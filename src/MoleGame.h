#pragma once

#include <Arduino.h>

#include "ArcadeInput.h"
#include "graphics/PetRenderer.h"

// Whack-a-mole for the CYD touchscreen.  Moles pop out of a 3x3 grid of holes;
// tapping one scores points before it ducks back down.
namespace mole {

void start(uint32_t now);
void update(uint32_t now, PetRenderer& renderer, const arcade::Input& in);

// Session best, shown on the arcade menu.
uint32_t best();

}  // namespace mole
