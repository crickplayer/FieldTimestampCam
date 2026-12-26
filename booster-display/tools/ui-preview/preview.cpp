// Desktop preview of the booster display screens.
// Build (from this folder):
//   g++ -std=c++17 -DARDUINO=100 -Istubs -I"<Adafruit GFX Library>" -I../../src \
//       preview.cpp ../../src/ui.cpp "<Adafruit GFX Library>/Adafruit_GFX.cpp" -o preview
//   ./preview <outdir> && python3 render.py <outdir> 2 && python3 sheet.py <outdir>
// The GFX library is in ../../.pio/libdeps/esp32-c3-super-mini/ after a PlatformIO build.
// Renders sample screens with the real ui.cpp into 240x240 RGB565 frames.
// Usage: preview <outdir>   (then render.py turns them into PNGs)
#include <stdio.h>
#include <string.h>
#include "ui.h"

static void side(UiSide &s, bool has, uint16_t cv, int pct, const char *pill, uint16_t col, bool stale = false) {
  s.has = has; s.centiV = cv; s.pct = pct; s.color = col; s.stale = stale;
  snprintf(s.pill, sizeof(s.pill), "%s", pill);
}
static void base(UiModel &m, const char *link, uint16_t lc, const char *sub = "") {
  snprintf(m.link, sizeof(m.link), "%s", link); m.linkColor = lc;
  snprintf(m.sub, sizeof(m.sub), "%s", sub); m.subColor = ui::MUTED;
  snprintf(m.version, sizeof(m.version), "v1.3.0 app0");
}
static void save(GFXcanvas16 &c, const char *dir, const char *name) {
  char p[512]; snprintf(p, sizeof(p), "%s/%s.rgb565", dir, name);
  FILE *f = fopen(p, "wb"); fwrite(c.getBuffer(), 2, 240 * 240, f); fclose(f);
}
static void row(UiModel &m, const char *l, const char *v, uint16_t c = ui::TEXT) {
  UiRow &r = m.rows[m.rowCount++];
  snprintf(r.label, sizeof(r.label), "%s", l); snprintf(r.value, sizeof(r.value), "%s", v); r.color = c;
}
int main(int argc, char **argv) {
  const char *dir = argc > 1 ? argv[1] : ".";
  GFXcanvas16 c(240, 240);
  { UiModel m; side(m.car, true, 1250, 58, "LOW BATTERY", ui::RED); side(m.starter, true, 1480, 98, "IDLE", ui::GREEN);
    m.hasTemp = true; m.tempF = 109; m.tempColor = ui::MUTED; base(m, "LIVE", ui::GREEN); uiDraw(c, m); save(c, dir, "1-live-low"); }
  { UiModel m; side(m.car, true, 1412, 81, "ENGINE ON", ui::CYAN); side(m.starter, true, 1481, 100, "CHARGING", ui::CYAN);
    m.hasTemp = true; m.tempF = 97; base(m, "LIVE", ui::GREEN); uiDraw(c, m); save(c, dir, "2-live-engine"); }
  { UiModel m; side(m.car, true, 1263, 81, "NORMAL", ui::GREEN); side(m.starter, false, 0, 0, "", ui::DIM);
    base(m, "BROADCAST", ui::CYAN, "connecting in 15s"); uiDraw(c, m); save(c, dir, "3-broadcast"); }
  { UiModel m; side(m.car, true, 1255, 58, "4 MIN AGO", ui::MUTED, true); side(m.starter, false, 0, 0, "", ui::DIM);
    base(m, "SEARCHING", ui::ORANGE, "conn err 13,13"); m.subColor = ui::RED; uiDraw(c, m); save(c, dir, "4-stale"); }
  { UiModel m; side(m.car, true, 1180, 22, "LOW BATTERY", ui::RED); side(m.starter, true, 1405, 31, "TOO HOT", ui::RED);
    m.hasTemp = true; m.tempF = 151; m.tempColor = ui::RED; base(m, "LIVE", ui::GREEN); uiDraw(c, m); save(c, dir, "5-alarm"); }
  { UiModel m; m.page = 1; base(m, "LIVE", ui::GREEN);
    row(m, "Car battery", "12.50 V  58%", ui::RED); row(m, "Starter", "14.80 V  98%", ui::GREEN);
    row(m, "Starter temp", "109\xB0" "F  43\xB0" "C"); row(m, "Engine", "off");
    row(m, "Starts", "1,284"); row(m, "Last crank", "10.42 V"); row(m, "Booster", "fw 1.4  -67 dBm");
    row(m, "Home Asst", "connected", ui::GREEN);
    uiDraw(c, m); save(c, dir, "6-details"); }
  { uiDrawSplash(c, "v1.3.0"); save(c, dir, "0-splash"); }
  return 0;
}
