#if defined(MOTOR_TDISPLAY_S3)

#include <Arduino.h>
#include <TFT_eSPI.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "Config.h"
#include "TDisplayDashboard.h"

namespace {
TFT_eSPI tft;
TFT_eSprite canvas(&tft);
QueueHandle_t snapshots = nullptr;
SpeedHistory history;

// Panel register data from LilyGO's examples/tft/tft.ino, LCD_MODULE_CMD_1.
// https://github.com/Xinyuan-LilyGO/T-Display-S3/blob/main/examples/tft/tft.ino
void initializeVendorPanel() {
  struct Command { uint8_t command; uint8_t length; uint8_t data[14]; };
  static const Command commands[] = {
      {0x3a, 1, {0x05}}, {0xb2, 5, {0x0b, 0x0b, 0x00, 0x33, 0x33}},
      {0xb7, 1, {0x75}}, {0xbb, 1, {0x28}}, {0xc0, 1, {0x2c}},
      {0xc2, 1, {0x01}}, {0xc3, 1, {0x1f}}, {0xc6, 1, {0x13}},
      {0xd0, 1, {0xa7}}, {0xd0, 2, {0xa4, 0xa1}}, {0xd6, 1, {0xa1}},
      {0xe0, 14, {0xf0, 0x05, 0x0a, 0x06, 0x06, 0x03, 0x2b,
                  0x32, 0x43, 0x36, 0x11, 0x10, 0x2b, 0x32}},
      {0xe1, 14, {0xf0, 0x08, 0x0c, 0x0b, 0x09, 0x24, 0x2b,
                  0x22, 0x43, 0x38, 0x15, 0x16, 0x2f, 0x37}}};
  tft.writecommand(0x11);
  delay(120);  // Initialization only, with motor STBY low and before loop starts.
  for (const auto& command : commands) {
    tft.writecommand(command.command);
    for (uint8_t i = 0; i < command.length; ++i) tft.writedata(command.data[i]);
  }
}

void displayTask(void*) {
  DashboardSnapshot data;
  for (;;) {
    if (xQueueReceive(snapshots, &data, portMAX_DELAY) == pdTRUE) {
      history.add(data.nowMs, data.targetRpm, data.actualRpm);
      dashboard::render(canvas, data, history);
      canvas.pushSprite(0, 0);
    }
  }
}
}  // namespace

bool beginTDisplayDashboard() {
  pinMode(config::kDisplayPowerPin, OUTPUT);
  digitalWrite(config::kDisplayPowerPin, HIGH);
  tft.init();
  if (config::kDisplayUseVendorInit) initializeVendorPanel();
  tft.setRotation(3);  // Landscape, 320x170, matching LilyGO's example.
  tft.fillScreen(dashboard::kBackground);
  pinMode(config::kDisplayBacklightPin, OUTPUT);
  digitalWrite(config::kDisplayBacklightPin, HIGH);
  canvas.setColorDepth(16);  // TFT_eSPI uses PSRAM for the sprite when available.
  if (!canvas.createSprite(320, 170)) {
    tft.setTextColor(dashboard::kRed, dashboard::kBackground);
    tft.drawString("Display memory error: use Serial", 4, 4, 2);
    return false;
  }
  snapshots = xQueueCreate(1, sizeof(DashboardSnapshot));
  if (!snapshots) {
    canvas.deleteSprite();
    return false;
  }
  // Arduino control loop remains on core 1. No TFT calls from that loop.
  if (xTaskCreatePinnedToCore(displayTask, "motor-screen", 4096, nullptr, 1,
                              nullptr, 0) != pdPASS) {
    vQueueDelete(snapshots);
    snapshots = nullptr;
    canvas.deleteSprite();
    return false;
  }
  return true;
}

bool publishTDisplayDashboard(const DashboardSnapshot& snapshot) {
  return snapshots && xQueueOverwrite(snapshots, &snapshot) == pdPASS;
}

#endif
