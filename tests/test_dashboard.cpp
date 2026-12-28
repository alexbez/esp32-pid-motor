#include <cassert>
#include <cfloat>
#include <cstdio>
#include <string>
#include <type_traits>
#include <vector>

#include "Dashboard.h"

namespace {
struct RecordingCanvas {
  std::vector<std::string> text;
  unsigned actualSegments = 0;
  unsigned targetSegments = 0;
  uint16_t lastColor = 0;
  void fillSprite(uint16_t) { text.clear(); actualSegments = targetSegments = 0; }
  void setTextColor(uint16_t color, uint16_t) { lastColor = color; }
  void drawString(const char* value, int x, int y, int) {
    assert(x >= 0 && x < 320 && y >= 0 && y < 170);
    text.emplace_back(value);
  }
  void drawRect(int x, int y, int w, int h, uint16_t) {
    assert(x >= 0 && y >= 0 && x + w <= 320 && y + h <= 170);
  }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t color) {
    assert(x0 >= 0 && x0 < 320 && x1 >= 0 && x1 < 320);
    assert(y0 >= 0 && y0 < 170 && y1 >= 0 && y1 < 170);
    if (color == dashboard::kGreen) ++actualSegments;
    if (color == dashboard::kYellow) ++targetSegments;
  }
  bool has(const char* value) const {
    for (const auto& line : text) if (line == value) return true;
    return false;
  }
};
}

int main() {
  static_assert(std::is_trivially_copyable<DashboardSnapshot>::value,
                "FreeRTOS queue snapshots must be copyable byte-for-byte");
  SpeedHistory history;
  assert(history.size() == 0);
  for (uint32_t i = 0; i < 200; ++i) history.add(i * 100, i, i - 0.5f);
  assert(history.size() == SpeedHistory::kCapacity);
  assert(history.at(0).timeMs == 7900);
  assert(history.at(120).timeMs == 19900);
  history.add(19900, 2, 3);  // Duplicate timestamp replaces newest sample.
  assert(history.size() == 121 && history.at(120).actual == 3);
  history.add(20000, NAN, 3);
  assert(history.at(120).timeMs == 19900);
  assert(dashboard::plotX(12000, 0) == dashboard::kPlotX);
  assert(dashboard::plotX(12000, 12000) ==
         dashboard::kPlotX + dashboard::kPlotWidth - 1);
  assert(dashboard::plotX(12001, 0) == -1);
  assert(dashboard::plotX(50, UINT32_MAX - 49) >= dashboard::kPlotX);
  assert(dashboard::plotY(-1000, -6, 72) ==
         dashboard::kPlotY + dashboard::kPlotHeight - 1);
  assert(dashboard::plotY(1000, -6, 72) == dashboard::kPlotY);
  assert(dashboard::plotY(NAN, -6, 72) ==
         dashboard::kPlotY + dashboard::kPlotHeight - 1);
  assert(dashboard::plotY(FLT_MAX / 2, -FLT_MAX, FLT_MAX) >= dashboard::kPlotY);

  history = SpeedHistory();
  history.add(0, 20, 18);
  history.add(100, 20, 19);
  DashboardSnapshot data;
  data.nowMs = 100;
  data.state = State::Ready;
  data.gains = {1, 3, 0.05f};
  data.commandRpm = 30;
  data.targetRpm = 20;
  data.actualRpm = 19;
  data.pwm = 100;
  std::snprintf(data.message, sizeof(data.message), "# EEPROM saved");
  RecordingCanvas canvas;
  dashboard::render(canvas, data, history);
  assert(canvas.has("RUNNING"));
  assert(canvas.has("SET RPM") && canvas.has("ACT RPM"));
  assert(canvas.has("30.0") && canvas.has("19.0"));
  assert(canvas.has("Kp 1  Ki 3  Kd 0.05"));
  assert(canvas.has("PID target 20.0 RPM   PWM 100"));
  assert(canvas.has("EEPROM saved"));
  assert(canvas.actualSegments == 1 && canvas.targetSegments == 1);
  data.nowMs = 13000;
  dashboard::render(canvas, data, history);
  assert(canvas.actualSegments == 0);  // Old samples are not squeezed into the window.
  data.state = State::NoFeedback;
  std::memset(data.message, 'x', sizeof(data.message) - 1);
  data.message[sizeof(data.message) - 1] = '\0';
  dashboard::render(canvas, data, history);
  assert(canvas.has("NO_FEEDBACK"));
  assert(canvas.text.back().size() == 51);
  assert(canvas.text.back().substr(48) == "...");
  data.actualRpm = NAN;
  data.maxRpm = NAN;
  dashboard::render(canvas, data, history);
  assert(canvas.has("---"));
  std::puts("Dashboard model/renderer tests passed");
}
