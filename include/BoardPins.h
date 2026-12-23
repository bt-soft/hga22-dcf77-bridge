/**
 * @file BoardPins.h
 * @brief A kijelző és a HGA-vevő javasolt RP2040 GPIO-kiosztása.
 *
 * A számozás GPIO-szám, nem a Pico fizikai lábszáma.
 */
#pragma once

#include <stdint.h>

#include "defines.h"

namespace BoardPins {

// ST7735 színes TFT kijelző
constexpr uint8_t DISPLAY_CS = 17;    // Chip select -> GPIO 17
constexpr uint8_t DISPLAY_SCK = 18;   // Serial clock -> GPIO 18
constexpr uint8_t DISPLAY_MOSI = 19;  // Master Out Slave In -> GPIO 19
constexpr uint8_t DISPLAY_DC = 20;    // Data/Command -> GPIO 20
constexpr uint8_t DISPLAY_RESET = 21; // Reset -> GPIO 21

constexpr uint8_t HGA_MIXER = 2; // HGA keverőjel kimenet -> GPIO 2

constexpr uint8_t HGA_ADC = 26; // HGA ADC-bemenet: GPIO26 / ADC0.

// A VSYS-mérés GPIO-lába és a hozzá tartozó ADC-csatorna.
#if HGA_VSYS_SOURCE == HGA_VSYS_PICO_INTERNAL
constexpr uint8_t VSYS_ADC = 29;
constexpr uint8_t VSYS_ADC_CHANNEL = 3;
#else
constexpr uint8_t VSYS_ADC = 28;
constexpr uint8_t VSYS_ADC_CHANNEL = 2;
#endif

// HGA AGC csatornák
constexpr uint8_t HGA_AGC_0 = 3; // HGA AGC channel 0 -> GPIO 3
constexpr uint8_t HGA_AGC_1 = 4; // HGA AGC channel 1 -> GPIO 4
constexpr uint8_t HGA_AGC_2 = 5; // HGA AGC channel 2 -> GPIO 5

// DCF77 kimenet
constexpr uint8_t DCF_OUTPUT = 0; // DCF77 output -> GPIO 0

// Gombok
constexpr uint8_t BUTTON_MENU = 6;   // Menu -> GPIO 6
constexpr uint8_t BUTTON_NEXT = 7;   // Next -> GPIO 7
constexpr uint8_t BUTTON_SELECT = 8; // OK -> GPIO 8
} // namespace BoardPins
