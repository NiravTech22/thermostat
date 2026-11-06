#pragma once
#include <cmath>
#include <cstdint>

// User-supplied control behavior retained.
struct Control {
  float target = 24.5f;
  float temperature = NAN;
  bool enabled = false;
  bool commandedOn = false;
  enum Fault { NONE, SENSOR, OVERHEAT, ACTUATOR } fault = NONE;
  uint32_t lastSwitch = 0;
  static constexpr uint32_t interval = 30000;
  static constexpr float cutoff = 35.0f;
  bool setTarget(float value) {
    if (!std::isfinite(value) || value < 10 || value > 30) return false;
    target = value;
    return true;
  }
  void sample(float value) {
    temperature = value;
    if (!std::isfinite(value) || value < -10 || value > 60) {
      if (fault == NONE) fault = SENSOR;
      enabled = false;
    } else if (value >= cutoff) {
      if (fault == NONE) fault = OVERHEAT;
      enabled = false;
    }
  }
  bool clearFault() {
    if (fault == ACTUATOR || !std::isfinite(temperature) || temperature < -10 || temperature >= 32) return false;
    fault = NONE;
    enabled = false;
    return true;
  }
  bool enable() {
    if (fault != NONE || !std::isfinite(temperature) || temperature >= cutoff) return false;
    enabled = true;
    return true;
  }
  bool desired(uint32_t now) const {
    if (!enabled || fault != NONE || !std::isfinite(temperature)) return false;
    if (temperature >= target) return false;
    if (commandedOn) return true;
    if (uint32_t(now - lastSwitch) < interval) return false;
    return temperature <= target - 0.5f;
  }
  void committed(bool on, uint32_t now) { commandedOn = on; lastSwitch = now; }
  uint32_t remaining(uint32_t now) const {
    if (commandedOn) return 0;
    uint32_t elapsed = now - lastSwitch;
    return elapsed >= interval ? 0 : interval - elapsed;
  }
};
