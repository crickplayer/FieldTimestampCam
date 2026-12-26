// Wi-Fi firmware update (OTA) for the booster display.
//
// KEEP THIS IN EVERY BUILD (see HANDOFF-OTA rules):
//   * Hold BOOT 1 s -> update mode: Wi-Fi AP "Booster-XXXX", 8-digit password on
//     screen, upload page at http://192.168.4.1 that accepts the WIFI-PAGE-ONLY .bin.
//   * New firmware marks itself valid only after running 20 s; a crash before
//     that makes the bootloader roll back to the previous slot.
//   * Partition layout: two 1.25 MB app slots (app0/app1) + otadata (default.csv).
#pragma once
#include <Arduino.h>

#define FW_VERSION "1.4.0"

void otaSetup();             // call at the start of setup()
void otaLoop();              // call at the start of every loop()
bool otaActive();            // true while in update mode (skip normal work)
const char *otaSlotName();   // running app slot, e.g. "app0"
const char *otaResetReason(); // "brownout", "crash", "watchdog" or ""
bool otaTakeShortPress();     // true once after a single short BOOT tap
bool otaTakeDoubleTap();      // true once after two quick taps
void otaOnEnterUpdateMode();  // weak hook: free memory before Wi-Fi starts
class WebServer;
void otaAddRoutes(WebServer &srv);  // weak hook: extra pages (home.cpp: /settings)
