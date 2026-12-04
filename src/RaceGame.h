#pragma once

#include <Arduino.h>

#include "graphics/PetRenderer.h"

// OutRun-style chase-view racer for the CYD playfield.
//
// Checkpoints and a countdown replace the old one-hit game over: traffic just
// scrubs speed, while the clock is the real opponent.  The road bends through
// random corners and the player steers with the on-screen touch zones.  The
// game owns no framebuffer: it draws the sky, curved road and cars through
// PetRenderer's strip compositor, so it shares the memory the pet already
// reserved.  The arcade menu starts the race and draws the shared MENU button.
namespace race {

// Reset the run and start playing immediately.
void start(uint32_t now);

// Advance and draw one frame.  `left`/`right` are the currently held steering
// directions; `tapped` is a fresh touch-down in the playfield (used to retry
// after a crash).  Caller is responsible for renderer.markFrameStart() and
// renderer.endFrame().
void update(uint32_t now, PetRenderer& renderer, bool left, bool right,
            bool tapped);

// Session best score, shown on the arcade menu and the crash screen.
uint32_t best();

}  // namespace race
