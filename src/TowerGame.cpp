#include "TowerGame.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "HighScores.h"

namespace tower {
namespace {

// ---- Geometry -------------------------------------------------------------
constexpr int W = PetRenderer::SCENE_W;
constexpr int H = PetRenderer::SCENE_H;
constexpr int TOP = 24;  // HUD bar
constexpr int BLOCK_H = 13;
constexpr int BASE_SCREEN_Y = H - 24;  // top edge of the base block
constexpr int STACK_TOP_Y = 96;        // where the newest block settles
constexpr int MAX_BLOCKS = 64;
constexpr float BASE_W = 124.0f;
constexpr float START_SPEED = 118.0f;
constexpr float SPEED_STEP = 9.0f;
constexpr float MAX_SPEED = 330.0f;
constexpr float MIN_OVERLAP = 4.0f;

// ---- Palette (RGB565) -----------------------------------------------------
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t C_SKY_0 = rgb565(10, 12, 30);
constexpr uint16_t C_SKY_1 = rgb565(18, 20, 48);
constexpr uint16_t C_SKY_2 = rgb565(30, 28, 66);
constexpr uint16_t C_SKY_3 = rgb565(48, 38, 84);
constexpr uint16_t C_MOON = rgb565(240, 236, 200);
constexpr uint16_t C_STAR = rgb565(180, 196, 226);
constexpr uint16_t C_STAR_DIM = rgb565(70, 84, 116);
constexpr uint16_t C_HUD = rgb565(6, 8, 18);
constexpr uint16_t C_HUD_LINE = rgb565(58, 78, 110);
constexpr uint16_t C_TEXT = TFT_WHITE;
constexpr uint16_t C_MUTED = rgb565(150, 164, 186);
constexpr uint16_t C_ACCENT = rgb565(255, 96, 148);
constexpr uint16_t C_GOLD = rgb565(255, 214, 90);
constexpr uint16_t C_PANEL = rgb565(24, 32, 50);
constexpr uint16_t C_SHADOW = rgb565(4, 6, 12);

constexpr uint16_t BLOCK[6] = {
    rgb565(232, 84, 96),   rgb565(244, 152, 64), rgb565(246, 210, 78),
    rgb565(88, 200, 122),  rgb565(74, 160, 236), rgb565(172, 116, 236),
};
constexpr uint16_t BLOCK_HI[6] = {
    rgb565(255, 172, 178), rgb565(255, 210, 150), rgb565(255, 244, 172),
    rgb565(184, 246, 198), rgb565(176, 216, 255), rgb565(222, 186, 255),
};
constexpr uint16_t BLOCK_LO[6] = {
    rgb565(150, 44, 54),   rgb565(160, 86, 26),  rgb565(164, 130, 26),
    rgb565(40, 120, 62),   rgb565(30, 88, 150),  rgb565(98, 54, 156),
};

// ---- State ----------------------------------------------------------------
struct Block {
  float x;
  float w;
};

Block blocks_[MAX_BLOCKS];
int count_ = 1;
float moveX_ = 0.0f;
float moveW_ = BASE_W;
float speed_ = START_SPEED;
int dir_ = 1;
uint32_t score_ = 0;
uint32_t best_ = 0;
uint32_t lastUpdate_ = 0;
uint32_t overAt_ = 0;
bool over_ = false;
bool newBest_ = false;
bool perfect_ = false;
uint32_t perfectAt_ = 0;

// ---- Small helpers --------------------------------------------------------
int textWidth(const char* s, uint8_t size) {
  return (int)strlen(s) * 6 * size;
}

void textLeft(PetRenderer& r, const char* s, int x, int y, uint8_t size,
              uint16_t color) {
  r.drawText(s, x + textWidth(s, size) / 2, y, size, color);
}

float clampf(float v, float lo, float hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

float cameraOffset() {
  float cam = (float)(count_ - 1) * BLOCK_H -
              (float)(BASE_SCREEN_Y - STACK_TOP_Y);
  return cam < 0.0f ? 0.0f : cam;
}

float stackTop(int i, float cam) {
  return (float)BASE_SCREEN_Y - (float)i * BLOCK_H + cam;
}

void drop(uint32_t now) {
  const Block& prev = blocks_[count_ - 1];
  const float left = fmaxf(moveX_, prev.x);
  const float right = fminf(moveX_ + moveW_, prev.x + prev.w);
  const float overlap = right - left;

  if (overlap < MIN_OVERLAP) {
    over_ = true;
    overAt_ = now;
    if (score_ > best_) {
      best_ = score_;
      newBest_ = true;
      highscores::submit(highscores::Tower, best_);
    }
    highscores::flush();
    return;
  }

  const bool perfect = fabsf(overlap - prev.w) < 1.5f;
  Block& b = blocks_[count_];
  b.w = perfect ? prev.w : overlap;
  b.x = perfect ? prev.x : left;
  ++count_;
  score_ = (uint32_t)(count_ - 1);
  if (score_ > best_) {
    best_ = score_;
    newBest_ = true;
    highscores::submit(highscores::Tower, best_);
  }
  perfect_ = perfect;
  perfectAt_ = now;

  moveW_ = b.w;
  speed_ = clampf(speed_ + SPEED_STEP, START_SPEED, MAX_SPEED);
  if (dir_ > 0) {
    moveX_ = (float)W - moveW_;
    dir_ = -1;
  } else {
    moveX_ = 0.0f;
    dir_ = 1;
  }

  if (count_ >= MAX_BLOCKS) {
    over_ = true;
    overAt_ = now;
    highscores::flush();
  }
}

// ---- Drawing --------------------------------------------------------------
void drawSky(PetRenderer& r) {
  r.clearScene(C_SKY_0);
  r.fillRect(0, TOP, W, 54, C_SKY_0);
  r.fillRect(0, TOP + 54, W, 54, C_SKY_1);
  r.fillRect(0, TOP + 108, W, 54, C_SKY_2);
  r.fillRect(0, TOP + 162, W, H - TOP - 162, C_SKY_3);

  r.fillSmoothCircle(34, 44, 12, C_MOON);
  r.fillSmoothCircle(39, 41, 10, C_SKY_0);

  static const int kStars[14][2] = {
      {18, 34}, {62, 52}, {96, 30}, {126, 62}, {158, 40}, {196, 56}, {232, 34},
      {40, 92}, {84, 110}, {148, 96}, {210, 104}, {112, 150}, {246, 138},
      {28, 176},
  };
  for (int i = 0; i < 14; i++) {
    const int x = kStars[i][0];
    const int y = kStars[i][1];
    r.fillRect(x, y, 1, 1, (i % 3 == 0) ? C_STAR : C_STAR_DIM);
  }
}

void drawBlock(PetRenderer& r, float x, float y, float w, int color,
               bool hot) {
  const int ix = (int)x;
  const int iy = (int)y;
  const int iw = (int)w;
  if (iw <= 0) return;
  r.fillRoundRect(ix, iy, iw, BLOCK_H, 4, hot ? BLOCK_HI[color] : BLOCK[color]);
  r.fillRect(ix + 2, iy + 2, iw - 4, 3, hot ? BLOCK[color] : BLOCK_HI[color]);
  r.fillRect(ix + 2, iy + BLOCK_H - 4, iw - 4, 3, BLOCK_LO[color]);
  if (iw > 16) {
    r.fillRect(ix + 5, iy + 6, 3, 2, BLOCK_HI[color]);
    r.fillRect(ix + iw - 8, iy + 6, 3, 2, BLOCK_HI[color]);
  }
}

void draw(PetRenderer& r, uint32_t now) {
  drawSky(r);

  const float cam = cameraOffset();
  const float topY = stackTop(count_ - 1, cam) - BLOCK_H;

  // Oldest block first so the newer ones sit on top at the seam.
  for (int i = 0; i < count_; i++) {
    const float y = stackTop(i, cam);
    if (y > H + BLOCK_H || y + BLOCK_H < TOP) continue;
    drawBlock(r, blocks_[i].x, y, blocks_[i].w, i % 6, false);
  }

  if (!over_) {
    drawBlock(r, moveX_, topY, moveW_, count_ % 6, true);
  }

  // HUD.
  r.fillRect(0, 0, W, TOP, C_HUD);
  r.drawFastHLine(0, TOP - 1, W, C_HUD_LINE);
  char buf[28];
  snprintf(buf, sizeof(buf), "HEIGHT %02lu", (unsigned long)score_);
  textLeft(r, buf, 6, 12, 1, C_TEXT);
  if (perfect_ && now - perfectAt_ < 700) {
    r.drawText("PERFECT", 122, 12, 1, C_GOLD);
  }

  if (over_) {
    const int pw = 204;
    const int ph = 106;
    const int x = W / 2 - pw / 2;
    const int y = 70;
    r.fillRoundRect(x + 3, y + 3, pw, ph, 13, C_SHADOW);
    r.fillRoundRect(x, y, pw, ph, 13, C_HUD);
    r.fillRoundRect(x + 2, y + 2, pw - 4, ph - 4, 11, C_PANEL);
    r.drawText("GAME OVER", W / 2, y + 22, 2, C_ACCENT);
    snprintf(buf, sizeof(buf), "HEIGHT %lu", (unsigned long)score_);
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
    highscores::submit(highscores::Tower, best_);
  }
  best_ = highscores::get(highscores::Tower);
  blocks_[0].x = ((float)W - BASE_W) * 0.5f;
  blocks_[0].w = BASE_W;
  count_ = 1;
  moveX_ = 0.0f;
  moveW_ = BASE_W;
  speed_ = START_SPEED;
  dir_ = 1;
  score_ = 0;
  over_ = false;
  newBest_ = false;
  perfect_ = false;
  perfectAt_ = 0;
  overAt_ = 0;
  lastUpdate_ = now;
}

void update(uint32_t now, PetRenderer& r, const arcade::Input& in) {
  float dt = (float)(now - lastUpdate_) / 1000.0f;
  if (dt < 0.0f) dt = 0.0f;
  if (dt > 0.12f) dt = 0.12f;
  lastUpdate_ = now;

  if (over_) {
    if (in.pressed && now - overAt_ > 500) start(now);
  } else {
    moveX_ += (float)dir_ * speed_ * dt;
    if (moveX_ <= 0.0f) {
      moveX_ = 0.0f;
      dir_ = 1;
    } else if (moveX_ + moveW_ >= (float)W) {
      moveX_ = (float)W - moveW_;
      dir_ = -1;
    }
    if (in.pressed && in.y >= TOP) drop(now);
  }

  draw(r, now);
}

uint32_t best() { return highscores::get(highscores::Tower); }

}  // namespace tower
