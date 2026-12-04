#pragma once

#include <Arduino.h>

#include "ArcadeInput.h"
#include "graphics/PetRenderer.h"

// Touch pinball for the CYD playfield.  Hold the left or right half to flip the
// matching paddle; bounce the ball off the bumpers and keep it off the drain.
namespace pinball {

void start(uint32_t now);
void update(uint32_t now, PetRenderer& renderer, const arcade::Input& in);

// Session best, shown on the arcade menu.
uint32_t best();

}  // namespace pinball
