#pragma once

#include "FreeRTOS.h"

namespace fake {
extern bool taskOk;
extern void (*worker)(void*);
extern int workerCore;
extern uint32_t workerStack;
}
inline BaseType_t xTaskCreatePinnedToCore(void (*function)(void*), const char*,
                                        uint32_t stack, void*, unsigned, void**, int core) {
  if (!fake::taskOk) return pdFAIL;
  fake::worker = function;
  fake::workerCore = core;
  fake::workerStack = stack;
  return pdPASS;
}
