#pragma once
#include <stdint.h>

// This pin map is for the CLASSIC ESP32 (ESP32 Dev Module), not ESP32-S3.
#if defined(ARDUINO_ARCH_ESP32) && !defined(CONFIG_IDF_TARGET_ESP32)
#error "Select a classic ESP32 board. This GPIO34 thermistor / GPIO32 pot map is not an ESP32-S3 pin map."
#endif

namespace Board {
constexpr int thermistor = 34;
constexpr int servo = 18;
constexpr int potentiometer = 32; // ADC1: works while Wi-Fi runs. NOT GPIO4.
constexpr int backlight = 14;     // One definition; wire LCD BLK here.
constexpr int displayDC = 2;
constexpr int displayCS = 5;
constexpr int displaySCK = 19;
constexpr int displayMOSI = 23;
constexpr int displayReset = 4;   // GPIO4 is exclusively LCD reset.
constexpr int angleOn = 30;
constexpr int angleOff = 180;
constexpr uint32_t travelMs = 700;
constexpr uint32_t sampleMs = 250;
constexpr uint32_t screenTimeoutMs = 5000;
constexpr uint32_t pokemonMs = 8000;
constexpr uint32_t saveQuietMs = 1000;
constexpr int potMin = 0;
constexpr int potMax = 4095;
constexpr bool reversePot = false;
constexpr bool enableOnDial = true; // Genuine movement may enable AUTO; never at boot.
static_assert(angleOn >= 0 && angleOn <= 180 && angleOff >= 0 && angleOff <= 180, "Servo angles must be 0..180");
static_assert(potMax > potMin, "Invalid potentiometer calibration");
static_assert(potentiometer != displayReset && potentiometer != thermistor && potentiometer != servo && potentiometer != backlight, "Potentiometer pin conflict");
}
