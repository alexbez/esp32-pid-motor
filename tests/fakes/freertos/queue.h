#pragma once

#include <cassert>
#include <cstring>
#include <vector>
#include "FreeRTOS.h"

struct FakeQueue {
  size_t itemSize = 0;
  bool occupied = false;
  std::vector<uint8_t> data;
};
using QueueHandle_t = FakeQueue*;
namespace fake {
extern bool queueOk;
extern FakeQueue queue;
struct EmptyQueue {};  // End the infinite worker loop deterministically in host tests.
}
inline QueueHandle_t xQueueCreate(unsigned length, size_t itemSize) {
  assert(length == 1);
  if (!fake::queueOk) return nullptr;
  fake::queue.itemSize = itemSize;
  fake::queue.occupied = false;
  fake::queue.data.resize(itemSize);
  return &fake::queue;
}
inline BaseType_t xQueueOverwrite(QueueHandle_t queue, const void* data) {
  std::memcpy(queue->data.data(), data, queue->itemSize);
  queue->occupied = true;
  return pdPASS;
}
inline BaseType_t xQueueReceive(QueueHandle_t queue, void* data, uint32_t timeout) {
  assert(timeout == portMAX_DELAY);
  if (!queue->occupied) throw fake::EmptyQueue();
  std::memcpy(data, queue->data.data(), queue->itemSize);
  queue->occupied = false;
  return pdTRUE;
}
inline void vQueueDelete(QueueHandle_t queue) {
  queue->data.clear();
  queue->occupied = false;
}
