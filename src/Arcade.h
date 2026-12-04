#pragma once

#include <Arduino.h>

#include "ArcadeInput.h"
#include "graphics/PetRenderer.h"

// Tiny arcade shell for the CYD playfield.  The fifth sidebar tile opens a menu
// with eight games in two columns; each game draws through the same
// PetRenderer strips, so the shell adds no framebuffer or sprite memory.
namespace arcade {

// Show the game menu.  Called when the sidebar opens the arcade.
void start(uint32_t now);

// Draw/advance the current arcade screen.  The caller owns markFrameStart()
// and endFrame().
void update(uint32_t now, PetRenderer& renderer, const Input& in);

}  // namespace arcade
