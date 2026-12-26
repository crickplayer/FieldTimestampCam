#include "ota.h"

#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <NimBLEDevice.h>
#include <Adafruit_GC9A01A.h>
#include "esp_ota_ops.h"
#include "esp_system.h"

extern Adafruit_GC9A01A tft;

static const int PIN_BOOT = 9;                          // BOOT button, active low
static const uint32_t HOLD_MS = 1000;
static const uint32_t MARK_VALID_AFTER_MS = 20000;
static const uint32_t UPDATE_MODE_TIMEOUT_MS = 10UL * 60UL * 1000UL;

// Tell the Arduino core not to mark this image valid at boot; we do it after
// 20 s of stable running so a crashing build rolls back automatically.
bool verifyRollbackLater() { return true; }

static bool active = false;
static bool markedValid = false;
static bool waitRelease = false;
static uint32_t bootDownAt = 0;
static uint32_t activeSince = 0;
static WebServer *server = nullptr;
static String apName, apPass;

// Survives brownout, crash and watchdog resets (not power-on): lets the board
// go straight back into update mode with the same password after a restart.
static const uint32_t RTC_MAGIC = 0xB0057E12;
RTC_NOINIT_ATTR static uint32_t rtcMagic;
RTC_NOINIT_ATTR static uint32_t rtcTries;
RTC_NOINIT_ATTR static char rtcPass[9];
static bool resumeUpdateMode = false;
static esp_reset_reason_t bootReason = ESP_RST_UNKNOWN;

static void clearResume() { rtcMagic = 0; rtcTries = 0; }

static void restartClean() {  // planned restart: don't resume update mode
  clearResume();
  delay(50);
  ESP.restart();
}

const char *otaResetReason() {
  switch (bootReason) {
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "watchdog";
    default: return "";
  }
}

static bool uploadOk = false;
static bool headerChecked = false;
static String uploadErr;
static size_t uploadBytes = 0;
static size_t uploadTotal = 0;
static uint32_t lastProgressDraw = 0;

const char *otaSlotName() {
  const esp_partition_t *p = esp_ota_get_running_partition();
  return p ? p->label : "?";
}

bool otaActive() { return active; }

static bool shortPress = false;   // single tap (reported 400 ms after release)
static bool doubleTap = false;
static bool tapPending = false;
static uint32_t lastTapAt = 0;
bool otaTakeShortPress() {
  bool p = shortPress;
  shortPress = false;
  return p;
}
bool otaTakeDoubleTap() {
  bool p = doubleTap;
  doubleTap = false;
  return p;
}

// Default: nothing to free. main.cpp overrides it to release its frame buffer.
__attribute__((weak)) void otaOnEnterUpdateMode() {}
// Default: no extra pages. home.cpp adds /settings (home Wi-Fi + Home Assistant).
__attribute__((weak)) void otaAddRoutes(WebServer &) {}

// ---------------------------------------------------------------- screen ----
static void center(const String &s, int y, int size, uint16_t col) {
  tft.setTextSize(size);
  tft.setTextColor(col, GC9A01A_BLACK);
  tft.setCursor(120 - (int)s.length() * 3 * size, y);
  tft.print(s);
}

static void drawUpdateScreen() {
  tft.fillScreen(GC9A01A_BLACK);
  center("UPDATE MODE", 34, 2, 0xFD20);
  center("Wi-Fi network", 62, 1, 0x9CF3);
  center(apName, 74, 2, GC9A01A_WHITE);
  center("Password", 100, 1, 0x9CF3);
  center(apPass, 112, 3, 0x07E8);
  center("Then open", 144, 1, 0x9CF3);
  center("192.168.4.1", 156, 2, 0x2E7F);
  center(String("v") + FW_VERSION + " " + otaSlotName(), 186, 1, 0x9CF3);
  center("Hold BOOT 1s to exit", 200, 1, 0x9CF3);
  if (strlen(otaResetReason()))
    center(String("restarted: ") + otaResetReason(), 212, 1, 0xF8A2);
}

static void drawProgress(const String &msg, int pct, uint16_t col) {
  tft.fillRect(30, 170, 180, 50, GC9A01A_BLACK);
  center(msg, 172, 1, col);
  if (pct >= 0) {
    tft.drawRect(40, 186, 160, 12, 0x9CF3);
    tft.fillRect(42, 188, (156 * pct) / 100, 8, col);
  }
}

// ------------------------------------------------------------------ web -----
static const char PAGE[] PROGMEM = R"HTML(<!doctype html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Booster display update</title><style>
body{font-family:sans-serif;background:#111;color:#eee;margin:0;padding:20px}
.card{max-width:420px;margin:auto;background:#1c1c1c;border-radius:12px;padding:20px}
h1{font-size:20px;margin:0 0 6px}p{color:#aaa;font-size:14px}
input,button{width:100%;margin-top:12px;font-size:16px}
button{padding:12px;border:0;border-radius:8px;background:#2a7;color:#fff}
progress{width:100%;height:18px;margin-top:12px}.warn{color:#fa0}
</style></head><body><div class="card">
<h1>Booster display update</h1>
<p>Running: v%VER% (%SLOT%)</p>
<p class="warn">Upload the file whose name ends in <b>WIFI-PAGE-ONLY.bin</b>.
The MERGED-USB file is for USB only and will be refused here.</p>
<input type="file" id="f" accept=".bin">
<button onclick="go()">Upload and install</button>
<progress id="p" max="100" value="0"></progress><p id="s"></p>
<p><a href="/settings" style="color:#6cf">Home Wi-Fi &amp; Home Assistant settings</a></p>
</div><script>
function go(){var f=document.getElementById('f').files[0];if(!f){alert('Choose a .bin file');return;}
var fd=new FormData();fd.append('update',f,f.name);var x=new XMLHttpRequest();
x.upload.onprogress=function(e){if(e.lengthComputable)document.getElementById('p').value=e.loaded*100/e.total;};
x.onload=function(){document.getElementById('s').innerHTML=x.responseText;};
x.onerror=function(){document.getElementById('s').innerText='Connection lost. If the board rebooted, the update probably worked.';};
document.getElementById('s').innerText='Uploading...';
x.open('POST','/update?size='+f.size);x.send(fd);}
</script></body></html>)HTML";

static void handleRoot() {
  String html = FPSTR(PAGE);
  html.replace("%VER%", FW_VERSION);
  html.replace("%SLOT%", otaSlotName());
  server->send(200, "text/html", html);
}

static void handleUpdateDone() {
  server->sendHeader("Connection", "close");
  if (uploadOk) {
    server->send(200, "text/plain",
                 "Update installed. The board is rebooting into the new firmware.");
    drawProgress("Installed - rebooting", 100, 0x07E8);
    Serial.println("[ota] update OK, rebooting");
    delay(800);
    restartClean();
  } else {
    server->send(400, "text/plain", "Update FAILED: " + uploadErr);
    drawProgress("FAILED: " + uploadErr.substring(0, 24), -1, 0xF8A2);
    Serial.println("[ota] update failed: " + uploadErr);
  }
}

static void handleUpload() {
  HTTPUpload &up = server->upload();
  switch (up.status) {
    case UPLOAD_FILE_START:
      uploadOk = false;
      headerChecked = false;
      uploadErr = "";
      uploadBytes = 0;
      uploadTotal = server->hasArg("size") ? server->arg("size").toInt() : 0;
      Serial.printf("[ota] upload start: %s (%u bytes)\r\n", up.filename.c_str(),
                    (unsigned)uploadTotal);
      if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) uploadErr = Update.errorString();
      drawProgress("Receiving...", 0, 0x2E7F);
      break;

    case UPLOAD_FILE_WRITE:
      if (uploadErr.length()) return;
      if (!headerChecked) {
        // An app image starts with 0xE9 and has the app descriptor magic
        // 0xABCD5432 at byte 32. The MERGED-USB file starts with the
        // bootloader, which does not, so it is refused here.
        const uint8_t *b = up.buf;
        if (up.currentSize < 36 || b[0] != 0xE9 || b[32] != 0x32 || b[33] != 0x54 ||
            b[34] != 0xCD || b[35] != 0xAB) {
          uploadErr = "not an app image - use the WIFI-PAGE-ONLY file";
          Update.abort();
          return;
        }
        headerChecked = true;
      }
      if (Update.write(up.buf, up.currentSize) != up.currentSize) {
        uploadErr = Update.errorString();
        Update.abort();
        return;
      }
      uploadBytes += up.currentSize;
      if (millis() - lastProgressDraw > 300) {
        lastProgressDraw = millis();
        int pct = uploadTotal ? (int)(uploadBytes * 100 / uploadTotal) : 50;
        drawProgress("Receiving " + String(uploadBytes / 1024) + " KB", min(pct, 99),
                     0x2E7F);
      }
      break;

    case UPLOAD_FILE_END:
      if (uploadErr.length()) return;
      if (Update.end(true)) {
        uploadOk = true;
        Serial.printf("[ota] wrote %u bytes\r\n", (unsigned)uploadBytes);
      } else {
        uploadErr = Update.errorString();
      }
      break;

    case UPLOAD_FILE_ABORTED:
      Update.abort();
      uploadErr = "upload aborted";
      break;
  }
}

static void enterUpdateMode() {
  Serial.println("[ota] entering update mode");
  active = true;
  activeSince = millis();
  otaOnEnterUpdateMode();  // let the app free memory (e.g. its screen frame)

  // Free the radio and RAM used by Bluetooth before starting Wi-Fi.
  NimBLEDevice::getScan()->stop();
  NimBLEDevice::deinit(true);

  uint64_t mac = ESP.getEfuseMac();
  char name[16];
  snprintf(name, sizeof(name), "Booster-%02X%02X", (uint8_t)(mac >> 32),
           (uint8_t)(mac >> 40));
  apName = name;
  if (resumeUpdateMode && rtcPass[8] == 0 && strlen(rtcPass) == 8) {
    apPass = rtcPass;  // same password as before the restart
  } else {
    char pass[9];
    snprintf(pass, sizeof(pass), "%08lu", (unsigned long)(esp_random() % 100000000UL));
    apPass = pass;
    memcpy(rtcPass, pass, 9);
    rtcTries = 0;
  }
  rtcMagic = RTC_MAGIC;
  resumeUpdateMode = false;

  WiFi.mode(WIFI_AP);
  WiFi.softAP(apName.c_str(), apPass.c_str());
  // Super Mini boards brown out / misbehave at full TX power: 8.5 dBm is plenty
  // for a phone next to the board.
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  Serial.printf("[ota] AP %s password %s ip %s\r\n", apName.c_str(), apPass.c_str(),
                WiFi.softAPIP().toString().c_str());

  server = new WebServer(80);
  server->on("/", HTTP_GET, handleRoot);
  server->on("/update", HTTP_POST, handleUpdateDone, handleUpload);
  otaAddRoutes(*server);
  server->onNotFound(handleRoot);
  server->begin();

  drawUpdateScreen();
}

// ------------------------------------------------------------ public api ----
void otaSetup() {
  pinMode(PIN_BOOT, INPUT_PULLUP);
  bootReason = esp_reset_reason();
  Serial.printf("[ota] reset reason %d %s\r\n", (int)bootReason, otaResetReason());
  if (bootReason == ESP_RST_POWERON || bootReason == ESP_RST_UNKNOWN ||
      bootReason == ESP_RST_SW || rtcMagic != RTC_MAGIC) {
    clearResume();
  } else if (rtcTries < 3) {
    rtcTries++;
    resumeUpdateMode = true;  // unexpected restart while in update mode
    Serial.printf("[ota] resuming update mode after %s (try %lu)\r\n",
                  otaResetReason(), (unsigned long)rtcTries);
  } else {
    Serial.println("[ota] too many restarts in update mode, giving up");
    clearResume();
  }
  // If BOOT is held through reset, wait for release so it doesn't trigger.
  waitRelease = digitalRead(PIN_BOOT) == LOW;
  Serial.printf("[ota] firmware v%s running from %s\r\n", FW_VERSION, otaSlotName());
}

void otaLoop() {
  uint32_t now = millis();

  // Rollback protection: confirm this image only after 20 s of stable running.
  if (!markedValid && now > MARK_VALID_AFTER_MS) {
    markedValid = true;
    esp_ota_img_states_t st;
    const esp_partition_t *run = esp_ota_get_running_partition();
    if (run && esp_ota_get_state_partition(run, &st) == ESP_OK &&
        st == ESP_OTA_IMG_PENDING_VERIFY) {
      esp_ota_mark_app_valid_cancel_rollback();
      Serial.printf("[ota] v%s on %s marked valid (rollback cancelled)\r\n", FW_VERSION,
                    run->label);
    } else {
      Serial.printf("[ota] v%s on %s already valid\r\n", FW_VERSION, otaSlotName());
    }
  }

  // BOOT held for 1 s: enter update mode, or leave it (reboot).
  // Shorter taps (50-900 ms): single tap -> otaTakeShortPress(), two taps
  // within 400 ms -> otaTakeDoubleTap().
  bool down = digitalRead(PIN_BOOT) == LOW;
  // a tap with no second tap within 400 ms is a single tap
  if (tapPending && !down && !bootDownAt && now - lastTapAt >= 400) {
    tapPending = false;
    shortPress = true;
  }
  if (!down) {
    if (bootDownAt && !waitRelease) {
      uint32_t held = now - bootDownAt;
      if (held >= 50 && held < 900 && !active) {
        if (tapPending && now - lastTapAt < 400) {
          tapPending = false;
          doubleTap = true;
        } else {
          tapPending = true;
          lastTapAt = now;
        }
      }
    }
    waitRelease = false;
    bootDownAt = 0;
  } else if (!waitRelease) {
    if (!bootDownAt) bootDownAt = now;
    if (now - bootDownAt >= HOLD_MS) {
      waitRelease = true;
      bootDownAt = 0;
      if (!active) {
        enterUpdateMode();
      } else {
        Serial.println("[ota] leaving update mode");
        restartClean();
      }
    }
  }

  if (resumeUpdateMode && !active) enterUpdateMode();

  if (active) {
    server->handleClient();
    if (now - activeSince > UPDATE_MODE_TIMEOUT_MS && Update.progress() == 0) {
      Serial.println("[ota] update mode timed out, rebooting");
      restartClean();
    }
  }
}
