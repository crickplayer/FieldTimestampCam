// Super Starter (Leagend JS300 / JS200) battery display
// ESP32-C3 Super Mini + 1.28" round GC9A01 240x240 TFT
//
// Protocol recovered from the "Super Starter" Android app (com.dc.js200):
//   * BLE service FFF0, write FFF3 (write-without-response), notify FFF4.
//   * Every message is AES-128 encrypted, each 16-byte block on its own
//     (app uses AES/CBC/NoPadding with a zero IV per block = ECB).
//     Commands shorter than 16 bytes are zero padded.
//   * App start-up sequence (read-only parts reproduced here):
//       D1 55 01 01  -> version reply  D1 55 01 ...
//       D1 55 02 00 01 -> "genuine" reply, only if version byte 5 == 00
//                         (this firmware: only as a fallback, see below)
//       D1 55 04     -> starter start-count reply D1 55 04 ...
//       D1 55 07     -> live data: D1 55 07 FF (ack) then D1 55 07 <data>
//   * The booster also advertises 16 encrypted bytes of manufacturer data
//     with the car-battery voltage/percent, readable without connecting.
//
// This firmware never sends start/boost, firmware-update, clock, battery-type
// or history commands.

#include <Arduino.h>
#include <stdarg.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>
#include <NimBLEDevice.h>
#include "mbedtls/aes.h"
#include "ota.h"  // Wi-Fi update: keep in every build
#include "ui.h"   // screen drawing (also used by tools/ui-preview)
#include "home.h" // home Wi-Fi + Home Assistant (MQTT discovery)
#include <Preferences.h>

// Screen upside down? The enclosure mounts the display with its header at the
// top, so the image is flipped 180 degrees there. Double-tap BOOT to toggle;
// the choice is saved in flash (NVS).
static Preferences prefs;
static bool screenFlip = false;

// ----------------------------------------------------------------------------
// User settings
// ----------------------------------------------------------------------------
// Lock onto one booster by MAC (lower case, e.g. "3c:ab:72:4e:7e:3d").
// Leave empty to use the first Super Starter found.
static const char *PINNED_MAC = "";

// true  = connect for full live data (car + starter + temperature).
//         While the ESP32 is connected, the phone app cannot connect.
// false = listen to broadcasts only (car battery only, phone app unaffected).
static const bool CONNECT_FOR_LIVE = true;

// The app answers "genuine" (D1 55 02 00 01) whenever the booster's version
// reply has byte 5 == 00. This firmware first tries WITHOUT it and only sends
// it if the booster then refuses to stream live data. Set false to never send.
static const bool SEND_GENUINE_REPLY = true;

// Display wiring (unchanged from the Schematik build)
static const int PIN_SCK = 4;
static const int PIN_MOSI = 6;
static const int PIN_CS = 7;
static const int PIN_DC = 3;
static const int PIN_RST = 10;

// ----------------------------------------------------------------------------
// Protocol constants
// ----------------------------------------------------------------------------
static const uint8_t AES_KEY[16] = {'l', 'e', 'a', 'g', 'e', 'n', 'd', 0xFF,
                                    0xFE, '0', '1', '0', '0', '0', '0', '@'};
static const NimBLEUUID SVC_UUID("fff0");
static const NimBLEUUID WRITE_UUID("fff3");
static const NimBLEUUID NOTIFY_UUID("fff4");

static const uint32_t CONNECT_TIMEOUT_MS = 10000;  // NimBLE 2.x: milliseconds
static const uint32_t STALE_MS = 8000;
static const uint32_t BROADCAST_STALE_MS = 30000;     // after this: dim "old" values
static const uint32_t BROADCAST_FORGET_MS = 900000;   // after this: show dashes

// ----------------------------------------------------------------------------
// State
// ----------------------------------------------------------------------------
Adafruit_GC9A01A tft(PIN_CS, PIN_DC, PIN_RST);

struct LiveData {
  bool valid = false;
  uint32_t at = 0;
  int carStatus = 0;       // -1 not connected, 0 normal, 1 low, 2 charging, 3 engine
  int carPct = 0;
  uint16_t carCentiV = 0;
  int starterStatus = 0;   // 0 idle, 1 discharging, 2 charging
  int starterPct = 0;
  uint16_t starterCentiV = 0;
  int starterTemp = 0;
  uint8_t flags = 0;       // byte 15 status bits
  bool engineOn = false;   // byte 24 == 01
};

struct AdvData {
  bool valid = false;
  uint32_t at = 0;
  int carStatus = 0;
  int carPct = 0;
  uint16_t carCentiV = 0;
  int rssi = 0;
  uint16_t crankCentiV = 0;  // bytes 11-12: last cranking voltage
  int crankState = 0;        // byte 13
};

struct RxPacket {
  uint8_t len;
  uint8_t data[64];
};

enum LinkState { SEARCHING, CONNECTING, HANDSHAKE, LIVE, BACKOFF };
enum HsStep { HS_START, HS_VERSION, HS_GENUINE, HS_STARTS, HS_LIVE_REQ, HS_DONE };

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static QueueHandle_t rxQueue;
static LiveData live;
static AdvData adv;

static volatile bool targetSeen = false;
static NimBLEAddress targetAddr;
static String targetName;

static NimBLEClient *client = nullptr;
static NimBLERemoteCharacteristic *writeChr = nullptr;
static volatile int lastDisconnectReason = 0;

static LinkState linkState = SEARCHING;
static HsStep hs = HS_START;
static uint32_t hsDeadline = 0;
static uint32_t nextConnectAt = 0;
static uint32_t lastLiveRequest = 0;
static int failedConnects = 0;
static String lastError = "";  // shown on screen under the status line
// Link diagnostics, shown on screen when a connection drops.
static uint32_t txCount = 0, rxCount = 0, connectedAt = 0;
static uint16_t linkMtu = 0;
static const char *selfDrop = nullptr;  // set when this firmware hangs up itself
static int lastErrCode = 0;    // NimBLE error from the last connect attempt
static String errHistory;      // last three connect error codes, e.g. "13,6,16"

static void noteConnectError(int code) {
  lastErrCode = code;
  errHistory = errHistory.length() ? errHistory + "," + String(code) : String(code);
  // keep only the last three codes
  int commas = 0;
  for (char c : errHistory) commas += c == ',';
  while (commas-- > 2) errHistory = errHistory.substring(errHistory.indexOf(',') + 1);
  lastError = "conn err " + errHistory;
}
static float fwVersion = 0;
static long startCount = -1;   // starter start counter (D1 55 04 reply)
static int uiPage = 0;         // 0 gauges, 1 details (short BOOT tap)
static uint32_t uiPageAt = 0;
static GFXcanvas16 *frame = nullptr;  // off-screen frame: flicker-free drawing

// Age of a timestamp taken with millis(). Never wraps when the timestamp is a
// little newer than a "now" read earlier in the same loop pass (that wrap made
// the 45 s no-data timeout fire after 3 s).
static inline uint32_t ageMs(uint32_t t) {
  uint32_t n = millis();
  return (int32_t)(n - t) > 0 ? n - t : 0;
}
static bool boosterAsksGenuine = false;  // version reply byte 5 == 00
static bool genuineSent = false;
static int liveRequestsNoData = 0;
static String statusLine = "Searching...";

// ----------------------------------------------------------------------------
// Crypto helpers
// ----------------------------------------------------------------------------
static void aesBlock(const uint8_t *in, uint8_t *out, bool encrypt) {
  mbedtls_aes_context ctx;
  mbedtls_aes_init(&ctx);
  if (encrypt)
    mbedtls_aes_setkey_enc(&ctx, AES_KEY, 128);
  else
    mbedtls_aes_setkey_dec(&ctx, AES_KEY, 128);
  mbedtls_aes_crypt_ecb(&ctx, encrypt ? MBEDTLS_AES_ENCRYPT : MBEDTLS_AES_DECRYPT,
                        in, out);
  mbedtls_aes_free(&ctx);
}

static size_t decryptPacket(const uint8_t *in, size_t len, uint8_t *out) {
  size_t blocks = len / 16;
  for (size_t i = 0; i < blocks; i++) aesBlock(in + i * 16, out + i * 16, false);
  return blocks * 16;
}

static String toHex(const uint8_t *d, size_t n) {
  static const char *h = "0123456789ABCDEF";
  String s;
  s.reserve(n * 2);
  for (size_t i = 0; i < n; i++) {
    s += h[d[i] >> 4];
    s += h[d[i] & 15];
  }
  return s;
}

// ----------------------------------------------------------------------------
// BLE: scanning
// ----------------------------------------------------------------------------
static bool nameLooksLikeBooster(const std::string &name) {
  if (name.find("Super Starter") != std::string::npos) return true;
  if (name.rfind("JS", 0) == 0 && name.size() >= 5 && isdigit((uint8_t)name[2]))
    return true;
  return false;
}

// Returns true if the advertisement carried valid encrypted booster data.
static bool decodeAdvert(const NimBLEAdvertisedDevice *dev) {
  const std::vector<uint8_t> &p = dev->getPayload();
  size_t i = 0;
  while (i + 1 < p.size()) {
    uint8_t adLen = p[i];
    if (adLen == 0 || i + 1 + adLen > p.size()) break;
    uint8_t adType = p[i + 1];
    // App looks for "11FF" or "12FF": manufacturer data of 16 or 17 bytes.
    if (adType == 0xFF && (adLen == 0x11 || adLen == 0x12)) {
      uint8_t plain[16];
      aesBlock(&p[i + 2], plain, false);
      char mac[18];
      snprintf(mac, sizeof(mac), "%02x:%02x:%02x:%02x:%02x:%02x", plain[0],
               plain[1], plain[2], plain[3], plain[4], plain[5]);
      if (dev->getAddress().toString() == std::string(mac)) {
        AdvData a;
        a.valid = true;
        a.at = millis();
        a.carPct = plain[8];
        a.carStatus = plain[9];
        a.carCentiV = (plain[6] << 8) | plain[7];  // 11-12 = last crank voltage
        a.rssi = dev->getRSSI();
        a.crankCentiV = (plain[11] << 8) | plain[12];
        a.crankState = plain[13];
        if (a.carPct <= 100 && a.carCentiV < 2000) {
          portENTER_CRITICAL(&mux);
          adv = a;
          portEXIT_CRITICAL(&mux);
          return true;
        }
      }
    }
    i += adLen + 1;
  }
  return false;
}

class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice *dev) override {
    std::string addr = dev->getAddress().toString();
    if (strlen(PINNED_MAC) && addr != PINNED_MAC) return;

    bool hasData = decodeAdvert(dev);
    bool looks = nameLooksLikeBooster(dev->getName()) ||
                 dev->isAdvertisingService(SVC_UUID);
    if (!hasData && !looks) return;

    if (!targetSeen) {
      Serial.printf("[scan] booster found: %s name='%s' rssi=%d data=%s\r\n",
                    addr.c_str(), dev->getName().c_str(), dev->getRSSI(),
                    hasData ? "yes" : "no");
    }
    portENTER_CRITICAL(&mux);
    targetAddr = dev->getAddress();
    portEXIT_CRITICAL(&mux);
    if (dev->getName().size()) targetName = dev->getName().c_str();
    targetSeen = true;
  }
} scanCallbacks;

static void startScan() {
  NimBLEScan *scan = NimBLEDevice::getScan();
  if (scan->isScanning()) return;
  scan->setScanCallbacks(&scanCallbacks, true);  // want duplicates: live adverts
  scan->setActiveScan(true);                     // name is in the scan response
  scan->setInterval(100);
  // Wi-Fi and Bluetooth share one radio: scan less of the time when the
  // home Wi-Fi link is on, so Wi-Fi gets its share.
  scan->setWindow(homeEnabled() ? 30 : 80);
  scan->start(0, false, true);                   // scan until stopped
}

// ----------------------------------------------------------------------------
// BLE: connection
// ----------------------------------------------------------------------------
static void onNotify(NimBLERemoteCharacteristic *, uint8_t *data, size_t len, bool) {
  RxPacket pkt;
  pkt.len = len > sizeof(pkt.data) ? sizeof(pkt.data) : len;
  memcpy(pkt.data, data, pkt.len);
  xQueueSend(rxQueue, &pkt, 0);
}

class ClientCallbacks : public NimBLEClientCallbacks {
  void onConnect(NimBLEClient *c) override {
    Serial.printf("[ble] connected to %s\r\n", c->getPeerAddress().toString().c_str());
  }
  void onDisconnect(NimBLEClient *, int reason) override {
    lastDisconnectReason = reason;
    Serial.printf("[ble] disconnected, reason %d (0x%X)\r\n", reason, reason);
  }
} clientCallbacks;

static bool sendCmd(const uint8_t *cmd, size_t len) {
  if (!writeChr || !client || !client->isConnected() || len > 16) return false;
  uint8_t padded[16] = {0}, enc[16];
  memcpy(padded, cmd, len);
  aesBlock(padded, enc, true);
  bool ok = writeChr->writeValue(enc, 16, false);
  if (ok) txCount++;
  Serial.printf("[tx] %s -> %s\r\n", toHex(cmd, len).c_str(), ok ? "ok" : "FAILED");
  return ok;
}

static void setStatus(const String &s) {
  if (s != statusLine) {
    statusLine = s;
    Serial.println("[status] " + s);
  }
}

static void resetBleStack() {
  Serial.printf("[ble] resetting Bluetooth stack after error %d\r\n", lastErrCode);
  NimBLEDevice::getScan()->stop();
  NimBLEDevice::deinit(true);  // drops every connection and the client object
  client = nullptr;
  writeChr = nullptr;
  delay(200);
  NimBLEDevice::init("BoosterDisplay");
  NimBLEDevice::setMTU(247);
}

static bool connectBooster() {
  NimBLEAddress addr;
  portENTER_CRITICAL(&mux);
  addr = targetAddr;
  portEXIT_CRITICAL(&mux);

  NimBLEDevice::getScan()->stop();
  delay(100);
  linkState = CONNECTING;
  setStatus("Connecting...");

  if (!client) {
    client = NimBLEDevice::createClient();
    client->setClientCallbacks(&clientCallbacks, false);
    client->setConnectTimeout(CONNECT_TIMEOUT_MS);
    client->setConnectionParams(12, 24, 0, 400);
  }

  Serial.printf("[ble] connecting to %s (type %d)\r\n", addr.toString().c_str(),
                addr.getType());
  if (!client->connect(addr, true, false, true)) {
    int err = client->getLastError();
    Serial.printf("[ble] connect failed, error %d\r\n", err);
    noteConnectError(err);
    return false;
  }

  NimBLERemoteService *svc = client->getService(SVC_UUID);
  if (!svc) {
    Serial.println("[ble] service FFF0 not found");
    lastError = "no FFF0 service";
    client->disconnect();
    return false;
  }
  NimBLERemoteCharacteristic *notifyChr = svc->getCharacteristic(NOTIFY_UUID);
  writeChr = svc->getCharacteristic(WRITE_UUID);
  if (!notifyChr || !writeChr) {
    Serial.println("[ble] FFF3/FFF4 not found");
    lastError = "no FFF3/FFF4";
    client->disconnect();
    writeChr = nullptr;
    return false;
  }
  if (!notifyChr->subscribe(true, onNotify, true)) {
    Serial.println("[ble] enabling FFF4 notifications failed");
    lastError = "notify err " + String(client->getLastError());
    client->disconnect();
    writeChr = nullptr;
    return false;
  }
  Serial.printf("[ble] ready, MTU %u\r\n", client->getMTU());
  xQueueReset(rxQueue);
  boosterAsksGenuine = false;
  genuineSent = false;
  liveRequestsNoData = 0;
  txCount = rxCount = 0;
  connectedAt = millis();
  linkMtu = client->getMTU();
  selfDrop = nullptr;
  linkState = HANDSHAKE;
  hs = HS_START;
  hsDeadline = millis() + 500;  // app waits 500 ms before the first command
  setStatus("Handshake...");
  return true;
}

// ----------------------------------------------------------------------------
// Protocol handling
// ----------------------------------------------------------------------------
static void requestLive() {
  static const uint8_t cmd[] = {0xD1, 0x55, 0x07};
  sendCmd(cmd, sizeof(cmd));
  lastLiveRequest = millis();
  liveRequestsNoData++;
  hs = HS_LIVE_REQ;
  hsDeadline = millis() + 3000;
}

static void advanceHandshake() {
  switch (hs) {
    case HS_START: {
      static const uint8_t cmd[] = {0xD1, 0x55, 0x01, 0x01};  // version
      sendCmd(cmd, sizeof(cmd));
      hs = HS_VERSION;
      hsDeadline = millis() + 2500;
      break;
    }
    case HS_VERSION: {  // version reply received or timed out

      static const uint8_t cmd[] = {0xD1, 0x55, 0x04};  // starter start count
      sendCmd(cmd, sizeof(cmd));
      hs = HS_STARTS;
      hsDeadline = millis() + 2000;
      break;
    }
    case HS_GENUINE:
    case HS_STARTS:
    case HS_LIVE_REQ:
      requestLive();
      break;
    case HS_DONE:
      break;
  }
}

static void parseLive(const uint8_t *b) {
  LiveData d;
  d.valid = true;
  d.at = millis();
  d.carStatus = b[5];
  d.carPct = b[6];
  d.carCentiV = (b[7] << 8) | b[8];
  d.starterTemp = b[9] == 1 ? -(int)b[10] : (int)b[10];
  d.starterStatus = b[11];
  d.starterPct = b[12];
  d.starterCentiV = (b[13] << 8) | b[14];
  d.flags = b[15];
  d.engineOn = b[24] == 0x01;
  if (d.flags & 0x40) d.carStatus = -1;               // battery not connected
  else if (d.engineOn) d.carStatus = 3;               // engine running flag
  if (d.carPct > 100 || d.starterPct > 100) return;   // corrupt frame
  portENTER_CRITICAL(&mux);
  live = d;
  portEXIT_CRITICAL(&mux);
}

static void handlePacket(const RxPacket &pkt) {
  rxCount++;
  uint8_t plain[64] = {0};
  size_t n = decryptPacket(pkt.data, pkt.len, plain);
  if (n < 16) {
    Serial.printf("[rx] short packet (%u bytes): %s\r\n", pkt.len,
                  toHex(pkt.data, pkt.len).c_str());
    return;
  }
  if (plain[0] != 0xD1 || plain[1] != 0x55) {
    Serial.printf("[rx] unknown: %s\r\n", toHex(plain, n).c_str());
    return;
  }
  uint8_t type = plain[2];
  if (type != 0x07 || plain[3] == 0xFF)
    Serial.printf("[rx] %s\r\n", toHex(plain, n).c_str());

  switch (type) {
    case 0x01:  // version
      fwVersion = plain[3] + plain[4] / 10.0f;
      Serial.printf("[proto] firmware %.1f, verified flag %02X, battery type %u\r\n",
                    fwVersion, plain[5], plain[6]);
      boosterAsksGenuine = plain[5] == 0x00;
      if (hs == HS_VERSION) advanceHandshake();
      break;
    case 0x02:
      Serial.printf("[proto] genuine reply result %02X\r\n", plain[3]);
      if (hs == HS_GENUINE) advanceHandshake();
      break;
    case 0x04:
      startCount = ((long)plain[3] << 24) | ((long)plain[4] << 16) | (plain[5] << 8) | plain[6];
      Serial.printf("[proto] starter start count %lu\r\n",
                    (unsigned long)((plain[3] << 24) | (plain[4] << 16) |
                                    (plain[5] << 8) | plain[6]));
      if (hs == HS_STARTS) advanceHandshake();
      break;
    case 0x07:
      if (plain[3] == 0xFF) {
        Serial.println("[proto] live data acknowledged");
        hs = HS_DONE;
      } else if (n >= 32) {
        parseLive(plain);
        if (liveRequestsNoData) {
          Serial.printf("[proto] live data flowing (genuine reply %s)\r\n",
                        genuineSent ? "WAS needed" : "not needed");
        }
        liveRequestsNoData = 0;
        hs = HS_DONE;
        linkState = LIVE;
      }
      break;
    default:
      break;  // alarms, history, CCA results: logged above, ignored
  }
}

// ----------------------------------------------------------------------------
// Display: build a UiModel from the current state, draw it with ui.cpp
// ----------------------------------------------------------------------------
static void setSide(UiSide &s, uint16_t cv, int pct, const char *pill, uint16_t col,
                    bool stale = false) {
  s.has = true;
  s.stale = stale;
  s.centiV = cv;
  s.pct = pct;
  s.color = col;
  snprintf(s.pill, sizeof(s.pill), "%s", pill);
}

static void carStatusInfo(int st, const char *&text, uint16_t &col) {
  switch (st) {
    case -1: text = "NO BATTERY"; col = ui::RED; break;
    case 1: text = "LOW BATTERY"; col = ui::RED; break;
    case 2: text = "CHARGING"; col = ui::CYAN; break;
    case 3: text = "ENGINE ON"; col = ui::CYAN; break;
    default: text = "NORMAL"; col = ui::GREEN; break;
  }
}

static void starterStatusInfo(const LiveData &d, const char *&text, uint16_t &col) {
  if (d.flags & 0x10) { text = "TOO HOT"; col = ui::RED; return; }
  if (d.flags & 0x20) { text = "TOO COLD"; col = ui::ORANGE; return; }
  if (d.flags & 0x01) { text = "FAULT"; col = ui::RED; return; }
  if (!(d.flags & 0x04)) { text = "OFF"; col = ui::MUTED; return; }
  if (d.starterStatus == 2) { text = "CHARGING"; col = ui::CYAN; return; }
  if (d.starterStatus == 1) { text = "DISCHARGING"; col = ui::ORANGE; return; }
  text = "IDLE";
  col = d.starterPct >= 50 ? ui::GREEN : d.starterPct >= 25 ? ui::ORANGE : ui::RED;
}

static void addRow(UiModel &m, const char *label, uint16_t col, const char *fmt, ...) {
  if (m.rowCount >= 8) return;
  UiRow &r = m.rows[m.rowCount++];
  snprintf(r.label, sizeof(r.label), "%s", label);
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(r.value, sizeof(r.value), fmt, ap);
  va_end(ap);
  r.color = col;
}

static void buildModel(UiModel &m) {
  memset(&m, 0, sizeof(m));
  LiveData d;
  AdvData a;
  portENTER_CRITICAL(&mux);
  d = live;
  a = adv;
  portEXIT_CRITICAL(&mux);

  bool liveFresh = d.valid && linkState == LIVE && ageMs(d.at) < STALE_MS;
  bool advFresh = a.valid && ageMs(a.at) < BROADCAST_STALE_MS;
  bool advOld = a.valid && !advFresh && ageMs(a.at) < BROADCAST_FORGET_MS;
  m.page = uiPage;

  // Car: live data first, then broadcast, then last known broadcast (dimmed).
  const char *txt;
  uint16_t col;
  if (liveFresh) {
    carStatusInfo(d.carStatus, txt, col);
    setSide(m.car, d.carCentiV, d.carPct, txt, col);
  } else if (advFresh) {
    carStatusInfo(a.carStatus, txt, col);
    setSide(m.car, a.carCentiV, a.carPct, txt, col);
  } else if (advOld) {
    char ago[20];
    snprintf(ago, sizeof(ago), "%lu MIN AGO", (unsigned long)(ageMs(a.at) / 60000 + 1));
    setSide(m.car, a.carCentiV, a.carPct, ago, ui::MUTED, true);
  } else {
    m.car.color = ui::DIM;
  }

  // Starter: only over the live connection.
  if (liveFresh) {
    starterStatusInfo(d, txt, col);
    setSide(m.starter, d.starterCentiV, d.starterPct, txt, col);
    m.hasTemp = true;
    m.tempF = (d.starterTemp * 9 + 160) / 5;  // C -> F, rounded
    m.tempColor = d.starterTemp >= 60 ? ui::RED
                : d.starterTemp >= 50 ? ui::ORANGE
                : d.starterTemp <= -10 ? ui::CYAN : ui::MUTED;
  } else {
    m.starter.color = ui::DIM;
  }

  // Link state + one line of detail (error first, else what it's doing).
  if (liveFresh) {
    snprintf(m.link, sizeof(m.link), "LIVE");
    m.linkColor = ui::GREEN;
  } else if (advFresh) {
    snprintf(m.link, sizeof(m.link), "BROADCAST");
    m.linkColor = ui::CYAN;
  } else {
    bool busy = linkState == CONNECTING || linkState == HANDSHAKE;
    snprintf(m.link, sizeof(m.link), "%s", busy ? "CONNECTING" : "SEARCHING");
    m.linkColor = ui::ORANGE;
  }
  if (!liveFresh) {
    if (lastError.length()) {
      snprintf(m.sub, sizeof(m.sub), "%s", lastError.c_str());
      m.subColor = ui::RED;
    } else if (CONNECT_FOR_LIVE) {
      String st = statusLine;
      st.toLowerCase();
      snprintf(m.sub, sizeof(m.sub), "%s", st.c_str());
      m.subColor = ui::MUTED;
    }
  }
  const char *why = otaResetReason();
  snprintf(m.version, sizeof(m.version), "v%s %s%s%s%s", FW_VERSION, otaSlotName(),
           why[0] ? " " : "", why, homeOnline() ? " HA" : "");
  m.versionColor = why[0] ? ui::RED : ui::DIM;

  // Details page rows (only built while that page shows: the signal strength
  // changes constantly and would force a redraw of the gauges page)
  if (m.page != 1) return;
  if (m.car.has)
    addRow(m, "Car battery", m.car.stale ? ui::MUTED : m.car.color, "%u.%02u V  %d%%",
           m.car.centiV / 100, m.car.centiV % 100, m.car.pct);
  else
    addRow(m, "Car battery", ui::DIM, "--");
  if (liveFresh) {
    addRow(m, "Starter", m.starter.color, "%u.%02u V  %d%%", d.starterCentiV / 100,
           d.starterCentiV % 100, d.starterPct);
    addRow(m, "Starter temp", m.tempColor, "%d\xB0" "F  %d\xB0" "C", m.tempF, d.starterTemp);
    if (d.engineOn) {
      // alternator check while the engine runs
      bool low = d.carCentiV < 1350, high = d.carCentiV > 1490;
      addRow(m, "Alternator", low || high ? ui::ORANGE : ui::GREEN, "%u.%02u V %s",
             d.carCentiV / 100, d.carCentiV % 100, low ? "LOW" : high ? "HIGH" : "OK");
    } else {
      addRow(m, "Engine", ui::MUTED, "off");
    }
  } else {
    addRow(m, "Starter", ui::DIM, "--");
  }
  if (startCount >= 0) addRow(m, "Starts", ui::TEXT, "%ld", startCount);
  if (a.valid && a.crankCentiV > 0 && a.crankCentiV < 2000)
    addRow(m, "Last crank", a.crankCentiV < 960 ? ui::RED : ui::TEXT, "%u.%02u V",
           a.crankCentiV / 100, a.crankCentiV % 100);
  if (a.valid || fwVersion > 0) {
    char fw[10] = "";
    if (fwVersion > 0) snprintf(fw, sizeof(fw), "fw %.1f ", fwVersion);
    if (a.valid)
      addRow(m, "Booster", ui::TEXT, "%s %d dBm", fw, a.rssi);
    else
      addRow(m, "Booster", ui::TEXT, "%s", fw);
  }
  addRow(m, "Home Asst", homeOnline() ? ui::GREEN : homeEnabled() ? ui::ORANGE : ui::DIM,
         "%s", homeStatusText());
}

// Readings for Home Assistant: the same sources as the screen, but last-known
// values are kept longer (with their age) because nobody is looking at them
// live from far away.
static void carStatusName(int st, char *out, size_t n) {
  const char *t = st == -1 ? "No battery" : st == 1 ? "Low battery" : st == 2 ? "Charging"
                : st == 3 ? "Engine on" : "Normal";
  snprintf(out, n, "%s", t);
}

static void buildHomeSnapshot(HomeSnapshot &s, const char *link) {
  LiveData d;
  AdvData a;
  portENTER_CRITICAL(&mux);
  d = live;
  a = adv;
  portEXIT_CRITICAL(&mux);
  const uint32_t KEEP_MS = BROADCAST_FORGET_MS;   // 15 min
  bool liveOk = d.valid && ageMs(d.at) < KEEP_MS;
  bool advOk = a.valid && ageMs(a.at) < KEEP_MS;
  // car: the newer of live data and broadcast
  bool useLive = liveOk && (!advOk || (int32_t)(d.at - a.at) >= 0);
  if (useLive || advOk) {
    s.hasCar = true;
    s.carCentiV = useLive ? d.carCentiV : a.carCentiV;
    s.carPct = useLive ? d.carPct : a.carPct;
    int st = useLive ? d.carStatus : a.carStatus;
    carStatusName(st, s.carStatus, sizeof(s.carStatus));
    s.carLow = st == 1;
    s.carAgeS = ageMs(useLive ? d.at : a.at) / 1000;
    snprintf(s.carSource, sizeof(s.carSource), "%s", useLive ? "live" : "broadcast");
    s.engineOn = st == 3;
  }
  // starter: live data only, up to 5 min old
  if (d.valid && ageMs(d.at) < 300000) {
    s.hasStarter = true;
    s.starterCentiV = d.starterCentiV;
    s.starterPct = d.starterPct;
    const char *txt;
    uint16_t col;
    starterStatusInfo(d, txt, col);
    // "LOW BATTERY" style -> "Low battery"
    snprintf(s.starterStatus, sizeof(s.starterStatus), "%s", txt);
    for (char *p = s.starterStatus + 1; *p; p++) *p = tolower(*p);
    s.tempC = d.starterTemp;
    s.engineOn = d.engineOn || s.engineOn;
  }
  if (a.valid && a.crankCentiV > 0 && a.crankCentiV < 2000) {
    s.hasCrank = true;
    s.crankCentiV = a.crankCentiV;
  }
  if (a.valid && ageMs(a.at) < 60000) {
    s.hasRssi = true;
    s.boosterRssi = a.rssi;
  }
  s.starts = startCount;
  snprintf(s.link, sizeof(s.link), "%s", link);
}

// Draw only when something on screen changed.
static void render(bool force = false) {
  static UiModel last;
  static bool drawn = false;
  UiModel m;
  buildModel(m);
  if (!force && drawn && memcmp(&m, &last, sizeof(m)) == 0) return;
  last = m;
  drawn = true;
  if (frame) {
    uiDraw(*frame, m);
    tft.drawRGBBitmap(0, 0, frame->getBuffer(), 240, 240);
  } else {
    uiDraw(tft, m);  // not enough memory for a frame: draw directly
  }
}

// Called by ota.cpp just before Wi-Fi update mode starts: give its memory back.
void otaOnEnterUpdateMode() {
  homeStop();  // update mode takes over Wi-Fi
  delete frame;
  frame = nullptr;
}

// ----------------------------------------------------------------------------
// Main
// ----------------------------------------------------------------------------
void setup() {
  SPI.begin(PIN_SCK, -1, PIN_MOSI, PIN_CS);
  tft.begin(16000000);  // 16 MHz: reliable over jumper wires
  prefs.begin("ui", false);
  screenFlip = prefs.getBool("flip", false);
  tft.setRotation(screenFlip ? 2 : 0);
  uiDrawSplash(tft, "v" FW_VERSION);

  Serial.begin(115200);
  // Give a USB serial console up to 3 s to attach so the boot lines are seen.
  for (uint32_t t0 = millis(); !Serial && millis() - t0 < 3000;) delay(10);
  Serial.println("\nSuper Starter display starting");
  otaSetup();

  rxQueue = xQueueCreate(16, sizeof(RxPacket));

  // Home Wi-Fi first, then Bluetooth: both must fit. The screen frame comes
  // last because it is the part that can be done without.
  homeSetup();
  NimBLEDevice::init("BoosterDisplay");
  NimBLEDevice::setMTU(247);

  // Off-screen frame (115 KB) for flicker-free drawing. Only if enough memory
  // stays free for Wi-Fi and a Bluetooth connection; otherwise draw directly
  // (a little flicker).
  const uint32_t FRAME = 240 * 240 * 2;
  const uint32_t reserve = homeEnabled() ? 60000 : 30000;
  Serial.printf("[ui] free heap before frame: %u (largest block %u)\r\n",
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
  if (ESP.getFreeHeap() >= FRAME + reserve && ESP.getMaxAllocHeap() >= FRAME + 64) {
    frame = new GFXcanvas16(240, 240);
    if (!frame->getBuffer()) {
      delete frame;
      frame = nullptr;
    }
  }
  Serial.printf("[ui] frame %s, free heap %u\r\n", frame ? "ok" : "unavailable",
                (unsigned)ESP.getFreeHeap());

  // Self-test the decoder with a frame captured from a real JS300.
  const uint8_t sample[16] = {0x6b, 0x8a, 0xdc, 0x7c, 0xb0, 0xa4, 0x0e, 0xb5,
                              0xe2, 0xe8, 0x36, 0x29, 0x25, 0x8d, 0x0e, 0x2c};
  uint8_t out[16];
  aesBlock(sample, out, false);
  bool ok = out[0] == 0xD1 && out[1] == 0x55 && out[2] == 0x07 && out[6] == 81;
  Serial.printf("Decoder self-test: %s (%s)\r\n", ok ? "PASS" : "FAIL",
                toHex(out, 16).c_str());

  startScan();
}

void loop() {
  // Wi-Fi update handling and the 20 s rollback confirmation come first.
  otaLoop();
  if (otaActive()) {
    delay(2);
    return;
  }

  uint32_t now = millis();

  RxPacket pkt;
  while (xQueueReceive(rxQueue, &pkt, 0) == pdTRUE) handlePacket(pkt);

  bool connected = client && client->isConnected();

  switch (linkState) {
    case SEARCHING:
    case BACKOFF:
      if (!NimBLEDevice::getScan()->isScanning()) startScan();
      if (!targetSeen) {
        setStatus("Searching...");
      } else if (!CONNECT_FOR_LIVE) {
        setStatus("Listening");
      } else if ((int32_t)(now - nextConnectAt) >= 0) {
        lastErrCode = 0;
        if (connectBooster()) {
          failedConnects = 0;
          lastError = "";
          errHistory = "";
        } else {
          failedConnects++;
          // 6 = no free connection slot, 16 = client still "not disconnected":
          // a stale connection is stuck in the stack. Reset Bluetooth to clear
          // it, but never while a live link is up (that used to cut it).
          bool linkUp = client && client->isConnected();
          if (linkUp) client->disconnect();  // clean close, then retry
          writeChr = nullptr;
          if ((lastErrCode == 6 || lastErrCode == 16) && !linkUp) resetBleStack();
          // Back off: 5 s, then 15 s, then 60 s (lets the phone app connect).
          // Scan between attempts so broadcast data keeps updating; back off
          // further after repeated failures (also gives the phone app a chance).
          uint32_t wait = failedConnects < 3 ? 15000 : failedConnects < 6 ? 30000 : 60000;
          nextConnectAt = millis() + wait;
          linkState = BACKOFF;
          setStatus("retry in " + String(wait / 1000) + "s");
          startScan();
        }
      }
      break;

    case CONNECTING:
      break;

    case HANDSHAKE:
      if (!connected) break;
      if ((hs == HS_LIVE_REQ || hs == HS_DONE) && liveRequestsNoData >= 3 &&
          boosterAsksGenuine && SEND_GENUINE_REPLY && !genuineSent) {
        // Booster won't stream without it: answer like the app does.
        static const uint8_t cmd[] = {0xD1, 0x55, 0x02, 0x00, 0x01};
        Serial.println("[proto] no live data, sending the app's genuine reply");
        sendCmd(cmd, sizeof(cmd));
        genuineSent = true;
        hs = HS_GENUINE;
        hsDeadline = now + 2000;
      }
      if ((int32_t)(now - hsDeadline) >= 0) advanceHandshake();
      if (hs == HS_DONE && ageMs(lastLiveRequest) > 6000) requestLive();
      break;

    case LIVE: {
      LiveData d;
      portENTER_CRITICAL(&mux);
      d = live;
      portEXIT_CRITICAL(&mux);
      if (connected && ageMs(d.at) > 5000 && ageMs(lastLiveRequest) > 5000) {
        Serial.println("[proto] live data paused, asking again");
        requestLive();
      }
      if (connected && ageMs(d.at) > 45000) {
        Serial.println("[proto] no data for 45 s, reconnecting");
        selfDrop = "NODATA";
        client->disconnect();
      }
      break;
    }
  }

  // Re-read the link state: connectBooster() above may have just connected,
  // and the value read at the top of loop() would wrongly say "not connected"
  // (that stale value used to tear down every fresh connection).
  now = millis();
  connected = client && client->isConnected();
  if ((linkState == HANDSHAKE || linkState == LIVE) && connected)
    linkMtu = client->getMTU();  // track MTU exchange result
  if (linkState == HANDSHAKE || linkState == LIVE) {
    if (!connected) {
      Serial.printf("[ble] link lost (reason %d)\r\n", lastDisconnectReason);
      // e.g. "534 VER r0/1 31s m247": reason, step reached, packets
      // received/sent, seconds connected, negotiated MTU.
      const char *step = selfDrop ? selfDrop
                       : linkState == LIVE ? "LIVE"
                       : hs == HS_START ? "START" : hs == HS_VERSION ? "VER"
                       : hs == HS_GENUINE ? "GEN" : hs == HS_STARTS ? "CNT"
                       : hs == HS_LIVE_REQ ? "REQ" : "ACK";
      writeChr = nullptr;
      linkState = BACKOFF;
      nextConnectAt = now + 5000;
      lastError = String(lastDisconnectReason) + " " + step + " r" + String(rxCount) +
                  "/" + String(txCount) + " " + String(ageMs(connectedAt) / 1000) +
                  "s m" + String(linkMtu);
      Serial.println("[ble] link lost: " + lastError);
      setStatus("retry in 5s");
      startScan();
    } else if (linkState == HANDSHAKE) {
      setStatus("Waiting for data");
    }
  }

  static uint32_t lastBeat = 0;
  if (now - lastBeat > 5000) {
    lastBeat = now;
    Serial.printf("[alive] v%s %s %lus status='%s' booster_seen=%s home='%s' heap=%u\r\n",
                  FW_VERSION, otaSlotName(), (unsigned long)(now / 1000), statusLine.c_str(),
                  targetSeen ? "yes" : "no", homeStatusText(), (unsigned)ESP.getFreeHeap());
  }

  // Hand the readings to the Home Assistant link once a second.
  static uint32_t lastHome = 0;
  if (homeEnabled() && ageMs(lastHome) >= 1000) {
    lastHome = millis();
    UiModel m;
    buildModel(m);  // for the link text shown on screen
    HomeSnapshot s;
    buildHomeSnapshot(s, m.link);
    homeUpdate(s);
  }

  // Short BOOT tap: switch between gauges and details. Details go back to
  // the gauges after 30 s.
  if (otaTakeDoubleTap()) {
    screenFlip = !screenFlip;
    prefs.putBool("flip", screenFlip);
    tft.setRotation(screenFlip ? 2 : 0);
    Serial.printf("[ui] screen flip %s\r\n", screenFlip ? "on" : "off");
    render(true);
  }
  if (otaTakeShortPress()) {
    uiPage ^= 1;
    uiPageAt = millis();
    render(true);
  }
  if (uiPage == 1 && ageMs(uiPageAt) > 30000) uiPage = 0;

  static uint32_t lastDraw = 0;
  if (ageMs(lastDraw) > 250) {
    lastDraw = millis();
    render();
  }
  delay(10);
}
