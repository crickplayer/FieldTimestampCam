#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>

using namespace ui;

namespace {

constexpr int CX = 120, CY = 120;
constexpr float DEG = 3.14159265f / 180.0f;

// Gauge geometry: angles in degrees, 0 = top, clockwise.
constexpr int R_IN = 106, R_OUT = 118;
constexpr float CAR_FROM = 215, CAR_TO = 325;       // left, fills upwards
constexpr float ST_FROM = 145, ST_TO = 35;          // right, fills upwards

uint16_t blend(uint16_t c, uint16_t bg, float f) {
  int r = ((c >> 11) & 31) * f + ((bg >> 11) & 31) * (1 - f);
  int gg = ((c >> 5) & 63) * f + ((bg >> 5) & 63) * (1 - f);
  int b = (c & 31) * f + (bg & 31) * (1 - f);
  return (r << 11) | (gg << 5) | b;
}

void polar(float r, float a, int &x, int &y) {
  x = (int)lroundf(CX + r * sinf(a * DEG));
  y = (int)lroundf(CY - r * cosf(a * DEG));
}

// Thick arc with rounded ends between angles a0 and a1 (either order).
void arc(Adafruit_GFX &g, float a0, float a1, uint16_t col) {
  if (fabsf(a1 - a0) < 0.5f) return;
  float lo = a0 < a1 ? a0 : a1, hi = a0 < a1 ? a1 : a0;
  for (float a = lo; a < hi; a += 1.5f) {
    float b = a + 1.5f > hi ? hi : a + 1.5f;
    int x0, y0, x1, y1, x2, y2, x3, y3;
    polar(R_IN, a, x0, y0);
    polar(R_OUT, a, x1, y1);
    polar(R_IN, b, x2, y2);
    polar(R_OUT, b, x3, y3);
    g.fillTriangle(x0, y0, x1, y1, x2, y2, col);
    g.fillTriangle(x1, y1, x2, y2, x3, y3, col);
  }
  const float rm = (R_IN + R_OUT) / 2.0f, rc = (R_OUT - R_IN) / 2.0f;
  int x, y;
  polar(rm, a0, x, y);
  g.fillCircle(x, y, (int)rc, col);
  polar(rm, a1, x, y);
  g.fillCircle(x, y, (int)rc, col);
}

void gauge(Adafruit_GFX &g, float from, float to, const UiSide &s) {
  arc(g, from, to, TRACK);
  if (!s.has) return;
  int pct = s.pct < 0 ? 0 : s.pct > 100 ? 100 : s.pct;
  if (pct == 0) return;
  float end = from + (to - from) * pct / 100.0f;
  arc(g, from, end, s.stale ? DIM : s.color);
}

void textBounds(Adafruit_GFX &g, const GFXfont *f, const char *s, int16_t &x1,
                int16_t &y1, uint16_t &w, uint16_t &h) {
  g.setFont(f);
  g.setTextSize(1);
  g.getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
}

// Draw text centred on cx with its baseline at y (GFX fonts) or its top at y
// (built-in font, f == nullptr).
void center(Adafruit_GFX &g, const GFXfont *f, const char *s, int cx, int y,
            uint16_t col) {
  int16_t x1, y1;
  uint16_t w, h;
  textBounds(g, f, s, x1, y1, w, h);
  g.setTextColor(col);
  g.setCursor(cx - (int)w / 2 - x1, y);
  g.print(s);
}

int width(Adafruit_GFX &g, const GFXfont *f, const char *s) {
  int16_t x1, y1;
  uint16_t w, h;
  textBounds(g, f, s, x1, y1, w, h);
  return w;
}

// Value with a small degree sign, e.g. "109" + deg + "F", centred on cx.
void centerDeg(Adafruit_GFX &g, const GFXfont *f, const char *num, const char *unit,
               int cx, int y, uint16_t col, int ringR) {
  int wn = width(g, f, num), wu = width(g, f, unit);
  int gap = ringR * 2 + 4;
  int total = wn + gap + wu;
  int x = cx - total / 2;
  int16_t x1, y1;
  uint16_t w, h;
  textBounds(g, f, num, x1, y1, w, h);
  g.setTextColor(col);
  g.setCursor(x - x1, y);
  g.print(num);
  g.drawCircle(x + wn + 2 + ringR, y + y1 + ringR, ringR, col);
  if (ringR > 2) g.drawCircle(x + wn + 2 + ringR, y + y1 + ringR, ringR - 1, col);
  textBounds(g, f, unit, x1, y1, w, h);
  g.setCursor(x + wn + gap - x1, y);
  g.print(unit);
}

void pill(Adafruit_GFX &g, int cx, int cy, const char *text, uint16_t col) {
  if (!text[0]) return;
  int w = (int)strlen(text) * 6 - 1;
  int pw = w + 14, ph = 15;
  g.fillRoundRect(cx - pw / 2, cy - ph / 2, pw, ph, 7, blend(col, BG, 0.22f));
  g.setFont(nullptr);
  g.setTextSize(1);
  g.setTextColor(col);
  g.setCursor(cx - w / 2, cy - 3);
  g.print(text);
}

void side(Adafruit_GFX &g, int cx, const char *label, uint16_t accent,
          const UiSide &s) {
  // nudge labels towards the centre line so they clear the curved gauge
  center(g, &FreeSans9pt7b, label, cx + (cx < CX ? 4 : -9), 64, accent);

  char v[12];
  if (s.has)
    snprintf(v, sizeof(v), "%u.%02u", s.centiV / 100, s.centiV % 100);
  else
    snprintf(v, sizeof(v), "--.--");
  uint16_t vcol = !s.has ? DIM : s.stale ? MUTED : TEXT;
  center(g, &FreeSansBold18pt7b, v, cx, 98, vcol);
  center(g, nullptr, "VOLTS", cx, 104, MUTED);

  char p[8];
  if (s.has)
    snprintf(p, sizeof(p), "%d%%", s.pct);
  else
    snprintf(p, sizeof(p), "--%%");
  center(g, &FreeSansBold12pt7b, p, cx, 138, !s.has ? DIM : s.stale ? MUTED : s.color);

  pill(g, cx, 156, s.pill, s.stale ? MUTED : s.color);
}

void linkLine(Adafruit_GFX &g, const UiModel &m, int y) {
  // dot + text, centred
  int w = (int)strlen(m.link) * 6 - 1 + 10;
  int x = CX - w / 2;
  g.fillCircle(x + 3, y + 3, 3, m.linkColor);
  g.setFont(nullptr);
  g.setTextSize(1);
  g.setTextColor(m.linkColor);
  g.setCursor(x + 10, y);
  g.print(m.link);
}

void drawMain(Adafruit_GFX &g, const UiModel &m) {
  gauge(g, CAR_FROM, CAR_TO, m.car);
  gauge(g, ST_FROM, ST_TO, m.starter);

  center(g, nullptr, "SUPER STARTER", CX, 22, MUTED);
  g.drawFastVLine(CX, 48, 118, TRACK);

  side(g, 72, "CAR", CAR_ACCENT, m.car);
  side(g, 168, "STARTER", STARTER_ACCENT, m.starter);

  if (m.hasTemp) {
    char t[8];
    snprintf(t, sizeof(t), "%d", m.tempF);
    centerDeg(g, &FreeSansBold12pt7b, t, "F", CX, 192, m.tempColor, 3);
  }
  linkLine(g, m, 201);
  if (m.sub[0]) center(g, nullptr, m.sub, CX, 212, m.subColor);
  if (m.version[0]) center(g, nullptr, m.version, CX, 224, m.versionColor);
}

void drawDetails(Adafruit_GFX &g, const UiModel &m) {
  g.drawCircle(CX, CY, 117, TRACK);
  g.drawCircle(CX, CY, 116, TRACK);
  center(g, &FreeSansBold9pt7b, "DETAILS", CX, 40, MUTED);
  g.drawFastHLine(70, 48, 100, TRACK);

  // 7 rows fit at 18 px; an 8th row squeezes them to 16 px
  const int top = 62, step = m.rowCount > 7 ? 16 : 18, xl = 34, xr = 206;
  for (int i = 0; i < m.rowCount && i < 8; i++) {
    int y = top + i * step;
    g.setFont(nullptr);
    g.setTextSize(1);
    g.setTextColor(MUTED);
    g.setCursor(xl, y);
    g.print(m.rows[i].label);
    // value right-aligned; '\xB0' becomes a drawn degree sign
    const char *v = m.rows[i].value;
    int len = (int)strlen(v);
    int w = len * 6 - 1;
    int x = xr - w;
    g.setTextColor(m.rows[i].color);
    for (int k = 0; k < len; k++) {
      if (v[k] == '\xB0') {
        g.drawCircle(x + k * 6 + 2, y + 1, 1, m.rows[i].color);
      } else {
        g.drawChar(x + k * 6, y, v[k], m.rows[i].color, m.rows[i].color, 1);
      }
    }
  }
  linkLine(g, m, 192);
  center(g, nullptr, "tap BOOT for gauges", CX, 206, DIM);
}

}  // namespace

void uiDraw(Adafruit_GFX &g, const UiModel &m) {
  g.fillScreen(BG);
  g.setTextWrap(false);
  if (m.page == 1)
    drawDetails(g, m);
  else
    drawMain(g, m);
}

void uiDrawSplash(Adafruit_GFX &g, const char *version) {
  g.fillScreen(BG);
  g.setTextWrap(false);
  arc(g, CAR_FROM, CAR_TO, TRACK);
  arc(g, ST_FROM, ST_TO, TRACK);
  center(g, &FreeSansBold12pt7b, "SUPER", CX, 112, TEXT);
  center(g, &FreeSansBold12pt7b, "STARTER", CX, 138, TEXT);
  center(g, nullptr, version, CX, 160, MUTED);
}
