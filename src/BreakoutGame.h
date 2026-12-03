#pragma once

#include <Arduino.h>

#include "ArcadeInput.h"
#include "graphics/PetRenderer.h"

// Touch-controlled brick breaker for the CYD playfield.  The paddle follows the
// finger; clearing a wall advances to a harder layout.
namespace breakout {

void start(uint32_t now);
void update(uint32_t now, PetRenderer& renderer, const arcade::Input& in);

// Session best, shown on the arcade menu.
uint32_t best();

}  // namespace breakout
