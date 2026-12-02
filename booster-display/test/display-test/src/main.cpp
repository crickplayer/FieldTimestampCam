// Screen test for ESP32-C3 Super Mini + GC9A01 (same wiring as the booster display).
// Alternates hardware SPI and software (bit-banged) SPI, filling the screen
// RED -> GREEN -> BLUE and printing the mode on screen and to serial.
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>

static const int PIN_SCK = 4, PIN_MOSI = 6, PIN_CS = 7, PIN_DC = 3, PIN_RST = 10;

Adafruit_GC9A01A hw(PIN_CS, PIN_DC, PIN_RST);
Adafruit_GC9A01A sw(PIN_CS, PIN_DC, PIN_MOSI, PIN_SCK, PIN_RST);

static void show(Adafruit_GC9A01A &t, const char *mode) {
  const uint16_t cols[] = {GC9A01A_RED, GC9A01A_GREEN, GC9A01A_BLUE};
  const char *names[] = {"RED", "GREEN", "BLUE"};
  for (int i = 0; i < 3; i++) {
    Serial.printf("[test] %s: filling %s\n", mode, names[i]);
    t.fillScreen(cols[i]);
    t.setTextColor(GC9A01A_WHITE);
    t.setTextSize(3);
    t.setCursor(50, 105);
    t.print(mode);
    delay(1500);
  }
}

void setup() {
  Serial.begin(115200);
  for (uint32_t t0 = millis(); !Serial && millis() - t0 < 3000;) delay(10);
  Serial.println("\n[test] display test starting");
}

void loop() {
  Serial.println("[test] --- HARDWARE SPI 4 MHz ---");
  SPI.begin(PIN_SCK, -1, PIN_MOSI, PIN_CS);
  hw.begin(4000000);
  show(hw, "HW SPI");
  SPI.end();

  Serial.println("[test] --- SOFTWARE SPI ---");
  sw.begin();
  show(sw, "SW SPI");
}
