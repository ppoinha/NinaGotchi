#include "BreakoutGame.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace breakout {
namespace {

// ---- Geometry -------------------------------------------------------------
constexpr int W = PetRenderer::SCENE_W;
constexpr int H = PetRenderer::SCENE_H;
constexpr int CX = W / 2;
constexpr int TOP = 24;          // HUD bar, also the ball's ceiling
constexpr int PADDLE_W = 46;
constexpr int PADDLE_H = 8;
constexpr int PADDLE_Y = 224;
constexpr int BALL_R = 4;
constexpr int COLS = 7;
constexpr int MAX_ROWS = 6;
constexpr int BRICK_X = 8;
constexpr int BRICK_Y = 34;
constexpr int BRICK_W = 33;
constexpr int BRICK_H = 9;
constexpr int BRICK_PITCH_X = 35;
constexpr int BRICK_PITCH_Y = 11;
constexpr float BASE_SPEED = 170.0f;
constexpr float SPEED_STEP = 16.0f;
constexpr float MAX_SPEED = 260.0f;
// The paddle eases toward the finger instead of snapping to it, so a tap on the
// far side of the screen is a quick glide rather than a teleport.
constexpr float PADDLE_FOLLOW = 600.0f;  // px per second

// ---- Palette (RGB565) -----------------------------------------------------
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t C_BG_TOP = rgb565(12, 16, 30);
constexpr uint16_t C_BG_MID = rgb565(18, 24, 42);
constexpr uint16_t C_BG_LOW = rgb565(26, 34, 56);
constexpr uint16_t C_HUD = rgb565(8, 12, 22);
constexpr uint16_t C_HUD_LINE = rgb565(60, 80, 110);
constexpr uint16_t C_TEXT = TFT_WHITE;
constexpr uint16_t C_MUTED = rgb565(150, 164, 186);
constexpr uint16_t C_DIM = rgb565(70, 82, 104);
constexpr uint16_t C_PANEL = rgb565(26, 36, 58);
constexpr uint16_t C_ACCENT = rgb565(255, 96, 148);
constexpr uint16_t C_GOLD = rgb565(255, 214, 90);
constexpr uint16_t C_BALL = rgb565(255, 255, 255);
constexpr uint16_t C_BALL_GLOW = rgb565(120, 210, 255);
constexpr uint16_t C_PADDLE = rgb565(24, 170, 220);
constexpr uint16_t C_PADDLE_HI = rgb565(150, 240, 255);
constexpr uint16_t C_SHADOW = rgb565(6, 8, 14);
constexpr uint16_t C_STAR = rgb565(80, 96, 126);

const uint16_t kRowColors[MAX_ROWS] = {
    rgb565(236, 82, 92),    // red
    rgb565(244, 158, 58),   // orange
    rgb565(250, 214, 74),   // yellow
    rgb565(88, 202, 120),   // green
    rgb565(74, 160, 236),   // blue
    rgb565(176, 110, 226),  // purple
};

// ---- State ----------------------------------------------------------------
enum class Phase { Playing, Cleared, Over };

bool bricks_[MAX_ROWS][COLS];
int rows_ = 4;
float ballX_ = (float)CX;
float ballY_ = (float)(PADDLE_Y - BALL_R - 2);
float vx_ = 0.0f;
float vy_ = 0.0f;
float speed_ = BASE_SPEED;
float paddleX_ = (float)CX;
float paddleTarget_ = (float)CX;
int lives_ = 3;
int level_ = 1;
uint32_t score_ = 0;
uint32_t best_ = 0;
uint32_t lastUpdate_ = 0;
uint32_t serveAt_ = 0;
uint32_t phaseAt_ = 0;
uint32_t overAt_ = 0;
bool waiting_ = true;
bool newBest_ = false;
Phase phase_ = Phase::Playing;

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

uint16_t shade(uint16_t c, float k) {
  int r = (c >> 11) & 0x1F;
  int g = (c >> 5) & 0x3F;
  int b = c & 0x1F;
  r = clampi((int)(r * k), 0, 31);
  g = clampi((int)(g * k), 0, 63);
  b = clampi((int)(b * k), 0, 31);
  return (uint16_t)((r << 11) | (g << 5) | b);
}

int textWidth(const char* s, uint8_t size) {
  return (int)strlen(s) * 6 * size;
}

void textLeft(PetRenderer& r, const char* s, int x, int y, uint8_t size,
              uint16_t color) {
  r.drawText(s, x + textWidth(s, size) / 2, y, size, color);
}

// ---- Level building -------------------------------------------------------
void buildLevel(int level) {
  rows_ = level + 2;
  if (rows_ > MAX_ROWS) rows_ = MAX_ROWS;
  if (rows_ < 3) rows_ = 3;

  for (int row = 0; row < MAX_ROWS; row++) {
    for (int col = 0; col < COLS; col++) {
      bool on = row < rows_;
      if (level == 2) {
        // Holes make the second wall feel different rather than just taller.
        on = on && ((row + col) % 3 != 0);
      } else if (level == 3) {
        // A pyramid with full-width shoulders.
        const int inset = row / 2;
        on = on && col >= inset && col < COLS - inset;
      } else if (level >= 4) {
        on = on && ((row * 5 + col * 3 + level) % 7 != 0);
      }
      bricks_[row][col] = on;
    }
  }

  // Never hand the player an already-cleared wall.
  bool any = false;
  for (int row = 0; row < rows_; row++) {
    for (int col = 0; col < COLS; col++) {
      if (bricks_[row][col]) any = true;
    }
  }
  if (!any) {
    for (int col = 0; col < COLS; col++) bricks_[0][col] = true;
  }
}

bool levelCleared() {
  for (int row = 0; row < rows_; row++) {
    for (int col = 0; col < COLS; col++) {
      if (bricks_[row][col]) return false;
    }
  }
  return true;
}

void resetBall(uint32_t now, uint32_t delayMs) {
  ballX_ = paddleX_;
  ballY_ = (float)(PADDLE_Y - BALL_R - 2);
  vx_ = 0.0f;
  vy_ = 0.0f;
  waiting_ = true;
  serveAt_ = now + delayMs;
}

void launch(uint32_t now) {
  (void)now;
  waiting_ = false;
  const float dir = (random(0, 2) == 0) ? -1.0f : 1.0f;
  const float angle = dir * (0.32f + (float)random(0, 22) / 100.0f);
  vx_ = sinf(angle) * speed_;
  vy_ = -cosf(angle) * speed_;
}

// ---- Physics --------------------------------------------------------------
void stepBall(float dt, uint32_t now) {
  // Small substeps keep the fast ball from tunnelling through a brick.
  int steps = (int)ceilf(dt / 0.008f);
  steps = clampi(steps, 1, 12);
  const float h = dt / (float)steps;

  for (int s = 0; s < steps && phase_ == Phase::Playing; s++) {
    const float prevX = ballX_;
    const float prevY = ballY_;
    ballX_ += vx_ * h;
    ballY_ += vy_ * h;

    if (ballX_ - BALL_R < 0.0f) {
      ballX_ = (float)BALL_R;
      vx_ = fabsf(vx_);
    } else if (ballX_ + BALL_R > (float)W) {
      ballX_ = (float)(W - BALL_R);
      vx_ = -fabsf(vx_);
    }
    if (ballY_ - BALL_R < (float)TOP) {
      ballY_ = (float)(TOP + BALL_R);
      vy_ = fabsf(vy_);
    }

    // Paddle: the bounce angle depends on where the ball lands, so the
    // player can aim as well as just keep the ball alive.
    if (vy_ > 0.0f && ballY_ + BALL_R >= (float)PADDLE_Y &&
        ballY_ - BALL_R <= (float)(PADDLE_Y + PADDLE_H) &&
        ballX_ >= paddleX_ - PADDLE_W / 2.0f - BALL_R &&
        ballX_ <= paddleX_ + PADDLE_W / 2.0f + BALL_R) {
      ballY_ = (float)(PADDLE_Y - BALL_R);
      float rel = (ballX_ - paddleX_) / (PADDLE_W * 0.5f);
      rel = clampf(rel, -1.0f, 1.0f);
      const float angle = rel * 1.05f;  // max ~60 degrees from vertical
      vx_ = sinf(angle) * speed_;
      vy_ = -cosf(angle) * speed_;
    }

    // One brick per substep, using the previous position to choose the face.
    int hitRow = -1;
    int hitCol = -1;
    for (int row = 0; row < rows_ && hitRow < 0; row++) {
      for (int col = 0; col < COLS; col++) {
        if (!bricks_[row][col]) continue;
        const int bx = BRICK_X + col * BRICK_PITCH_X;
        const int by = BRICK_Y + row * BRICK_PITCH_Y;
        if (ballX_ + BALL_R < (float)bx ||
            ballX_ - BALL_R > (float)(bx + BRICK_W) ||
            ballY_ + BALL_R < (float)by ||
            ballY_ - BALL_R > (float)(by + BRICK_H)) {
          continue;
        }

        if (prevY + BALL_R <= (float)by + 1.0f) {
          ballY_ = (float)(by - BALL_R);
          vy_ = -fabsf(vy_);
        } else if (prevY - BALL_R >= (float)(by + BRICK_H) - 1.0f) {
          ballY_ = (float)(by + BRICK_H + BALL_R);
          vy_ = fabsf(vy_);
        } else if (prevX + BALL_R <= (float)bx + 1.0f) {
          ballX_ = (float)(bx - BALL_R);
          vx_ = -fabsf(vx_);
        } else if (prevX - BALL_R >= (float)(bx + BRICK_W) - 1.0f) {
          ballX_ = (float)(bx + BRICK_W + BALL_R);
          vx_ = fabsf(vx_);
        } else {
          vy_ = -vy_;
        }
        hitRow = row;
        hitCol = col;
        break;
      }
    }

    if (hitRow >= 0) {
      bricks_[hitRow][hitCol] = false;
      score_ += (uint32_t)(10 + (level_ - 1) * 5);
      if (levelCleared()) {
        score_ += (uint32_t)(100 + level_ * 50);
        phase_ = Phase::Cleared;
        phaseAt_ = now;
        return;
      }
    }

    if (ballY_ - BALL_R > (float)H) {
      --lives_;
      if (lives_ <= 0) {
        phase_ = Phase::Over;
        overAt_ = now;
        return;
      }
      resetBall(now, 700);
      return;
    }
  }
}

// ---- Drawing --------------------------------------------------------------
void drawOverlayPanel(PetRenderer& r, int x, int y, int w, int h) {
  r.fillRoundRect(x + 3, y + 3, w, h, 13, C_SHADOW);
  r.fillRoundRect(x, y, w, h, 13, C_HUD);
  r.fillRoundRect(x + 2, y + 2, w - 4, h - 4, 11, C_PANEL);
}

void draw(PetRenderer& r) {
  r.clearScene(C_BG_TOP);
  r.fillRect(0, 0, W, 70, C_BG_TOP);
  r.fillRect(0, 70, W, 70, C_BG_MID);
  r.fillRect(0, 140, W, H - 140, C_BG_LOW);

  // A few fixed pinpricks give the dark field some depth without costing much.
  r.fillRect(24, 28, 1, 1, C_STAR);
  r.fillRect(96, 30, 1, 1, C_STAR);
  r.fillRect(166, 28, 1, 1, C_STAR);
  r.fillRect(232, 31, 1, 1, C_STAR);
  r.fillRect(52, 42, 1, 1, C_STAR);
  r.fillRect(206, 44, 1, 1, C_STAR);

  // HUD.
  r.fillRect(0, 0, W, TOP, C_HUD);
  r.drawFastHLine(0, TOP - 1, W, C_HUD_LINE);
  char buf[28];
  snprintf(buf, sizeof(buf), "SCORE %04lu", (unsigned long)score_);
  textLeft(r, buf, 6, 12, 1, C_TEXT);
  snprintf(buf, sizeof(buf), "LVL %d", level_);
  r.drawText(buf, CX, 12, 1, C_TEXT);
  for (int i = 0; i < 3; i++) {
    r.fillSmoothCircle(158 + i * 10, 12, 3,
                       i < lives_ ? C_ACCENT : C_DIM);
  }

  // Bricks.
  for (int row = 0; row < rows_; row++) {
    const uint16_t colour = kRowColors[row % MAX_ROWS];
    for (int col = 0; col < COLS; col++) {
      if (!bricks_[row][col]) continue;
      const int x = BRICK_X + col * BRICK_PITCH_X;
      const int y = BRICK_Y + row * BRICK_PITCH_Y;
      r.fillRect(x, y, BRICK_W, BRICK_H, colour);
      r.fillRect(x + 2, y + 1, BRICK_W - 4, 2, shade(colour, 1.30f));
      r.drawFastHLine(x + 2, y + BRICK_H - 1, BRICK_W - 4,
                      shade(colour, 0.62f));
    }
  }

  // Paddle.
  const int px = (int)paddleX_ - PADDLE_W / 2;
  r.fillRoundRect(px, PADDLE_Y, PADDLE_W, PADDLE_H, 4, C_PADDLE);
  r.fillRect(px + 3, PADDLE_Y + 1, PADDLE_W - 6, 2, C_PADDLE_HI);

  // Ball, with a soft cyan halo.
  r.fillSmoothCircle((int)ballX_, (int)ballY_, BALL_R + 2, C_BALL_GLOW);
  r.fillSmoothCircle((int)ballX_, (int)ballY_, BALL_R, C_BALL);

  if (waiting_ && phase_ == Phase::Playing) {
    r.drawText("TAP TO SERVE", CX, PADDLE_Y - 34, 1, C_MUTED);
  }

  if (phase_ == Phase::Cleared) {
    const int pw = 190;
    const int ph = 76;
    const int x = CX - pw / 2;
    const int y = 88;
    drawOverlayPanel(r, x, y, pw, ph);
    r.drawText("LEVEL CLEAR", CX, y + 24, 2, C_GOLD);
    snprintf(buf, sizeof(buf), "NEXT: LVL %d", level_ + 1);
    r.drawText(buf, CX, y + 52, 1, C_MUTED);
  } else if (phase_ == Phase::Over) {
    const int pw = 204;
    const int ph = 112;
    const int x = CX - pw / 2;
    const int y = 72;
    drawOverlayPanel(r, x, y, pw, ph);
    r.drawText("GAME OVER", CX, y + 22, 2, C_ACCENT);
    snprintf(buf, sizeof(buf), "SCORE %lu", (unsigned long)score_);
    r.drawText(buf, CX, y + 50, 2, C_TEXT);
    if (newBest_) {
      r.drawText("NEW BEST!", CX, y + 70, 1, C_GOLD);
    } else {
      snprintf(buf, sizeof(buf), "BEST %lu", (unsigned long)best_);
      r.drawText(buf, CX, y + 70, 1, C_GOLD);
    }
    r.drawText("TAP TO RETRY", CX, y + 92, 1, C_TEXT);
  }
}

}  // namespace

void start(uint32_t now) {
  if (score_ > best_) best_ = score_;
  level_ = 1;
  score_ = 0;
  lives_ = 3;
  speed_ = BASE_SPEED;
  paddleX_ = (float)CX;
  paddleTarget_ = (float)CX;
  phase_ = Phase::Playing;
  newBest_ = false;
  lastUpdate_ = now;
  buildLevel(level_);
  resetBall(now, 650);
}

void update(uint32_t now, PetRenderer& r, const arcade::Input& in) {
  float dt = (float)(now - lastUpdate_) / 1000.0f;
  if (dt < 0.0f) dt = 0.0f;
  if (dt > 0.1f) dt = 0.1f;
  lastUpdate_ = now;

  if (phase_ == Phase::Over) {
    if (in.pressed && now - overAt_ > 450) start(now);
  } else if (phase_ == Phase::Cleared) {
    if (now - phaseAt_ > 1300) {
      ++level_;
      speed_ = BASE_SPEED + (level_ - 1) * SPEED_STEP;
      if (speed_ > MAX_SPEED) speed_ = MAX_SPEED;
      buildLevel(level_);
      phase_ = Phase::Playing;
      resetBall(now, 500);
    }
  } else {
    if (in.touched) {
      paddleTarget_ = (float)clampi(in.x, PADDLE_W / 2, W - PADDLE_W / 2);
    }
    // Glide toward the finger.  Clamping the per-frame step keeps the motion
    // smooth at 20 FPS and stops the paddle from jumping across the screen.
    const float maxStep = PADDLE_FOLLOW * dt;
    if (paddleX_ < paddleTarget_) {
      paddleX_ = fminf(paddleX_ + maxStep, paddleTarget_);
    } else if (paddleX_ > paddleTarget_) {
      paddleX_ = fmaxf(paddleX_ - maxStep, paddleTarget_);
    }
    if (waiting_) {
      ballX_ = paddleX_;
      ballY_ = (float)(PADDLE_Y - BALL_R - 2);
      if (now >= serveAt_ || in.pressed) launch(now);
    }
    if (!waiting_ && phase_ == Phase::Playing) stepBall(dt, now);
  }

  // Record the best as it grows so leaving through MENU keeps the score.
  if (score_ > best_) {
    best_ = score_;
    newBest_ = true;
  }

  draw(r);
}

uint32_t best() { return best_; }

}  // namespace breakout
