#pragma once
#include <cmath>
#include <cstdint>
#include "BoardConfig.h"

// Called every 10 ms with an average of eight ADC readings.
// Seed once at boot so a stationary dial never overrides the saved target or enables heat.
struct Dial {
  float filtered = 0;
  int anchor = 0;
  int direction = 0;
  unsigned confirmations = 0;
  bool initialized = false;
  static constexpr int movementCounts = 24;
  void seed(int raw) {
    filtered = raw; anchor = raw; initialized = true;
    direction = 0; confirmations = 0;
  }
  bool update(int raw) {
    if (!initialized) { seed(raw); return false; }
    filtered += 0.35f * (raw - filtered);
    int position = (int)lroundf(filtered);
    int delta = position - anchor;
    if (std::abs(delta) < movementCounts) {
      direction = 0; confirmations = 0;
      return false;
    }
    int nextDirection = delta > 0 ? 1 : -1;
    confirmations = nextDirection == direction ? confirmations + 1 : 1;
    direction = nextDirection;
    if (confirmations < 2) return false;
    anchor = position;
    confirmations = 0;
    return true;
  }
  float target() const {
    float position = (filtered - Board::potMin) / (Board::potMax - Board::potMin);
    position = fmaxf(0, fminf(1, position));
    // Reach exactly 10/30 C despite the movement deadband near either end stop.
    float endZone = float(movementCounts) / (Board::potMax - Board::potMin);
    if (position <= endZone) position = 0;
    if (position >= 1-endZone) position = 1;
    if (Board::reversePot) position = 1-position;
    return roundf((10.0f + 20.0f * position) * 10.0f) / 10.0f;
  }
};
