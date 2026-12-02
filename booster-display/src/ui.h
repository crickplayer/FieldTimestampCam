// Screen drawing for the booster display (240x240 round GC9A01).
//
// Pure drawing: takes a UiModel and draws into any Adafruit_GFX target (the
// device's off-screen frame, or a canvas in the desktop preview tool in
// tools/ui-preview). No Bluetooth, timing or Arduino String here.
#pragma once
#include <stdint.h>
#include <Adafruit_GFX.h>

// RGB565 palette (dark theme for an IPS round panel)
namespace ui {
constexpr uint16_t BG = 0x0000;
constexpr uint16_t TRACK = 0x2124;     // empty gauge
constexpr uint16_t TEXT = 0xFFFF;
constexpr uint16_t MUTED = 0x9CF3;     // labels
constexpr uint16_t DIM = 0x52AA;       // stale / unavailable
constexpr uint16_t GREEN = 0x362B;     // normal
constexpr uint16_t RED = 0xFA27;       // low / fault
constexpr uint16_t ORANGE = 0xFCE1;    // warning
constexpr uint16_t CYAN = 0x369E;      // charging / engine on
constexpr uint16_t CAR_ACCENT = 0x669F;
constexpr uint16_t STARTER_ACCENT = 0xBADE;
}  // namespace ui

struct UiSide {
  bool has = false;      // values available
  bool stale = false;    // last known values (drawn dimmed)
  uint16_t centiV = 0;   // volts x100
  int pct = 0;
  char pill[20] = "";    // status text, e.g. "LOW BATTERY"
  uint16_t color = ui::DIM;  // status colour: gauge, percent and pill
};

struct UiRow {
  char label[18] = "";
  char value[22] = "";   // '\xB0' is drawn as a degree sign
  uint16_t color = ui::TEXT;
};

struct UiModel {
  int page = 0;          // 0 = gauges, 1 = details
  UiSide car, starter;
  bool hasTemp = false;
  int tempF = 0;
  uint16_t tempColor = ui::MUTED;
  char link[16] = "";    // "LIVE", "BROADCAST", "SEARCHING", ...
  uint16_t linkColor = ui::DIM;
  char sub[28] = "";     // small line under the link: retry / error
  uint16_t subColor = ui::MUTED;
  char version[28] = ""; // "v1.3.0 app0"
  uint16_t versionColor = ui::DIM;
  UiRow rows[8];         // details page
  int rowCount = 0;
};

void uiDraw(Adafruit_GFX &g, const UiModel &m);
void uiDrawSplash(Adafruit_GFX &g, const char *version);
