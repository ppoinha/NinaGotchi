#include "SimonGame.h"

#include <stdio.h>
#include <string.h>

#include "HighScores.h"

namespace simon {
namespace {

// ---- Geometry -------------------------------------------------------------
constexpr int W = PetRenderer::SCENE_W;
constexpr int H = PetRenderer::SCENE_H;
constexpr int TOP = 24;  // HUD bar
constexpr int PAD_W = 104;
constexpr int PAD_H = 86;
constexpr int GAP_X = 11;
constexpr int GAP_Y = 10;
constexpr int GRID_W = PAD_W * 2 + GAP_X;
constexpr int GRID_X = (W - GRID_W) / 2;
constexpr int GRID_Y = 30;
constexpr int MAX_LEN = 32;

constexpr uint32_t ON_MS = 330;
constexpr uint32_t OFF_MS = 150;
constexpr uint32_t PAUSE_MS = 650;
constexpr uint32_t TAP_MS = 140;

// ---- Palette (RGB565) -----------------------------------------------------
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t C_BG = rgb565(10, 13, 24);
constexpr uint16_t C_BG2 = rgb565(16, 21, 36);
constexpr uint16_t C_HUD = rgb565(6, 9, 18);
constexpr uint16_t C_HUD_LINE = rgb565(54, 74, 104);
constexpr uint16_t C_TEXT = TFT_WHITE;
constexpr uint16_t C_MUTED = rgb565(150, 164, 186);
constexpr uint16_t C_ACCENT = rgb565(255, 96, 148);
constexpr uint16_t C_GOLD = rgb565(255, 214, 90);
constexpr uint16_t C_PANEL = rgb565(24, 32, 50);
constexpr uint16_t C_SHADOW = rgb565(4, 6, 12);

constexpr uint16_t PAD[4] = {
    rgb565(232, 68, 78),    // red
    rgb565(78, 202, 116),   // green
    rgb565(72, 150, 240),   // blue
    rgb565(244, 200, 70),   // yellow
};
constexpr uint16_t PAD_DIM[4] = {
    rgb565(92, 30, 38),
    rgb565(30, 82, 50),
    rgb565(28, 60, 100),
    rgb565(98, 80, 28),
};
constexpr uint16_t PAD_HI[4] = {
    rgb565(255, 168, 168),
    rgb565(176, 250, 190),
    rgb565(176, 214, 255),
    rgb565(255, 244, 176),
};
constexpr uint16_t PAD_GLOW[4] = {
    rgb565(140, 44, 52),
    rgb565(44, 120, 74),
    rgb565(40, 90, 150),
    rgb565(150, 122, 44),
};

// ---- State ----------------------------------------------------------------
enum class Phase { Show, Input, Pause, Over };
Phase phase_ = Phase::Over;

uint8_t seq_[MAX_LEN];
int len_ = 0;
int flashIdx_ = 0;
bool flashOn_ = false;
uint32_t flashAt_ = 0;
int inputIdx_ = 0;
int tapPad_ = -1;
uint32_t tapAt_ = 0;
uint32_t pauseUntil_ = 0;
uint32_t inputUnlockAt_ = 0;

// A shuffled bag of two of each colour keeps the sequence balanced and varied
// instead of relying on a bare random() draw.
uint8_t bag_[8];
int bagPos_ = 8;
uint32_t score_ = 0;
uint32_t best_ = 0;
uint32_t overAt_ = 0;
bool newBest_ = false;

// ---- Small helpers --------------------------------------------------------
int textWidth(const char* s, uint8_t size) {
  return (int)strlen(s) * 6 * size;
}

void textLeft(PetRenderer& r, const char* s, int x, int y, uint8_t size,
              uint16_t color) {
  r.drawText(s, x + textWidth(s, size) / 2, y, size, color);
}

int padX(int i) { return GRID_X + (i % 2) * (PAD_W + GAP_X); }
int padY(int i) { return GRID_Y + (i / 2) * (PAD_H + GAP_Y); }

int padAt(int x, int y) {
  // The glow border is part of the pad too, so the whole coloured square is
  // tappable rather than just the painted middle.
  constexpr int M = 4;
  for (int i = 0; i < 4; i++) {
    const int px = padX(i);
    const int py = padY(i);
    if (x >= px - M && x < px + PAD_W + M && y >= py - M &&
        y < py + PAD_H + M) {
      return i;
    }
  }
  return -1;
}

void refillBag() {
  for (int i = 0; i < 8; i++) bag_[i] = (uint8_t)(i / 2);
  for (int i = 7; i > 0; i--) {
    const int j = (int)random(0, i + 1);
    const uint8_t t = bag_[i];
    bag_[i] = bag_[j];
    bag_[j] = t;
  }
  bagPos_ = 0;
}

uint8_t nextPad() {
  if (bagPos_ >= 8) refillBag();
  uint8_t v = bag_[bagPos_++];
  // Avoid an immediate repeat when a different colour is still in the bag.
  if (len_ > 0 && v == seq_[len_ - 1]) {
    for (int k = bagPos_; k < 8; k++) {
      if (bag_[k] != v) {
        const uint8_t t = bag_[bagPos_ - 1];
        bag_[bagPos_ - 1] = bag_[k];
        bag_[k] = t;
        v = bag_[bagPos_ - 1];
        break;
      }
    }
  }
  return v;
}

void beginShow(uint32_t now) {
  phase_ = Phase::Show;
  flashIdx_ = 0;
  flashOn_ = true;
  flashAt_ = now;
}

void nextRound(uint32_t now) {
  if (len_ >= MAX_LEN) {
    phase_ = Phase::Over;
    overAt_ = now;
    return;
  }
  seq_[len_] = nextPad();
  ++len_;
  beginShow(now);
}

void finish(uint32_t now) {
  phase_ = Phase::Over;
  overAt_ = now;
  if (score_ > best_) {
    best_ = score_;
    newBest_ = true;
    highscores::submit(highscores::Simon, best_);
  }
  highscores::flush();
}

// ---- Drawing --------------------------------------------------------------
void drawPad(PetRenderer& r, int i, bool lit) {
  const int x = padX(i);
  const int y = padY(i);
  if (lit) {
    r.fillRoundRect(x - 3, y - 3, PAD_W + 6, PAD_H + 6, 15, PAD_GLOW[i]);
  }
  r.fillRoundRect(x, y, PAD_W, PAD_H, 12, lit ? PAD[i] : PAD_DIM[i]);
  r.fillRoundRect(x + 4, y + 4, PAD_W - 8, PAD_H - 8, 9,
                  lit ? PAD_HI[i] : PAD_GLOW[i]);
  r.fillRoundRect(x + 8, y + 8, PAD_W - 16, PAD_H - 16, 7,
                  lit ? PAD[i] : PAD_DIM[i]);
  r.fillSmoothCircle(x + PAD_W / 2, y + PAD_H / 2, 15,
                     lit ? PAD_HI[i] : PAD_GLOW[i]);
  r.fillSmoothCircle(x + PAD_W / 2, y + PAD_H / 2, 9,
                     lit ? PAD[i] : PAD_DIM[i]);
}

void draw(PetRenderer& r, uint32_t now) {
  r.clearScene(C_BG);
  r.fillRect(0, TOP, W, 96, C_BG2);
  r.fillRect(0, TOP, W, 2, C_HUD_LINE);
  r.fillRect(0, H - 20, W, 20, C_BG2);

  // Decorative corner dots.
  r.fillRect(10, H - 14, 2, 2, C_HUD_LINE);
  r.fillRect(W - 12, H - 14, 2, 2, C_HUD_LINE);

  const int lit =
      (phase_ == Phase::Show && flashOn_) ? (int)seq_[flashIdx_] : -1;
  const int tapped =
      (tapPad_ >= 0 && now - tapAt_ < TAP_MS) ? tapPad_ : -1;
  for (int i = 0; i < 4; i++) {
    drawPad(r, i, i == lit || i == tapped);
  }

  // HUD.
  r.fillRect(0, 0, W, TOP, C_HUD);
  r.drawFastHLine(0, TOP - 1, W, C_HUD_LINE);
  char buf[28];
  snprintf(buf, sizeof(buf), "ROUND %02d", len_);
  textLeft(r, buf, 6, 12, 1, C_TEXT);

  const char* status = "";
  uint16_t statusColor = C_MUTED;
  if (phase_ == Phase::Show) {
    status = "WATCH";
    statusColor = C_GOLD;
  } else if (phase_ == Phase::Input) {
    status = "YOUR TURN";
    statusColor = C_TEXT;
  } else if (phase_ == Phase::Pause) {
    status = "NICE!";
    statusColor = PAD[1];
  }
  r.drawText(status, 120, 12, 1, statusColor);

  if (phase_ == Phase::Over) {
    const int pw = 204;
    const int ph = 106;
    const int x = W / 2 - pw / 2;
    const int y = 70;
    r.fillRoundRect(x + 3, y + 3, pw, ph, 13, C_SHADOW);
    r.fillRoundRect(x, y, pw, ph, 13, C_HUD);
    r.fillRoundRect(x + 2, y + 2, pw - 4, ph - 4, 11, C_PANEL);
    r.drawText("GAME OVER", W / 2, y + 22, 2, C_ACCENT);
    snprintf(buf, sizeof(buf), "ROUNDS %lu", (unsigned long)score_);
    r.drawText(buf, W / 2, y + 48, 2, C_TEXT);
    snprintf(buf, sizeof(buf), newBest_ ? "NEW BEST %lu" : "HI %lu",
             (unsigned long)best_);
    r.drawText(buf, W / 2, y + 68, 1, C_GOLD);
    r.drawText("TAP TO RETRY", W / 2, y + 88, 1, C_MUTED);
  }
}

}  // namespace

void start(uint32_t now) {
  if (score_ > best_) {
    best_ = score_;
    highscores::submit(highscores::Simon, best_);
  }
  best_ = highscores::get(highscores::Simon);
  len_ = 0;
  bagPos_ = 8;  // fresh shuffle each run
  seq_[0] = nextPad();
  len_ = 1;
  inputIdx_ = 0;
  tapPad_ = -1;
  score_ = 0;
  newBest_ = false;
  overAt_ = 0;
  inputUnlockAt_ = 0;
  beginShow(now);
}

void update(uint32_t now, PetRenderer& r, const arcade::Input& in) {
  if (phase_ == Phase::Over) {
    if (in.pressed && now - overAt_ > 500) start(now);
  } else if (phase_ == Phase::Show) {
    if (now - flashAt_ >= (flashOn_ ? ON_MS : OFF_MS)) {
      flashAt_ = now;
      if (flashOn_) {
        flashOn_ = false;
      } else {
        ++flashIdx_;
        if (flashIdx_ >= len_) {
          phase_ = Phase::Input;
          inputIdx_ = 0;
          // Ignore a tap that was already on its way as the last pad went dark.
          inputUnlockAt_ = now + 120;
        } else {
          flashOn_ = true;
        }
      }
    }
  } else if (phase_ == Phase::Pause) {
    if ((int32_t)(now - pauseUntil_) >= 0) nextRound(now);
  } else if (phase_ == Phase::Input) {
    if (in.pressed && (int32_t)(now - inputUnlockAt_) >= 0) {
      const int p = padAt(in.x, in.y);
      if (p >= 0) {
        if (p == seq_[inputIdx_]) {
          tapPad_ = p;
          tapAt_ = now;
          ++inputIdx_;
          if (inputIdx_ >= len_) {
            score_ = (uint32_t)len_;
            if (score_ > best_) {
              best_ = score_;
              newBest_ = true;
              highscores::submit(highscores::Simon, best_);
            }
            phase_ = Phase::Pause;
            pauseUntil_ = now + PAUSE_MS;
          }
        } else {
          finish(now);
        }
      }
    }
  }

  draw(r, now);
}

uint32_t best() { return highscores::get(highscores::Simon); }

}  // namespace simon
