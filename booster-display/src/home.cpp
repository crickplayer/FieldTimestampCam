// Home Wi-Fi + Home Assistant (MQTT discovery) link. See home.h.
#include "home.h"
#include "ota.h"

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <PubSubClient.h>

namespace {

struct Settings {
  String ssid, wpass, host, user, mpass;
  uint16_t port = 1883;
  bool on = false;  // Wi-Fi name and broker are both filled in
};
Settings cfg;

char devId[16];        // "booster_ab12" (MQTT client id, unique_id prefix)
char hostName[16];     // "booster-ab12" (Wi-Fi / mDNS host name)
char stateTopic[48];   // "booster/booster_ab12/state"
char statusTopic[48];  // "booster/booster_ab12/status"

enum { ST_OFF, ST_WIFI, ST_BROKER, ST_ONLINE };
volatile int linkSt = ST_OFF;
volatile int lastMqttErr = 0;   // PubSubClient state(), 99 = broker name not found
volatile bool stopReq = false;
volatile bool taskDone = true;
volatile bool resendDiscovery = false;
TaskHandle_t task = nullptr;
const char *statusBeforeStop = nullptr;  // shown on the settings page

portMUX_TYPE snapMux = portMUX_INITIALIZER_UNLOCKED;
HomeSnapshot snap;
bool snapValid = false;

WiFiClient net;
PubSubClient mqtt(net);
WebServer *web = nullptr;

void loadSettings() {
  Preferences p;
  if (p.begin("home", true)) {
    cfg.ssid = p.getString("ssid", "");
    cfg.wpass = p.getString("wpass", "");
    cfg.host = p.getString("host", "");
    cfg.port = p.getUShort("port", 1883);
    cfg.user = p.getString("user", "");
    cfg.mpass = p.getString("mpass", "");
    p.end();
  }
  cfg.on = cfg.ssid.length() && cfg.host.length();
}

// ------------------------------------------------------------ JSON bits ----
void kvNum(String &j, const char *k, bool has, long v) {
  j += '"'; j += k; j += "\":";
  if (has) j += String(v); else j += "null";
  j += ',';
}
void kvCenti(String &j, const char *k, bool has, uint16_t cv) {
  j += '"'; j += k; j += "\":";
  if (has) {
    char b[12];
    snprintf(b, sizeof(b), "%u.%02u", cv / 100, cv % 100);
    j += b;
  } else {
    j += "null";
  }
  j += ',';
}
void kvStr(String &j, const char *k, bool has, const char *v) {
  j += '"'; j += k; j += "\":";
  if (has) { j += '"'; j += v; j += '"'; } else { j += "null"; }
  j += ',';
}

void publishState(const HomeSnapshot &s) {
  String j;
  j.reserve(520);
  j = "{";
  kvCenti(j, "car_v", s.hasCar, s.carCentiV);
  kvNum(j, "car_pct", s.hasCar, s.carPct);
  kvStr(j, "car_status", s.hasCar, s.carStatus);
  kvStr(j, "car_low", s.hasCar, s.carLow ? "ON" : "OFF");
  kvNum(j, "car_age", s.hasCar, s.carAgeS);
  kvStr(j, "car_source", s.hasCar, s.carSource);
  kvCenti(j, "starter_v", s.hasStarter, s.starterCentiV);
  kvNum(j, "starter_pct", s.hasStarter, s.starterPct);
  kvStr(j, "starter_status", s.hasStarter, s.starterStatus);
  kvNum(j, "temp_f", s.hasStarter, (s.tempC * 9 + 160) / 5);
  kvNum(j, "temp_c", s.hasStarter, s.tempC);
  bool hasEngine = s.hasStarter || s.hasCar;
  kvStr(j, "engine", hasEngine, s.engineOn ? "ON" : "OFF");
  kvCenti(j, "crank_v", s.hasCrank, s.crankCentiV);
  kvNum(j, "rssi", s.hasRssi, s.boosterRssi);
  kvNum(j, "starts", s.starts >= 0, s.starts);
  kvStr(j, "link", true, s.link);
  kvNum(j, "wifi_rssi", true, WiFi.RSSI());
  kvNum(j, "uptime", true, (long)(millis() / 1000));
  j += "\"fw\":\"" FW_VERSION "\"}";
  bool ok = mqtt.publish(stateTopic, j.c_str(), true);
  Serial.printf("[home] state %s (%u bytes)\r\n", ok ? "sent" : "FAILED", j.length());
}

// --------------------------------------------------- MQTT discovery ----------
struct Ent {
  const char *comp, *key, *name, *unit, *dclass, *sclass, *icon, *cat;
  int prec;  // suggested display precision, -1 = none
};
const Ent ENTS[] = {
    {"sensor", "car_v", "Car battery voltage", "V", "voltage", "measurement", nullptr, nullptr, 2},
    {"sensor", "car_pct", "Car battery", "%", "battery", "measurement", nullptr, nullptr, -1},
    {"sensor", "car_status", "Car battery status", nullptr, nullptr, nullptr, "mdi:car-battery", nullptr, -1},
    {"binary_sensor", "car_low", "Car battery low", nullptr, "battery", nullptr, nullptr, nullptr, -1},
    {"sensor", "starter_v", "Starter voltage", "V", "voltage", "measurement", nullptr, nullptr, 2},
    {"sensor", "starter_pct", "Starter battery", "%", "battery", "measurement", nullptr, nullptr, -1},
    {"sensor", "starter_status", "Starter status", nullptr, nullptr, nullptr, "mdi:battery-charging-high", nullptr, -1},
    {"sensor", "temp_f", "Starter temperature", "\xC2\xB0" "F", "temperature", "measurement", nullptr, nullptr, 0},
    {"binary_sensor", "engine", "Engine running", nullptr, "running", nullptr, nullptr, nullptr, -1},
    {"sensor", "crank_v", "Last crank voltage", "V", "voltage", "measurement", "mdi:engine", nullptr, 2},
    {"sensor", "starts", "Engine starts", nullptr, nullptr, "total_increasing", "mdi:counter", nullptr, -1},
    {"sensor", "link", "Booster link", nullptr, nullptr, nullptr, "mdi:bluetooth", "diagnostic", -1},
    {"sensor", "car_age", "Car data age", "s", "duration", "measurement", nullptr, "diagnostic", -1},
    {"sensor", "rssi", "Booster signal", "dBm", "signal_strength", "measurement", nullptr, "diagnostic", -1},
    {"sensor", "wifi_rssi", "Wi-Fi signal", "dBm", "signal_strength", "measurement", nullptr, "diagnostic", -1},
};

void addKey(String &j, const char *k, const char *v) {
  if (!v) return;
  j += ",\""; j += k; j += "\":\""; j += v; j += '"';
}

bool sendDiscovery() {
  bool all = true;
  for (const Ent &e : ENTS) {
    String j;
    j.reserve(700);
    j = "{\"name\":\"";
    j += e.name;
    j += "\",\"unique_id\":\"";
    j += devId; j += '_'; j += e.key;
    j += "\",\"state_topic\":\"";
    j += stateTopic;
    j += "\",\"value_template\":\"{{ value_json.";
    j += e.key;
    j += " }}\",\"availability_topic\":\"";
    j += statusTopic;
    j += '"';
    addKey(j, "unit_of_measurement", e.unit);
    addKey(j, "device_class", e.dclass);
    addKey(j, "state_class", e.sclass);
    addKey(j, "icon", e.icon);
    addKey(j, "entity_category", e.cat);
    if (e.prec >= 0) { j += ",\"suggested_display_precision\":"; j += String(e.prec); }
    j += ",\"device\":{\"identifiers\":[\"";
    j += devId;
    j += "\"],\"name\":\"Booster Monitor\",\"manufacturer\":\"DIY\","
         "\"model\":\"ESP32-C3 + Leagend JS300\",\"sw_version\":\"" FW_VERSION "\"}}";
    String topic = String("homeassistant/") + e.comp + "/" + devId + "/" + e.key + "/config";
    if (!mqtt.publish(topic.c_str(), j.c_str(), true)) all = false;
    mqtt.loop();
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  Serial.printf("[home] discovery %s (%u entities)\r\n", all ? "sent" : "PARTLY FAILED",
                (unsigned)(sizeof(ENTS) / sizeof(ENTS[0])));
  return all;
}

void onMqtt(char *topic, byte *payload, unsigned int len) {
  // Home Assistant restarted: send the discovery again (it is retained too).
  if (!strcmp(topic, "homeassistant/status") && len == 6 && !memcmp(payload, "online", 6))
    resendDiscovery = true;
}

IPAddress resolveBroker() {
  IPAddress ip;
  if (ip.fromString(cfg.host)) return ip;
  String h = cfg.host;
  if (h.endsWith(".local")) {       // e.g. homeassistant.local
    h.remove(h.length() - 6);
    ip = MDNS.queryHost(h, 2500);
    if ((uint32_t)ip) return ip;
  }
  if (WiFi.hostByName(cfg.host.c_str(), ip) == 1 && (uint32_t)ip) return ip;
  return IPAddress();
}

bool importantChange(const HomeSnapshot &a, const HomeSnapshot &b) {
  return a.hasCar != b.hasCar || a.hasStarter != b.hasStarter || a.engineOn != b.engineOn ||
         a.carPct != b.carPct || a.starterPct != b.starterPct ||
         strcmp(a.carStatus, b.carStatus) || strcmp(a.starterStatus, b.starterStatus) ||
         strcmp(a.link, b.link);
}

void homeTask(void *) {
  uint32_t wifiSince = millis(), nextTry = 0, backoff = 5000, lastPub = 0;
  bool mdnsUp = false, hasLast = false, wasWifi = false;
  HomeSnapshot last;
  mqtt.setBufferSize(1024);
  mqtt.setSocketTimeout(5);
  mqtt.setKeepAlive(30);
  mqtt.setCallback(onMqtt);

  while (!stopReq) {
    if (WiFi.status() != WL_CONNECTED) {
      linkSt = ST_WIFI;
      if (wasWifi) { Serial.println("[home] Wi-Fi lost"); wasWifi = false; }
      if (millis() - wifiSince > 30000) {   // retry the join every 30 s
        Serial.printf("[home] joining Wi-Fi '%s'\r\n", cfg.ssid.c_str());
        WiFi.disconnect();
        WiFi.begin(cfg.ssid.c_str(), cfg.wpass.c_str());
        wifiSince = millis();
      }
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    wifiSince = millis();
    if (!wasWifi) {
      wasWifi = true;
      Serial.printf("[home] Wi-Fi ok, ip %s, signal %d dBm\r\n",
                    WiFi.localIP().toString().c_str(), WiFi.RSSI());
    }
    if (!mdnsUp) mdnsUp = MDNS.begin(hostName);

    if (!mqtt.connected()) {
      linkSt = ST_BROKER;
      if ((int32_t)(millis() - nextTry) >= 0) {
        IPAddress ip = resolveBroker();
        bool ok = false;
        if ((uint32_t)ip) {
          mqtt.setServer(ip, cfg.port);
          const char *u = cfg.user.length() ? cfg.user.c_str() : nullptr;
          const char *pw = u && cfg.mpass.length() ? cfg.mpass.c_str() : nullptr;
          ok = mqtt.connect(devId, u, pw, statusTopic, 0, true, "offline");
          lastMqttErr = ok ? 0 : mqtt.state();
        } else {
          lastMqttErr = 99;
        }
        if (ok) {
          Serial.printf("[home] MQTT connected to %s:%u\r\n", ip.toString().c_str(), cfg.port);
          mqtt.publish(statusTopic, "online", true);
          mqtt.subscribe("homeassistant/status");
          sendDiscovery();
          resendDiscovery = false;
          hasLast = false;  // send the readings straight away
          backoff = 5000;
          linkSt = ST_ONLINE;
        } else {
          Serial.printf("[home] MQTT connect to '%s' failed (%d), retry in %lus\r\n",
                        cfg.host.c_str(), lastMqttErr, (unsigned long)(backoff / 1000));
          nextTry = millis() + backoff;
          backoff = backoff < 60000 ? backoff * 2 : 60000;
        }
      }
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }

    linkSt = ST_ONLINE;
    mqtt.loop();
    if (resendDiscovery) {
      resendDiscovery = false;
      sendDiscovery();
      hasLast = false;
    }
    HomeSnapshot s;
    bool have;
    portENTER_CRITICAL(&snapMux);
    s = snap;
    have = snapValid;
    portEXIT_CRITICAL(&snapMux);
    if (have) {
      uint32_t since = millis() - lastPub;
      bool due = !hasLast || since >= 30000 || (since >= 5000 && importantChange(s, last));
      if (due) {
        publishState(s);
        last = s;
        hasLast = true;
        lastPub = millis();
      }
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }

  if (mqtt.connected()) {
    mqtt.publish(statusTopic, "offline", true);
    mqtt.disconnect();
  }
  linkSt = ST_OFF;
  taskDone = true;
  vTaskDelete(nullptr);
}

// --------------------------------------------------------- settings page ----
String esc(const String &s) {
  String o;
  o.reserve(s.length() + 8);
  for (char c : s) {
    switch (c) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      case '\'': o += "&#39;"; break;
      default: o += c;
    }
  }
  return o;
}

const char STYLE[] PROGMEM = R"CSS(<meta name="viewport" content="width=device-width,initial-scale=1">
<style>body{font-family:sans-serif;background:#111;color:#eee;margin:0;padding:20px}
.card{max-width:420px;margin:auto;background:#1c1c1c;border-radius:12px;padding:20px}
h1{font-size:20px;margin:0 0 6px}p,label{color:#aaa;font-size:14px}label{display:block;margin-top:12px}
input{width:100%;box-sizing:border-box;font-size:16px;padding:8px;margin-top:4px;background:#000;color:#eee;border:1px solid #444;border-radius:6px}
button{width:100%;margin-top:16px;padding:12px;border:0;border-radius:8px;font-size:16px;background:#2a7;color:#fff}
.off{background:#555}a{color:#6cf}.ok{color:#2c8}.bad{color:#f84}</style>)CSS";

void handleSettingsPage() {
  loadSettings();
  String h;
  h.reserve(3000);
  h = "<!doctype html><html><head><title>Home Assistant settings</title>";
  h += FPSTR(STYLE);
  h += "</head><body><div class=\"card\"><h1>Home Wi-Fi &amp; Home Assistant</h1>";
  if (cfg.on && statusBeforeStop) {
    bool good = !strcmp(statusBeforeStop, "connected");
    h += "<p>Before update mode: <b class=\"";
    h += good ? "ok" : "bad";
    h += "\">";
    h += statusBeforeStop;
    h += "</b></p>";
  } else if (!cfg.on) {
    h += "<p>Not set up yet.</p>";
  }
  h += "<form method=\"post\" action=\"/settings\">"
       "<label>Home Wi-Fi name (2.4 GHz)<input name=\"ssid\" maxlength=\"32\" value=\"";
  h += esc(cfg.ssid);
  h += "\"></label><label>Wi-Fi password<input name=\"wpass\" type=\"password\" maxlength=\"63\" placeholder=\"";
  h += cfg.wpass.length() ? "saved - leave empty to keep" : "";
  h += "\"></label><label>MQTT broker: Home Assistant's IP address, e.g. 192.168.1.20"
       "<input name=\"host\" maxlength=\"63\" value=\"";
  h += esc(cfg.host);
  h += "\"></label><label>MQTT port<input name=\"port\" type=\"number\" value=\"";
  h += String(cfg.port);
  h += "\"></label><label>MQTT username<input name=\"user\" maxlength=\"63\" autocapitalize=\"off\" value=\"";
  h += esc(cfg.user);
  h += "\"></label><label>MQTT password<input name=\"mpass\" type=\"password\" maxlength=\"63\" placeholder=\"";
  h += cfg.mpass.length() ? "saved - leave empty to keep" : "";
  h += "\"></label><button>Save and restart</button></form>"
       "<form method=\"post\" action=\"/settings\"><input type=\"hidden\" name=\"off\" value=\"1\">"
       "<button class=\"off\">Turn the Home Assistant link off</button></form>"
       "<p>Device id: <b>";
  h += devId;
  h += "</b><br>Readings topic: ";
  h += stateTopic;
  h += "</p><p><a href=\"/\">Back to the firmware update page</a></p></div></body></html>";
  web->send(200, "text/html", h);
}

void handleSettingsSave() {
  Preferences p;
  String msg;
  if (p.begin("home", false)) {
    if (web->hasArg("off")) {
      p.clear();
      msg = "Home Assistant link turned off.";
    } else {
      String ssid = web->arg("ssid"), host = web->arg("host");
      ssid.trim();
      host.trim();
      p.putString("ssid", ssid);
      if (web->arg("wpass").length()) p.putString("wpass", web->arg("wpass"));
      p.putString("host", host);
      long port = web->arg("port").toInt();
      p.putUShort("port", port > 0 && port < 65536 ? (uint16_t)port : 1883);
      String user = web->arg("user");
      user.trim();
      p.putString("user", user);
      if (web->arg("mpass").length()) p.putString("mpass", web->arg("mpass"));
      msg = "Saved. The board restarts now and joins &quot;" + esc(ssid) +
            "&quot;. Tap BOOT once for the details page: the &quot;Home Asst&quot; row says "
            "&quot;connected&quot; when it works.";
    }
    p.end();
  } else {
    msg = "Could not save the settings.";
  }
  String h = "<!doctype html><html><head><title>Saved</title>";
  h += FPSTR(STYLE);
  h += "</head><body><div class=\"card\"><h1>Home Assistant settings</h1><p>";
  h += msg;
  h += "</p></div></body></html>";
  web->sendHeader("Connection", "close");
  web->send(200, "text/html", h);
  Serial.println("[home] settings saved, restarting");
  delay(1500);
  ESP.restart();  // software restart: update mode does not resume
}

}  // namespace

// Extra pages for the update-mode web server (ota.cpp calls this).
void otaAddRoutes(WebServer &srv) {
  web = &srv;
  srv.on("/settings", HTTP_GET, handleSettingsPage);
  srv.on("/settings", HTTP_POST, handleSettingsSave);
}

// ---------------------------------------------------------------- public ----
void homeSetup() {
  uint64_t mac = ESP.getEfuseMac();
  uint8_t a = (uint8_t)(mac >> 32), b = (uint8_t)(mac >> 40);
  snprintf(devId, sizeof(devId), "booster_%02x%02x", a, b);
  snprintf(hostName, sizeof(hostName), "booster-%02x%02x", a, b);
  snprintf(stateTopic, sizeof(stateTopic), "booster/%s/state", devId);
  snprintf(statusTopic, sizeof(statusTopic), "booster/%s/status", devId);
  loadSettings();
  if (!cfg.on) {
    Serial.println("[home] not set up: hold BOOT 1 s, then open 192.168.4.1/settings");
    return;
  }
  Serial.printf("[home] joining Wi-Fi '%s', broker %s:%u, id %s\r\n", cfg.ssid.c_str(),
                cfg.host.c_str(), cfg.port, devId);
  WiFi.setHostname(hostName);
  WiFi.mode(WIFI_STA);
  // Super Mini boards misbehave at full Wi-Fi power (same as update mode).
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  WiFi.setAutoReconnect(true);
  WiFi.begin(cfg.ssid.c_str(), cfg.wpass.c_str());
  linkSt = ST_WIFI;
  stopReq = false;
  taskDone = false;
  if (xTaskCreate(homeTask, "home", 8192, nullptr, 1, &task) != pdPASS) {
    Serial.println("[home] could not start the Home Assistant task");
    taskDone = true;
    task = nullptr;
  }
}

void homeUpdate(const HomeSnapshot &s) {
  portENTER_CRITICAL(&snapMux);
  snap = s;
  snapValid = true;
  portEXIT_CRITICAL(&snapMux);
}

void homeStop() {
  statusBeforeStop = homeStatusText();
  if (!cfg.on) return;
  if (task && !taskDone) {
    stopReq = true;
    for (int i = 0; i < 100 && !taskDone; i++) delay(100);  // up to 10 s
    if (!taskDone) {
      Serial.println("[home] task did not stop, removing it");
      vTaskDelete(task);
    }
  }
  task = nullptr;
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  delay(100);
  Serial.println("[home] stopped (update mode)");
}

bool homeEnabled() { return cfg.on; }
bool homeOnline() { return cfg.on && linkSt == ST_ONLINE; }

const char *homeStatusText() {
  if (!cfg.on) return "not set up";
  switch (linkSt) {
    case ST_ONLINE: return "connected";
    case ST_WIFI: return "no Wi-Fi";
    case ST_BROKER:
      if (lastMqttErr == 4 || lastMqttErr == 5) return "bad MQTT login";
      if (lastMqttErr == 99) return "broker not found";
      return lastMqttErr ? "no broker" : "connecting";
    default: return "stopped";
  }
}
