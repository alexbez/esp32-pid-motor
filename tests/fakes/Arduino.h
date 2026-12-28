#pragma once

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>

#define IRAM_ATTR
#define DRAM_ATTR
using portMUX_TYPE = int;
constexpr int portMUX_INITIALIZER_UNLOCKED = 0;
inline void portENTER_CRITICAL(portMUX_TYPE*) {}
inline void portEXIT_CRITICAL(portMUX_TYPE*) {}
inline void portENTER_CRITICAL_ISR(portMUX_TYPE*) {}
inline void portEXIT_CRITICAL_ISR(portMUX_TYPE*) {}
constexpr int LOW = 0, HIGH = 1, INPUT = 0, OUTPUT = 1, INPUT_PULLUP = 2;
constexpr int CHANGE = 3, ADC_11db = 3;

namespace fake {
extern int adc;
extern int pwm;
extern int pins[49];
extern int ledPin;
extern uint8_t ledRed, ledGreen, ledBlue;
extern unsigned ledWrites;
extern uint32_t nowMs;
}

struct FakeSerial {
  std::string input;
  std::string output;
  int txSpace = 128;
  void begin(int) {}
  void println(const char* text) { output += std::string(text) + '\n'; }
  int available() const { return static_cast<int>(input.size()); }
  int read() {
    const int value = input.front();
    input.erase(0, 1);
    return value;
  }
  int availableForWrite() const { return txSpace; }
  size_t write(const uint8_t* text, size_t length) {
    output.append(reinterpret_cast<const char*>(text), length);
    return length;
  }
};
extern FakeSerial Serial;
inline void pinMode(int, int) {}
inline void digitalWrite(int pin, int value) { fake::pins[pin] = value; }
inline int digitalRead(int pin) { return fake::pins[pin]; }
inline int analogRead(int) { return fake::adc; }
inline void analogReadResolution(int) {}
inline void analogSetPinAttenuation(int, int) {}
inline void ledcSetup(int, int, int) {}
inline void ledcAttachPin(int, int) {}
inline void ledcWrite(int, int pwm) { fake::pwm = pwm; }
inline int digitalPinToInterrupt(int pin) { return pin; }
inline void attachInterrupt(int, void (*)(), int) {}
inline uint32_t millis() { return fake::nowMs; }
inline uint32_t micros() { return fake::nowMs * 1000; }
inline void delay(uint32_t milliseconds) { fake::nowMs += milliseconds; }
inline float constrain(float value, float low, float high) {
  return value < low ? low : (value > high ? high : value);
}
