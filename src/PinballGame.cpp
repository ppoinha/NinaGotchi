#include "PinballGame.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "HighScores.h"

namespace pinball {
namespace {

// ---- Geometry -------------------------------------------------------------
constexpr int W = PetRenderer::SCENE_W;
constexpr int H = PetRenderer::SCENE_H;
constexpr int CX = W / 2;
constexpr int TOP = 24;  // HUD bar
constexpr int WALL_L = 7;
constexpr int WALL_R = W - 7;
constexpr int CEIL = TOP + 2;
constexpr float BALL_R = 5.0f;
constexpr float GRAVITY = 250.0f;
constexpr float MAX_SPEED = 430.0f;
constexpr float STEP = 1.0f / 120.0f;
constexpr int MAX_BALLS = 3;
constexpr uint32_t SERVE_MS = 700;

// Flipper pivots at the outer edges; the tips point inward so the drain gap sits
// in the middle, like a real table.
constexpr float FL_PIVOT_X = 40.0f;
constexpr float FR_PIVOT_X = 219.0f;
constexpr float FL_PIVOT_Y = 214.0f;
constexpr float FR_PIVOT_Y = 214.0f;
constexpr float FL_IDLE_X = 108.0f;
constexpr float FL_IDLE_Y = 230.0f;
constexpr float FR_IDLE_X = 151.0f;
constexpr float FR_IDLE_Y = 230.0f;
constexpr float FL_ACTIVE_X = 108.0f;
constexpr float FL_ACTIVE_Y = 192.0f;
constexpr float FR_ACTIVE_X = 151.0f;
constexpr float FR_ACTIVE_Y = 192.0f;

// The sides below the flipper pivots are sealed with a sloped guide, so the only
// way out is the centre drain between the flipper tips.
constexpr float SIDE_GUIDE_Y = 188.0f;
constexpr float FLOOR_Y = 230.0f;
constexpr float DRAIN_L = 108.0f;
constexpr float DRAIN_R = 151.0f;
constexpr float BALL_REST_Y = (float)(H - 23);  // sitting on the spring cap

// ---- Palette (RGB565) -----------------------------------------------------
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t C_BG_0 = rgb565(12, 10, 30);
constexpr uint16_t C_BG_1 = rgb565(18, 14, 42);
constexpr uint16_t C_BG_2 = rgb565(24, 18, 54);
constexpr uint16_t C_BG_3 = rgb565(30, 22, 66);
constexpr uint16_t C_WALL = rgb565(90, 120, 190);
constexpr uint16_t C_WALL_HI = rgb565(170, 206, 250);
constexpr uint16_t C_GRID = rgb565(40, 34, 72);
constexpr uint16_t C_HUD = rgb565(6, 8, 18);
constexpr uint16_t C_HUD_LINE = rgb565(64, 84, 128);
constexpr uint16_t C_TEXT = TFT_WHITE;
constexpr uint16_t C_MUTED = rgb565(150, 164, 186);
constexpr uint16_t C_ACCENT = rgb565(255, 96, 148);
constexpr uint16_t C_GOLD = rgb565(255, 214, 90);
constexpr uint16_t C_PANEL = rgb565(24, 32, 50);
constexpr uint16_t C_SHADOW = rgb565(4, 6, 12);
constexpr uint16_t C_BALL = rgb565(236, 244, 255);
constexpr uint16_t C_BALL_HI = TFT_WHITE;
constexpr uint16_t C_BALL_LO = rgb565(150, 170, 200);
constexpr uint16_t C_FLIP = rgb565(240, 120, 60);
constexpr uint16_t C_FLIP_HI = rgb565(255, 206, 130);
constexpr uint16_t C_SPRING = rgb565(232, 186, 84);
constexpr uint16_t C_SPRING_HI = rgb565(255, 238, 160);
constexpr uint16_t C_DEAD = rgb565(12, 10, 28);

constexpr int BUMPER_COUNT = 5;
constexpr float BUMPER_X[BUMPER_COUNT] = {72, 187, 130, 56, 203};
constexpr float BUMPER_Y[BUMPER_COUNT] = {78, 72, 128, 150, 150};
constexpr float BUMPER_R[BUMPER_COUNT] = {14, 14, 15, 10, 10};
constexpr uint16_t BUMPER[BUMPER_COUNT] = {
    rgb565(236, 84, 120), rgb565(84, 190, 240), rgb565(248, 196, 72),
    rgb565(120, 220, 140), rgb565(180, 130, 240),
};
constexpr uint16_t BUMPER_HI[BUMPER_COUNT] = {
    rgb565(255, 176, 198), rgb565(180, 226, 255), rgb565(255, 242, 172),
    rgb565(190, 250, 200), rgb565(224, 196, 255),
};

// ---- State ----------------------------------------------------------------
enum class Phase { Ready, Play, Over };
Phase phase_ = Phase::Ready;

float ballX_ = CX;
float ballY_ = 160;
float vx_ = 0.0f;
float vy_ = 0.0f;
float acc_ = 0.0f;
float flipL_ = 0.0f;
float flipR_ = 0.0f;
int lives_ = MAX_BALLS;
uint32_t score_ = 0;
uint32_t best_ = 0;
uint32_t serveAt_ = 0;
uint32_t overAt_ = 0;
uint32_t bumperHitAt_[BUMPER_COUNT] = {0};
uint32_t lastUpdate_ = 0;
uint32_t slowSince_ = 0;
bool newBest_ = false;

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

void flipTip(bool left, float& tx, float& ty) {
  const float t = left ? flipL_ : flipR_;
  const float ix = left ? FL_IDLE_X : FR_IDLE_X;
  const float iy = left ? FL_IDLE_Y : FR_IDLE_Y;
  const float ax = left ? FL_ACTIVE_X : FR_ACTIVE_X;
  const float ay = left ? FL_ACTIVE_Y : FR_ACTIVE_Y;
  tx = ix + (ax - ix) * t;
  ty = iy + (ay - iy) * t;
}

void closestOnSegment(float px, float py, float ax, float ay, float bx,
                      float by, float& cx, float& cy) {
  const float dx = bx - ax;
  const float dy = by - ay;
  const float len2 = dx * dx + dy * dy;
  float t = len2 > 0.0f ? ((px - ax) * dx + (py - ay) * dy) / len2 : 0.0f;
  t = clampf(t, 0.0f, 1.0f);
  cx = ax + dx * t;
  cy = ay + dy * t;
}

void collideFlipper(float ax, float ay, float bx, float by, bool active) {
  float cx, cy;
  closestOnSegment(ballX_, ballY_, ax, ay, bx, by, cx, cy);
  float dx = ballX_ - cx;
  float dy = ballY_ - cy;
  const float minD = BALL_R + 4.0f;
  float d2 = dx * dx + dy * dy;
  if (d2 >= minD * minD) return;

  float d = sqrtf(d2);
  if (d < 0.001f) {
    dx = 0.0f;
    dy = -1.0f;
    d = 1.0f;
  }
  const float nx = dx / d;
  const float ny = dy / d;
  ballX_ = cx + nx * minD;
  ballY_ = cy + ny * minD;

  const float vn = vx_ * nx + vy_ * ny;
  if (vn < 0.0f) {
    const float rest = active ? 0.95f : 0.55f;
    vx_ -= (1.0f + rest) * vn * nx;
    vy_ -= (1.0f + rest) * vn * ny;
  }
  if (active) {
    const float kick = 190.0f;
    vx_ += nx * kick;
    vy_ += ny * kick;
    if (vy_ > -120.0f) vy_ = -120.0f;
  }
}

void collideStaticSegment(float ax, float ay, float bx, float by, float rest) {
  float cx, cy;
  closestOnSegment(ballX_, ballY_, ax, ay, bx, by, cx, cy);
  float dx = ballX_ - cx;
  float dy = ballY_ - cy;
  const float minD = BALL_R + 3.0f;
  float d2 = dx * dx + dy * dy;
  if (d2 >= minD * minD) return;

  float d = sqrtf(d2);
  if (d < 0.001f) {
    dx = 0.0f;
    dy = -1.0f;
    d = 1.0f;
  }
  const float nx = dx / d;
  const float ny = dy / d;
  ballX_ = cx + nx * minD;
  ballY_ = cy + ny * minD;

  const float vn = vx_ * nx + vy_ * ny;
  if (vn < 0.0f) {
    vx_ -= (1.0f + rest) * vn * nx;
    vy_ -= (1.0f + rest) * vn * ny;
  }
}

void collideBumpers(uint32_t now) {
  for (int i = 0; i < BUMPER_COUNT; i++) {
    float dx = ballX_ - BUMPER_X[i];
    float dy = ballY_ - BUMPER_Y[i];
    const float minD = BUMPER_R[i] + BALL_R;
    float d2 = dx * dx + dy * dy;
    if (d2 >= minD * minD) continue;

    float d = sqrtf(d2);
    if (d < 0.001f) {
      dx = 0.0f;
      dy = -1.0f;
      d = 1.0f;
    }
    const float nx = dx / d;
    const float ny = dy / d;
    ballX_ = BUMPER_X[i] + nx * minD;
    ballY_ = BUMPER_Y[i] + ny * minD;

    const float vn = vx_ * nx + vy_ * ny;
    if (vn < 0.0f) {
      vx_ -= 1.9f * vn * nx;
      vy_ -= 1.9f * vn * ny;
    }
    vx_ += nx * 85.0f;
    vy_ += ny * 85.0f;

    if (now - bumperHitAt_[i] > 90) {
      bumperHitAt_[i] = now;
      score_ += 100;
      if (score_ > best_) {
        best_ = score_;
        newBest_ = true;
        highscores::submit(highscores::Pinball, best_);
      }
    }
  }
}

void drain(uint32_t now) {
  --lives_;
  if (lives_ <= 0) {
    lives_ = 0;
    phase_ = Phase::Over;
    overAt_ = now;
    if (score_ > best_) {
      best_ = score_;
      newBest_ = true;
      highscores::submit(highscores::Pinball, best_);
    }
    highscores::flush();
    return;
  }
  phase_ = Phase::Ready;
  serveAt_ = now + SERVE_MS;
  ballX_ = CX;
  ballY_ = BALL_REST_Y;
  vx_ = 0.0f;
  vy_ = 0.0f;
  acc_ = 0.0f;
}

void step(uint32_t now) {
  vy_ += GRAVITY * STEP;
  ballX_ += vx_ * STEP;
  ballY_ += vy_ * STEP;

  // Walls and ceiling.
  if (ballX_ < WALL_L + BALL_R) {
    ballX_ = WALL_L + BALL_R;
    vx_ = fabsf(vx_) * 0.8f;
  } else if (ballX_ > WALL_R - BALL_R) {
    ballX_ = WALL_R - BALL_R;
    vx_ = -fabsf(vx_) * 0.8f;
  }
  if (ballY_ < CEIL + BALL_R) {
    ballY_ = CEIL + BALL_R;
    vy_ = fabsf(vy_) * 0.8f;
  }

  // Sealed side funnels: the ball can only leave through the centre drain.
  collideStaticSegment(WALL_L, SIDE_GUIDE_Y, FL_PIVOT_X, FL_PIVOT_Y, 0.7f);
  collideStaticSegment(FL_PIVOT_X, FL_PIVOT_Y, FL_PIVOT_X, (float)H, 0.7f);
  collideStaticSegment(WALL_R, SIDE_GUIDE_Y, FR_PIVOT_X, FR_PIVOT_Y, 0.7f);
  collideStaticSegment(FR_PIVOT_X, FR_PIVOT_Y, FR_PIVOT_X, (float)H, 0.7f);

  // Solid floor either side of the centre drain, so a ball can never slip down
  // an outlane.  Only the gap between the flipper tips leads out of the table.
  collideStaticSegment(WALL_L, FLOOR_Y, DRAIN_L, FLOOR_Y, 0.35f);
  collideStaticSegment(DRAIN_R, FLOOR_Y, WALL_R, FLOOR_Y, 0.35f);

  // Safety: never let the ball settle outside the guides.
  if (ballY_ > FL_PIVOT_Y) {
    if (ballX_ < FL_PIVOT_X + BALL_R) {
      ballX_ = FL_PIVOT_X + BALL_R;
      if (vx_ < 0.0f) vx_ = -vx_;
    } else if (ballX_ > FR_PIVOT_X - BALL_R) {
      ballX_ = FR_PIVOT_X - BALL_R;
      if (vx_ > 0.0f) vx_ = -vx_;
    }
  }

  collideBumpers(now);

  float tx, ty;
  flipTip(true, tx, ty);
  collideFlipper(FL_PIVOT_X, FL_PIVOT_Y, tx, ty, flipL_ > 0.35f);
  flipTip(false, tx, ty);
  collideFlipper(FR_PIVOT_X, FR_PIVOT_Y, tx, ty, flipR_ > 0.35f);

  // Speed clamp keeps the sub-step stable.
  const float sp2 = vx_ * vx_ + vy_ * vy_;
  if (sp2 > MAX_SPEED * MAX_SPEED) {
    const float s = MAX_SPEED / sqrtf(sp2);
    vx_ *= s;
    vy_ *= s;
  }

  if (ballY_ > (float)(H - 1)) drain(now);
}

// ---- Drawing --------------------------------------------------------------
void drawSegment(PetRenderer& r, float ax, float ay, float bx, float by,
                 int radius, uint16_t color) {
  const int steps = 14;
  for (int i = 0; i <= steps; i++) {
    const float t = (float)i / (float)steps;
    r.fillSmoothCircle((int)(ax + (bx - ax) * t), (int)(ay + (by - ay) * t),
                       radius, color);
  }
}

void drawSidePanels(PetRenderer& r) {
  // Solid dead zones so the eye reads the sides as table edge, not outlanes.
  r.fillTriangle(WALL_L, SIDE_GUIDE_Y, FL_PIVOT_X, FL_PIVOT_Y, FL_PIVOT_X, H,
                 C_DEAD);
  r.fillTriangle(WALL_L, SIDE_GUIDE_Y, FL_PIVOT_X, H, WALL_L, H, C_DEAD);
  r.fillTriangle(WALL_R, SIDE_GUIDE_Y, FR_PIVOT_X, FR_PIVOT_Y, FR_PIVOT_X, H,
                 C_DEAD);
  r.fillTriangle(WALL_R, SIDE_GUIDE_Y, FR_PIVOT_X, H, WALL_R, H, C_DEAD);

  drawSegment(r, WALL_L, SIDE_GUIDE_Y, FL_PIVOT_X, FL_PIVOT_Y, 3, C_WALL);
  drawSegment(r, FL_PIVOT_X, FL_PIVOT_Y, FL_PIVOT_X, H, 3, C_WALL);
  drawSegment(r, WALL_R, SIDE_GUIDE_Y, FR_PIVOT_X, FR_PIVOT_Y, 3, C_WALL);
  drawSegment(r, FR_PIVOT_X, FR_PIVOT_Y, FR_PIVOT_X, H, 3, C_WALL);
  drawSegment(r, WALL_L, SIDE_GUIDE_Y, FL_PIVOT_X, FL_PIVOT_Y, 1, C_WALL_HI);
  drawSegment(r, FL_PIVOT_X, FL_PIVOT_Y, FL_PIVOT_X, H, 1, C_WALL_HI);
  drawSegment(r, WALL_R, SIDE_GUIDE_Y, FR_PIVOT_X, FR_PIVOT_Y, 1, C_WALL_HI);
  drawSegment(r, FR_PIVOT_X, FR_PIVOT_Y, FR_PIVOT_X, H, 1, C_WALL_HI);

  // Solid floor outside the centre drain; the only exit is between the tips.
  const int fy = (int)FLOOR_Y;
  r.fillRect(WALL_L, fy, (int)DRAIN_L - WALL_L, H - fy, C_DEAD);
  r.fillRect((int)DRAIN_R, fy, WALL_R - (int)DRAIN_R, H - fy, C_DEAD);
  drawSegment(r, WALL_L, FLOOR_Y, DRAIN_L, FLOOR_Y, 2, C_WALL);
  drawSegment(r, DRAIN_R, FLOOR_Y, WALL_R, FLOOR_Y, 2, C_WALL);
  drawSegment(r, WALL_L, FLOOR_Y, DRAIN_L, FLOOR_Y, 1, C_WALL_HI);
  drawSegment(r, DRAIN_R, FLOOR_Y, WALL_R, FLOOR_Y, 1, C_WALL_HI);
}

void drawSpring(PetRenderer& r, uint32_t now) {
  const int baseY = H - 4;
  r.fillRect(CX - 12, baseY, 24, 3, C_WALL);
  r.fillRect(CX - 10, baseY - 1, 20, 1, C_WALL_HI);

  const int top = H - 18;
  const int wobble =
      (phase_ == Phase::Ready) ? (int)(2.0f * sinf((float)now / 90.0f)) : 0;
  for (int i = 0; i < 4; i++) {
    const int y = top + 4 + i * 3 + wobble;
    const int w = 4 + i * 2;
    r.fillRect(CX - w, y, w * 2, 1, C_SPRING);
  }
  const int capY = top + wobble;
  r.fillRoundRect(CX - 9, capY, 18, 4, 2, C_WALL_HI);
  r.fillRect(CX - 7, capY + 1, 14, 1, C_SPRING_HI);
}

void drawFlipper(PetRenderer& r, bool left) {
  float tx, ty;
  flipTip(left, tx, ty);
  const float px = left ? FL_PIVOT_X : FR_PIVOT_X;
  const float py = left ? FL_PIVOT_Y : FR_PIVOT_Y;
  const float t = left ? flipL_ : flipR_;
  drawSegment(r, px, py, tx, ty, 6, C_SHADOW);
  drawSegment(r, px, py, tx, ty, 5, t > 0.35f ? C_FLIP_HI : C_FLIP);
  drawSegment(r, px + (tx - px) * 0.15f, py + (ty - py) * 0.15f,
              px + (tx - px) * 0.75f, py + (ty - py) * 0.75f, 2,
              t > 0.35f ? TFT_WHITE : C_FLIP_HI);
  r.fillSmoothCircle((int)px, (int)py, 5, C_WALL_HI);
  r.fillSmoothCircle((int)px, (int)py, 2, C_BG_0);
}

void draw(PetRenderer& r, uint32_t now) {
  r.clearScene(C_BG_0);
  r.fillRect(0, TOP, W, 54, C_BG_0);
  r.fillRect(0, TOP + 54, W, 54, C_BG_1);
  r.fillRect(0, TOP + 108, W, 54, C_BG_2);
  r.fillRect(0, TOP + 162, W, H - TOP - 162, C_BG_3);

  // Faint grid dots give the table a lit-playfield feel.
  for (int y = TOP + 16; y < H - 8; y += 22) {
    for (int x = WALL_L + 12; x < WALL_R - 8; x += 24) {
      r.fillRect(x, y, 1, 1, C_GRID);
    }
  }

  // Rails.
  r.fillRect(WALL_L - 3, TOP, 3, H - TOP, C_WALL);
  r.fillRect(WALL_R, TOP, 3, H - TOP, C_WALL);
  r.fillRect(WALL_L - 3, TOP, W - (WALL_L - 3) - (W - WALL_R - 3), 3,
             C_WALL);
  r.fillRect(WALL_L, TOP, 1, H - TOP, C_WALL_HI);

  drawSidePanels(r);

  // Bumpers with a hit flash.
  for (int i = 0; i < BUMPER_COUNT; i++) {
    const bool hit = bumperHitAt_[i] != 0 && now - bumperHitAt_[i] < 110;
    r.fillSmoothCircle((int)BUMPER_X[i], (int)BUMPER_Y[i],
                       (int)BUMPER_R[i] + 3, C_SHADOW);
    r.fillSmoothCircle((int)BUMPER_X[i], (int)BUMPER_Y[i],
                       (int)BUMPER_R[i], hit ? TFT_WHITE : BUMPER[i]);
    r.fillSmoothCircle((int)BUMPER_X[i] - 3, (int)BUMPER_Y[i] - 3,
                       (int)BUMPER_R[i] / 2, BUMPER_HI[i]);
    r.fillSmoothCircle((int)BUMPER_X[i] + 3, (int)BUMPER_Y[i] + 3,
                       (int)BUMPER_R[i] / 3, BUMPER[i]);
  }

  drawFlipper(r, true);
  drawFlipper(r, false);
  drawSpring(r, now);

  // Ball with a soft shadow and a specular dot.
  r.fillSmoothCircle((int)ballX_ + 2, (int)ballY_ + 2, (int)BALL_R, C_SHADOW);
  r.fillSmoothCircle((int)ballX_, (int)ballY_, (int)BALL_R, C_BALL);
  r.fillSmoothCircle((int)ballX_ - 2, (int)ballY_ - 2, 2, C_BALL_HI);
  r.fillSmoothCircle((int)ballX_ + 2, (int)ballY_ + 2, 1, C_BALL_LO);

  if (phase_ == Phase::Ready) {
    r.drawText("READY", CX, 176, 2, C_GOLD);
  }

  // HUD.
  r.fillRect(0, 0, W, TOP, C_HUD);
  r.drawFastHLine(0, TOP - 1, W, C_HUD_LINE);
  char buf[28];
  snprintf(buf, sizeof(buf), "SCORE %05lu", (unsigned long)score_);
  textLeft(r, buf, 6, 12, 1, C_TEXT);
  snprintf(buf, sizeof(buf), "BALLS %d", lives_);
  r.drawText(buf, 122, 12, 1, C_MUTED);

  if (phase_ == Phase::Over) {
    const int pw = 204;
    const int ph = 106;
    const int x = CX - pw / 2;
    const int y = 70;
    r.fillRoundRect(x + 3, y + 3, pw, ph, 13, C_SHADOW);
    r.fillRoundRect(x, y, pw, ph, 13, C_HUD);
    r.fillRoundRect(x + 2, y + 2, pw - 4, ph - 4, 11, C_PANEL);
    r.drawText("GAME OVER", CX, y + 22, 2, C_ACCENT);
    snprintf(buf, sizeof(buf), "SCORE %lu", (unsigned long)score_);
    r.drawText(buf, CX, y + 48, 2, C_TEXT);
    snprintf(buf, sizeof(buf), newBest_ ? "NEW BEST %lu" : "HI %lu",
             (unsigned long)best_);
    r.drawText(buf, CX, y + 68, 1, C_GOLD);
    r.drawText("TAP TO RETRY", CX, y + 88, 1, C_MUTED);
  }
}

}  // namespace

void start(uint32_t now) {
  if (score_ > best_) {
    best_ = score_;
    highscores::submit(highscores::Pinball, best_);
  }
  best_ = highscores::get(highscores::Pinball);
  phase_ = Phase::Ready;
  ballX_ = CX;
  ballY_ = BALL_REST_Y;
  vx_ = 0.0f;
  vy_ = 0.0f;
  acc_ = 0.0f;
  flipL_ = 0.0f;
  flipR_ = 0.0f;
  lives_ = MAX_BALLS;
  score_ = 0;
  newBest_ = false;
  serveAt_ = now + SERVE_MS;
  overAt_ = 0;
  lastUpdate_ = now;
  slowSince_ = 0;
  for (int i = 0; i < BUMPER_COUNT; i++) bumperHitAt_[i] = 0;
}

void update(uint32_t now, PetRenderer& r, const arcade::Input& in) {
  float dt = (float)(now - lastUpdate_) / 1000.0f;
  if (dt < 0.0f) dt = 0.0f;
  if (dt > 0.1f) dt = 0.1f;
  lastUpdate_ = now;

  const bool left = in.touched && in.x < W / 2;
  const bool right = in.touched && in.x >= W / 2;
  const float ease = dt * 18.0f > 1.0f ? 1.0f : dt * 18.0f;
  flipL_ += ((left ? 1.0f : 0.0f) - flipL_) * ease;
  flipR_ += ((right ? 1.0f : 0.0f) - flipR_) * ease;

  if (phase_ == Phase::Over) {
    if (in.pressed && now - overAt_ > 500) start(now);
  } else if (phase_ == Phase::Ready) {
    if ((int32_t)(now - serveAt_) >= 0) {
      phase_ = Phase::Play;
      ballX_ = CX;
      ballY_ = BALL_REST_Y;
      // The spring gives every serve a different angle and power.
      vx_ = (float)random(-70, 71);
      vy_ = -(240.0f + (float)random(0, 90));
      acc_ = 0.0f;
    }
  } else {
    acc_ += dt;
    int guard = 0;
    while (acc_ >= STEP && guard < 10 && phase_ == Phase::Play) {
      step(now);
      acc_ -= STEP;
      ++guard;
    }
    if (guard >= 10) acc_ = 0.0f;

    // A tiny nudge frees a ball that settles on a flipper tip or in a corner.
    if (phase_ == Phase::Play) {
      const float sp2 = vx_ * vx_ + vy_ * vy_;
      if (sp2 < 25.0f * 25.0f) {
        if (slowSince_ == 0) {
          slowSince_ = now;
        } else if (now - slowSince_ > 1200) {
          vx_ += (float)random(-70, 71);
          vy_ = -110.0f;
          slowSince_ = 0;
        }
      } else {
        slowSince_ = 0;
      }
    }
  }

  draw(r, now);
}

uint32_t best() { return highscores::get(highscores::Pinball); }

}  // namespace pinball
