#pragma once

#include <Arduino.h>

#include "ArcadeInput.h"
#include "graphics/PetRenderer.h"

// Match-three puzzle for the CYD playfield.  Tap two neighbouring gems to swap
// them; a line of three or more clears, the board falls and cascades score.
namespace match3 {

void start(uint32_t now);
void update(uint32_t now, PetRenderer& renderer, const arcade::Input& in);

// Session best, shown on the arcade menu.
uint32_t best();

}  // namespace match3
