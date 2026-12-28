#pragma once

// External 1.8-inch 128x160 ST7735/ST7735S SPI module on a classic ESP32.
// These settings are project-owned; do not edit dependency library files.
#if defined(MOTOR_ST7735)
#define ST7735_DRIVER
// Select exactly ONE profile. If offsets/colors are wrong, verify the module.
#define ST7735_BLACKTAB
// Alternatives include ST7735_REDTAB, ST7735_GREENTAB, ST7735_GREENTAB2.
#define TFT_WIDTH 128
#define TFT_HEIGHT 160
#define TFT_RGB_ORDER TFT_RGB
// Uncomment exactly one only if required by the panel:
// #define TFT_INVERSION_ON
// #define TFT_INVERSION_OFF

#define TFT_MOSI 23
#define TFT_SCLK 18
#define TFT_MISO -1
#define TFT_CS 21
#define TFT_DC 22
#define TFT_RST 19
// Backlight is supplied externally, NOT directly from an ESP32 GPIO.

#define LOAD_GLCD
#define LOAD_FONT2
#define SPI_FREQUENCY 10000000
#define SPI_READ_FREQUENCY 1000000
#endif
