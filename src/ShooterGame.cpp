#include "ShooterGame.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace shooter {
namespace {

// ---- Geometry -------------------------------------------------------------
constexpr int W = PetRenderer::SCENE_W;
constexpr int H = PetRenderer::SCENE_H;
constexpr int CX = W / 2;
constexpr int TOP = 24;  // HUD bar, also the playfield ceiling
constexpr int PLAYER_Y = 210;
constexpr int PLAYER_HALF = 12;
constexpr float PLAYER_SPEED = 155.0f;  // scene px per second
constexpr int MAX_BULLETS = 4;
constexpr float BULLET_SPEED = 320.0f;
constexpr uint32_t FIRE_MS = 240;
constexpr int MAX_ENEMIES = 6;
constexpr int MAX_SPARKS = 4;
constexpr int START_LIVES = 3;
constexpr uint32_t INVULN_MS = 1200;
constexpr uint32_t SPARK_MS = 240;

// ---- Palette (RGB565) -----------------------------------------------------
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t C_SPACE_TOP = rgb565(8, 10, 26);
constexpr uint16_t C_SPACE_MID = rgb565(14, 20, 44);
constexpr uint16_t C_SPACE_LOW = rgb565(22, 30, 60);
constexpr uint16_t C_HUD = rgb565(6, 8, 20);
constexpr uint16_t C_HUD_LINE = rgb565(60, 80, 110);
constexpr uint16_t C_TEXT = TFT_WHITE;
constexpr uint16_t C_MUTED = rgb565(150, 164, 186);
constexpr uint16_t C_STAR = rgb565(150, 178, 214);
constexpr uint16_t C_STAR_DIM = rgb565(70, 92, 130);
constexpr uint16_t C_SHIP = rgb565(120, 226, 255);
constexpr uint16_t C_SHIP_DARK = rgb565(56, 146, 196);
constexpr uint16_t C_SHIP_GLASS = rgb565(240, 250, 255);
constexpr uint16_t C_FLAME = rgb565(255, 176, 60);
constexpr uint16_t C_FLAME_CORE = rgb565(255, 244, 170);
constexpr uint16_t C_BULLET = rgb565(255, 246, 180);
constexpr uint16_t C_BULLET_GLOW = rgb565(255, 170, 70);
constexpr uint16_t C_ALIEN = rgb565(168, 96, 224);
constexpr uint16_t C_ALIEN_LIGHT = rgb565(214, 164, 250);
constexpr uint16_t C_GOLD = rgb565(238, 190, 64);
constexpr uint16_t C_GOLD_LIGHT = rgb565(255, 234, 150);
constexpr uint16_t C_EYE = rgb565(20, 16, 14);
constexpr uint16_t C_SPARK = rgb565(255, 236, 150);
constexpr uint16_t C_ACCENT = rgb565(255, 96, 148);
constexpr uint16_t C_PANEL = rgb565(26, 36, 58);
constexpr uint16_t C_SHADOW = rgb565(5, 7, 12);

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
  uint8_t kind;  // 0 = alien, 1 = gold scout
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
uint32_t overAt_ = 0;

// ---- Small helpers --------------------------------------------------------
int clampi(int v, int lo, int hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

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
  e.kind = (random(0, 100) < 16) ? 1 : 0;
  e.baseX = (float)(24 + random(0, W - 48));
  e.y = (float)(TOP + 2);
  e.phase = (float)random(0, 628) / 100.0f;
  e.x = e.baseX;

  float speed = (e.kind == 1) ? 44.0f + (float)random(0, 16)
                              : 26.0f + (float)random(0, 16);
  float bonus = (float)(elapsed / 1000) * 3.0f;
  if (bonus > 26.0f) bonus = 26.0f;
  e.speed = speed + bonus;
  e.active = true;

  (void)now;
}

// ---- Drawing --------------------------------------------------------------
void drawLifeIcon(PetRenderer& r, int x, int y, bool alive) {
  const uint16_t c = alive ? C_SHIP : rgb565(52, 62, 84);
  r.fillTriangle(x, y - 5, x - 4, y + 3, x + 4, y + 3, c);
}

void drawEnemy(PetRenderer& r, const Enemy& e) {
  const int x = (int)e.x;
  const int y = (int)e.y;
  if (e.kind == 1) {
    r.fillTriangle(x, y + 9, x - 8, y - 6, x + 8, y - 6, C_GOLD);
    r.fillTriangle(x, y + 5, x - 4, y - 4, x + 4, y - 4, C_GOLD_LIGHT);
    r.fillSmoothCircle(x - 3, y - 1, 1, C_EYE);
    r.fillSmoothCircle(x + 3, y - 1, 1, C_EYE);
  } else {
    r.fillRect(x - 9, y - 11, 2, 5, C_ALIEN);
    r.fillRect(x + 7, y - 11, 2, 5, C_ALIEN);
    r.fillTriangle(x, y + 10, x - 11, y - 7, x + 11, y - 7, C_ALIEN);
    r.fillTriangle(x, y + 6, x - 6, y - 5, x + 6, y - 5, C_ALIEN_LIGHT);
    r.fillSmoothCircle(x - 4, y - 2, 2, C_EYE);
    r.fillSmoothCircle(x + 4, y - 2, 2, C_EYE);
  }
}

void drawPlayer(PetRenderer& r, uint32_t now) {
  // Blink while invulnerable so a hit reads clearly.
  if (now < invulnUntil_ && (now / 110) % 2 == 0) return;

  const int x = (int)playerX_;
  const int y = PLAYER_Y;
  const int flame = 8 + (int)((now / 70) % 4);

  r.fillTriangle(x - 5, y + 7, x + 5, y + 7, x, y + 7 + flame, C_FLAME);
  r.fillTriangle(x - 2, y + 7, x + 2, y + 7, x, y + 4 + flame, C_FLAME_CORE);

  r.fillTriangle(x - 6, y - 2, x - 16, y + 8, x - 4, y + 8, C_SHIP_DARK);
  r.fillTriangle(x + 6, y - 2, x + 16, y + 8, x + 4, y + 8, C_SHIP_DARK);

  r.fillTriangle(x, y - 15, x - 9, y + 8, x + 9, y + 8, C_SHIP);
  r.fillTriangle(x, y - 10, x - 4, y + 4, x + 4, y + 4, C_SHIP_GLASS);
  r.fillRect(x - 1, y - 14, 2, 4, C_SHIP_GLASS);
}

// Fixed star table, scrolled with time so the field drifts without per-frame
// random calls or allocations.
struct Star {
  int x;
  int y;
  uint8_t speed;
};
const Star kStars[16] = {
    {18, 30, 1},  {52, 70, 2},  {88, 24, 1},  {120, 96, 3},
    {150, 44, 1}, {184, 80, 2}, {220, 30, 1}, {244, 110, 2},
    {32, 140, 3}, {72, 190, 1}, {110, 150, 2}, {146, 210, 3},
    {190, 170, 1}, {228, 200, 2}, {64, 120, 1}, {208, 140, 3},
};

void draw(PetRenderer& r, uint32_t now) {
  r.clearScene(C_SPACE_TOP);
  r.fillRect(0, 0, W, 80, C_SPACE_TOP);
  r.fillRect(0, 80, W, 80, C_SPACE_MID);
  r.fillRect(0, 160, W, H - 160, C_SPACE_LOW);

  const uint32_t span = (uint32_t)(H - TOP);
  for (int i = 0; i < 16; i++) {
    const Star& s = kStars[i];
    const int y = TOP + (int)(((uint32_t)s.y + (now / 24) * s.speed) % span);
    r.fillRect(s.x, y, 1, 1, C_STAR);
    if (s.speed >= 3) r.fillRect(s.x, y - 2, 1, 2, C_STAR_DIM);
  }

  // Tracers.
  for (int i = 0; i < MAX_BULLETS; i++) {
    if (!bullets_[i].active) continue;
    const int bx = (int)bullets_[i].x;
    const int by = (int)bullets_[i].y;
    r.fillRect(bx - 1, by - 6, 3, 8, C_BULLET_GLOW);
    r.fillRect(bx, by - 5, 1, 6, C_BULLET);
  }

  for (int i = 0; i < MAX_ENEMIES; i++) {
    if (enemies_[i].active) drawEnemy(r, enemies_[i]);
  }

  for (int i = 0; i < MAX_SPARKS; i++) {
    if (!sparks_[i].active) continue;
    const uint32_t age = now - sparks_[i].at;
    const int rad = 3 + (int)(age / 28);
    const int sx = (int)sparks_[i].x;
    const int sy = (int)sparks_[i].y;
    r.fillRect(sx - rad, sy, rad * 2 + 1, 1, C_SPARK);
    r.fillRect(sx, sy - rad, 1, rad * 2 + 1, C_SPARK);
  }

  drawPlayer(r, now);

  // HUD.
  r.fillRect(0, 0, W, TOP, C_HUD);
  r.drawFastHLine(0, TOP - 1, W, C_HUD_LINE);
  char buf[28];
  snprintf(buf, sizeof(buf), "SCORE %04lu", (unsigned long)score_);
  textLeft(r, buf, 6, 12, 1, C_TEXT);
  for (int i = 0; i < 3; i++) {
    drawLifeIcon(r, 158 + i * 10, 12, i < lives_);
  }

  if (over_) {
    const int pw = 204;
    const int ph = 108;
    const int x = CX - pw / 2;
    const int y = 72;
    r.fillRoundRect(x + 3, y + 3, pw, ph, 13, C_SHADOW);
    r.fillRoundRect(x, y, pw, ph, 13, C_HUD);
    r.fillRoundRect(x + 2, y + 2, pw - 4, ph - 4, 11, C_PANEL);
    r.drawText("GAME OVER", CX, y + 22, 2, C_ACCENT);
    snprintf(buf, sizeof(buf), "SCORE %lu", (unsigned long)score_);
    r.drawText(buf, CX, y + 50, 2, C_TEXT);
    if (newBest_) {
      r.drawText("NEW BEST!", CX, y + 70, 1, C_GOLD_LIGHT);
    } else {
      snprintf(buf, sizeof(buf), "BEST %lu", (unsigned long)best_);
      r.drawText(buf, CX, y + 70, 1, C_GOLD_LIGHT);
    }
    r.drawText("TAP TO RETRY", CX, y + 90, 1, C_MUTED);
  }
}

}  // namespace

void start(uint32_t now) {
  if (score_ > best_) best_ = score_;
  for (int i = 0; i < MAX_BULLETS; i++) bullets_[i].active = false;
  for (int i = 0; i < MAX_ENEMIES; i++) enemies_[i].active = false;
  for (int i = 0; i < MAX_SPARKS; i++) sparks_[i].active = false;
  playerX_ = (float)CX;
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

    // Automatic fire: one tracer at a time from the nose.
    if (now - lastFire_ >= FIRE_MS) {
      for (int i = 0; i < MAX_BULLETS; i++) {
        if (bullets_[i].active) continue;
        bullets_[i].x = playerX_;
        bullets_[i].y = (float)(PLAYER_Y - 16);
        bullets_[i].active = true;
        lastFire_ = now;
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
      e.x = clampf(e.baseX + sinf(e.phase) * 10.0f, 12.0f,
                   (float)(W - 12));
      if (e.y > (float)(H + 12)) {
        // The alien simply flies past; the player only loses lives on contact.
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
        score_ += (e.kind == 1) ? 25u : 10u;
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
    }
  }

  draw(r, now);
}

uint32_t best() { return best_; }

}  // namespace shooter
