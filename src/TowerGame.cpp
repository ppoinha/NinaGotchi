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
constexpr uint32_t GOLD_BONUS = 5;
constexpr int GOLD_CHANCE = 14;  // percent
constexpr float RESTORE_STEP = 3.0f;
constexpr int RESTORE_AFTER = 2;  // perfect drops in a row before widening

// ---- Palette (RGB565) -----------------------------------------------------
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t C_HUD = rgb565(6, 8, 18);
constexpr uint16_t C_HUD_LINE = rgb565(58, 78, 110);
constexpr uint16_t C_TEXT = TFT_WHITE;
constexpr uint16_t C_MUTED = rgb565(150, 164, 186);
constexpr uint16_t C_ACCENT = rgb565(255, 96, 148);
constexpr uint16_t C_GOLD = rgb565(255, 214, 90);
constexpr uint16_t C_PANEL = rgb565(24, 32, 50);
constexpr uint16_t C_SHADOW = rgb565(4, 6, 12);
constexpr uint16_t C_GOLD_BLK = rgb565(246, 200, 72);
constexpr uint16_t C_GOLD_HI = rgb565(255, 246, 182);
constexpr uint16_t C_GOLD_LO = rgb565(176, 128, 28);

// The tower climbs through four environments; each brings its own sky, celestial
// body and block palette.
constexpr int THEME_COUNT = 4;
constexpr int THEME_STEP = 10;  // blocks per environment

struct Theme {
  uint16_t sky0, sky1, sky2, sky3;
  uint16_t body, glow;
  uint16_t star, starDim;
  bool crescent;
};

constexpr Theme THEMES[THEME_COUNT] = {
    // Night
    {rgb565(10, 12, 30), rgb565(18, 20, 48), rgb565(30, 28, 66),
     rgb565(48, 38, 84), rgb565(240, 236, 200), rgb565(60, 66, 110),
     rgb565(180, 196, 226), rgb565(70, 84, 116), true},
    // Sunset
    {rgb565(42, 18, 52), rgb565(86, 30, 66), rgb565(150, 56, 68),
     rgb565(230, 120, 70), rgb565(255, 190, 96), rgb565(140, 60, 60),
     rgb565(255, 210, 160), rgb565(130, 80, 100), false},
    // Neon
    {rgb565(6, 16, 30), rgb565(10, 32, 48), rgb565(18, 54, 68),
     rgb565(28, 84, 92), rgb565(120, 240, 230), rgb565(24, 70, 80),
     rgb565(140, 255, 240), rgb565(50, 100, 110), true},
    // Dawn
    {rgb565(24, 20, 54), rgb565(54, 34, 80), rgb565(100, 56, 104),
     rgb565(176, 104, 128), rgb565(255, 232, 156), rgb565(140, 90, 120),
     rgb565(255, 240, 200), rgb565(130, 110, 150), false},
};

constexpr uint16_t PAL_BASE[THEME_COUNT][6] = {
    {rgb565(232, 84, 96), rgb565(244, 152, 64), rgb565(246, 210, 78),
     rgb565(88, 200, 122), rgb565(74, 160, 236), rgb565(172, 116, 236)},
    {rgb565(240, 110, 170), rgb565(250, 150, 120), rgb565(250, 210, 120),
     rgb565(140, 220, 160), rgb565(120, 180, 250), rgb565(200, 140, 250)},
    {rgb565(60, 190, 200), rgb565(80, 220, 220), rgb565(120, 150, 250),
     rgb565(60, 120, 220), rgb565(100, 220, 180), rgb565(240, 160, 120)},
    {rgb565(220, 60, 70), rgb565(240, 100, 60), rgb565(250, 160, 70),
     rgb565(250, 210, 90), rgb565(190, 120, 80), rgb565(150, 80, 120)},
};
constexpr uint16_t PAL_HI[THEME_COUNT][6] = {
    {rgb565(255, 172, 178), rgb565(255, 210, 150), rgb565(255, 244, 172),
     rgb565(184, 246, 198), rgb565(176, 216, 255), rgb565(222, 186, 255)},
    {rgb565(255, 190, 220), rgb565(255, 210, 180), rgb565(255, 240, 190),
     rgb565(200, 250, 210), rgb565(190, 225, 255), rgb565(235, 200, 255)},
    {rgb565(160, 240, 245), rgb565(180, 255, 255), rgb565(200, 210, 255),
     rgb565(170, 200, 255), rgb565(190, 255, 230), rgb565(255, 220, 190)},
    {rgb565(255, 150, 160), rgb565(255, 180, 140), rgb565(255, 220, 160),
     rgb565(255, 245, 180), rgb565(235, 180, 150), rgb565(210, 150, 190)},
};
constexpr uint16_t PAL_LO[THEME_COUNT][6] = {
    {rgb565(150, 44, 54), rgb565(160, 86, 26), rgb565(164, 130, 26),
     rgb565(40, 120, 62), rgb565(30, 88, 150), rgb565(98, 54, 156)},
    {rgb565(160, 60, 110), rgb565(170, 90, 70), rgb565(170, 140, 70),
     rgb565(80, 140, 100), rgb565(70, 110, 170), rgb565(130, 80, 170)},
    {rgb565(30, 120, 130), rgb565(40, 150, 150), rgb565(70, 90, 170),
     rgb565(30, 70, 150), rgb565(50, 150, 120), rgb565(170, 100, 70)},
    {rgb565(140, 30, 40), rgb565(160, 60, 30), rgb565(170, 100, 30),
     rgb565(170, 140, 40), rgb565(120, 70, 40), rgb565(90, 40, 70)},
};

// ---- State ----------------------------------------------------------------
struct Block {
  float x;
  float w;
  bool gold;
};

Block blocks_[MAX_BLOCKS];
int count_ = 1;
float moveX_ = 0.0f;
float moveW_ = BASE_W;
float speed_ = START_SPEED;
int dir_ = 1;
uint32_t score_ = 0;
uint32_t best_ = 0;
uint32_t bonus_ = 0;
int perfectStreak_ = 0;
bool moveGold_ = false;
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

void textRight(PetRenderer& r, const char* s, int x, int y, uint8_t size,
               uint16_t color) {
  r.drawText(s, x - textWidth(s, size) / 2, y, size, color);
}

int themeFor(int index) {
  const int t = (index / THEME_STEP) % THEME_COUNT;
  return t < 0 ? 0 : t;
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
  b.gold = moveGold_;
  ++count_;
  if (b.gold) bonus_ += GOLD_BONUS;
  score_ = (uint32_t)(count_ - 1) + bonus_;
  if (score_ > best_) {
    best_ = score_;
    newBest_ = true;
    highscores::submit(highscores::Tower, best_);
  }
  perfect_ = perfect;
  perfectAt_ = now;

  if (perfect) {
    if (perfectStreak_ < 99) ++perfectStreak_;
  } else {
    perfectStreak_ = 0;
  }

  moveW_ = b.w;
  if (perfectStreak_ >= RESTORE_AFTER) {
    moveW_ = clampf(moveW_ + RESTORE_STEP, 0.0f, BASE_W);
  }
  moveGold_ = random(0, 100) < GOLD_CHANCE;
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
void drawSky(PetRenderer& r, int theme) {
  const Theme& t = THEMES[theme];
  r.clearScene(t.sky0);
  r.fillRect(0, TOP, W, 54, t.sky0);
  r.fillRect(0, TOP + 54, W, 54, t.sky1);
  r.fillRect(0, TOP + 108, W, 54, t.sky2);
  r.fillRect(0, TOP + 162, W, H - TOP - 162, t.sky3);

  if (t.crescent) {
    r.fillSmoothCircle(34, 44, 12, t.body);
    r.fillSmoothCircle(39, 41, 10, t.sky0);
  } else {
    r.fillSmoothCircle(34, 44, 16, t.glow);
    r.fillSmoothCircle(34, 44, 12, t.body);
  }

  static const int kStars[14][2] = {
      {18, 34}, {62, 52}, {96, 30}, {126, 62}, {158, 40}, {196, 56}, {232, 34},
      {40, 92}, {84, 110}, {148, 96}, {210, 104}, {112, 150}, {246, 138},
      {28, 176},
  };
  for (int i = 0; i < 14; i++) {
    const int x = kStars[i][0];
    const int y = kStars[i][1];
    r.fillRect(x, y, 1, 1, (i % 3 == 0) ? t.star : t.starDim);
  }
}

void drawBlock(PetRenderer& r, float x, float y, float w, int theme, int color,
               bool hot, bool gold) {
  const int ix = (int)x;
  const int iy = (int)y;
  const int iw = (int)w;
  if (iw <= 0) return;

  const uint16_t base = gold ? C_GOLD_BLK : PAL_BASE[theme][color];
  const uint16_t hi = gold ? C_GOLD_HI : PAL_HI[theme][color];
  const uint16_t lo = gold ? C_GOLD_LO : PAL_LO[theme][color];

  r.fillRoundRect(ix, iy, iw, BLOCK_H, 4, hot ? hi : base);
  r.fillRect(ix + 2, iy + 2, iw - 4, 3, hot ? base : hi);
  r.fillRect(ix + 2, iy + BLOCK_H - 4, iw - 4, 3, lo);
  if (iw > 16) {
    r.fillRect(ix + 5, iy + 6, 3, 2, hi);
    r.fillRect(ix + iw - 8, iy + 6, 3, 2, hi);
  }
  if (gold && iw > 18) {
    // Small sparkle so a gold block never reads as a plain yellow one.
    const int cx = ix + iw / 2;
    r.fillRect(cx, iy + 5, 1, 4, C_GOLD_HI);
    r.fillRect(cx - 2, iy + 6, 5, 2, C_GOLD_HI);
  }
}

void draw(PetRenderer& r, uint32_t now) {
  const int theme = themeFor(count_ - 1);
  drawSky(r, theme);

  const float cam = cameraOffset();
  const float topY = stackTop(count_ - 1, cam) - BLOCK_H;

  // Oldest block first so the newer ones sit on top at the seam.
  for (int i = 0; i < count_; i++) {
    const float y = stackTop(i, cam);
    if (y > H + BLOCK_H || y + BLOCK_H < TOP) continue;
    drawBlock(r, blocks_[i].x, y, blocks_[i].w, themeFor(i), i % 6, false,
              blocks_[i].gold);
  }

  if (!over_) {
    drawBlock(r, moveX_, topY, moveW_, themeFor(count_), count_ % 6, true,
              moveGold_);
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
  if (bonus_ > 0) {
    // Keep clear of the shared MENU pill at the top-right.
    snprintf(buf, sizeof(buf), "+%lu", (unsigned long)bonus_);
    textRight(r, buf, 190, 12, 1, C_GOLD);
  }

  if (over_) {
    const int pw = 204;
    const int ph = 112;
    const int x = W / 2 - pw / 2;
    const int y = 68;
    r.fillRoundRect(x + 3, y + 3, pw, ph, 13, C_SHADOW);
    r.fillRoundRect(x, y, pw, ph, 13, C_HUD);
    r.fillRoundRect(x + 2, y + 2, pw - 4, ph - 4, 11, C_PANEL);
    r.drawText("GAME OVER", W / 2, y + 20, 2, C_ACCENT);
    snprintf(buf, sizeof(buf), "HEIGHT %lu", (unsigned long)score_);
    r.drawText(buf, W / 2, y + 44, 2, C_TEXT);
    if (bonus_ > 0) {
      snprintf(buf, sizeof(buf), "GOLD +%lu", (unsigned long)bonus_);
      r.drawText(buf, W / 2, y + 62, 1, C_GOLD);
    }
    snprintf(buf, sizeof(buf), newBest_ ? "NEW BEST %lu" : "HI %lu",
             (unsigned long)best_);
    r.drawText(buf, W / 2, y + (bonus_ > 0 ? 78 : 68), 1, C_GOLD);
    r.drawText("TAP TO RETRY", W / 2, y + (bonus_ > 0 ? 96 : 88), 1, C_MUTED);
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
  blocks_[0].gold = false;
  count_ = 1;
  moveX_ = 0.0f;
  moveW_ = BASE_W;
  speed_ = START_SPEED;
  dir_ = 1;
  score_ = 0;
  bonus_ = 0;
  perfectStreak_ = 0;
  moveGold_ = random(0, 100) < GOLD_CHANCE;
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
