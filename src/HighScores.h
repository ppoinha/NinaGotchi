#pragma once

#include <Arduino.h>

// Persistent per-game high scores.  The values live in NVS (Preferences), so
// they survive power cycles, and are cached in RAM so the menu and the game-over
// cards never touch flash while drawing.
namespace highscores {

enum Game : uint8_t {
  Race = 0,
  Breakout,
  Mole,
  Shooter,
  Simon,
  Pinball,
  Match3,
  Tower,
  Count
};

// Load the stored scores.  Safe to call more than once.
void begin();

// Best score for a game, or 0 if it has never been played.
uint32_t get(Game game);

// Record a score if it beats the stored best.  The RAM cache updates at once;
// the NVS write is deferred until flush() or tick().
void submit(Game game, uint32_t score);

// Write any pending scores to NVS now.
void flush();

// Flush after a short idle period.  Call once per frame with millis().
void tick(uint32_t now);

}  // namespace highscores
