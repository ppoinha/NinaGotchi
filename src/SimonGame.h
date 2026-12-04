#pragma once

#include <Arduino.h>

#include "ArcadeInput.h"
#include "graphics/PetRenderer.h"

// Simon Says for the CYD playfield.  The pads flash a growing sequence and the
// player repeats it by tapping the pads in order.
namespace simon {

void start(uint32_t now);
void update(uint32_t now, PetRenderer& renderer, const arcade::Input& in);

// Session best (rounds completed), shown on the arcade menu.
uint32_t best();

}  // namespace simon
