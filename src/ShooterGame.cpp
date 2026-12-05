#include "ShooterGame.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "HighScores.h"

namespace shooter {
namespace {

// ---- Geometry -------------------------------------------------------------
constexpr int W = PetRenderer::SCENE_W;
constexpr int H = PetRenderer::SCENE_H;
constexpr int CX = W / 2;
constexpr int TOP = 24;  // HUD bar, also the playfield ceiling
constexpr int PLAYER_Y = 210;
constexpr int PLAYER_HALF = 12;
constexpr float PLAYER_SPEED = 160.0f;  // scene px per second
constexpr float BANK_LERP = 9.0f;       // how fast the ship rolls into a turn
constexpr int MAX_BULLETS = 4;
constexpr float BULLET_SPEED = 320.0f;
constexpr uint32_t FIRE_MS = 240;
constexpr uint32_t MUZZLE_MS = 70;
constexpr int MAX_ENEMIES = 6;
constexpr int MAX_SPARKS = 4;
constexpr int START_LIVES = 3;
constexpr uint32_t INVULN_MS = 1200;
constexpr uint32_t SPARK_MS = 260;
constexpr uint32_t WAVE_MS = 20000;

// ---- Palette (RGB565) -----------------------------------------------------
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// Space and background haze.
constexpr uint16_t C_SPACE_0 = rgb565(6, 8, 22);
constexpr uint16_t C_SPACE_1 = rgb565(10, 14, 34);
constexpr uint16_t C_SPACE_2 = rgb565(15, 21, 46);
constexpr uint16_t C_SPACE_3 = rgb565(20, 28, 60);
constexpr uint16_t C_SPACE_4 = rgb565(11, 16, 38);
constexpr uint16_t C_NEBULA_A = rgb565(26, 16, 46);
constexpr uint16_t C_NEBULA_B = rgb565(32, 19, 54);
constexpr uint16_t C_NEBULA_C = rgb565(38, 22, 62);
constexpr uint16_t C_NEBULA_D = rgb565(44, 26, 70);
constexpr uint16_t C_NEBULA_TEAL_A = rgb565(10, 30, 46);
constexpr uint16_t C_NEBULA_TEAL_B = rgb565(12, 36, 54);
constexpr uint16_t C_NEBULA_TEAL_C = rgb565(14, 42, 62);
constexpr uint16_t C_PLANET = rgb565(118, 156, 208);
constexpr uint16_t C_PLANET_LIGHT = rgb565(168, 198, 236);
constexpr uint16_t C_PLANET_DARK = rgb565(84, 112, 158);
constexpr uint16_t C_PLANET_RING = rgb565(154, 136, 110);
constexpr uint16_t C_MOON = rgb565(150, 158, 176);
constexpr uint16_t C_STAR = rgb565(190, 210, 240);
constexpr uint16_t C_STAR_DIM = rgb565(80, 100, 138);
constexpr uint16_t C_STAR_WARM = rgb565(240, 220, 190);

// Player ship.
constexpr uint16_t C_SHIP = rgb565(96, 214, 250);
constexpr uint16_t C_SHIP_LIGHT = rgb565(190, 245, 255);
constexpr uint16_t C_SHIP_DARK = rgb565(38, 118, 170);
constexpr uint16_t C_SHIP_EDGE = rgb565(214, 250, 255);
constexpr uint16_t C_SHIP_GLASS = rgb565(240, 252, 255);
constexpr uint16_t C_ENGINE_GLOW = rgb565(20, 72, 92);
constexpr uint16_t C_FLAME = rgb565(255, 160, 48);
constexpr uint16_t C_FLAME_CORE = rgb565(255, 246, 190);
constexpr uint16_t C_SHIELD = rgb565(120, 230, 255);
constexpr uint16_t C_WINGTIP = rgb565(255, 96, 96);

// Plasma bolts.
constexpr uint16_t C_BULLET = rgb565(120, 220, 255);
constexpr uint16_t C_BULLET_GLOW = rgb565(40, 120, 200);
constexpr uint16_t C_BULLET_CORE = TFT_WHITE;

// Purple alien.
constexpr uint16_t C_ALIEN = rgb565(176, 96, 232);
constexpr uint16_t C_ALIEN_LIGHT = rgb565(226, 170, 255);
constexpr uint16_t C_ALIEN_DARK = rgb565(104, 48, 160);
constexpr uint16_t C_ALIEN_GLOW = rgb565(38, 18, 66);

// Gold scout.
constexpr uint16_t C_GOLD = rgb565(240, 190, 56);
constexpr uint16_t C_GOLD_LIGHT = rgb565(255, 238, 160);
constexpr uint16_t C_GOLD_DARK = rgb565(168, 118, 24);
constexpr uint16_t C_GOLD_GLOW = rgb565(72, 52, 12);

// Teal darter.
constexpr uint16_t C_TEAL = rgb565(64, 220, 196);
constexpr uint16_t C_TEAL_LIGHT = rgb565(186, 255, 240);
constexpr uint16_t C_TEAL_DARK = rgb565(24, 136, 128);
constexpr uint16_t C_TEAL_GLOW = rgb565(10, 56, 56);

// Effects and HUD.
constexpr uint16_t C_EXPLOSION_CORE = rgb565(255, 250, 210);
constexpr uint16_t C_EXPLOSION_HOT = rgb565(255, 220, 96);
constexpr uint16_t C_EXPLOSION_WARM = rgb565(255, 140, 60);
constexpr uint16_t C_EYE = rgb565(18, 14, 12);
constexpr uint16_t C_HUD = rgb565(5, 7, 18);
constexpr uint16_t C_HUD_LINE = rgb565(70, 120, 170);
constexpr uint16_t C_TEXT = TFT_WHITE;
constexpr uint16_t C_MUTED = rgb565(150, 164, 186);
constexpr uint16_t C_ACCENT = rgb565(255, 96, 148);
constexpr uint16_t C_PANEL = rgb565(22, 32, 54);
constexpr uint16_t C_SHADOW = rgb565(4, 6, 12);

// ---- State ----------------------------------------------------------------
struct Bullet {
  float x;
  float y;
  bool active;
};

struct Enemy {
  float x;
  float baseX;
  float y;
  float phase;
  float speed;
  uint8_t kind;  // 0 = purple alien, 1 = gold scout, 2 = teal darter
  bool active;
};

struct Spark {
  float x;
  float y;
  uint32_t at;
  bool active;
};

Bullet bullets_[MAX_BULLETS];
Enemy enemies_[MAX_ENEMIES];
Spark sparks_[MAX_SPARKS];
float playerX_ = (float)CX;
float bank_ = 0.0f;  // -1 left, +1 right; shears the hull into the turn
int lives_ = START_LIVES;
uint32_t score_ = 0;
uint32_t best_ = 0;
bool over_ = false;
bool newBest_ = false;
uint32_t lastUpdate_ = 0;
uint32_t startedAt_ = 0;
uint32_t lastSpawn_ = 0;
uint32_t lastFire_ = 0;
uint32_t nextSpawnMs_ = 900;
uint32_t invulnUntil_ = 0;
uint32_t muzzleUntil_ = 0;
uint32_t overAt_ = 0;

// ---- Small helpers --------------------------------------------------------
float clampf(float v, float lo, float hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

int textWidth(const char* s, uint8_t size) {
  return (int)strlen(s) * 6 * size;
}

void textLeft(PetRenderer& r, const char* s, int x, int y, uint8_t size,
              uint16_t color) {
  r.drawText(s, x + textWidth(s, size) / 2, y, size, color);
}

// ---- Spawning and damage --------------------------------------------------
void spawnSpark(float x, float y, uint32_t now) {
  for (int i = 0; i < MAX_SPARKS; i++) {
    if (sparks_[i].active) continue;
    sparks_[i].x = x;
    sparks_[i].y = y;
    sparks_[i].at = now;
    sparks_[i].active = true;
    return;
  }
}

void loseLife(uint32_t now) {
  if (over_) return;
  --lives_;
  invulnUntil_ = now + INVULN_MS;
  if (lives_ <= 0) {
    lives_ = 0;
    over_ = true;
    overAt_ = now;
    highscores::flush();
  }
}

void spawnEnemy(uint32_t now, uint32_t elapsed) {
  int slot = -1;
  for (int i = 0; i < MAX_ENEMIES; i++) {
    if (!enemies_[i].active) {
      slot = i;
      break;
    }
  }
  if (slot < 0) return;

  // Do not stack a fresh alien on top of one still entering the screen.
  for (int i = 0; i < MAX_ENEMIES; i++) {
    if (enemies_[i].active && enemies_[i].y < TOP + 18.0f) return;
  }

  Enemy& e = enemies_[slot];
  const int roll = (int)random(0, 100);
  if (roll < 16) {
    e.kind = 1;  // gold scout: rare, fast, 25 points
  } else if (roll < 38) {
    e.kind = 2;  // teal darter: quicker weave, 15 points
  } else {
    e.kind = 0;  // purple alien: the bulk of the wave
  }

  e.baseX = (float)(24 + random(0, W - 48));
  e.y = (float)(TOP + 2);
  e.phase = (float)random(0, 628) / 100.0f;
  e.x = e.baseX;

  float speed;
  if (e.kind == 1) {
    speed = 46.0f + (float)random(0, 16);
  } else if (e.kind == 2) {
    speed = 34.0f + (float)random(0, 14);
  } else {
    speed = 26.0f + (float)random(0, 16);
  }
  float bonus = (float)(elapsed / 1000) * 3.0f;
  if (bonus > 26.0f) bonus = 26.0f;
  e.speed = speed + bonus;
  e.active = true;

  (void)now;
}

// ---- Enemy art ------------------------------------------------------------
void drawAlien(PetRenderer& r, int x, int y) {
  r.fillSmoothCircle(x, y - 9, 5, C_ALIEN_GLOW);

  // Antennae with glowing tips.
  r.fillRect(x - 10, y - 14, 2, 7, C_ALIEN_DARK);
  r.fillRect(x + 8, y - 14, 2, 7, C_ALIEN_DARK);
  r.fillSmoothCircle(x - 9, y - 15, 2, C_ALIEN_LIGHT);
  r.fillSmoothCircle(x + 9, y - 15, 2, C_ALIEN_LIGHT);

  // Swept wings behind the body.
  r.fillTriangle(x, y + 3, x - 16, y - 7, x - 6, y + 9, C_ALIEN_DARK);
  r.fillTriangle(x, y + 3, x + 16, y - 7, x + 6, y + 9, C_ALIEN_DARK);

  // Body and belly.
  r.fillTriangle(x, y + 11, x - 9, y - 6, x + 9, y - 6, C_ALIEN);
  r.fillEllipse(x, y - 1, 6, 7, C_ALIEN_LIGHT);

  // Eyes with tiny highlights.
  r.fillSmoothCircle(x - 3, y - 2, 2, C_EYE);
  r.fillSmoothCircle(x + 3, y - 2, 2, C_EYE);
  r.fillRect(x - 4, y - 3, 1, 1, TFT_WHITE);
  r.fillRect(x + 2, y - 3, 1, 1, TFT_WHITE);
}

void drawScout(PetRenderer& r, int x, int y) {
  r.fillSmoothCircle(x, y - 2, 7, C_GOLD_GLOW);

  // Side fins.
  r.fillTriangle(x - 8, y - 6, x - 15, y + 3, x - 5, y + 3, C_GOLD_DARK);
  r.fillTriangle(x + 8, y - 6, x + 15, y + 3, x + 5, y + 3, C_GOLD_DARK);

  // Arrow hull.
  r.fillTriangle(x, y + 10, x - 8, y - 7, x + 8, y - 7, C_GOLD);
  r.fillTriangle(x, y + 6, x - 4, y - 5, x + 4, y - 5, C_GOLD_LIGHT);

  // Eyes and a sparkle on the nose.
  r.fillSmoothCircle(x - 3, y - 1, 1, C_EYE);
  r.fillSmoothCircle(x + 3, y - 1, 1, C_EYE);
  r.fillRect(x, y - 11, 1, 4, C_GOLD_LIGHT);
  r.fillRect(x - 2, y - 9, 5, 1, C_GOLD_LIGHT);
}

void drawDarter(PetRenderer& r, int x, int y) {
  r.fillSmoothCircle(x, y - 4, 5, C_TEAL_GLOW);

  // Long swept wings.
  r.fillTriangle(x, y + 11, x - 13, y - 4, x - 3, y - 8, C_TEAL_DARK);
  r.fillTriangle(x, y + 11, x + 13, y - 4, x + 3, y - 8, C_TEAL_DARK);

  // Needle body.
  r.fillTriangle(x, y + 11, x - 6, y - 9, x + 6, y - 9, C_TEAL);
  r.fillEllipse(x, y - 3, 4, 6, C_TEAL_LIGHT);

  // Eyes and a rear thruster dot.
  r.fillSmoothCircle(x - 2, y - 2, 1, C_EYE);
  r.fillSmoothCircle(x + 2, y - 2, 1, C_EYE);
  r.fillRect(x - 2, y - 11, 4, 2, C_TEAL_LIGHT);
}

void drawEnemy(PetRenderer& r, const Enemy& e) {
  const int x = (int)e.x;
  const int y = (int)e.y;
  if (e.kind == 1) {
    drawScout(r, x, y);
  } else if (e.kind == 2) {
    drawDarter(r, x, y);
  } else {
    drawAlien(r, x, y);
  }
}

// ---- Player art -----------------------------------------------------------
void drawPlayer(PetRenderer& r, uint32_t now) {
  const int x = (int)playerX_;
  const int y = PLAYER_Y;
  const int lean = (int)(bank_ * 6.0f);
  const bool invuln = now < invulnUntil_;
  const bool blink = invuln && (now / 110) % 2 == 0;

  // Shield pips orbit while the invulnerability blink is running.
  if (invuln) {
    const int phase = (int)((now / 90) % 8);
    static const int8_t kShieldX[8] = {0, 13, 18, 13, 0, -13, -18, -13};
    static const int8_t kShieldY[8] = {-18, -13, 0, 13, 18, 13, 0, -13};
    for (int i = 0; i < 8; i++) {
      const int j = (i + phase) % 8;
      r.fillRect(x + kShieldX[j] - 1, y + kShieldY[j] - 1, 2, 2, C_SHIELD);
    }
  }

  if (!blink) {
    // Soft engine glow under the hull.
    r.fillSmoothCircle(x, y + 12, 7, C_ENGINE_GLOW);

    const int flame = 9 + (int)((now / 60) % 5);
    r.fillTriangle(x - 6, y + 7, x - 1, y + 7, x - 3, y + 7 + flame,
                   C_FLAME);
    r.fillTriangle(x + 1, y + 7, x + 6, y + 7, x + 3, y + 7 + flame,
                   C_FLAME);
    r.fillRect(x - 4, y + 7, 3, flame / 2, C_FLAME_CORE);
    r.fillRect(x + 1, y + 7, 3, flame / 2, C_FLAME_CORE);

    // Swept wings, sheared by the bank angle.
    r.fillTriangle(x - 6, y - 2, x - 17 - lean, y + 8, x - 4, y + 8,
                   C_SHIP_DARK);
    r.fillTriangle(x + 6, y - 2, x + 17 - lean, y + 8, x + 4, y + 8,
                   C_SHIP_DARK);
    r.fillTriangle(x - 4, y + 1, x - 14 - lean, y + 7, x - 3, y + 7, C_SHIP);
    r.fillTriangle(x + 4, y + 1, x + 14 - lean, y + 7, x + 3, y + 7, C_SHIP);

    // Hull, canopy and nose stripe.
    r.fillTriangle(x + lean, y - 16, x - 9, y + 8, x + 9, y + 8, C_SHIP);
    r.fillTriangle(x + lean, y - 16, x - 4, y + 2, x + 4, y + 2,
                   C_SHIP_LIGHT);
    r.fillTriangle(x + lean, y - 10, x - 4, y + 4, x + 4, y + 4,
                   C_SHIP_GLASS);
    r.fillRect(x + lean - 1, y - 15, 2, 5, C_SHIP_EDGE);

    // Wingtip marker lights.
    r.fillRect(x - 16 - lean, y + 6, 2, 2, C_WINGTIP);
    r.fillRect(x + 15 - lean, y + 6, 2, 2, C_WINGTIP);
  }

  // Muzzle flare still reads during the blink.
  if (now < muzzleUntil_) {
    r.fillSmoothCircle(x + lean, y - 18, 3, C_BULLET_GLOW);
    r.fillSmoothCircle(x + lean, y - 18, 1, C_BULLET_CORE);
  }
}

// ---- Background art -------------------------------------------------------
struct Star {
  int x;
  int y;
  uint8_t speed;
};
const Star kStars[24] = {
    {14, 30, 1},  {38, 64, 2},  {62, 22, 3},  {86, 92, 1},
    {108, 44, 2}, {132, 120, 1}, {154, 28, 3}, {176, 78, 2},
    {198, 52, 1}, {220, 104, 3}, {242, 36, 2}, {250, 150, 1},
    {8, 140, 2},  {30, 196, 1}, {54, 160, 3}, {76, 214, 2},
    {98, 180, 1}, {120, 206, 3}, {142, 168, 2}, {164, 224, 1},
    {186, 148, 3}, {208, 190, 2}, {230, 214, 1}, {248, 132, 3},
};

void drawBackground(PetRenderer& r, uint32_t now) {
  r.clearScene(C_SPACE_0);
  r.fillRect(0, 0, W, 48, C_SPACE_0);
  r.fillRect(0, 48, W, 48, C_SPACE_1);
  r.fillRect(0, 96, W, 48, C_SPACE_2);
  r.fillRect(0, 144, W, 48, C_SPACE_3);
  r.fillRect(0, 192, W, H - 192, C_SPACE_4);

  // Soft nebula washes give the flat bands some depth.  The offset, closely
  // spaced ellipses read as cloud instead of a hard bullseye.
  r.fillEllipse(198, 120, 58, 34, C_NEBULA_A);
  r.fillEllipse(194, 116, 46, 26, C_NEBULA_B);
  r.fillEllipse(202, 124, 34, 18, C_NEBULA_C);
  r.fillEllipse(198, 120, 22, 12, C_NEBULA_D);
  r.fillEllipse(38, 158, 50, 28, C_NEBULA_TEAL_A);
  r.fillEllipse(34, 154, 38, 20, C_NEBULA_TEAL_B);
  r.fillEllipse(42, 162, 26, 14, C_NEBULA_TEAL_C);

  // Ringed planet with a lit crescent (the shadow uses the band colour so the
  // seam is invisible) and a couple of craters.
  r.fillEllipse(226, 66, 21, 8, C_PLANET_RING);
  r.fillEllipse(226, 66, 17, 5, C_SPACE_1);
  r.fillSmoothCircle(226, 66, 15, C_PLANET);
  r.fillSmoothCircle(230, 63, 13, C_SPACE_1);
  r.fillSmoothCircle(220, 62, 3, C_PLANET_LIGHT);
  r.fillSmoothCircle(219, 71, 2, C_PLANET_DARK);
  r.fillSmoothCircle(223, 74, 1, C_PLANET_DARK);

  // Distant moon.
  r.fillSmoothCircle(34, 36, 6, C_MOON);
  r.fillSmoothCircle(37, 34, 5, C_SPACE_0);
  r.fillSmoothCircle(31, 37, 1, C_STAR_DIM);
  r.fillSmoothCircle(33, 34, 1, C_STAR_DIM);

  // Scroll + twinkle.  Large stars get a short warm trail.
  const uint32_t span = (uint32_t)(H - TOP);
  for (int i = 0; i < 24; i++) {
    const Star& s = kStars[i];
    const int y =
        TOP + (int)(((uint32_t)s.y + (now / 26) * s.speed) % span);
    if (s.speed >= 3) {
      r.fillRect(s.x, y - 2, 1, 3, C_STAR_DIM);
      r.fillRect(s.x, y, 2, 1, C_STAR);
      r.fillRect(s.x, y, 1, 1, C_STAR_WARM);
    } else {
      uint16_t c = C_STAR_DIM;
      if ((now / 350 + (uint32_t)i) % 5 != 0) c = C_STAR;
      r.fillRect(s.x, y, 1, 1, c);
    }
  }
}

// ---- Effects --------------------------------------------------------------
void drawSpark(PetRenderer& r, const Spark& s, uint32_t now) {
  const uint32_t age = now - s.at;
  if (age > SPARK_MS) return;

  const int cx = (int)s.x;
  const int cy = (int)s.y;
  const float t = (float)age / (float)SPARK_MS;
  const int rad = 3 + (int)(t * 18.0f);
  static const int8_t kDirX[8] = {0, 7, 10, 7, 0, -7, -10, -7};
  static const int8_t kDirY[8] = {-10, -7, 0, 7, 10, 7, 0, -7};
  const uint16_t ring = (age < 90) ? C_EXPLOSION_HOT : C_EXPLOSION_WARM;
  for (int i = 0; i < 8; i++) {
    const int px = cx + kDirX[i] * rad / 10;
    const int py = cy + kDirY[i] * rad / 10;
    r.fillRect(px, py, 2, 2, ring);
  }

  const int core = (int)((1.0f - t) * 5.0f) + 1;
  r.fillSmoothCircle(cx, cy, core, C_EXPLOSION_CORE);

  // A little debris falls away late in the burst.
  if (age > 80) {
    const int fall = (int)((age - 80) / 40);
    r.fillRect(cx - 6, cy + 4 + fall, 2, 2, C_EXPLOSION_WARM);
    r.fillRect(cx + 5, cy + 3 + fall, 2, 2, C_EXPLOSION_WARM);
    r.fillRect(cx, cy + 7 + fall, 1, 2, C_EXPLOSION_HOT);
  }
}

void drawBullets(PetRenderer& r) {
  for (int i = 0; i < MAX_BULLETS; i++) {
    if (!bullets_[i].active) continue;
    const int bx = (int)bullets_[i].x;
    const int by = (int)bullets_[i].y;
    r.fillRect(bx - 2, by - 10, 5, 13, C_BULLET_GLOW);
    r.fillRect(bx - 1, by - 9, 3, 11, C_BULLET);
    r.fillRect(bx, by - 8, 1, 9, C_BULLET_CORE);
    r.fillRect(bx, by + 3, 1, 4, C_BULLET_GLOW);
  }
}

// ---- HUD and overlays -----------------------------------------------------
void drawLifeIcon(PetRenderer& r, int x, int y, bool alive) {
  const uint16_t c = alive ? C_SHIP : rgb565(52, 62, 84);
  r.fillTriangle(x, y - 5, x - 4, y + 3, x + 4, y + 3, c);
  r.fillRect(x - 4, y + 1, 8, 2, c);
}

void drawHud(PetRenderer& r, uint32_t elapsed) {
  r.fillRect(0, 0, W, TOP, C_HUD);
  r.drawFastHLine(0, TOP - 1, W, C_HUD_LINE);

  char buf[28];
  snprintf(buf, sizeof(buf), "SCORE %04lu", (unsigned long)score_);
  textLeft(r, buf, 6, 12, 1, C_TEXT);

  const int wave = 1 + (int)(elapsed / WAVE_MS);
  snprintf(buf, sizeof(buf), "WAVE %02d", wave > 99 ? 99 : wave);
  r.drawText(buf, 112, 12, 1, C_MUTED);

  for (int i = 0; i < 3; i++) {
    drawLifeIcon(r, 158 + i * 10, 12, i < lives_);
  }
}

void drawGameOver(PetRenderer& r, uint32_t elapsed) {
  const int pw = 206;
  const int ph = 116;
  const int x = CX - pw / 2;
  const int y = 62;
  r.fillRoundRect(x + 3, y + 3, pw, ph, 13, C_SHADOW);
  r.fillRoundRect(x, y, pw, ph, 13, C_HUD);
  r.fillRoundRect(x + 2, y + 2, pw - 4, ph - 4, 11, C_PANEL);
  r.drawFastHLine(x + 14, y + 8, pw - 28, C_HUD_LINE);

  r.drawText("GAME OVER", CX, y + 22, 2, C_ACCENT);
  char buf[28];
  snprintf(buf, sizeof(buf), "SCORE %lu", (unsigned long)score_);
  r.drawText(buf, CX, y + 47, 2, C_TEXT);
  const int wave = 1 + (int)(elapsed / WAVE_MS);
  snprintf(buf, sizeof(buf), "WAVE %d", wave > 99 ? 99 : wave);
  r.drawText(buf, CX, y + 65, 1, C_MUTED);
  snprintf(buf, sizeof(buf), newBest_ ? "NEW BEST %lu" : "HI %lu",
           (unsigned long)best_);
  r.drawText(buf, CX, y + 80, 1, C_GOLD_LIGHT);
  r.drawText("TAP TO RETRY", CX, y + 99, 1, C_MUTED);
}

void draw(PetRenderer& r, uint32_t now, uint32_t elapsed) {
  drawBackground(r, now);
  drawBullets(r);
  for (int i = 0; i < MAX_ENEMIES; i++) {
    if (enemies_[i].active) drawEnemy(r, enemies_[i]);
  }
  for (int i = 0; i < MAX_SPARKS; i++) {
    if (sparks_[i].active) drawSpark(r, sparks_[i], now);
  }
  drawPlayer(r, now);
  drawHud(r, elapsed);
  if (over_) drawGameOver(r, elapsed);
}

}  // namespace

void start(uint32_t now) {
  if (score_ > best_) {
    best_ = score_;
    highscores::submit(highscores::Shooter, best_);
  }
  best_ = highscores::get(highscores::Shooter);
  for (int i = 0; i < MAX_BULLETS; i++) bullets_[i].active = false;
  for (int i = 0; i < MAX_ENEMIES; i++) enemies_[i].active = false;
  for (int i = 0; i < MAX_SPARKS; i++) sparks_[i].active = false;
  playerX_ = (float)CX;
  bank_ = 0.0f;
  lives_ = START_LIVES;
  score_ = 0;
  over_ = false;
  newBest_ = false;
  lastUpdate_ = now;
  startedAt_ = now;
  lastSpawn_ = now;
  lastFire_ = now;
  nextSpawnMs_ = 900;
  invulnUntil_ = 0;
  muzzleUntil_ = 0;
  overAt_ = 0;
}

void update(uint32_t now, PetRenderer& r, bool left, bool right,
            bool tapped) {
  float dt = (float)(now - lastUpdate_) / 1000.0f;
  if (dt < 0.0f) dt = 0.0f;
  if (dt > 0.12f) dt = 0.12f;
  lastUpdate_ = now;

  if (over_) {
    if (tapped && now - overAt_ > 500) start(now);
  } else {
    const uint32_t elapsed = now - startedAt_;

    if (left) playerX_ -= PLAYER_SPEED * dt;
    if (right) playerX_ += PLAYER_SPEED * dt;
    playerX_ = clampf(playerX_, PLAYER_HALF + 2.0f,
                      (float)(W - PLAYER_HALF - 2));

    // Roll the hull into the direction of travel.
    float targetBank = 0.0f;
    if (left) targetBank = -1.0f;
    if (right) targetBank = 1.0f;
    float bankStep = dt * BANK_LERP;
    if (bankStep > 1.0f) bankStep = 1.0f;
    bank_ += (targetBank - bank_) * bankStep;

    // Automatic fire: one tracer at a time from the nose.
    if (now - lastFire_ >= FIRE_MS) {
      for (int i = 0; i < MAX_BULLETS; i++) {
        if (bullets_[i].active) continue;
        bullets_[i].x = playerX_;
        bullets_[i].y = (float)(PLAYER_Y - 16);
        bullets_[i].active = true;
        lastFire_ = now;
        muzzleUntil_ = now + MUZZLE_MS;
        break;
      }
    }

    for (int i = 0; i < MAX_BULLETS; i++) {
      if (!bullets_[i].active) continue;
      bullets_[i].y -= BULLET_SPEED * dt;
      if (bullets_[i].y < (float)TOP) bullets_[i].active = false;
    }

    if (now - lastSpawn_ >= nextSpawnMs_) {
      spawnEnemy(now, elapsed);
      lastSpawn_ = now;
      int interval = 900 - (int)(elapsed * 12 / 1000);
      if (interval < 420) interval = 420;
      nextSpawnMs_ = (uint32_t)interval;
    }

    for (int i = 0; i < MAX_ENEMIES; i++) {
      Enemy& e = enemies_[i];
      if (!e.active) continue;
      e.y += e.speed * dt;
      e.phase += dt * 2.4f;
      const float amp = (e.kind == 1) ? 12.0f : (e.kind == 2 ? 18.0f : 10.0f);
      e.x = clampf(e.baseX + sinf(e.phase) * amp, 12.0f, (float)(W - 12));
      if (e.y > (float)(H + 12)) {
        // The alien simply flies past; only contact costs a life.
        e.active = false;
      }
    }

    // Tracer hits.
    for (int b = 0; b < MAX_BULLETS; b++) {
      if (!bullets_[b].active) continue;
      for (int i = 0; i < MAX_ENEMIES; i++) {
        Enemy& e = enemies_[i];
        if (!e.active) continue;
        if (fabsf(bullets_[b].x - e.x) > 12.0f) continue;
        if (fabsf(bullets_[b].y - e.y) > 13.0f) continue;
        bullets_[b].active = false;
        e.active = false;
        score_ += (e.kind == 1) ? 25u : (e.kind == 2 ? 15u : 10u);
        spawnSpark(e.x, e.y, now);
        break;
      }
    }

    // Ship collisions, ignored while the blink invulnerability is running.
    if (now >= invulnUntil_) {
      for (int i = 0; i < MAX_ENEMIES; i++) {
        Enemy& e = enemies_[i];
        if (!e.active) continue;
        if (fabsf(e.x - playerX_) > (float)(PLAYER_HALF + 8)) continue;
        if (fabsf(e.y - (float)PLAYER_Y) > 14.0f) continue;
        e.active = false;
        spawnSpark(e.x, e.y, now);
        loseLife(now);
        break;
      }
    }

    for (int i = 0; i < MAX_SPARKS; i++) {
      if (sparks_[i].active && now - sparks_[i].at > SPARK_MS) {
        sparks_[i].active = false;
      }
    }

    if (score_ > best_) {
      best_ = score_;
      newBest_ = true;
      highscores::submit(highscores::Shooter, best_);
    }
  }

  const uint32_t elapsed =
      over_ ? (overAt_ - startedAt_) : (now - startedAt_);
  draw(r, now, elapsed);
}

uint32_t best() { return highscores::get(highscores::Shooter); }

}  // namespace shooter
