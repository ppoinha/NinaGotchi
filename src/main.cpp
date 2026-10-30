#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include "audio.h"

// --- HARDWARE PINS ---
#define XPT2046_IRQ 36
#define XPT2046_MOSI 32
#define XPT2046_MISO 39
#define XPT2046_CLK 25
#define XPT2046_CS 33
#define TFT_BL 21

TFT_eSPI tft = TFT_eSPI();
TFT_eSprite faceSprite = TFT_eSprite(&tft);
SPIClass touchSPI = SPIClass(VSPI);
XPT2046_Touchscreen touch(XPT2046_CS, XPT2046_IRQ);

#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 240
#define SPRITE_W 220 
#define SPRITE_H 220 
#define FACE_TRANSPARENT 0x0123

#define BG_X 61
#define BG_Y 0
#define BG_W (SCREEN_WIDTH - BG_X)
#define BG_H SCREEN_HEIGHT

// --- COLORS ---
#define COLOR_PINK 0xFC18 
#define COLOR_BROWN 0x9300
#define COLOR_MIDNIGHT 0x18FF
#define COLOR_PURPLE 0x780F
#define COLOR_ORANGE 0xFD20
#define COLOR_SKY 0x5DFF
#define COLOR_LEAF 0x07E0
#define COLOR_COOKIE 0xFD20
#define COLOR_CHIP 0x4208

// --- MODES & TIMING ---
enum AppMode { PET_MODE, LEARNING_MODE };
AppMode currentAppMode = PET_MODE;

unsigned long lastTouchTime = 0;
const unsigned long SLEEP_THRESHOLD = 300000; 
unsigned long lastMoodChange = 0;
const unsigned long MOOD_INTERVAL = 10000;    
unsigned long lastValueChange = 0;
unsigned long animEndTime = 0; 
unsigned long feedingStartTime = 0; 
String currentLearningValue = "A";
unsigned long lastBackgroundChange = 0;

bool isPetting = false, isDizzy = false, isFeeding = false, isSleeping = false, isHungry = false;
int currentMood = 0, cookieX = 0;
int currentBackground = 0;
const unsigned long BACKGROUND_INTERVAL = 12000;
const int BACKGROUND_COUNT = 24;

// --- DRAWING HELPERS ---

void drawHeart(TFT_eSprite &sp, int x, int y, int size, uint16_t color) {
  sp.fillSmoothCircle(x - size/2, y, size/2, color);
  sp.fillSmoothCircle(x + size/2, y, size/2, color);
  sp.fillTriangle(x - size, y + size/4, x + size, y + size/4, x, y + size, color);
}

void drawSidebar(int activeBtn) {
  int btnH = 60; 
  tft.setTextDatum(MC_DATUM);
  tft.fillRect(0, 0, 60, 240, 0x2104); 
  if (activeBtn == 1) tft.fillRect(0, 0, 60, btnH, TFT_WHITE);
  uint16_t hCol = (activeBtn == 1) ? TFT_BLACK : TFT_RED;
  tft.fillSmoothCircle(23, 25, 7, hCol);
  tft.fillSmoothCircle(37, 25, 7, hCol);
  tft.fillTriangle(16, 28, 44, 28, 30, 45, hCol);
  if (activeBtn == 2) tft.fillRect(0, btnH, 60, btnH, TFT_WHITE);
  tft.fillSmoothCircle(30, 90, 15, COLOR_BROWN);
  tft.fillCircle(25, 85, 2, TFT_BLACK); 
  tft.fillCircle(35, 92, 2, TFT_BLACK);
  tft.fillCircle(28, 98, 2, TFT_BLACK);
  if (activeBtn == 3) tft.fillRect(0, btnH*2, 60, btnH, TFT_WHITE);
  uint16_t sCol = (activeBtn == 3) ? COLOR_PINK : TFT_WHITE;
  for(int i=0; i<3; i++) {
    tft.drawSmoothArc(30, 150, 16-i*4, 14-i*4, 0, 270, sCol, (activeBtn == 3) ? TFT_WHITE : 0x2104);
  }
  tft.fillRect(0, btnH * 3, 60, btnH, (activeBtn == 4) ? TFT_YELLOW : 0x0186);
  tft.setTextColor(currentAppMode == LEARNING_MODE ? TFT_RED : TFT_WHITE);
  tft.setTextSize(2);
  tft.drawString(currentAppMode == LEARNING_MODE ? "X" : "1/A", 30, 210);
  tft.drawFastVLine(60, 0, 240, TFT_DARKGREY);
}

uint16_t blend565(uint16_t c1, uint16_t c2, float t) {
  t = constrain(t, 0.0f, 1.0f);
  uint8_t r1 = (c1 >> 11) & 0x1F;
  uint8_t g1 = (c1 >> 5) & 0x3F;
  uint8_t b1 = c1 & 0x1F;
  uint8_t r2 = (c2 >> 11) & 0x1F;
  uint8_t g2 = (c2 >> 5) & 0x3F;
  uint8_t b2 = c2 & 0x1F;
  uint8_t r = r1 + (int)((r2 - r1) * t);
  uint8_t g = g1 + (int)((g2 - g1) * t);
  uint8_t b = b1 + (int)((b2 - b1) * t);
  return (r << 11) | (g << 5) | b;
}

void drawSkyGradient(uint16_t top, uint16_t bottom) {
  for (int y = 0; y < BG_H; y += 3) {
    float t = (float)y / BG_H;
    tft.drawFastHLine(BG_X, y, BG_W, blend565(top, bottom, t));
    tft.drawFastHLine(BG_X, y + 1, BG_W, blend565(top, bottom, t));
    tft.drawFastHLine(BG_X, y + 2, BG_W, blend565(top, bottom, t));
  }
}

void drawGround(int horizonY, uint16_t color) {
  tft.fillRect(BG_X, horizonY, BG_W, BG_H - horizonY, color);
}

void drawSun(int x, int y, int r, uint16_t core, unsigned long now) {
  tft.fillSmoothCircle(x, y, r, core);
  for (int i = 0; i < 8; i++) {
    float a = (i * 45 + (now / 25) % 360) * 0.0174533;
    int x1 = x + cos(a) * (r + 4);
    int y1 = y + sin(a) * (r + 4);
    int x2 = x + cos(a) * (r + 12);
    int y2 = y + sin(a) * (r + 12);
    tft.drawLine(x1, y1, x2, y2, core);
  }
}

void drawMoon(int x, int y, int r, uint16_t c) {
  tft.fillSmoothCircle(x, y, r, c);
  tft.fillSmoothCircle(x + r / 3, y - r / 5, r - 3, 0x0010);
}

void drawCloud(int x, int y, int w, uint16_t c) {
  tft.fillSmoothCircle(x, y, w / 5, c);
  tft.fillSmoothCircle(x + w / 5, y - 6, w / 4, c);
  tft.fillSmoothCircle(x + (w * 2) / 5, y, w / 5, c);
  tft.fillSmoothRoundRect(x - w / 8, y, (w * 3) / 5, w / 6, 6, c);
}

void drawTree(int x, int baseY, int h, uint16_t trunk, uint16_t leaves) {
  tft.fillSmoothRoundRect(x - 4, baseY - h / 3, 8, h / 3, 3, trunk);
  tft.fillSmoothCircle(x, baseY - (h * 2) / 3, h / 4, leaves);
  tft.fillSmoothCircle(x - h / 6, baseY - (h * 3) / 5, h / 5, leaves);
  tft.fillSmoothCircle(x + h / 6, baseY - (h * 3) / 5, h / 5, leaves);
}

void drawFlower(int x, int y, uint16_t petal, uint16_t center) {
  tft.drawFastVLine(x, y, 10, 0x03E0);
  tft.fillSmoothCircle(x, y - 3, 3, petal);
  tft.fillSmoothCircle(x - 3, y, 3, petal);
  tft.fillSmoothCircle(x + 3, y, 3, petal);
  tft.fillSmoothCircle(x, y + 3, 3, petal);
  tft.fillSmoothCircle(x, y, 2, center);
}

void drawBird(int x, int y, uint16_t c) {
  tft.drawSmoothArc(x - 4, y, 6, 5, 210, 340, c, c);
  tft.drawSmoothArc(x + 4, y, 6, 5, 200, 330, c, c);
}

void drawPlane(int x, int y, uint16_t c) {
  tft.fillSmoothRoundRect(x, y, 24, 6, 3, c);
  tft.fillTriangle(x + 10, y - 5, x + 18, y + 3, x + 6, y + 3, c);
  tft.fillTriangle(x + 18, y + 1, x + 26, y + 3, x + 18, y + 5, c);
}

void drawCar(int x, int y, uint16_t body, uint16_t wheel) {
  tft.fillSmoothRoundRect(x, y, 28, 10, 3, body);
  tft.fillSmoothRoundRect(x + 5, y - 6, 15, 7, 2, body);
  tft.fillSmoothCircle(x + 6, y + 10, 3, wheel);
  tft.fillSmoothCircle(x + 22, y + 10, 3, wheel);
}

void drawStar(int x, int y, uint16_t c) {
  tft.drawPixel(x, y, c);
  tft.drawPixel(x + 1, y, c);
  tft.drawPixel(x - 1, y, c);
  tft.drawPixel(x, y + 1, c);
  tft.drawPixel(x, y - 1, c);
}

void drawAnimatedBackground(unsigned long now) {
  int horizon = 170;
  int driftA = (now / 45) % (BG_W + 60) - 30;
  int driftB = (now / 70) % (BG_W + 80) - 40;
  int driftC = (now / 30) % (BG_W + 120) - 60;
  int carX = (now / 20) % (BG_W + 40) - 40;
  int planeX = (now / 12) % (BG_W + 80) - 40;
  int moonTravel = (now / 100) % (BG_W + 70) - 35;

  switch (currentBackground) {
    case 0: // Sunny meadow
      drawSkyGradient(0x7D7F, 0xB6DF);
      drawGround(horizon, 0x4D69);
      drawSun(BG_X + 40, 40, 16, TFT_YELLOW, now);
      drawCloud(BG_X + driftA, 45, 50, TFT_WHITE);
      drawCloud(BG_X + ((driftB + 90) % BG_W), 72, 56, 0xDEFB);
      for (int i = 0; i < 8; i++) drawFlower(BG_X + 20 + i * 28, 198 + (i % 2), COLOR_PINK, TFT_YELLOW);
      break;
    case 1: // Sunset plane
      drawSkyGradient(0xFB40, 0xD1A6);
      drawGround(180, 0x8A22);
      drawSun(BG_X + 215, 145, 20, 0xFD20, now);
      drawCloud(BG_X + ((driftA + 70) % BG_W), 68, 58, 0xFE79);
      drawPlane(BG_X + planeX, 55, TFT_WHITE);
      break;
    case 2: // Night stars
      drawSkyGradient(0x0010, 0x18C5);
      drawGround(182, 0x10A2);
      drawMoon(BG_X + 200, 45, 16, 0xEF7D);
      for (int i = 0; i < 28; i++) drawStar(BG_X + ((i * 31 + now / 90) % BG_W), 12 + ((i * 37) % 120), TFT_WHITE);
      break;
    case 3: // Rainy day
      drawSkyGradient(0x5AEB, 0x7BEF);
      drawGround(182, 0x34A6);
      drawCloud(BG_X + 40, 42, 70, 0xAD55);
      drawCloud(BG_X + 130, 60, 75, 0xA514);
      for (int i = 0; i < 34; i++) {
        int x = BG_X + ((i * 29 + now / 3) % BG_W);
        int y = ((i * 47 + now / 2) % BG_H);
        tft.drawLine(x, y, x - 2, y + 7, COLOR_SKY);
      }
      break;
    case 4: // Storm
      drawSkyGradient(0x39E7, 0x4A8A);
      drawGround(184, 0x2C04);
      drawCloud(BG_X + 65, 46, 95, 0x8430);
      drawCloud(BG_X + 155, 58, 85, 0x7BEF);
      for (int i = 0; i < 30; i++) {
        int x = BG_X + ((i * 43 + now / 2) % BG_W);
        int y = ((i * 39 + now / 2) % BG_H);
        tft.drawLine(x, y, x - 3, y + 8, 0x9E7F);
      }
      if ((now / 250) % 12 == 0) {
        tft.drawLine(BG_X + 190, 35, BG_X + 175, 80, TFT_WHITE);
        tft.drawLine(BG_X + 175, 80, BG_X + 188, 100, TFT_WHITE);
        tft.drawLine(BG_X + 188, 100, BG_X + 172, 128, TFT_WHITE);
      }
      break;
    case 5: // Snow fall
      drawSkyGradient(0xAEFF, 0xD6FF);
      drawGround(185, 0xFFFF);
      drawTree(BG_X + 35, 188, 75, 0x8A22, 0x4A69);
      drawTree(BG_X + 225, 188, 65, 0x8A22, 0x4A69);
      for (int i = 0; i < 32; i++) {
        int x = BG_X + ((i * 41 + now / 6) % BG_W);
        int y = ((i * 57 + now / 5) % BG_H);
        tft.fillSmoothCircle(x, y, 2, TFT_WHITE);
      }
      break;
    case 6: // Spring bloom
      drawSkyGradient(0x76BE, 0xB6FF);
      drawGround(176, 0x3D88);
      drawSun(BG_X + 210, 35, 14, TFT_YELLOW, now);
      for (int i = 0; i < 12; i++) drawFlower(BG_X + 12 + i * 20, 195 + (i % 3), 0xFC7F, 0xFEA0);
      drawCloud(BG_X + driftA, 55, 52, TFT_WHITE);
      break;
    case 7: // Autumn leaves
      drawSkyGradient(0xFD20, 0xFBE0);
      drawGround(178, 0x93C0);
      drawTree(BG_X + 42, 186, 78, 0x8A22, 0xD3C0);
      drawTree(BG_X + 210, 186, 85, 0x8A22, 0xCB40);
      for (int i = 0; i < 18; i++) {
        int x = BG_X + ((i * 35 + now / 4) % BG_W);
        int y = 60 + ((i * 23 + now / 5) % 140);
        tft.fillSmoothCircle(x, y, 2, (i % 2) ? 0xFC40 : 0xE2A0);
      }
      break;
    case 8: // Deep winter
      drawSkyGradient(0x4B7F, 0x85DF);
      drawGround(182, 0xE73F);
      drawMoon(BG_X + 58, 38, 12, 0xFFFF);
      for (int i = 0; i < 26; i++) drawStar(BG_X + ((i * 19 + now / 120) % BG_W), 14 + (i * 17) % 110, 0xEF7D);
      for (int i = 0; i < 22; i++) {
        int x = BG_X + ((i * 47 + now / 7) % BG_W);
        int y = ((i * 29 + now / 6) % BG_H);
        tft.fillSmoothCircle(x, y, 1, TFT_WHITE);
      }
      break;
    case 9: // City day car
      drawSkyGradient(0x7D7F, 0xCF3F);
      drawGround(188, 0x5AEB);
      for (int i = 0; i < 8; i++) {
        int bx = BG_X + 8 + i * 30;
        int bh = 40 + (i % 3) * 20;
        tft.fillRect(bx, 188 - bh, 20, bh, 0x39E7);
      }
      drawCar(BG_X + carX, 194, TFT_RED, TFT_BLACK);
      break;
    case 10: // Countryside birds
      drawSkyGradient(0x55DF, 0x9EFF);
      drawGround(180, 0x4D69);
      drawSun(BG_X + 48, 42, 15, TFT_YELLOW, now);
      drawBird(BG_X + ((driftA + 40) % BG_W), 50, TFT_WHITE);
      drawBird(BG_X + ((driftA + 90) % BG_W), 65, TFT_WHITE);
      drawTree(BG_X + 215, 188, 80, 0x8A22, COLOR_LEAF);
      break;
    case 11: // Beach waves
      drawSkyGradient(0x65DF, 0xAEFF);
      tft.fillRect(BG_X, 150, BG_W, 50, 0x2D7F);
      tft.fillRect(BG_X, 200, BG_W, 40, 0xFE80);
      drawSun(BG_X + 38, 40, 14, 0xFD80, now);
      for (int i = 0; i < 6; i++) {
        int y = 154 + i * 8 + sin((now / 120.0f) + i) * 2;
        tft.drawFastHLine(BG_X + ((now / 4 + i * 30) % BG_W), y, 40, 0xDFFF);
      }
      break;
    case 12: // Night city
      drawSkyGradient(0x0008, 0x1083);
      drawGround(188, 0x0841);
      drawMoon(BG_X + 198, 32, 10, 0xEF7D);
      for (int i = 0; i < 9; i++) {
        int bx = BG_X + 6 + i * 28;
        int bh = 45 + (i % 4) * 18;
        tft.fillRect(bx, 188 - bh, 18, bh, 0x18E3);
        for (int w = 0; w < 3; w++) tft.fillRect(bx + 3, 188 - bh + 6 + w * 10, 3, 4, ((now / 500 + i + w) % 2) ? TFT_YELLOW : 0x3186);
      }
      break;
    case 13: // Dawn
      drawSkyGradient(0xC4FF, 0xFDB8);
      drawGround(182, 0x5D09);
      drawSun(BG_X + 35 + (now / 150) % 80, 145 - (now / 250) % 60, 16, 0xFD20, now);
      drawCloud(BG_X + ((driftB + 60) % BG_W), 70, 65, 0xFF9D);
      break;
    case 14: // Dusk fireflies
      drawSkyGradient(0x7A69, 0x4188);
      drawGround(178, 0x2BA6);
      drawTree(BG_X + 36, 188, 78, 0x8A22, 0x4BA0);
      drawTree(BG_X + 208, 188, 70, 0x8A22, 0x4BA0);
      for (int i = 0; i < 16; i++) {
        int x = BG_X + 20 + ((i * 37 + now / 11) % (BG_W - 40));
        int y = 90 + (sin((now / 280.0f) + i) * 35);
        tft.fillSmoothCircle(x, y, 2, ((now / 120 + i) % 2) ? 0xFFE0 : 0xF7E0);
      }
      break;
    case 15: // Rainbow after rain
      drawSkyGradient(0x8EFF, 0xD77F);
      drawGround(182, 0x3D88);
      for (int i = 0; i < 6; i++) tft.drawSmoothArc(BG_X + 130, 190, 120 - i * 6, 118 - i * 6, 200, 340, (i == 0) ? TFT_RED : (i == 1) ? 0xFD20 : (i == 2) ? TFT_YELLOW : (i == 3) ? TFT_GREEN : (i == 4) ? TFT_BLUE : 0xF81F, 0x3D88);
      drawCloud(BG_X + 22, 75, 52, TFT_WHITE);
      drawCloud(BG_X + 200, 80, 52, TFT_WHITE);
      break;
    case 16: // High sky plane + contrails
      drawSkyGradient(0x76DF, 0xAFFF);
      drawGround(185, 0x45A8);
      drawSun(BG_X + 220, 35, 13, TFT_YELLOW, now);
      drawPlane(BG_X + planeX, 48, TFT_WHITE);
      tft.drawLine(BG_X + planeX - 35, 50, BG_X + planeX, 50, 0xE73F);
      tft.drawLine(BG_X + planeX - 35, 52, BG_X + planeX, 52, 0xE73F);
      break;
    case 17: // Desert heat
      drawSkyGradient(0x7DFF, 0xD6DF);
      drawGround(176, 0xFD20);
      drawSun(BG_X + 45, 34, 18, 0xFD80, now);
      tft.fillSmoothRoundRect(BG_X + 210, 145, 10, 34, 5, 0x2BE0);
      tft.fillSmoothRoundRect(BG_X + 205, 156, 7, 13, 3, 0x2BE0);
      tft.fillSmoothRoundRect(BG_X + 220, 152, 7, 13, 3, 0x2BE0);
      for (int i = 0; i < 5; i++) tft.drawFastHLine(BG_X + 20 + i * 40, 165 + sin((now / 150.0f) + i) * 2, 25, 0xFEDF);
      break;
    case 18: // Mountain night meteor
      drawSkyGradient(0x0008, 0x2945);
      drawGround(185, 0x18A3);
      tft.fillTriangle(BG_X + 20, 185, BG_X + 85, 90, BG_X + 150, 185, 0x5AEB);
      tft.fillTriangle(BG_X + 120, 185, BG_X + 190, 95, BG_X + 255, 185, 0x4228);
      for (int i = 0; i < 22; i++) drawStar(BG_X + ((i * 29 + now / 140) % BG_W), 15 + (i * 11) % 120, TFT_WHITE);
      tft.drawLine(BG_X + ((now / 6) % BG_W), 20, BG_X + ((now / 6) % BG_W) - 18, 30, 0xFFFF);
      break;
    case 19: // Forest butterflies
      drawSkyGradient(0x5DDF, 0xAEFF);
      drawGround(180, 0x2D47);
      drawTree(BG_X + 30, 188, 85, 0x8A22, 0x3C60);
      drawTree(BG_X + 95, 188, 78, 0x8A22, 0x3C60);
      drawTree(BG_X + 220, 188, 88, 0x8A22, 0x3C60);
      for (int i = 0; i < 8; i++) {
        int x = BG_X + 30 + ((i * 33 + now / 8) % (BG_W - 60));
        int y = 70 + sin((now / 160.0f) + i) * 24;
        tft.fillSmoothCircle(x - 2, y, 3, 0xF81F);
        tft.fillSmoothCircle(x + 2, y, 3, 0x07FF);
      }
      break;
    case 20: // Moon rising
      drawSkyGradient(0x1083, 0x4A29);
      drawGround(184, 0x2145);
      drawMoon(BG_X + moonTravel, 170 - ((now / 55) % 120), 14, 0xE73F);
      for (int i = 0; i < 18; i++) drawStar(BG_X + ((i * 39 + now / 110) % BG_W), 10 + (i * 15) % 100, 0xD69A);
      break;
    case 21: // Sun setting
      drawSkyGradient(0xFC20, 0x7A49);
      drawGround(184, 0x4240);
      drawSun(BG_X + 200, 165 - ((now / 80) % 95), 18, 0xFD20, now);
      drawCloud(BG_X + ((driftC + 40) % BG_W), 78, 60, 0xFDB8);
      break;
    case 22: // Balloon ride
      drawSkyGradient(0x7DFF, 0xB6FF);
      drawGround(182, 0x4D69);
      drawSun(BG_X + 42, 38, 13, TFT_YELLOW, now);
      drawCloud(BG_X + ((driftA + 60) % BG_W), 56, 58, TFT_WHITE);
      tft.fillSmoothCircle(BG_X + 150 + sin(now / 500.0f) * 70, 90 + sin(now / 220.0f) * 8, 12, 0xF81F);
      tft.drawLine(BG_X + 150 + sin(now / 500.0f) * 70, 102 + sin(now / 220.0f) * 8, BG_X + 150 + sin(now / 500.0f) * 70, 116 + sin(now / 220.0f) * 8, TFT_BLACK);
      tft.fillRect(BG_X + 144 + sin(now / 500.0f) * 70, 116 + sin(now / 220.0f) * 8, 12, 8, 0x8A22);
      break;
    default: // Road trip + clouds
      drawSkyGradient(0x7D7F, 0xB67F);
      drawGround(186, 0x4208);
      tft.fillRect(BG_X, 196, BG_W, 44, 0x2945);
      for (int i = 0; i < 8; i++) tft.fillRect(BG_X + 8 + i * 32 + (now / 5) % 32, 216, 16, 3, TFT_WHITE);
      drawCloud(BG_X + ((driftA + 100) % BG_W), 50, 62, TFT_WHITE);
      drawCar(BG_X + ((BG_W - carX) % BG_W), 194, COLOR_ORANGE, TFT_BLACK);
      break;
  }
}

void generateRandomValue() {
  if (random(0, 100) < 50) currentLearningValue = String(random(0, 11));
  else currentLearningValue = String((char)random(65, 91));
  
  // Play corresponding sound
  String path = "/";
  if (currentLearningValue.length() == 1 && isAlpha(currentLearningValue.charAt(0))) {
    path += String((char)tolower(currentLearningValue.charAt(0)));
  } else {
    path += currentLearningValue;
  }
  path += ".mp3";
  audio_play(path.c_str());
}

// --- PARTICLE SYSTEM ---
#define MAX_PARTICLES 15
struct Particle {
  float x, y;
  float vx, vy;
  int life;
  int maxLife;
  uint16_t color;
  int type; // 0: heart, 1: sweat, 2: star
  bool active;
};
Particle particles[MAX_PARTICLES];

void spawnParticle(float x, float y, int type, uint16_t color) {
  for (int i = 0; i < MAX_PARTICLES; i++) {
    if (!particles[i].active) {
      particles[i].x = x;
      particles[i].y = y;
      particles[i].type = type;
      particles[i].color = color;
      particles[i].active = true;
      if (type == 0) { // Heart
        particles[i].vx = (random(-10, 10) / 10.0);
        particles[i].vy = (random(-20, -5) / 10.0);
        particles[i].maxLife = random(30, 60);
      } else if (type == 1) { // Sweat
        particles[i].vx = 0;
        particles[i].vy = (random(5, 15) / 10.0);
        particles[i].maxLife = random(20, 40);
      } else if (type == 2) { // Zzz
        particles[i].vx = (random(5, 15) / 10.0);
        particles[i].vy = (random(-15, -5) / 10.0);
        particles[i].maxLife = random(40, 80);
      }
      particles[i].life = particles[i].maxLife;
      break;
    }
  }
}

void updateAndDrawParticles(TFT_eSprite &sp) {
  for (int i = 0; i < MAX_PARTICLES; i++) {
    if (particles[i].active) {
      particles[i].x += particles[i].vx;
      particles[i].y += particles[i].vy;
      particles[i].life--;
      
      if (particles[i].life <= 0) {
        particles[i].active = false;
        continue;
      }
      
      float fade = (float)particles[i].life / particles[i].maxLife;
      int size = max(1, (int)(5 * fade));
      
      if (particles[i].type == 0) {
        drawHeart(sp, particles[i].x, particles[i].y, size * 2, particles[i].color);
      } else if (particles[i].type == 1) {
        sp.fillSmoothCircle(particles[i].x, particles[i].y, size, TFT_CYAN);
        sp.fillTriangle(particles[i].x - size, particles[i].y, particles[i].x + size, particles[i].y, particles[i].x, particles[i].y - size * 2, TFT_CYAN);
      } else if (particles[i].type == 2) {
        sp.setTextColor(TFT_WHITE);
        sp.setTextSize(size > 2 ? 2 : 1);
        sp.drawString("Z", particles[i].x, particles[i].y);
      }
    }
  }
}

void drawEye(TFT_eSprite &sp, int x, int y, int w, int h, uint16_t color, bool blink, int lookX, int lookY, float eyelidTop, float eyelidBottom) {
  if (blink) {
    sp.drawFastHLine(x - w, y, w * 2, color);
    sp.drawFastHLine(x - w, y + 1, w * 2, color);
    return;
  }
  
  // Base eye
  sp.fillSmoothRoundRect(x - w, y - h, w * 2, h * 2, w, color);
  
  // Pupil
  int pw = w * 0.6;
  int ph = h * 0.6;
  sp.fillSmoothRoundRect(x - pw + lookX, y - ph + lookY, pw * 2, ph * 2, pw, TFT_BLACK);
  
  // Gloss / Highlight
  sp.fillSmoothCircle(x - pw/2 + lookX, y - ph/2 + lookY, pw * 0.4, TFT_WHITE);
  sp.fillSmoothCircle(x + pw/2 + lookX, y + ph/2 + lookY, pw * 0.15, TFT_WHITE);
  
  // Eyelids (masking)
  if (eyelidTop > 0) {
    sp.fillRect(x - w - 2, y - h - 2, w * 2 + 4, h * 2 * eyelidTop + 2, color);
  }
  if (eyelidBottom > 0) {
    sp.fillRect(x - w - 2, y + h - (h * 2 * eyelidBottom), w * 2 + 4, h * 2 * eyelidBottom + 2, color);
  }
}

void drawMouth(TFT_eSprite &sp, int x, int y, int w, int h, uint16_t color, int type) {
  if (type == 0) { // Smile (Thicker, nicer arc)
    sp.drawSmoothArc(x, y - h/2, w, w - 4, 90, 270, color, TFT_BLACK);
  } else if (type == 1) { // Sad
    sp.drawSmoothArc(x, y + h/2, w, w - 4, 270, 90, color, TFT_BLACK);
  } else if (type == 2) { // Open / Surprised (Dark inside, little tongue)
    sp.fillSmoothRoundRect(x - w/2, y - h/2, w, h, w/2, color);
    sp.fillSmoothRoundRect(x - w/2 + 3, y - h/2 + 3, w - 6, h - 6, (w-6)/2, TFT_BLACK);
    // Tongue
    sp.fillSmoothCircle(x, y + h/2 - 4, w/2 - 2, TFT_RED);
  } else if (type == 3) { // Flat
    sp.fillSmoothRoundRect(x - w, y - 2, w * 2, 4, 2, color);
  } else if (type == 4) { // Happy open (D-shape with tongue)
    // Draw full circle for outer lip
    sp.fillSmoothCircle(x, y, w, color);
    // Inner dark mouth
    sp.fillSmoothCircle(x, y, w - 3, TFT_BLACK);
    // Tongue
    sp.fillSmoothCircle(x - w/3, y + w/2, w/2, TFT_RED);
    sp.fillSmoothCircle(x + w/3, y + w/2, w/2, TFT_RED);
    // Mask top half to make it a D shape
    sp.fillRect(x - w - 2, y - w - 2, w * 2 + 4, w + 2, TFT_BLACK);
    // Top lip line
    sp.fillSmoothRoundRect(x - w, y - 2, w * 2, 4, 2, color);
  }
}

void drawBlush(TFT_eSprite &sp, int x, int y, int w, int h, uint16_t color) {
  for (int i = 0; i < w; i+=2) {
    sp.drawSmoothArc(x, y, i, i-1, 0, 360, color, TFT_BLACK);
  }
}

void drawFace(float scale, bool smallMode) {
  faceSprite.fillSprite(FACE_TRANSPARENT);
  int cx = SPRITE_W / 2; int cy = SPRITE_H / 2;
  float finalScale = smallMode ? 0.56 : (scale * 0.84);
  int drawX = smallMode ? 50 : cx;
  int drawY = cy;
  
  bool pettingActive = (millis() < animEndTime && isPetting);
  bool dizzyActive = (millis() < animEndTime && isDizzy);
  
  float subAnim = (float)(millis() % 2000) / 2000.0;
  bool blinkState = (millis() % 4000 < 150); // Slower blink rate, faster blink duration

  uint16_t moodColor = COLOR_PINK;
  if (isSleeping) moodColor = COLOR_MIDNIGHT;
  else if (pettingActive) moodColor = TFT_MAGENTA;
  else if (dizzyActive) moodColor = TFT_WHITE;
  else if (isFeeding) moodColor = COLOR_ORANGE; 
  else if (isHungry) moodColor = TFT_RED;
  else {
    uint16_t palette[] = {COLOR_PINK, TFT_YELLOW, COLOR_PURPLE, COLOR_ORANGE, TFT_CYAN, COLOR_LEAF, TFT_RED, COLOR_SKY, TFT_WHITE, COLOR_BROWN, 0xFC18, 0xFD20, 0x780F, 0x07E0, 0x5DFF, 0xFC18, 0xFFFF, 0x9300, 0xFC18, 0x780F};
    moodColor = palette[currentMood % 20];
  }

  // Animated ears
  int earBaseOffsetX = 72 * finalScale;
  int earBaseY = drawY - (52 * finalScale);
  int earSwing = sin(millis() * 0.007) * (6 * finalScale);
  int earBob = sin(millis() * 0.005) * (4 * finalScale);
  int earOuter = 15 * finalScale;
  int earInner = 8 * finalScale;

  faceSprite.fillSmoothCircle(drawX - earBaseOffsetX - earSwing, earBaseY + earBob, earOuter, moodColor);
  faceSprite.fillSmoothCircle(drawX + earBaseOffsetX + earSwing, earBaseY - earBob, earOuter, moodColor);
  faceSprite.fillSmoothCircle(drawX - earBaseOffsetX - earSwing + 1, earBaseY + earBob + 1, earInner, COLOR_PINK);
  faceSprite.fillSmoothCircle(drawX + earBaseOffsetX + earSwing - 1, earBaseY - earBob + 1, earInner, COLOR_PINK);

  // Face outline (breathing scale applied)
  faceSprite.drawSmoothArc(drawX, drawY, 100*finalScale, 96*finalScale, 0, 360, moodColor, TFT_BLACK);

  int eyeSp = 45 * finalScale;
  int eyeY = drawY - (10 * finalScale);
  int mouthY = drawY + (35 * finalScale);
  
  int lookX = 0, lookY = 0;
  float eyelidTop = 0.0, eyelidBottom = 0.0;
  int mouthType = 0;
  int mouthW = 15 * finalScale;
  int mouthH = 15 * finalScale;
  int mouthX = drawX;
  
  // Idle looking around
  if (!isSleeping && !pettingActive && !dizzyActive && !isFeeding) {
    if (millis() % 5000 < 1000) lookX = -5 * finalScale;
    else if (millis() % 7000 < 1000) lookX = 5 * finalScale;
    if (millis() % 6000 < 1000) lookY = -5 * finalScale;
  }

  if (isSleeping) {
    blinkState = true; // Eyes closed
    mouthType = 2; // Open O
    mouthW = 8 * finalScale; mouthH = 8 * finalScale;
    if (random(100) < 5) spawnParticle(drawX + 40, drawY - 40, 2, TFT_WHITE); // Zzz
  } else if (pettingActive) {
    eyelidBottom = 0.3; // Happy eyes
    mouthType = 4; // Happy open
    mouthW = 20 * finalScale; mouthH = 20 * finalScale;
    drawBlush(faceSprite, drawX - eyeSp, eyeY + 15 * finalScale, 12 * finalScale, 8 * finalScale, TFT_RED);
    drawBlush(faceSprite, drawX + eyeSp, eyeY + 15 * finalScale, 12 * finalScale, 8 * finalScale, TFT_RED);
    if (random(100) < 20) spawnParticle(drawX + random(-40, 40), drawY + random(-40, 40), 0, moodColor); // Hearts
  } else if (dizzyActive) {
    lookX = sin(millis() * 0.01) * 10 * finalScale;
    lookY = cos(millis() * 0.01) * 10 * finalScale;
    eyelidTop = 0.2; eyelidBottom = 0.2;
    mouthType = 2; // Open O
    mouthW = 12 * finalScale; mouthH = 18 * finalScale;
    if (random(100) < 15) spawnParticle(drawX - 60 + random(0, 120), drawY - 60, 1, TFT_CYAN); // Sweat
    
    // Floating "Agh"
    float progress = (float)(animEndTime - millis()) / 3000.0;
    int floatY = mouthY - map((int)(progress * 100), 0, 100, 80, 20);
    uint16_t fadeCol = (progress > 0.6) ? TFT_WHITE : (progress > 0.3 ? TFT_SILVER : TFT_DARKGREY);
    faceSprite.setTextColor(fadeCol); faceSprite.setTextSize(progress > 0.5 ? 2 : 1);
    faceSprite.drawString("Aghhhh !!!", drawX, floatY);
  } else if (isFeeding) {
    lookX = (cookieX < drawX) ? -10 * finalScale : 0;
    lookY = 5 * finalScale;
    
    if (cookieX < drawX + 10) {
      float distToMouth = abs(drawX - cookieX);
      int cookieSize = (distToMouth < 40) ? map(distToMouth, 0, 40, 6, 18) : 18;
      faceSprite.fillSmoothCircle(cookieX, mouthY, cookieSize, COLOR_COOKIE);
      if (cookieSize > 8) {
        faceSprite.fillCircle(cookieX-2, mouthY-2, 2, COLOR_CHIP);
        faceSprite.fillCircle(cookieX+2, mouthY+2, 2, COLOR_CHIP);
      }
      mouthType = 2; // Open O
      mouthW = 10 + (sin(millis() * 0.015) * 6); mouthH = mouthW;
      cookieX += 3; 
    } else {
      eyelidBottom = 0.3; // Happy
      mouthType = 4; // Happy open
      faceSprite.setTextColor(TFT_WHITE); faceSprite.setTextSize(2);
      faceSprite.drawString("Yumm !", drawX + 45, mouthY - 25);
      if (millis() - feedingStartTime > 5000 && !audio_is_playing()) isFeeding = false; 
    }
  } else if (isHungry) {
    eyelidTop = 0.3; // Sad/tired eyes
    mouthType = 1; // Sad mouth
    mouthW = 12 * finalScale; mouthH = 10 * finalScale;
    
    // Floating "Hungry" text
    float floatOffset = sin(millis() * 0.005) * 5;
    faceSprite.setTextColor(TFT_WHITE); faceSprite.setTextSize(2);
    faceSprite.setTextDatum(MC_DATUM);
    faceSprite.drawString("Hungry...", drawX, drawY - 60 + floatOffset);
  } else {
    // Mood specific overrides
    switch(currentMood) {
      case 0: eyelidBottom = 0.2; mouthType = 4; mouthW = 16 * finalScale; break; // Happy startup
      case 1: eyelidTop = 0.4; mouthType = 3; break; // Angry/Serious
      case 2: eyelidBottom = 0.3; mouthType = 1; break; // Sad
      case 3: lookY = -10 * finalScale; mouthType = 2; mouthW = 10; mouthH = 15; break; // Surprised/Looking up
      case 4: blinkState = (millis() % 500 < 250); mouthType = 3; break; // Glitchy/Fast blink
      default: mouthType = 0; break; // Normal smile
    }
  }

  // Synchronize mouth with eye direction for more expressive movement
  mouthX += lookX * 0.35;
  mouthY += lookY * 0.20;
  if (!isSleeping && !dizzyActive) {
    mouthW += abs(lookX) / 2;
    mouthH += abs(lookY) / 2;
    mouthH += sin(millis() * 0.013) * 2;
  }

  // Draw Eyes
  int eyeW = 12 * finalScale;
  int eyeH = 16 * finalScale;
  drawEye(faceSprite, drawX - eyeSp, eyeY, eyeW, eyeH, moodColor, blinkState, lookX, lookY, eyelidTop, eyelidBottom);
  drawEye(faceSprite, drawX + eyeSp, eyeY, eyeW, eyeH, moodColor, blinkState, lookX, lookY, eyelidTop, eyelidBottom);
  
  // Draw Mouth
  drawMouth(faceSprite, mouthX, mouthY, mouthW, mouthH, moodColor, mouthType);

  // Update and draw particles
  updateAndDrawParticles(faceSprite);

  if (smallMode) {
    faceSprite.setTextColor(TFT_WHITE, TFT_BLACK); faceSprite.setTextDatum(MC_DATUM);
    faceSprite.setTextSize(4); faceSprite.drawString(currentLearningValue, 150, cy, 4); 
  }

  int shake = (dizzyActive && !isSleeping) ? random(-4, 4) : 0;
  faceSprite.pushSprite(75 + shake, (SCREEN_HEIGHT - SPRITE_H) / 2, FACE_TRANSPARENT);
}

void setup() {
  pinMode(TFT_BL, OUTPUT); digitalWrite(TFT_BL, HIGH);
  tft.init(); tft.setRotation(1); tft.invertDisplay(true); tft.fillScreen(TFT_BLACK);
  touchSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
  touch.begin(touchSPI); touch.setRotation(1);
  audio_begin();
  audio_play_once("/henina.mp3");
  faceSprite.createSprite(SPRITE_W, SPRITE_H);
  faceSprite.setTextDatum(MC_DATUM);
  tft.fillScreen(TFT_BLACK);
  drawSidebar(0);
  lastTouchTime = millis();
  lastBackgroundChange = millis();
  currentBackground = random(0, BACKGROUND_COUNT);
}

void loop() {
  unsigned long now = millis();
  static int lastBtn = 0;
  static bool wasPetting = false;
  static bool wasFeeding = false;
  static bool wasDizzy = false;
  static int lastMoodForSound = -1;
  int currentActiveBtn = 0;

  audio_loop();

  if (touch.touched()) {
    if (isSleeping) { isSleeping = false; tft.fillRect(61, 0, 259, 240, TFT_BLACK); }
    lastTouchTime = now;
    TS_Point p = touch.getPoint();
    int tx = map(p.x, 200, 3700, 0, SCREEN_WIDTH);
    int ty = map(p.y, 240, 3800, 0, SCREEN_HEIGHT);
    if (tx < 60) { 
      if (ty < 60) { 
        isPetting = true; 
        isDizzy = false; 
        animEndTime = now + 3000; 
        currentActiveBtn = 1; 
        if (!wasPetting) audio_play("/ailunina.mp3");
        wasPetting = true;
      }
      else if (ty < 120) { 
        if(!isFeeding) { 
          isFeeding = true; 
          isHungry = false; // Reset hungry state when fed
          cookieX = 0; 
          feedingStartTime = now; 
          if (!wasFeeding) audio_play("/yumtasty.mp3");
          wasFeeding = true;
        } 
        currentActiveBtn = 2; 
      }
      else if (ty < 180) { 
        isDizzy = true; 
        isPetting = false; 
        animEndTime = now + 3000; 
        currentActiveBtn = 3; 
        if (!wasDizzy) audio_play("/awishap.mp3");
        wasDizzy = true;
      }
      else { 
        if (lastBtn != 4) {
          currentAppMode = (currentAppMode == PET_MODE) ? LEARNING_MODE : PET_MODE;
          if (currentAppMode == LEARNING_MODE) { generateRandomValue(); lastValueChange = now; }
          tft.fillRect(61, 0, 259, 240, TFT_BLACK);
        }
        currentActiveBtn = 4;
      }
      if (currentActiveBtn != lastBtn) { drawSidebar(currentActiveBtn); lastBtn = currentActiveBtn; }
    }
  } else {
    if (lastBtn != 0) { drawSidebar(0); lastBtn = 0; }
  }

  if (now > animEndTime) {
    // Only end the animation if the audio has finished playing
    if (!audio_is_playing()) {
      isPetting = false;
      isDizzy = false;
      wasPetting = false;
      wasDizzy = false;
    }
  }

  if (!isFeeding) {
    wasFeeding = false;
  }

  if (!isSleeping && (now - lastTouchTime > SLEEP_THRESHOLD)) { 
    isSleeping = true; 
    tft.fillRect(61, 0, 259, 240, TFT_BLACK); 
  }

  // Only change mood if no animation is active and no audio is playing
  if (!isSleeping && currentAppMode == PET_MODE && !isPetting && !isDizzy && !isFeeding && !audio_is_playing() && (now - lastMoodChange > MOOD_INTERVAL)) {
    if (!isHungry) {
      // 10% chance to become hungry instead of a normal mood change
      if (random(0, 100) < 10) {
        isHungry = true;
      } else {
        currentMood = random(0, 20); 
      }
    }
    lastMoodChange = now;
    if (currentMood == 3 && lastMoodForSound != 3 && !isHungry) {
      audio_play("/onorain.mp3");
    }
    lastMoodForSound = currentMood;
  }

  if (currentAppMode == LEARNING_MODE && !isSleeping && (now - lastValueChange > 3000)) {
    generateRandomValue(); lastValueChange = now;
  }

  if (now - lastBackgroundChange > BACKGROUND_INTERVAL) {
    currentBackground = random(0, BACKGROUND_COUNT);
    lastBackgroundChange = now;
  }

  drawAnimatedBackground(now);
  drawFace(1.0f, (currentAppMode == LEARNING_MODE));
  delay(20);
}
