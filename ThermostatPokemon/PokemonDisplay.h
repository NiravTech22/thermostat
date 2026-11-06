#pragma once
#include <stdint.h>
#include "Control.h"

namespace PokemonDisplay {
bool begin(uint32_t now);
void wake();
void sleep();
bool awake();
// Render at most one 12-row tile per call. Thermostat servicing stays in loop().
void service(const Control &control, bool moving, uint32_t now);
}
