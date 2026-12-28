#pragma once

#include <Arduino.h>

inline void neopixelWrite(uint8_t pin, uint8_t red, uint8_t green, uint8_t blue) {
  fake::ledPin = pin;
  fake::ledRed = red;
  fake::ledGreen = green;
  fake::ledBlue = blue;
  ++fake::ledWrites;
}
