#include "Background.h"

#include <math.h>

namespace scene {
namespace {

constexpr uint16_t C_PINK = 0xFC18;
constexpr uint16_t C_BROWN = 0x9300;
constexpr uint16_t C_SKY = 0x5DFF;
constexpr uint16_t C_LEAF = 0x07E0;
constexpr uint16_t C_ORANGE = 0xFD20;

uint16_t blend565(uint16_t a, uint16_t b, float t) {
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  const int r1 = (a >> 11) & 0x1F, g1 = (a >> 5) & 0x3F, b1 = a & 0x1F;
  const int r2 = (b >> 11) & 0x1F, g2 = (b >> 5) & 0x3F, b2 = b & 0x1F;
  const int r = r1 + (int)((r2 - r1) * t);
  const int g = g1 + (int)((g2 - g1) * t);
  const int bl = b1 + (int)((b2 - b1) * t);
  return (uint16_t)((r << 11) | (g << 5) | bl);
}

// One smooth line per row rather than the old 3 px colour bands, so the sky no
// longer posterises.  Only the rows owned by this target surface are painted.
void skyGradient(TFT_eSPI& g, uint16_t top, uint16_t bottom, int ox, int oy) {
  const int h = g.height();
  for (int y = 0; y < h; y++) {
    const int sy = y - oy;
    if (sy < 0 || sy >= H) continue;
    g.drawFastHLine(ox, y, W, blend565(top, bottom, (float)sy / H));
  }
}

void ground(TFT_eSPI& g, int horizon, uint16_t color, int ox, int oy) {
  int startScene = horizon;
  if (startScene < -oy) startScene = -oy;
  int endScene = H;
  if (endScene > g.height() - oy) endScene = g.height() - oy;
  if (endScene <= startScene) return;
  g.fillRect(ox, startScene + oy, W, endScene - startScene, color);
}

void drawSun(TFT_eSPI& g, int x, int y, int r, uint16_t core, uint32_t now,
             uint16_t sky) {
  g.fillSmoothCircle(x, y, r + 7, blend565(sky, core, 0.28f));
  g.fillSmoothCircle(x, y, r, core);
  g.fillSmoothCircle(x - r / 3, y - r / 3, r / 3, blend565(core, 0xFFFF, 0.45f));
  for (int i = 0; i < 8; i++) {
    const float a = (i * 45 + (now / 35) % 360) * 0.0174533f;
    const int x1 = x + (int)(cosf(a) * (r + 5));
    const int y1 = y + (int)(sinf(a) * (r + 5));
    const int x2 = x + (int)(cosf(a) * (r + 13));
    const int y2 = y + (int)(sinf(a) * (r + 13));
    g.drawLine(x1, y1, x2, y2, core);
  }
}

void drawMoon(TFT_eSPI& g, int x, int y, int r, uint16_t c, uint16_t sky) {
  g.fillSmoothCircle(x, y, r + 5, blend565(sky, c, 0.18f));
  g.fillSmoothCircle(x, y, r, c);
  g.fillSmoothCircle(x + r / 3, y - r / 5, r - 3, sky);
  g.fillSmoothCircle(x - r / 2, y + r / 3, 2, blend565(c, sky, 0.25f));
}

void drawCloud(TFT_eSPI& g, int x, int y, int w, uint16_t c) {
  const uint16_t shade = blend565(c, 0x0000, 0.10f);
  const int bodyH = (w / 6 > 4) ? w / 6 : 4;
  int r = bodyH / 2;                 // radius must stay <= h/2
  if (r < 2) r = 2;
  g.fillSmoothCircle(x, y, w / 5, c);
  g.fillSmoothCircle(x + w / 5, y - 6, w / 4, c);
  g.fillSmoothCircle(x + (w * 2) / 5, y, w / 5, c);
  g.fillSmoothRoundRect(x - w / 8, y, (w * 3) / 5, bodyH, r, c);
  g.fillSmoothRoundRect(x - w / 8, y + w / 16, (w * 3) / 5, bodyH / 2, r, shade);
}

void drawTree(TFT_eSPI& g, int x, int baseY, int h, uint16_t trunk,
              uint16_t leaves) {
  g.fillSmoothRoundRect(x - 4, baseY - h / 3, 8, h / 3, 3, trunk);
  g.fillSmoothCircle(x, baseY - (h * 2) / 3, h / 4, leaves);
  g.fillSmoothCircle(x - h / 6, baseY - (h * 3) / 5, h / 5, leaves);
  g.fillSmoothCircle(x + h / 6, baseY - (h * 3) / 5, h / 5, leaves);
  g.fillSmoothCircle(x - h / 10, baseY - (h * 13) / 20, h / 9,
                     blend565(leaves, 0xFFFF, 0.18f));
}

void drawPine(TFT_eSPI& g, int x, int baseY, int h) {
  const uint16_t green = 0x2C64, dark = 0x1B44;
  g.fillRect(x - 2, baseY - 6, 4, 7, C_BROWN);
  g.fillTriangle(x, baseY - h, x - h / 3, baseY - h / 3, x + h / 3, baseY - h / 3,
                 green);
  g.fillTriangle(x, baseY - h * 3 / 4, x - h / 3, baseY - 2, x + h / 3, baseY - 2,
                 dark);
  g.fillTriangle(x, baseY - h * 3 / 4, x - h / 4, baseY - h / 4, x, baseY - h / 4,
                 blend565(green, 0xFFFF, 0.12f));
}

void drawFlower(TFT_eSPI& g, int x, int y, uint16_t petal, uint16_t center) {
  g.drawFastVLine(x, y, 10, 0x03E0);
  g.fillSmoothCircle(x, y - 3, 3, petal);
  g.fillSmoothCircle(x - 3, y, 3, petal);
  g.fillSmoothCircle(x + 3, y, 3, petal);
  g.fillSmoothCircle(x, y + 3, 3, petal);
  g.fillSmoothCircle(x, y, 2, center);
}

void drawBird(TFT_eSPI& g, int x, int y, uint16_t c) {
  g.drawSmoothArc(x - 4, y, 6, 5, 210, 340, c, c);
  g.drawSmoothArc(x + 4, y, 6, 5, 200, 330, c, c);
}

void drawPlane(TFT_eSPI& g, int x, int y, uint16_t c) {
  g.fillSmoothRoundRect(x, y, 24, 6, 3, c);
  g.fillTriangle(x + 10, y - 5, x + 18, y + 3, x + 6, y + 3, c);
  g.fillTriangle(x + 18, y + 1, x + 26, y + 3, x + 18, y + 5, c);
}

void drawCar(TFT_eSPI& g, int x, int y, uint16_t body, uint16_t wheel) {
  g.fillSmoothRoundRect(x, y, 28, 10, 3, body);
  g.fillSmoothRoundRect(x + 5, y - 6, 15, 7, 2, body);
  g.fillRect(x + 7, y - 5, 4, 4, 0xCEFF);
  g.fillRect(x + 14, y - 5, 4, 4, 0xCEFF);
  g.fillSmoothCircle(x + 6, y + 10, 3, wheel);
  g.fillSmoothCircle(x + 22, y + 10, 3, wheel);
}

void drawStar(TFT_eSPI& g, int x, int y, uint16_t c) {
  g.fillRect(x, y, 2, 2, c);
  g.drawPixel(x - 1, y, c);
  g.drawPixel(x + 1, y, c);
  g.drawPixel(x, y - 1, c);
  g.drawPixel(x, y + 1, c);
}

void drawCactus(TFT_eSPI& g, int x, int baseY) {
  const uint16_t c = 0x2BE0, hi = 0x4EE0;
  g.fillSmoothRoundRect(x - 5, baseY - 34, 10, 34, 5, c);
  g.fillSmoothRoundRect(x - 15, baseY - 25, 7, 14, 3, c);
  g.fillSmoothRoundRect(x + 8, baseY - 29, 7, 14, 3, c);
  g.drawFastVLine(x - 2, baseY - 30, 26, hi);
}

void drawHills(TFT_eSPI& g, uint16_t color, int baseY, int ox, int oy, int phase) {
  for (int i = 0; i < 4; i++) {
    const int x = ox + ((i * 74 + phase) % (W + 80)) - 40;
    const int h = 28 + (i % 2) * 16;
    g.fillTriangle(x, baseY + oy, x + 55, baseY + oy - h, x + 110, baseY + oy,
                   color);
  }
}

}  // namespace

uint16_t groundColor(int index) {
  switch (index) {
    case 0:  return 0x4D69;
    case 1:  return 0x8A22;
    case 2:  return 0x10A2;
    case 3:  return 0x34A6;
    case 4:  return 0x2C04;
    case 5:  return 0xE7DF;
    case 6:  return 0x3D88;
    case 7:  return 0x93C0;
    case 8:  return 0xE73F;
    case 9:  return 0x5AEB;
    case 10: return 0x4D69;
    case 11: return 0xFE80;
    case 12: return 0x0841;
    case 13: return 0x5D09;
    case 14: return 0x2BA6;
    case 15: return 0x3D88;
    case 16: return 0x45A8;
    case 17: return 0xF5C0;
    case 18: return 0x18A3;
    case 19: return 0x2D47;
    case 20: return 0x2145;
    case 21: return 0x4240;
    case 22: return 0x4D69;
    default: return 0x2945;
  }
}

void draw(TFT_eSPI& g, int index, uint32_t now, int ox, int oy) {
  const int X = ox;
  const int Y = oy;

  // Drift phases shared by the scenes, so every animated prop moves at a
  // slightly different speed (parallax rather than a single marching layer).
  const int driftA = (int)((now / 45) % (W + 60)) - 30;
  const int driftB = (int)((now / 70) % (W + 80)) - 40;
  const int driftC = (int)((now / 30) % (W + 120)) - 60;
  const int carX = (int)((now / 20) % (W + 40)) - 40;
  const int planeX = (int)((now / 12) % (W + 80)) - 40;
  const int moonTravel = (int)((now / 100) % (W + 70)) - 35;

  switch (index) {
    case 0:  // Sunny meadow
      skyGradient(g, 0x7D7F, 0xB6DF, ox, oy);
      ground(g, 170, 0x4D69, ox, oy);
      ground(g, 214, 0x45C6, ox, oy);
      drawHills(g, 0x7E92, 176, ox, oy, (int)(now / 400));
      drawSun(g, X + 42, Y + 42, 16, TFT_YELLOW, now, 0x7D7F);
      drawCloud(g, X + driftA, Y + 46, 50, TFT_WHITE);
      drawCloud(g, X + ((driftB + 90) % W), Y + 74, 56, 0xDEFB);
      for (int i = 0; i < 8; i++)
        drawFlower(g, X + 20 + i * 28, Y + 198 + (i % 2), C_PINK, TFT_YELLOW);
      break;

    case 1:  // Sunset plane
      skyGradient(g, 0xFB40, 0xD1A6, ox, oy);
      ground(g, 180, 0x8A22, ox, oy);
      drawHills(g, 0x7A01, 184, ox, oy, 40);
      drawSun(g, X + 215, Y + 145, 20, 0xFD20, now, 0xFB40);
      drawCloud(g, X + ((driftA + 70) % W), Y + 68, 58, 0xFE79);
      drawPlane(g, X + planeX, Y + 55, TFT_WHITE);
      break;

    case 2:  // Night stars
      skyGradient(g, 0x0010, 0x18C5, ox, oy);
      ground(g, 182, 0x10A2, ox, oy);
      drawMoon(g, X + 200, Y + 45, 16, 0xEF7D, 0x0010);
      for (int i = 0; i < 28; i++) {
        const int tw = 0xC618 + ((now / 300 + i) % 3) * 0x0841;
        drawStar(g, X + ((i * 31 + now / 90) % W), Y + 12 + ((i * 37) % 120), tw);
      }
      break;

    case 3:  // Rainy day
      skyGradient(g, 0x5AEB, 0x7BEF, ox, oy);
      ground(g, 182, 0x34A6, ox, oy);
      drawCloud(g, X + 40, Y + 42, 70, 0xAD55);
      drawCloud(g, X + 130, Y + 60, 75, 0xA514);
      for (int i = 0; i < 34; i++) {
        const int x = X + ((i * 29 + now / 3) % W);
        const int y = Y + ((i * 47 + now / 2) % H);
        g.drawLine(x, y, x - 2, y + 7, C_SKY);
      }
      break;

    case 4:  // Storm
      skyGradient(g, 0x39E7, 0x4A8A, ox, oy);
      ground(g, 184, 0x2C04, ox, oy);
      drawCloud(g, X + 65, Y + 46, 95, 0x8430);
      drawCloud(g, X + 155, Y + 58, 85, 0x7BEF);
      for (int i = 0; i < 30; i++) {
        const int x = X + ((i * 43 + now / 2) % W);
        const int y = Y + ((i * 39 + now / 2) % H);
        g.drawLine(x, y, x - 3, y + 8, 0x9E7F);
      }
      if ((now / 250) % 12 == 0) {
        g.drawLine(X + 190, Y + 35, X + 175, Y + 80, TFT_WHITE);
        g.drawLine(X + 175, Y + 80, X + 188, Y + 100, TFT_WHITE);
        g.drawLine(X + 188, Y + 100, X + 172, Y + 128, TFT_WHITE);
      }
      break;

    case 5:  // Snow fall
      skyGradient(g, 0xAEFF, 0xD6FF, ox, oy);
      ground(g, 185, 0xFFFF, ox, oy);
      ground(g, 214, 0xE7DF, ox, oy);
      drawPine(g, X + 35, Y + 190, 70);
      drawPine(g, X + 225, Y + 190, 60);
      for (int i = 0; i < 32; i++) {
        const int x = X + ((i * 41 + now / 6) % W);
        const int y = Y + ((i * 57 + now / 5) % H);
        g.fillSmoothCircle(x, y, 2, TFT_WHITE);
      }
      break;

    case 6:  // Spring bloom
      skyGradient(g, 0x76BE, 0xB6FF, ox, oy);
      ground(g, 176, 0x3D88, ox, oy);
      drawHills(g, 0x6D67, 180, ox, oy, 80);
      drawSun(g, X + 210, Y + 35, 14, TFT_YELLOW, now, 0x76BE);
      for (int i = 0; i < 12; i++)
        drawFlower(g, X + 12 + i * 20, Y + 195 + (i % 3), 0xFC7F, 0xFEA0);
      drawCloud(g, X + driftA, Y + 55, 52, TFT_WHITE);
      break;

    case 7:  // Autumn leaves
      skyGradient(g, 0xFD20, 0xFBE0, ox, oy);
      ground(g, 178, 0x93C0, ox, oy);
      drawTree(g, X + 42, Y + 186, 78, 0x8A22, 0xD3C0);
      drawTree(g, X + 210, Y + 186, 85, 0x8A22, 0xCB40);
      for (int i = 0; i < 18; i++) {
        const int x = X + ((i * 35 + now / 4) % W);
        const int y = Y + 60 + ((i * 23 + now / 5) % 140);
        g.fillSmoothCircle(x, y, 2, (i % 2) ? 0xFC40 : 0xE2A0);
      }
      break;

    case 8:  // Deep winter
      skyGradient(g, 0x4B7F, 0x85DF, ox, oy);
      ground(g, 182, 0xE73F, ox, oy);
      drawMoon(g, X + 58, Y + 38, 12, 0xFFFF, 0x4B7F);
      for (int i = 0; i < 26; i++)
        drawStar(g, X + ((i * 19 + now / 120) % W), Y + 14 + (i * 17) % 110,
                 0xEF7D);
      for (int i = 0; i < 22; i++) {
        const int x = X + ((i * 47 + now / 7) % W);
        const int y = Y + ((i * 29 + now / 6) % H);
        g.fillSmoothCircle(x, y, 1, TFT_WHITE);
      }
      break;

    case 9:  // City day
      skyGradient(g, 0x7D7F, 0xCF3F, ox, oy);
      ground(g, 188, 0x5AEB, ox, oy);
      for (int i = 0; i < 8; i++) {
        const int bx = X + 8 + i * 30;
        const int bh = 40 + (i % 3) * 20;
        g.fillRect(bx, Y + 188 - bh, 20, bh, 0x39E7);
        for (int w = 0; w < 3; w++)
          g.fillRect(bx + 4, Y + 188 - bh + 8 + w * 12, 4, 5, 0xBDF7);
      }
      drawCar(g, X + carX, Y + 194, TFT_RED, TFT_BLACK);
      break;

    case 10:  // Countryside birds
      skyGradient(g, 0x55DF, 0x9EFF, ox, oy);
      ground(g, 180, 0x4D69, ox, oy);
      drawHills(g, 0x7E92, 184, ox, oy, 20);
      drawSun(g, X + 48, Y + 42, 15, TFT_YELLOW, now, 0x55DF);
      drawBird(g, X + ((driftA + 40) % W), Y + 50, TFT_WHITE);
      drawBird(g, X + ((driftA + 90) % W), Y + 65, TFT_WHITE);
      drawTree(g, X + 215, Y + 188, 80, 0x8A22, C_LEAF);
      break;

    case 11:  // Beach waves
      skyGradient(g, 0x65DF, 0xAEFF, ox, oy);
      g.fillRect(ox, Y + 150, W, 50, 0x2D7F);
      g.fillRect(ox, Y + 200, W, 40, 0xFE80);
      drawSun(g, X + 38, Y + 40, 14, 0xFD80, now, 0x65DF);
      for (int i = 0; i < 6; i++) {
        const int y = Y + 154 + i * 8 + (int)(sinf((now / 120.0f) + i) * 2);
        g.drawFastHLine(X + ((now / 4 + i * 30) % W), y, 40, 0xDFFF);
      }
      break;

    case 12:  // Night city
      skyGradient(g, 0x0008, 0x1083, ox, oy);
      ground(g, 188, 0x0841, ox, oy);
      drawMoon(g, X + 198, Y + 32, 10, 0xEF7D, 0x0008);
      for (int i = 0; i < 9; i++) {
        const int bx = X + 6 + i * 28;
        const int bh = 45 + (i % 4) * 18;
        g.fillRect(bx, Y + 188 - bh, 18, bh, 0x18E3);
        for (int w = 0; w < 3; w++)
          g.fillRect(bx + 3, Y + 188 - bh + 6 + w * 10, 3, 4,
                     ((now / 500 + i + w) % 2) ? TFT_YELLOW : 0x3186);
      }
      break;

    case 13:  // Dawn
      skyGradient(g, 0xC4FF, 0xFDB8, ox, oy);
      ground(g, 182, 0x5D09, ox, oy);
      drawHills(g, 0x9C62, 184, ox, oy, 100);
      drawSun(g, X + 35 + (now / 150) % 80, Y + 145 - (now / 250) % 60, 16,
              0xFD20, now, 0xC4FF);
      drawCloud(g, X + ((driftB + 60) % W), Y + 70, 65, 0xFF9D);
      break;

    case 14:  // Dusk fireflies
      skyGradient(g, 0x7A69, 0x4188, ox, oy);
      ground(g, 178, 0x2BA6, ox, oy);
      drawTree(g, X + 36, Y + 188, 78, 0x8A22, 0x4BA0);
      drawTree(g, X + 208, Y + 188, 70, 0x8A22, 0x4BA0);
      for (int i = 0; i < 16; i++) {
        const int x = X + 20 + ((i * 37 + now / 11) % (W - 40));
        const int y = Y + 90 + (int)(sinf((now / 280.0f) + i) * 35);
        g.fillSmoothCircle(x, y, 2, ((now / 120 + i) % 2) ? 0xFFE0 : 0xF7E0);
      }
      break;

    case 15:  // Rainbow after rain
      skyGradient(g, 0x8EFF, 0xD77F, ox, oy);
      ground(g, 182, 0x3D88, ox, oy);
      for (int i = 0; i < 6; i++) {
        const uint16_t c = (i == 0) ? TFT_RED
                          : (i == 1) ? 0xFD20
                          : (i == 2) ? TFT_YELLOW
                          : (i == 3) ? TFT_GREEN
                          : (i == 4) ? TFT_BLUE
                                     : 0xF81F;
        g.drawSmoothArc(X + 130, Y + 190, 120 - i * 6, 118 - i * 6, 200, 340, c,
                        0x3D88);
      }
      drawCloud(g, X + 22, Y + 75, 52, TFT_WHITE);
      drawCloud(g, X + 200, Y + 80, 52, TFT_WHITE);
      break;

    case 16:  // High sky plane
      skyGradient(g, 0x76DF, 0xAFFF, ox, oy);
      ground(g, 185, 0x45A8, ox, oy);
      drawSun(g, X + 220, Y + 35, 13, TFT_YELLOW, now, 0x76DF);
      drawPlane(g, X + planeX, Y + 48, TFT_WHITE);
      g.drawLine(X + planeX - 35, Y + 50, X + planeX, Y + 50, 0xE73F);
      g.drawLine(X + planeX - 35, Y + 52, X + planeX, Y + 52, 0xE73F);
      break;

    case 17:  // Desert heat
      skyGradient(g, 0x7DFF, 0xD6DF, ox, oy);
      ground(g, 176, 0xFD20, ox, oy);
      ground(g, 208, 0xF5C0, ox, oy);
      drawSun(g, X + 45, Y + 34, 18, 0xFD80, now, 0x7DFF);
      drawCactus(g, X + 210, Y + 184);
      for (int i = 0; i < 5; i++)
        g.drawFastHLine(X + 20 + i * 40,
                        Y + 165 + (int)(sinf((now / 150.0f) + i) * 2), 25,
                        0xFEDF);
      break;

    case 18:  // Mountain night meteor
      skyGradient(g, 0x0008, 0x2945, ox, oy);
      ground(g, 185, 0x18A3, ox, oy);
      g.fillTriangle(X + 20, Y + 185, X + 85, Y + 90, X + 150, Y + 185, 0x5AEB);
      g.fillTriangle(X + 120, Y + 185, X + 190, Y + 95, X + 255, Y + 185, 0x4228);
      for (int i = 0; i < 22; i++)
        drawStar(g, X + ((i * 29 + now / 140) % W), Y + 15 + (i * 11) % 120,
                 TFT_WHITE);
      g.drawLine(X + ((now / 6) % W), Y + 20, X + ((now / 6) % W) - 18, Y + 30,
                 0xFFFF);
      break;

    case 19:  // Forest butterflies
      skyGradient(g, 0x5DDF, 0xAEFF, ox, oy);
      ground(g, 180, 0x2D47, ox, oy);
      drawTree(g, X + 30, Y + 188, 85, 0x8A22, 0x3C60);
      drawTree(g, X + 95, Y + 188, 78, 0x8A22, 0x3C60);
      drawTree(g, X + 220, Y + 188, 88, 0x8A22, 0x3C60);
      for (int i = 0; i < 8; i++) {
        const int x = X + 30 + ((i * 33 + now / 8) % (W - 60));
        const int y = Y + 70 + (int)(sinf((now / 160.0f) + i) * 24);
        g.fillSmoothCircle(x - 2, y, 3, 0xF81F);
        g.fillSmoothCircle(x + 2, y, 3, 0x07FF);
      }
      break;

    case 20:  // Moon rising
      skyGradient(g, 0x1083, 0x4A29, ox, oy);
      ground(g, 184, 0x2145, ox, oy);
      drawMoon(g, X + moonTravel, Y + 170 - ((now / 55) % 120), 14, 0xE73F,
               0x1083);
      for (int i = 0; i < 18; i++)
        drawStar(g, X + ((i * 39 + now / 110) % W), Y + 10 + (i * 15) % 100,
                 0xD69A);
      break;

    case 21:  // Sun setting
      skyGradient(g, 0xFC20, 0x7A49, ox, oy);
      ground(g, 184, 0x4240, ox, oy);
      drawSun(g, X + 200, Y + 165 - ((now / 80) % 95), 18, 0xFD20, now, 0xFC20);
      drawCloud(g, X + ((driftC + 40) % W), Y + 78, 60, 0xFDB8);
      break;

    case 22:  // Balloon ride
      skyGradient(g, 0x7DFF, 0xB6FF, ox, oy);
      ground(g, 182, 0x4D69, ox, oy);
      drawHills(g, 0x7E92, 184, ox, oy, 60);
      drawSun(g, X + 42, Y + 38, 13, TFT_YELLOW, now, 0x7DFF);
      drawCloud(g, X + ((driftA + 60) % W), Y + 56, 58, TFT_WHITE);
      {
        const int bx = X + 150 + (int)(sinf(now / 500.0f) * 70);
        const int by = Y + 90 + (int)(sinf(now / 220.0f) * 8);
        g.fillSmoothCircle(bx, by, 12, 0xF81F);
        g.fillSmoothCircle(bx - 5, by - 3, 4, 0xFC9F);
        g.drawLine(bx, by + 12, bx, by + 26, TFT_BLACK);
        g.fillRect(bx - 6, by + 26, 12, 8, 0x8A22);
      }
      break;

    default:  // Road trip + clouds
      skyGradient(g, 0x7D7F, 0xB67F, ox, oy);
      ground(g, 186, 0x4208, ox, oy);
      g.fillRect(ox, Y + 196, W, 44, 0x2945);
      for (int i = 0; i < 8; i++)
        g.fillRect(X + 8 + i * 32 + (now / 5) % 32, Y + 216, 16, 3, TFT_WHITE);
      drawCloud(g, X + ((driftA + 100) % W), Y + 50, 62, TFT_WHITE);
      drawCar(g, X + ((W - carX) % W), Y + 194, C_ORANGE, TFT_BLACK);
      break;
  }
}

}  // namespace scene
