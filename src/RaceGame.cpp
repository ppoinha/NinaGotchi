#include "RaceGame.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "HighScores.h"

namespace race {
namespace {

// ---- Scene geometry -------------------------------------------------------
constexpr int W = PetRenderer::SCENE_W;
constexpr int H = PetRenderer::SCENE_H;
constexpr int CX = W / 2;
constexpr int HORIZON = 58;
constexpr int ROAD_TOP_HALF = 10;
constexpr int ROAD_BOTTOM_HALF = 125;
constexpr int ROAD_SLICES = 12;
constexpr int PLAYER_Y = 198;  // ground contact line of the player's car
constexpr int PLAYER_HALF = 30;
constexpr float STEER_SPEED = 135.0f;  // scene px per second
constexpr int MAX_CARS = 5;

// ---- OutRun-style rules ---------------------------------------------------
constexpr float START_TIME_S = 36.0f;
constexpr float MAX_TIME_S = 60.0f;
constexpr float CHECKPOINT_M = 1200.0f;
constexpr float CHECKPOINT_BONUS_S = 22.0f;
constexpr float MIN_SPEED = 55.0f;      // km/h
constexpr float MAX_SPEED = 210.0f;     // km/h
constexpr float ACCEL = 22.0f;          // km/h per second
constexpr float OFFROAD_DECEL = 90.0f;  // km/h per second
constexpr float CURVE_AMP = 84.0f;      // px of bend at the horizon
constexpr float CURVE_DRIFT = 38.0f;    // sideways push at full curve, px/s
constexpr float CURVE_LERP = 1.8f;
constexpr float CAR_HALF = 36.0f;       // collision half-width
constexpr float HIT_SPEED_SCALE = 0.50f;

// ---- Palette (RGB565) -----------------------------------------------------
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t C_SKY_TOP = rgb565(38, 104, 190);
constexpr uint16_t C_SKY_MID = rgb565(86, 152, 214);
constexpr uint16_t C_SKY_LOW = rgb565(150, 205, 235);
constexpr uint16_t C_SUN = rgb565(255, 238, 170);
constexpr uint16_t C_SUN_CORE = rgb565(255, 252, 220);
constexpr uint16_t C_CLOUD = rgb565(232, 242, 250);
constexpr uint16_t C_HILL_FAR = rgb565(54, 112, 96);
constexpr uint16_t C_HILL_NEAR = rgb565(42, 92, 78);
constexpr uint16_t C_GRASS = rgb565(44, 128, 60);
constexpr uint16_t C_GRASS_DARK = rgb565(34, 104, 48);
constexpr uint16_t C_ROAD = rgb565(58, 62, 70);
constexpr uint16_t C_ROAD_DARK = rgb565(46, 50, 58);
constexpr uint16_t C_DASH = rgb565(240, 238, 205);
constexpr uint16_t C_RUMBLE_R = rgb565(205, 56, 62);
constexpr uint16_t C_RUMBLE_W = rgb565(238, 238, 232);
constexpr uint16_t C_TREE = rgb565(26, 90, 52);
constexpr uint16_t C_TREE_LIT = rgb565(40, 118, 64);
constexpr uint16_t C_TRUNK = rgb565(92, 62, 38);
constexpr uint16_t C_TIRE = rgb565(24, 26, 32);
constexpr uint16_t C_GLASS = rgb565(38, 58, 84);
constexpr uint16_t C_GLINT = rgb565(92, 132, 168);
constexpr uint16_t C_PLATE = rgb565(228, 226, 206);
constexpr uint16_t C_BRAKE = rgb565(255, 70, 60);
constexpr uint16_t C_TAIL = rgb565(150, 34, 40);
constexpr uint16_t C_DARK = rgb565(24, 26, 32);
constexpr uint16_t C_SHADOW = rgb565(28, 34, 30);
constexpr uint16_t C_SMOKE = rgb565(180, 186, 190);
constexpr uint16_t C_DUST = rgb565(188, 158, 112);
constexpr uint16_t C_PLAYER = rgb565(24, 164, 214);
constexpr uint16_t C_PLAYER_ROOF = rgb565(16, 128, 176);
constexpr uint16_t C_UI_BG = rgb565(12, 18, 30);
constexpr uint16_t C_UI_BG2 = rgb565(24, 34, 52);
constexpr uint16_t C_UI_ACCENT = rgb565(255, 96, 148);
constexpr uint16_t C_UI_TEXT = TFT_WHITE;
constexpr uint16_t C_TEXT_SHADOW = rgb565(10, 14, 22);

const uint16_t kEnemyColors[] = {
    rgb565(214, 58, 66),    // red
    rgb565(242, 158, 46),   // orange
    rgb565(74, 182, 112),   // green
    rgb565(154, 92, 206),   // purple
    rgb565(218, 216, 206),  // white
};

// ---- State ----------------------------------------------------------------
struct Car {
  float p;           // 0 = horizon, 1 = bottom of the scene
  int lane;          // -1, 0, 1
  float speedScale;  // relative approach speed
  uint16_t color;
  bool active;
  bool bumped;  // already traded paint; do not slow the player again
};

Car cars_[MAX_CARS];
float playerX_ = CX;
float scroll_ = 0.0f;
float speed_ = 90.0f;
float elapsed_ = 0.0f;
uint32_t score_ = 0;
uint32_t best_ = 0;
bool newBest_ = false;
uint32_t lastUpdate_ = 0;
uint32_t lastSpawn_ = 0;
uint32_t nextSpawnMs_ = 1100;
uint32_t gameOverAt_ = 0;
bool gameOver_ = false;
bool started_ = false;
bool timeUp_ = false;

// Curves and checkpoints.
float curve_ = 0.0f;
float curveTarget_ = 0.0f;
uint32_t lastCurveChange_ = 0;
uint32_t curveHoldMs_ = 3600;
float timeLeft_ = START_TIME_S;
float distance_ = 0.0f;
float nextCheckpoint_ = CHECKPOINT_M;
int checkpoints_ = 0;
uint32_t checkpointAt_ = 0;
uint32_t bumpUntil_ = 0;
bool offRoad_ = false;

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

// A rounded rect that is safe for tiny scaled car parts.
void roundRect(PetRenderer& r, int x, int y, int w, int h, int radius,
               uint16_t color) {
  if (w <= 0 || h <= 0) return;
  const int lim = (w < h ? w : h) / 2;
  if (radius > lim) radius = lim;
  if (radius < 1 || w < 6 || h < 6) {
    r.fillRect(x, y, w, h, color);
    return;
  }
  r.fillRoundRect(x, y, w, h, radius, color);
}

// Perspective helpers.  d is world distance; larger d is farther away, so the
// screen y gets smaller as d grows.
float screenYof(float d) {
  return (float)HORIZON + (float)(H - HORIZON) / (1.0f + d * 0.30f);
}

int screenYi(float d) {
  return clampi((int)screenYof(d), HORIZON, H + 8);
}

int roadHalf(int y) {
  if (y <= HORIZON) return ROAD_TOP_HALF;
  if (y >= H) return ROAD_BOTTOM_HALF;
  const float t = (float)(y - HORIZON) / (float)(H - HORIZON);
  return ROAD_TOP_HALF +
         (int)((ROAD_BOTTOM_HALF - ROAD_TOP_HALF) * t + 0.5f);
}

// Curves are drawn by shifting the road centre sideways as a function of
// screen depth.  The far end bends the most, while the near lane stays close
// to the car, which reads as a corner rather than a sliding camera.
float roadShiftF(int y) {
  float t = (float)(y - HORIZON) / (float)(H - HORIZON);
  t = clampf(t, 0.0f, 1.0f);
  const float far = 1.0f - t;
  return curve_ * CURVE_AMP * (0.45f + 0.55f * far * far);
}

int roadCenterX(int y) { return CX + (int)lroundf(roadShiftF(y)); }

void quad(PetRenderer& r, int x0, int y0, int x1, int y1, int x2, int y2,
          int x3, int y3, uint16_t color) {
  r.fillTriangle(x0, y0, x1, y1, x2, y2, color);
  r.fillTriangle(x0, y0, x2, y2, x3, y3, color);
}

// ---- Car art --------------------------------------------------------------
// A rear-view car built from a handful of shaded shapes.  Keeping it vector
// based costs no sprite memory and scales smoothly from the horizon to the
// bottom of the scene.
void drawCar(PetRenderer& r, int cx, int groundY, float s, uint16_t body,
             bool player, bool braking) {
  if (s < 0.12f) return;
  const int cw = (int)(56.0f * s);
  const int ch = (int)(46.0f * s);
  if (cw < 6 || ch < 4) return;

  const int left = cx - cw / 2;
  const int wheelW = clampi((int)(8.0f * s), 2, 20);
  const int wheelH = clampi((int)(13.0f * s), 3, 24);

  // Ground shadow, then the two rear tyres.
  r.fillEllipse(cx, groundY + clampi((int)(2.0f * s), 1, 5),
                clampi((int)(cw * 0.58f), 3, 60),
                clampi((int)(5.0f * s), 1, 8), C_SHADOW);
  roundRect(r, left - wheelW / 4, groundY - wheelH, wheelW, wheelH,
            clampi((int)(3.0f * s), 1, 5), C_TIRE);
  roundRect(r, left + cw - wheelW + wheelW / 4, groundY - wheelH, wheelW,
            wheelH, clampi((int)(3.0f * s), 1, 5), C_TIRE);

  // Lower body / boot, then the cabin above it.
  roundRect(r, left, groundY - (int)(29.0f * s), cw, (int)(21.0f * s),
            clampi((int)(6.0f * s), 1, 12), body);
  const int uw = (int)(cw * 0.76f);
  const int ux = cx - uw / 2;
  const int uy = groundY - (int)(45.0f * s);
  roundRect(r, ux, uy, uw, (int)(21.0f * s), clampi((int)(5.0f * s), 1, 10),
            player ? C_PLAYER_ROOF : shade(body, 0.86f));

  // A thin body highlight gives the flat colour some form.
  r.fillRect(left + clampi((int)(4.0f * s), 1, 8),
             groundY - (int)(28.0f * s),
             clampi(cw - (int)(8.0f * s), 1, cw),
             clampi((int)(2.0f * s), 1, 3), shade(body, 1.28f));

  // Rear window.
  const int ww = (int)(uw * 0.80f);
  const int wh = clampi((int)(13.0f * s), 2, 26);
  const int wx = cx - ww / 2;
  const int wy = uy + clampi((int)(4.0f * s), 1, 7);
  roundRect(r, wx, wy, ww, wh, clampi((int)(3.0f * s), 1, 6), C_GLASS);
  r.fillRect(wx + clampi((int)(2.0f * s), 1, 5),
             wy + clampi((int)(2.0f * s), 1, 4),
             clampi((int)(ww * 0.42f), 1, ww),
             clampi((int)(1.0f * s), 1, 2), C_GLINT);

  // Tail lights.
  const int tlw = clampi((int)(9.0f * s), 2, 18);
  const int tlh = clampi((int)(5.0f * s), 1, 10);
  const int tly = groundY - (int)(24.0f * s);
  const int tlPad = clampi((int)(4.0f * s), 1, 8);
  roundRect(r, left + tlPad, tly, tlw, tlh,
            clampi((int)(2.0f * s), 1, 4), braking ? C_BRAKE : C_TAIL);
  roundRect(r, left + cw - tlPad - tlw, tly, tlw, tlh,
            clampi((int)(2.0f * s), 1, 4), braking ? C_BRAKE : C_TAIL);

  // Number plate and, for the player, a small rear wing.
  const int pw = clampi((int)(15.0f * s), 3, 30);
  const int ph = clampi((int)(5.0f * s), 2, 10);
  r.fillRect(cx - pw / 2, groundY - (int)(13.0f * s), pw, ph, C_PLATE);
  if (player) {
    roundRect(r, left - clampi((int)(2.0f * s), 1, 5),
              groundY - (int)(31.0f * s),
              cw + clampi((int)(4.0f * s), 2, 10),
              clampi((int)(3.0f * s), 2, 5), 1, C_DARK);
  }
}

// ---- Scene painting -------------------------------------------------------
void drawRoadSurface(PetRenderer& r) {
  int prevY = HORIZON;
  int prevC = roadCenterX(HORIZON);
  int prevHalf = roadHalf(HORIZON);

  for (int i = 1; i <= ROAD_SLICES; i++) {
    const int y = HORIZON + (H - HORIZON) * i / ROAD_SLICES;
    const int c = roadCenterX(y);
    const int half = roadHalf(y);
    // Overlap by a pixel so adjacent slices cannot show a hairline seam.
    const int yDraw = (y < H) ? y + 1 : H;

    quad(r, prevC - prevHalf, prevY, prevC + prevHalf, prevY, c + half, yDraw,
         c - half, yDraw, C_ROAD);

    // Slightly darker centre gives the asphalt a subtle crown.
    const int inPrev = prevHalf > 10 ? 10 : prevHalf;
    const int inNow = half > 10 ? 10 : half;
    if (half > inNow || prevHalf > inPrev) {
      quad(r, prevC - prevHalf + inPrev, prevY, prevC + prevHalf - inPrev,
           prevY, c + half - inNow, yDraw, c - half + inNow, yDraw,
           C_ROAD_DARK);
    }

    prevY = y;
    prevC = c;
    prevHalf = half;
  }
}

void drawBackground(PetRenderer& r) {
  r.clearScene(C_SKY_TOP);
  const int band1 = 20;
  const int band2 = 41;
  r.fillRect(0, 0, W, band1, C_SKY_TOP);
  r.fillRect(0, band1, W, band2 - band1, C_SKY_MID);
  r.fillRect(0, band2, W, HORIZON - band2, C_SKY_LOW);

  // Sun sits below the HUD line so the score text stays readable.
  r.fillSmoothCircle(W - 46, 40, 19, rgb565(208, 222, 238));
  r.fillSmoothCircle(W - 46, 40, 13, C_SUN);
  r.fillSmoothCircle(W - 46, 40, 8, C_SUN_CORE);
  r.fillSmoothCircle(50, 34, 8, C_CLOUD);
  r.fillSmoothCircle(65, 31, 11, C_CLOUD);
  r.fillSmoothCircle(80, 35, 7, C_CLOUD);

  // Hills: circles centred on the horizon, so only their caps show above the
  // grass once the ground is painted.
  r.fillSmoothCircle(26, HORIZON + 8, 30, C_HILL_FAR);
  r.fillSmoothCircle(82, HORIZON + 4, 38, C_HILL_NEAR);
  r.fillSmoothCircle(140, HORIZON + 10, 26, C_HILL_FAR);
  r.fillSmoothCircle(200, HORIZON + 4, 34, C_HILL_NEAR);
  r.fillSmoothCircle(252, HORIZON + 9, 28, C_HILL_FAR);

  // Grass, with a darker strip right at the horizon.
  r.fillRect(0, HORIZON, W, H - HORIZON, C_GRASS);
  r.fillRect(0, HORIZON, W, 5, C_GRASS_DARK);

  drawRoadSurface(r);
}

void drawRoadMarkings(PetRenderer& r) {
  const float SEG = 3.0f;
  const int SEGS = 7;
  const float phase = fmodf(scroll_, SEG);

  for (int k = 0; k < SEGS; k++) {
    float d0 = (float)k * SEG - phase;
    if (d0 < 0.02f) d0 += (float)SEGS * SEG;
    const float d1 = d0 + SEG;

    const int yNear = screenYi(d0);
    const int yFar = screenYi(d1);
    if (yNear <= yFar) continue;
    if (yFar > H) continue;

    const int halfNear = roadHalf(yNear);
    const int halfFar = roadHalf(yFar);
    const int cNear = roadCenterX(yNear);
    const int cFar = roadCenterX(yFar);
    const int wNear = 2 + (yNear - HORIZON) * 3 / 100;
    const int wFar = 2 + (yFar - HORIZON) * 3 / 100;

    const int colourIndex = k + (int)(scroll_ / SEG);
    const uint16_t c = (colourIndex & 1) ? C_RUMBLE_W : C_RUMBLE_R;

    // Left rumble strip.
    quad(r, cFar - halfFar - wFar, yFar, cFar - halfFar, yFar,
         cNear - halfNear, yNear, cNear - halfNear - wNear, yNear, c);
    // Right rumble strip.
    quad(r, cFar + halfFar, yFar, cFar + halfFar + wFar, yFar,
         cNear + halfNear + wNear, yNear, cNear + halfNear, yNear, c);

    // Centre line dash (shorter than the rumble segment).
    const float dDash = d0 + SEG * 0.42f;
    const int ydNear = screenYi(d0);
    const int ydFar = screenYi(dDash);
    if (ydNear > ydFar) {
      const int cdNear = roadCenterX(ydNear);
      const int cdFar = roadCenterX(ydFar);
      const int wdNear = 1 + (ydNear - HORIZON) * 18 / 1000;
      const int wdFar = 1 + (ydFar - HORIZON) * 18 / 1000;
      quad(r, cdFar - wdFar, ydFar, cdFar + wdFar, ydFar,
           cdNear + wdNear, ydNear, cdNear - wdNear, ydNear, C_DASH);
    }
  }
}

void drawTrees(PetRenderer& r) {
  const float SEG = 4.0f;
  const int COUNT = 6;
  const float phase = fmodf(scroll_ * 0.85f, SEG);
  for (int side = -1; side <= 1; side += 2) {
    for (int k = 0; k < COUNT; k++) {
      float d = (float)k * SEG - phase;
      if (d < 0.15f) d += (float)COUNT * SEG;
      const int y = screenYi(d);
      if (y <= HORIZON + 3 || y > H) continue;
      const float s = 1.0f / (1.0f + d * 0.30f);
      const int h = 3 + (int)(24.0f * s);
      const int x = roadCenterX(y) +
                    side * (roadHalf(y) + 7 + (int)(10.0f * s));
      if (x < 3 || x > W - 3) continue;

      const int trunkH = clampi((int)(h * 0.28f), 1, h);
      r.fillRect(x - 1, y - trunkH, 2, trunkH, C_TRUNK);
      r.fillTriangle(x, y - h, x - (int)(h * 0.42f),
                     y - (int)(h * 0.24f), x + (int)(h * 0.42f),
                     y - (int)(h * 0.24f), C_TREE);
      r.fillTriangle(x, y - (int)(h * 0.62f), x - (int)(h * 0.56f),
                     y - (int)(h * 0.04f), x + (int)(h * 0.56f),
                     y - (int)(h * 0.04f), C_TREE_LIT);
    }
  }
}

// ---- HUD and overlays -----------------------------------------------------
void drawHud(PetRenderer& r, uint32_t now) {
  char buf[24];

  // Countdown, flashing red when a checkpoint is getting away.
  const int secs = (int)ceilf(timeLeft_);
  snprintf(buf, sizeof(buf), "TIME %02d", secs);
  const uint16_t timerColor =
      (timeLeft_ < 10.0f && (now / 250) % 2 == 0) ? C_BRAKE : C_UI_TEXT;
  textLeft(r, buf, 7, 9, 1, C_TEXT_SHADOW);
  textLeft(r, buf, 6, 8, 1, timerColor);

  snprintf(buf, sizeof(buf), "%03d KM/H", (int)(speed_ + 0.5f));
  r.drawText(buf, CX, 9, 1, C_TEXT_SHADOW);
  r.drawText(buf, CX - 1, 8, 1, C_UI_TEXT);

  // Distance doubles as the score.  Kept left of the arcade MENU pill.
  snprintf(buf, sizeof(buf), "%05luM", (unsigned long)score_);
  r.drawText(buf, 173, 9, 1, C_TEXT_SHADOW);
  r.drawText(buf, 172, 8, 1, C_UI_TEXT);

  // Progress from the last checkpoint to the next one, squeezed into the gap
  // between the HUD text and the top of the road.
  const float previous = nextCheckpoint_ - CHECKPOINT_M;
  float progress = (distance_ - previous) / CHECKPOINT_M;
  progress = clampf(progress, 0.0f, 1.0f);
  const int barW = 185;
  r.fillRect(6, 17, barW, 3, C_UI_BG);
  r.fillRect(6, 17, (int)(barW * progress), 3, C_SUN);
}

void drawCheckpoint(PetRenderer& r, uint32_t now) {
  if (checkpointAt_ == 0 || gameOver_) return;
  if (now - checkpointAt_ > 1100) return;

  const int pw = 178;
  const int ph = 62;
  const int x = CX - pw / 2;
  const int y = 72;
  r.fillRoundRect(x + 3, y + 3, pw, ph, 13, C_TEXT_SHADOW);
  r.fillRoundRect(x, y, pw, ph, 13, C_UI_BG);
  r.fillRoundRect(x + 2, y + 2, pw - 4, ph - 4, 11, C_UI_BG2);

  char buf[24];
  snprintf(buf, sizeof(buf), "CHECKPOINT %d", checkpoints_);
  r.drawText(buf, CX, y + 20, 2, C_SUN);
  snprintf(buf, sizeof(buf), "+%d SEC", (int)CHECKPOINT_BONUS_S);
  r.drawText(buf, CX, y + 45, 1, C_UI_TEXT);
}

void drawSteerButton(PetRenderer& r, int x, int y, int w, int h, bool pressed,
                     bool leftArrow) {
  r.fillRoundRect(x, y, w, h, 9, pressed ? C_UI_ACCENT : C_UI_BG);
  if (!pressed) r.fillRoundRect(x + 1, y + 1, w - 2, h - 2, 8, C_UI_BG2);
  const int cx = x + w / 2;
  const int cy = y + h / 2;
  const uint16_t arrow = pressed ? C_UI_BG : C_UI_TEXT;
  if (leftArrow) {
    r.fillTriangle(cx + 7, cy - 8, cx + 7, cy + 8, cx - 8, cy, arrow);
  } else {
    r.fillTriangle(cx - 7, cy - 8, cx - 7, cy + 8, cx + 8, cy, arrow);
  }
}

void drawSteerButtons(PetRenderer& r, bool left, bool right) {
  const int bw = 50;
  const int bh = 26;
  const int y = H - bh - 3;
  drawSteerButton(r, 6, y, bw, bh, left, true);
  drawSteerButton(r, W - 6 - bw, y, bw, bh, right, false);
}

void drawBumpSmoke(PetRenderer& r, uint32_t now) {
  if (now >= bumpUntil_) return;
  const int px = (int)playerX_;
  for (int i = 0; i < 3; i++) {
    const int wobble = ((now / 60 + i * 2) % 5) - 2;
    r.fillSmoothCircle(px - 24 + i * 24 + wobble, PLAYER_Y - 3 - i * 2,
                       3 + i, C_SMOKE);
  }
}

void drawDust(PetRenderer& r, uint32_t now) {
  if (!offRoad_ || gameOver_) return;
  const int px = (int)playerX_;
  for (int i = 0; i < 3; i++) {
    const int wobble = ((now / 50 + i * 3) % 6) - 3;
    r.fillSmoothCircle(px - 26 + i * 26 + wobble, PLAYER_Y + 1, 4 + i,
                       C_DUST);
  }
}

void drawGameOver(PetRenderer& r) {
  const int pw = 208;
  const int ph = 124;
  const int x = CX - pw / 2;
  const int y = 60;
  r.fillRoundRect(x + 3, y + 3, pw, ph, 13, C_TEXT_SHADOW);
  r.fillRoundRect(x, y, pw, ph, 13, C_UI_BG);
  r.fillRoundRect(x + 2, y + 2, pw - 4, ph - 4, 11, C_UI_BG2);

  r.drawText(timeUp_ ? "TIME UP!" : "GAME OVER", CX - 1, y + 28, 3,
             C_UI_ACCENT);
  char buf[28];
  snprintf(buf, sizeof(buf), "DIST %lu M", (unsigned long)score_);
  r.drawText(buf, CX, y + 58, 2, C_UI_TEXT);
  snprintf(buf, sizeof(buf), "CHECKPOINTS %d", checkpoints_);
  r.drawText(buf, CX, y + 76, 1, C_UI_TEXT);
  snprintf(buf, sizeof(buf), newBest_ ? "NEW BEST %lu M" : "HI %lu M",
           (unsigned long)best_);
  r.drawText(buf, CX, y + 89, 1, C_SUN);
  r.drawText("TAP TO RETRY", CX, y + 104, 1, C_UI_TEXT);
}

// ---- Simulation -----------------------------------------------------------
void pickCurve(uint32_t now) {
  const int roll = random(0, 100);
  if (roll < 30) {
    curveTarget_ = 0.0f;  // short straight gives the player a breather
  } else {
    const float mag = (roll < 62) ? 0.5f : (roll < 86) ? 0.8f : 1.0f;
    curveTarget_ = (random(0, 2) == 0) ? -mag : mag;
  }
  curveHoldMs_ = 3000 + (uint32_t)random(0, 2600);
  lastCurveChange_ = now;
}

void updateCurve(uint32_t now, float dt) {
  if ((int32_t)(now - lastCurveChange_) >= (int32_t)curveHoldMs_) {
    pickCurve(now);
  }
  float k = dt * CURVE_LERP;
  if (k > 1.0f) k = 1.0f;
  curve_ += (curveTarget_ - curve_) * k;
}

void spawnCar() {
  int slot = -1;
  for (int i = 0; i < MAX_CARS; i++) {
    if (!cars_[i].active) {
      slot = i;
      break;
    }
  }
  if (slot < 0) return;

  // Do not spawn a second car right at the horizon: a wall of cars there is
  // undodgeable.
  for (int i = 0; i < MAX_CARS; i++) {
    if (cars_[i].active && cars_[i].p < 0.20f) return;
  }

  int lane = 0;
  bool freeLane = false;
  for (int attempt = 0; attempt < 6 && !freeLane; attempt++) {
    lane = random(0, 3) - 1;
    bool clash = false;
    for (int i = 0; i < MAX_CARS; i++) {
      if (cars_[i].active && cars_[i].lane == lane && cars_[i].p < 0.40f) {
        clash = true;
        break;
      }
    }
    if (!clash) freeLane = true;
  }
  if (!freeLane) return;

  Car& c = cars_[slot];
  c.p = 0.015f + (float)random(0, 15) * 0.001f;
  c.lane = lane;
  c.speedScale = 0.85f + (float)random(0, 45) / 100.0f;
  c.color = kEnemyColors[random(0, (long)(sizeof(kEnemyColors) /
                                           sizeof(kEnemyColors[0])))];
  c.active = true;
  c.bumped = false;
}

// Trading paint no longer ends the run: it scrubs speed and knocks the car
// sideways, so a clean line is faster but a bump is survivable.
void bump(uint32_t now, float otherX) {
  speed_ *= HIT_SPEED_SCALE;
  if (speed_ < MIN_SPEED) speed_ = MIN_SPEED;
  bumpUntil_ = now + 420;
  playerX_ += (otherX < playerX_) ? 10.0f : -10.0f;
  playerX_ = clampf(playerX_, PLAYER_HALF + 2.0f,
                    (float)(W - PLAYER_HALF - 2));
}

}  // namespace

void start(uint32_t now) {
  best_ = highscores::get(highscores::Race);
  for (int i = 0; i < MAX_CARS; i++) {
    cars_[i].active = false;
    cars_[i].bumped = false;
  }
  playerX_ = (float)CX;
  scroll_ = 0.0f;
  speed_ = 90.0f;
  elapsed_ = 0.0f;
  score_ = 0;
  gameOver_ = false;
  timeUp_ = false;
  newBest_ = false;
  lastUpdate_ = now;
  lastSpawn_ = now;
  nextSpawnMs_ = 1100;
  curve_ = 0.0f;
  curveTarget_ = 0.0f;
  lastCurveChange_ = now;
  curveHoldMs_ = 3600;
  timeLeft_ = START_TIME_S;
  distance_ = 0.0f;
  nextCheckpoint_ = CHECKPOINT_M;
  checkpoints_ = 0;
  checkpointAt_ = 0;
  bumpUntil_ = 0;
  offRoad_ = false;
  started_ = true;
}

void update(uint32_t now, PetRenderer& r, bool left, bool right, bool tapped) {
  if (!started_) start(now);

  float dt = (float)(now - lastUpdate_) / 1000.0f;
  if (dt < 0.0f) dt = 0.0f;
  if (dt > 0.12f) dt = 0.12f;
  lastUpdate_ = now;

  if (!gameOver_) {
    elapsed_ += dt;
    updateCurve(now, dt);

    if (left) playerX_ -= STEER_SPEED * dt;
    if (right) playerX_ += STEER_SPEED * dt;
    // A curve pushes the car toward the outside, so the player has to hold
    // the wheel into the corner.
    playerX_ -= curve_ * CURVE_DRIFT * dt;
    playerX_ = clampf(playerX_, PLAYER_HALF + 2.0f,
                      (float)(W - PLAYER_HALF - 2));

    const int roadCenter = roadCenterX(PLAYER_Y);
    const int roadEdge = roadHalf(PLAYER_Y) - 8;
    offRoad_ = fabsf(playerX_ - (float)roadCenter) > (float)roadEdge;

    if (offRoad_) {
      speed_ -= OFFROAD_DECEL * dt;
    } else {
      speed_ += ACCEL * dt;
    }
    speed_ = clampf(speed_, MIN_SPEED, MAX_SPEED);

    scroll_ += dt * speed_ / 70.0f;
    distance_ += (speed_ / 3.6f) * dt;  // km/h -> m/s
    timeLeft_ -= dt;
    score_ = (uint32_t)distance_;
    if (score_ > best_) {
      best_ = score_;
      newBest_ = true;
      highscores::submit(highscores::Race, best_);
    }

    // A checkpoint extends the clock.  Test it before the time-up test so a
    // photo-finish crossing still saves the run.
    if (distance_ >= nextCheckpoint_) {
      nextCheckpoint_ += CHECKPOINT_M;
      timeLeft_ += CHECKPOINT_BONUS_S;
      if (timeLeft_ > MAX_TIME_S) timeLeft_ = MAX_TIME_S;
      ++checkpoints_;
      checkpointAt_ = now;
    }

    if (timeLeft_ <= 0.0f) {
      timeLeft_ = 0.0f;
      gameOver_ = true;
      timeUp_ = true;
      gameOverAt_ = now;
      offRoad_ = false;
      highscores::flush();
    }

    if (!gameOver_) {
      if (now - lastSpawn_ >= nextSpawnMs_) {
        spawnCar();
        lastSpawn_ = now;
        float interval = 1400.0f - elapsed_ * 10.0f;
        if (interval < 700.0f) interval = 700.0f;
        nextSpawnMs_ = (uint32_t)interval;
      }

      for (int i = 0; i < MAX_CARS; i++) {
        Car& c = cars_[i];
        if (!c.active) continue;
        c.p += dt * (speed_ / 260.0f) * c.speedScale;
        if (c.p > 1.04f) {
          c.active = false;
          continue;
        }
        if (!c.bumped && c.p > 0.70f && c.p < 0.84f) {
          const int y =
              (int)((float)HORIZON + (float)(H - HORIZON) * c.p);
          const int half = roadHalf(y);
          const int ex =
              roadCenterX(y) + (int)((float)c.lane * (float)half * 0.58f);
          if (fabsf((float)ex - playerX_) < CAR_HALF) {
            c.bumped = true;
            bump(now, (float)ex);
          }
        }
      }
    }
  } else if (tapped && now - gameOverAt_ > 450) {
    start(now);
  }

  // ---- Compose the frame --------------------------------------------------
  drawBackground(r);
  drawRoadMarkings(r);
  drawTrees(r);

  // Traffic is drawn first and the player last, so a car that is being
  // overtaken can never hide the player's car during a bump.
  for (int i = 0; i < MAX_CARS; i++) {
    const Car& c = cars_[i];
    if (!c.active) continue;
    const int y = (int)((float)HORIZON + (float)(H - HORIZON) * c.p);
    const int half = roadHalf(y);
    const int x =
        roadCenterX(y) + (int)((float)c.lane * (float)half * 0.58f);
    drawCar(r, x, y, 0.30f + 0.95f * c.p, c.color, false, false);
  }

  drawDust(r, now);

  int playerDrawX = (int)playerX_;
  if (now < bumpUntil_) playerDrawX += ((now / 40) % 2) ? 2 : -2;
  drawCar(r, playerDrawX, PLAYER_Y, 1.05f, C_PLAYER, true, left || right);
  drawBumpSmoke(r, now);

  drawHud(r, now);
  drawCheckpoint(r, now);
  if (gameOver_) drawGameOver(r);
  drawSteerButtons(r, left, right);
}

uint32_t best() { return highscores::get(highscores::Race); }

}  // namespace race
