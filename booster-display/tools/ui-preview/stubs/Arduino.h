// Minimal Arduino stand-in so Adafruit_GFX and ui.cpp build on a desktop.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <algorithm>
#define PROGMEM
#ifndef ARDUINO
#define ARDUINO 100
#endif
typedef bool boolean;
inline float radians(float d) { return d * 0.017453292f; }
inline float degrees(float r) { return r * 57.29578f; }
using std::min;
using std::max;
class __FlashStringHelper;
class String {
 public:
  String(const char *s = "") : s_(s) {}
  const char *c_str() const { return s_; }
  unsigned length() const { return strlen(s_); }
 private:
  const char *s_;
};
#include "Print.h"
