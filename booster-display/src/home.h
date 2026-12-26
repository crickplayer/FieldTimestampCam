// Home Wi-Fi + Home Assistant link for the booster display.
//
// The board joins the home Wi-Fi as a client (alongside Bluetooth) and sends
// its readings to an MQTT broker, usually the one inside Home Assistant
// (Mosquitto add-on). Home Assistant's MQTT discovery then creates a
// "Booster Monitor" device with all the sensors, no YAML needed.
//
// Settings (Wi-Fi name/password, broker address, port, user, password) are
// entered on http://192.168.4.1/settings in update mode (hold BOOT 1 s) and
// saved in flash. Nothing here runs until they are filled in.
//
// Topics (XXXX = last 4 hex digits of the board's MAC, as in "Booster-XXXX"):
//   booster/booster_xxxx/state    JSON with every reading, retained, every 30 s
//   booster/booster_xxxx/status   "online" / "offline" (last will), retained
//   homeassistant/<component>/booster_xxxx/<key>/config   discovery, retained
#pragma once
#include <Arduino.h>

// Readings handed over by main.cpp. A false "has..." flag is sent as null, so
// Home Assistant shows the sensor as "unknown" instead of an old value.
struct HomeSnapshot {
  bool hasCar = false;
  uint16_t carCentiV = 0;
  int carPct = 0;
  char carStatus[16] = "";     // "Normal", "Low battery", "Charging", "Engine on", "No battery"
  bool carLow = false;
  uint32_t carAgeS = 0;        // seconds since the car reading was taken
  char carSource[12] = "";     // "live" or "broadcast"

  bool hasStarter = false;
  uint16_t starterCentiV = 0;
  int starterPct = 0;
  char starterStatus[16] = ""; // "Idle", "Charging", "Discharging", "Off", "Too hot", ...
  int tempC = 0;
  bool engineOn = false;

  bool hasCrank = false;
  uint16_t crankCentiV = 0;
  bool hasRssi = false;
  int boosterRssi = 0;
  long starts = -1;            // engine start counter, -1 = unknown
  char link[12] = "";          // "LIVE", "BROADCAST", "SEARCHING", "CONNECTING"
};

void homeSetup();                    // in setup(), before Bluetooth starts
void homeUpdate(const HomeSnapshot &s);  // latest readings (call about once a second)
void homeStop();                     // before update mode takes over Wi-Fi
bool homeEnabled();                  // settings are filled in
bool homeOnline();                   // connected to the MQTT broker
const char *homeStatusText();        // short status for the details page
