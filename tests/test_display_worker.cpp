#include <cassert>
#include <cstdio>

#include "../src/TftDashboard.cpp"

namespace fake {
int pins[49]{};
uint32_t nowMs = 0;
bool queueOk = true, taskOk = true, spriteOk = true;
FakeQueue queue;
void (*worker)(void*) = nullptr;
int workerCore = -1;
uint32_t workerStack = 0;
unsigned frames = 0, spriteDeletes = 0;
}

int main() {
  DashboardSnapshot data;
  assert(!publishTftDashboard(data));  // Not initialized.
  fake::spriteOk = false;
  assert(!beginTftDashboard());
  fake::spriteOk = true;
  fake::queueOk = false;
  assert(!beginTftDashboard());
  assert(fake::spriteDeletes == 1);
  fake::queueOk = true;
  fake::taskOk = false;
  assert(!beginTftDashboard());
  assert(snapshots == nullptr && fake::spriteDeletes == 2);
  fake::taskOk = true;
  assert(beginTftDashboard());
  assert(fake::workerCore == 0 && fake::workerStack >= 4096);
  assert(fake::queue.itemSize == sizeof(DashboardSnapshot));
#if defined(MOTOR_TDISPLAY_S3)
  assert(fake::pins[config::kDisplayPowerPin] == HIGH);
  assert(fake::pins[config::kDisplayBacklightPin] == HIGH);
#else
  assert(config::kDisplayPowerPin == -1 && config::kDisplayBacklightPin == -1);
#endif

  data.nowMs = 100;
  data.actualRpm = 10;
  assert(publishTftDashboard(data));
  data.nowMs = 200;
  data.actualRpm = 20;
  assert(publishTftDashboard(data));  // Overwrites instead of waiting for rendering.
  assert(fake::frames == 0);
  try {
    fake::worker(nullptr);  // Render the queued frame, then stop at the empty queue.
  } catch (const fake::EmptyQueue&) {}
  assert(fake::frames == 1 && history.size() == 1);
  assert(history.at(0).timeMs == 200 && history.at(0).actual == 20);
  bool sawActual = false;
  for (const auto& text : canvas.text) if (text == "20.0") sawActual = true;
  assert(sawActual);
  vQueueDelete(snapshots);
  snapshots = nullptr;
  std::puts("Display worker/queue tests passed");
}
