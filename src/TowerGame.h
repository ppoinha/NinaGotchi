#pragma once

#include <Arduino.h>

#include "ArcadeInput.h"
#include "graphics/PetRenderer.h"

// Tower stacker for the CYD playfield.  A block slides left/right above the
// tower; tap to drop it.  The overhang is trimmed away, so the tower narrows
// until a drop misses entirely.  The sky and palette change every ten blocks,
// gold blocks add bonus height, and consecutive perfect drops widen the next
// block.
namespace tower {

void start(uint32_t now);
void update(uint32_t now, PetRenderer& renderer, const arcade::Input& in);

// Persistent best (height plus gold bonus), shown on the arcade menu.
uint32_t best();

}  // namespace tower
