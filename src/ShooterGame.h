#pragma once

#include <Arduino.h>

#include "ArcadeInput.h"
#include "graphics/PetRenderer.h"

// Auto-firing space shooter for the CYD playfield.  The ship slides left/right
// with the touch zones while it fires on its own, so the player only has to line
// up with the descending aliens.  Drawn entirely with PetRenderer primitives;
// no extra framebuffer or sprite memory.
namespace shooter {

void start(uint32_t now);
void update(uint32_t now, PetRenderer& renderer, bool left, bool right,
            bool tapped);

// Session best, shown on the arcade menu.
uint32_t best();

}  // namespace shooter
