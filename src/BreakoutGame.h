#pragma once

#include <Arduino.h>

#include "ArcadeInput.h"
#include "graphics/PetRenderer.h"

// Touch-controlled brick breaker for the CYD playfield.  The paddle steers with
// the same left/right touch zones as the racer and shooter; clearing a wall
// advances to a harder layout.
namespace breakout {

void start(uint32_t now);
void update(uint32_t now, PetRenderer& renderer, const arcade::Input& in);

// Session best, shown on the arcade menu.
uint32_t best();

}  // namespace breakout
