#include "HighScores.h"

#include <Preferences.h>

namespace highscores {
namespace {

constexpr const char* kNamespace = "ninagotchi";
constexpr uint32_t FLUSH_MS = 4000;

constexpr const char* kKeys[Count] = {
    "race", "bricks", "mole", "shooter",
    "simon", "pinball", "match3", "tower",
};

Preferences prefs_;
bool opened_ = false;
bool loaded_ = false;
uint32_t best_[Count] = {0};
uint8_t dirtyMask_ = 0;
uint32_t dirtyAt_ = 0;

bool ensureOpen() {
  if (opened_) return true;
  opened_ = prefs_.begin(kNamespace, false);
  return opened_;
}

void load() {
  if (loaded_) return;
  loaded_ = true;
  if (!ensureOpen()) return;
  for (uint8_t i = 0; i < Count; i++) {
    best_[i] = prefs_.getUInt(kKeys[i], 0);
  }
}

}  // namespace

void begin() {
  load();
  flush();
}

uint32_t get(Game game) {
  load();
  const uint8_t g = (uint8_t)game;
  return g < Count ? best_[g] : 0;
}

void submit(Game game, uint32_t score) {
  load();
  const uint8_t g = (uint8_t)game;
  if (g >= Count || score <= best_[g]) return;
  best_[g] = score;
  if (dirtyMask_ == 0) dirtyAt_ = millis();
  dirtyMask_ |= (uint8_t)(1u << g);
}

void flush() {
  if (dirtyMask_ == 0) return;
  if (ensureOpen()) {
    for (uint8_t i = 0; i < Count; i++) {
      if (dirtyMask_ & (uint8_t)(1u << i)) {
        prefs_.putUInt(kKeys[i], best_[i]);
      }
    }
  }
  dirtyMask_ = 0;
  dirtyAt_ = 0;
}

void tick(uint32_t now) {
  if (dirtyMask_ == 0) return;
  if ((int32_t)(now - dirtyAt_) >= (int32_t)FLUSH_MS) flush();
}

}  // namespace highscores
