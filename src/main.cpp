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

bool isPetting = false, isDizzy = false, isFeeding = false, isSleeping = false, isHungry = false;
int currentMood = 0, cookieX = 0;
float breathScale = 1.0, breathDir = 0.003;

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
    sp.fillRect(x - w - 2, y - h - 2, w * 2 + 4, h * 2 * eyelidTop + 2, TFT_BLACK);
  }
  if (eyelidBottom > 0) {
    sp.fillRect(x - w - 2, y + h - (h * 2 * eyelidBottom), w * 2 + 4, h * 2 * eyelidBottom + 2, TFT_BLACK);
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
  faceSprite.fillSprite(TFT_BLACK);
  int cx = SPRITE_W / 2; int cy = SPRITE_H / 2;
  float finalScale = smallMode ? 0.6 : scale;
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

  // Draw Eyes
  int eyeW = 12 * finalScale;
  int eyeH = 16 * finalScale;
  drawEye(faceSprite, drawX - eyeSp, eyeY, eyeW, eyeH, moodColor, blinkState, lookX, lookY, eyelidTop, eyelidBottom);
  drawEye(faceSprite, drawX + eyeSp, eyeY, eyeW, eyeH, moodColor, blinkState, lookX, lookY, eyelidTop, eyelidBottom);
  
  // Draw Mouth
  drawMouth(faceSprite, drawX, mouthY, mouthW, mouthH, moodColor, mouthType);

  // Update and draw particles
  updateAndDrawParticles(faceSprite);

  if (smallMode) {
    faceSprite.setTextColor(TFT_WHITE, TFT_BLACK); faceSprite.setTextDatum(MC_DATUM);
    faceSprite.setTextSize(4); faceSprite.drawString(currentLearningValue, 150, cy, 4); 
  }

  int shake = (dizzyActive && !isSleeping) ? random(-4, 4) : 0;
  faceSprite.pushSprite(75 + shake, (SCREEN_HEIGHT - SPRITE_H) / 2);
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

  breathScale += isSleeping ? (breathDir * 0.5) : breathDir;
  if (breathScale > 1.1 || breathScale < 0.9) breathDir *= -1;
  drawFace(breathScale, (currentAppMode == LEARNING_MODE));
  delay(20);
}
