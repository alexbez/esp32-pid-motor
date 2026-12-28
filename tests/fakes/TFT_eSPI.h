#pragma once

#include <cassert>
#include <cstdint>
#include <string>
#include <vector>
#include "Config.h"

namespace fake {
extern bool spriteOk;
extern unsigned frames, spriteDeletes;
}

class TFT_eSPI {
 public:
  void init() {}
  void writecommand(uint8_t) {}
  void writedata(uint8_t) {}
  void setRotation(int rotation) { assert(rotation == config::kDisplayRotation); }
  void fillScreen(uint16_t) {}
  void setTextColor(uint16_t, uint16_t) {}
  void drawString(const char*, int, int, int) {}
};

class TFT_eSprite {
 public:
  explicit TFT_eSprite(TFT_eSPI*) {}
  std::vector<std::string> text;
  void setColorDepth(int depth) { assert(depth == 16); }
  void* createSprite(int width, int height) {
    assert(width == config::kDisplayWidth && height == config::kDisplayHeight);
    return fake::spriteOk ? this : nullptr;
  }
  void deleteSprite() { ++fake::spriteDeletes; }
  void fillSprite(uint16_t) { text.clear(); }
  void setTextColor(uint16_t, uint16_t) {}
  void drawString(const char* value, int x, int y, int) {
    assert(x >= 0 && x < config::kDisplayWidth && y >= 0 && y < config::kDisplayHeight);
    text.emplace_back(value);
  }
  void drawRect(int x, int y, int width, int height, uint16_t) {
    assert(x >= 0 && y >= 0 && x + width <= config::kDisplayWidth &&
           y + height <= config::kDisplayHeight);
  }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t) {
    assert(x0 >= 0 && x0 < config::kDisplayWidth && x1 >= 0 && x1 < config::kDisplayWidth);
    assert(y0 >= 0 && y0 < config::kDisplayHeight && y1 >= 0 && y1 < config::kDisplayHeight);
  }
  void pushSprite(int x, int y) {
    assert(x == 0 && y == 0);
    ++fake::frames;
  }
};
