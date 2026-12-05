#include "MoleGame.h"

#include <stdio.h>
#include <string.h>

#include "HighScores.h"

namespace mole {
namespace {

// ---- Geometry -------------------------------------------------------------
constexpr int W = PetRenderer::SCENE_W;
constexpr int H = PetRenderer::SCENE_H;
constexpr int CX = W / 2;
constexpr int TOP = 24;  // HUD bar
constexpr int COLS = 3;
constexpr int ROWS = 3;
constexpr int HOLE_COUNT = COLS * ROWS;
constexpr int HOLE_RX = 29;
constexpr int HOLE_RY = 13;
constexpr int HORIZON = 58;
constexpr uint32_t GAME_MS = 45000;
constexpr uint32_t POP_MS = 130;
constexpr uint32_t RETRACT_MS = 150;
constexpr int MAX_ACTIVE = 4;

// ---- Palette (RGB565) -----------------------------------------------------
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t C_HUD = rgb565(8, 12, 22);
constexpr uint16_t C_HUD_LINE = rgb565(60, 80, 110);
constexpr uint16_t C_TEXT = TFT_WHITE;
constexpr uint16_t C_ACCENT = rgb565(255, 96, 148);
constexpr uint16_t C_GOLD = rgb565(255, 214, 90);
constexpr uint16_t C_SKY_TOP = rgb565(96, 170, 228);
constexpr uint16_t C_SKY_LOW = rgb565(184, 226, 246);
constexpr uint16_t C_SUN = rgb565(255, 238, 170);
constexpr uint16_t C_CLOUD = rgb565(236, 246, 252);
constexpr uint16_t C_HILL = rgb565(94, 172, 112);
constexpr uint16_t C_HILL2 = rgb565(74, 152, 96);
constexpr uint16_t C_GRASS = rgb565(58, 148, 74);
constexpr uint16_t C_GRASS_DARK = rgb565(42, 116, 58);
constexpr uint16_t C_GRASS_LIGHT = rgb565(78, 174, 92);
constexpr uint16_t C_DIRT = rgb565(126, 88, 52);
constexpr uint16_t C_HOLE_RIM = rgb565(112, 74, 42);
constexpr uint16_t C_HOLE = rgb565(42, 28, 20);
constexpr uint16_t C_HOLE_DEEP = rgb565(22, 14, 10);
constexpr uint16_t C_MOLE = rgb565(140, 88, 50);
constexpr uint16_t C_MOLE_DARK = rgb565(104, 62, 34);
constexpr uint16_t C_MOLE_LIGHT = rgb565(216, 168, 112);
constexpr uint16_t C_GOLD_BODY = rgb565(232, 180, 56);
constexpr uint16_t C_GOLD_DARK = rgb565(188, 136, 32);
constexpr uint16_t C_GOLD_LIGHT = rgb565(255, 232, 146);
constexpr uint16_t C_NOSE = rgb565(238, 122, 142);
constexpr uint16_t C_EYE = rgb565(20, 16, 14);
constexpr uint16_t C_HIT = rgb565(255, 244, 140);
constexpr uint16_t C_PANEL = rgb565(26, 36, 58);
constexpr uint16_t C_SHADOW = rgb565(6, 8, 14);

// ---- State ----------------------------------------------------------------
struct Hole {
  bool active;
  bool gold;
  bool hit;
  uint32_t spawnAt;
  uint32_t upUntil;
  uint32_t hitAt;
};

Hole holes_[HOLE_COUNT];
uint32_t score_ = 0;
uint32_t best_ = 0;
uint32_t startedAt_ = 0;
uint32_t lastSpawn_ = 0;
uint32_t nextSpawnMs_ = 800;
uint32_t overAt_ = 0;
bool over_ = false;
bool newBest_ = false;

// ---- Small helpers --------------------------------------------------------
int clampi(int v, int lo, int hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

int holeX(int col) { return 48 + col * 81; }  // 48, 129, 210
int holeY(int row) { return 78 + row * 60; }  // 78, 138, 198

int textWidth(const char* s, uint8_t size) {
  return (int)strlen(s) * 6 * size;
}

void textLeft(PetRenderer& r, const char* s, int x, int y, uint8_t size,
              uint16_t color) {
  r.drawText(s, x + textWidth(s, size) / 2, y, size, color);
}

float riseOf(const Hole& h, uint32_t now) {
  if (!h.active) return 0.0f;
  const uint32_t age = now - h.spawnAt;
  if (age < POP_MS) return (float)age / (float)POP_MS;

  const uint32_t retractAt = h.upUntil - RETRACT_MS;
  if ((int32_t)(now - retractAt) > 0) {
    if ((int32_t)(now - h.upUntil) >= 0) return 0.0f;
    return (float)(h.upUntil - now) / (float)RETRACT_MS;
  }
  return 1.0f;
}

// ---- Spawning -------------------------------------------------------------
int activeCount() {
  int n = 0;
  for (int i = 0; i < HOLE_COUNT; i++) {
    if (holes_[i].active) ++n;
  }
  return n;
}

void spawnMole(uint32_t now, uint32_t elapsed) {
  if (activeCount() >= MAX_ACTIVE) return;

  int candidates[HOLE_COUNT];
  int n = 0;
  for (int i = 0; i < HOLE_COUNT; i++) {
    if (!holes_[i].active) candidates[n++] = i;
  }
  if (n == 0) return;

  Hole& h = holes_[candidates[random(0, n)]];
  int upMs = 1080 - (int)(elapsed * 9 / 1000);
  if (upMs < 680) upMs = 680;

  h.active = true;
  h.gold = random(0, 100) < 14;
  h.hit = false;
  h.spawnAt = now;
  h.upUntil = now + (uint32_t)upMs;
  h.hitAt = 0;
}

void finish(uint32_t now) {
  over_ = true;
  overAt_ = now;
  highscores::flush();
  for (int i = 0; i < HOLE_COUNT; i++) holes_[i].active = false;
}

void tryWhack(uint32_t now, int x, int y) {
  for (int i = 0; i < HOLE_COUNT; i++) {
    Hole& h = holes_[i];
    if (!h.active || h.hit) continue;
    const float rise = riseOf(h, now);
    if (rise < 0.35f) continue;

    const int hx = holeX(i % COLS);
    const int hy = holeY(i / COLS);
    const int my = hy + 22 - (int)(rise * 44.0f);
    const int top = my - 24;
    const int bottom = hy + 10;
    if (x < hx - 24 || x > hx + 24 || y < top || y > bottom) continue;

    h.hit = true;
    h.hitAt = now;
    score_ += h.gold ? 30 : 10;
    return;
  }
}

// ---- Drawing --------------------------------------------------------------
void drawMole(PetRenderer& r, int hx, int hy, float rise, bool gold, bool hit,
              uint32_t now, uint32_t hitAt) {
  if (rise <= 0.02f) return;

  const int my = hy + 22 - (int)(rise * 44.0f);
  const uint16_t body = gold ? C_GOLD_BODY : C_MOLE;
  const uint16_t bodyDark = gold ? C_GOLD_DARK : C_MOLE_DARK;
  const uint16_t belly = gold ? C_GOLD_LIGHT : C_MOLE_LIGHT;

  if (hit) {
    // A bright impact flash behind the body, plus four little spikes.
    r.fillSmoothCircle(hx, my, 24, C_HIT);
    r.fillTriangle(hx - 31, my, hx - 18, my - 6, hx - 18, my + 6, C_HIT);
    r.fillTriangle(hx + 31, my, hx + 18, my - 6, hx + 18, my + 6, C_HIT);
    r.fillTriangle(hx, my - 30, hx - 6, my - 17, hx + 6, my - 17, C_HIT);
    r.fillTriangle(hx, my + 30, hx - 6, my + 17, hx + 6, my + 17, C_HIT);
  }

  // Base shadow inside the hole.
  r.fillEllipse(hx, hy + 8, 20, 6, C_HOLE_DEEP);

  // Ears, body and belly.
  r.fillSmoothCircle(hx - 13, my - 12, 6, body);
  r.fillSmoothCircle(hx + 13, my - 12, 6, body);
  r.fillSmoothCircle(hx - 13, my - 12, 3, C_NOSE);
  r.fillSmoothCircle(hx + 13, my - 12, 3, C_NOSE);
  r.fillEllipse(hx, my, 17, 20, body);
  r.fillEllipse(hx, my + 9, 11, 8, belly);

  // Eyes.  Hit moles get crossed-out triangles, awake ones get shiny dots.
  if (hit) {
    r.fillTriangle(hx - 10, my - 9, hx - 8, my - 11, hx - 4, my - 3, C_EYE);
    r.fillTriangle(hx - 10, my - 3, hx - 8, my - 1, hx - 4, my - 9, C_EYE);
    r.fillTriangle(hx + 4, my - 9, hx + 10, my - 3, hx + 8, my - 11, C_EYE);
    r.fillTriangle(hx + 4, my - 3, hx + 10, my - 9, hx + 8, my - 1, C_EYE);
  } else {
    r.fillSmoothCircle(hx - 7, my - 7, 2, C_EYE);
    r.fillSmoothCircle(hx + 7, my - 7, 2, C_EYE);
    r.fillRect(hx - 7, my - 8, 1, 1, TFT_WHITE);
    r.fillRect(hx + 7, my - 8, 1, 1, TFT_WHITE);
  }

  // Snout, nose and whiskers.
  r.fillEllipse(hx, my + 3, 8, 6, belly);
  r.fillSmoothCircle(hx, my + 1, 3, C_NOSE);
  r.fillRect(hx - 18, my + 4, 7, 1, bodyDark);
  r.fillRect(hx + 11, my + 4, 7, 1, bodyDark);

  if (gold && !hit) {
    r.fillRect(hx, my - 27, 2, 7, C_GOLD_LIGHT);
    r.fillRect(hx - 2, my - 25, 6, 2, C_GOLD_LIGHT);
  }

  if (hit) {
    const uint32_t age = now - hitAt;
    if (age < 450) {
      char buf[8];
      snprintf(buf, sizeof(buf), "+%d", gold ? 30 : 10);
      const int dy = (int)(age / 32);
      r.drawText(buf, hx, clampi(hy - 50 - dy, TOP + 8, H - 8), 2, C_GOLD);
    }
  }
}

void draw(PetRenderer& r, uint32_t now) {
  r.clearScene(C_SKY_TOP);
  r.fillRect(0, TOP, W, HORIZON - TOP, C_SKY_TOP);
  r.fillRect(0, TOP + 14, W, HORIZON - TOP - 14, C_SKY_LOW);

  // Sun and a small cloud live in the thin strip above the grass.  The sun is
  // kept clear of the row-0 mole position so it never shows as a stray sliver.
  r.fillSmoothCircle(16, 30, 6, C_SUN);
  r.fillSmoothCircle(206, 38, 6, C_CLOUD);
  r.fillSmoothCircle(216, 36, 9, C_CLOUD);
  r.fillSmoothCircle(227, 39, 5, C_CLOUD);

  // Hills behind the meadow.
  r.fillSmoothCircle(26, HORIZON + 2, 26, C_HILL);
  r.fillSmoothCircle(118, HORIZON, 34, C_HILL2);
  r.fillSmoothCircle(222, HORIZON + 3, 24, C_HILL);
  r.fillRect(0, HORIZON, W, H - HORIZON, C_GRASS);
  r.fillRect(0, HORIZON, W, 4, C_GRASS_DARK);

  // A few grass tufts keep the field from looking like flat paint.
  const int tuftX[] = {14, 72, 150, 238};
  for (int i = 0; i < 4; i++) {
    const int x = tuftX[i];
    r.fillTriangle(x - 4, H - 10, x, H - 22, x + 4, H - 10, C_GRASS_LIGHT);
    r.fillTriangle(x + 8, H - 12, x + 11, H - 24, x + 14, H - 12,
                   C_GRASS_DARK);
  }

  // Holes and moles, row by row so lower rows correctly overlap upper ones.
  for (int row = 0; row < ROWS; row++) {
    for (int col = 0; col < COLS; col++) {
      const int i = row * COLS + col;
      const int hx = holeX(col);
      const int hy = holeY(row);

      r.fillEllipse(hx, hy + 5, HOLE_RX + 5, HOLE_RY + 3, C_DIRT);
      r.fillEllipse(hx, hy, HOLE_RX, HOLE_RY, C_HOLE_RIM);
      r.fillEllipse(hx, hy + 1, HOLE_RX - 3, HOLE_RY - 2, C_HOLE);
      r.fillEllipse(hx, hy + 2, HOLE_RX - 9, HOLE_RY - 5, C_HOLE_DEEP);

      Hole& h = holes_[i];
      drawMole(r, hx, hy, riseOf(h, now), h.gold, h.hit, now, h.hitAt);

      // Front lip: hides the mole's base and sells the hole depth.
      r.fillEllipse(hx, hy + 7, HOLE_RX, 10, C_HOLE_RIM);
      r.fillEllipse(hx, hy + 8, HOLE_RX - 4, 7, C_HOLE);
    }
  }

  // HUD.
  r.fillRect(0, 0, W, TOP, C_HUD);
  r.drawFastHLine(0, TOP - 1, W, C_HUD_LINE);
  char buf[28];
  snprintf(buf, sizeof(buf), "SCORE %04lu", (unsigned long)score_);
  textLeft(r, buf, 6, 12, 1, C_TEXT);

  uint32_t elapsed = now - startedAt_;
  if (elapsed > GAME_MS) elapsed = GAME_MS;
  const int seconds = (int)((GAME_MS - elapsed + 999) / 1000);
  snprintf(buf, sizeof(buf), "TIME %02d", seconds);
  r.drawText(buf, CX, 12, 1, over_ ? C_ACCENT : C_TEXT);

  if (over_) {
    const int pw = 204;
    const int ph = 108;
    const int x = CX - pw / 2;
    const int y = 72;
    r.fillRoundRect(x + 3, y + 3, pw, ph, 13, C_SHADOW);
    r.fillRoundRect(x, y, pw, ph, 13, C_HUD);
    r.fillRoundRect(x + 2, y + 2, pw - 4, ph - 4, 11, C_PANEL);
    r.drawText("TIME UP!", CX, y + 22, 2, C_ACCENT);
    snprintf(buf, sizeof(buf), "SCORE %lu", (unsigned long)score_);
    r.drawText(buf, CX, y + 51, 2, C_TEXT);
    snprintf(buf, sizeof(buf), newBest_ ? "NEW BEST %lu" : "HI %lu",
             (unsigned long)best_);
    r.drawText(buf, CX, y + 71, 1, C_GOLD);
    r.drawText("TAP TO PLAY AGAIN", CX, y + 90, 1, C_TEXT);
  }
}

}  // namespace

void start(uint32_t now) {
  if (score_ > best_) {
    best_ = score_;
    highscores::submit(highscores::Mole, best_);
  }
  best_ = highscores::get(highscores::Mole);
  for (int i = 0; i < HOLE_COUNT; i++) {
    holes_[i].active = false;
    holes_[i].gold = false;
    holes_[i].hit = false;
    holes_[i].spawnAt = 0;
    holes_[i].upUntil = 0;
    holes_[i].hitAt = 0;
  }
  score_ = 0;
  over_ = false;
  newBest_ = false;
  startedAt_ = now;
  lastSpawn_ = now;
  nextSpawnMs_ = 800;
}

void update(uint32_t now, PetRenderer& r, const arcade::Input& in) {
  const uint32_t elapsed = now - startedAt_;

  if (over_) {
    if (in.pressed && now - overAt_ > 500) start(now);
  } else if (elapsed >= GAME_MS) {
    finish(now);
  } else {
    if (now - lastSpawn_ >= nextSpawnMs_) {
      spawnMole(now, elapsed);
      lastSpawn_ = now;
      int interval = 820 - (int)(elapsed * 7 / 1000);
      if (interval < 460) interval = 460;
      nextSpawnMs_ = (uint32_t)interval;
    }

    for (int i = 0; i < HOLE_COUNT; i++) {
      Hole& h = holes_[i];
      if (!h.active) continue;
      if (h.hit) {
        if ((uint32_t)(now - h.hitAt) > 320) h.active = false;
      } else if ((int32_t)(now - h.upUntil) >= 0) {
        h.active = false;
      }
    }

    if (in.pressed) tryWhack(now, in.x, in.y);

    // Record the best as it grows so leaving through MENU keeps the score.
    if (score_ > best_) {
      best_ = score_;
      newBest_ = true;
      highscores::submit(highscores::Mole, best_);
    }
  }

  draw(r, now);
}

uint32_t best() { return highscores::get(highscores::Mole); }

}  // namespace mole
