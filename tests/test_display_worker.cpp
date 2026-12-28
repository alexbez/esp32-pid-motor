#include <cassert>
#include <cstdio>

#include "../src/TDisplayDashboard.cpp"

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
  assert(!publishTDisplayDashboard(data));  // Not initialized.
  fake::spriteOk = false;
  assert(!beginTDisplayDashboard());
  fake::spriteOk = true;
  fake::queueOk = false;
  assert(!beginTDisplayDashboard());
  assert(fake::spriteDeletes == 1);
  fake::queueOk = true;
  fake::taskOk = false;
  assert(!beginTDisplayDashboard());
  assert(snapshots == nullptr && fake::spriteDeletes == 2);
  fake::taskOk = true;
  assert(beginTDisplayDashboard());
  assert(fake::workerCore == 0 && fake::workerStack >= 4096);
  assert(fake::queue.itemSize == sizeof(DashboardSnapshot));
  assert(fake::pins[config::kDisplayPowerPin] == HIGH);
  assert(fake::pins[config::kDisplayBacklightPin] == HIGH);

  data.nowMs = 100;
  data.actualRpm = 10;
  assert(publishTDisplayDashboard(data));
  data.nowMs = 200;
  data.actualRpm = 20;
  assert(publishTDisplayDashboard(data));  // Overwrites instead of waiting for rendering.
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
