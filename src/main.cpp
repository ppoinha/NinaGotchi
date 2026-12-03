#include <Arduino.h>
#include <LittleFS.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <esp_heap_caps.h>

#include "audio.h"
#include "graphics/AnimationManager.h"
#include "graphics/Background.h"
#include "graphics/PetRenderer.h"
#include "Arcade.h"

// --- HARDWARE PINS ---------------------------------------------------------
#define XPT2046_IRQ 36
#define XPT2046_MOSI 32
#define XPT2046_MISO 39
#define XPT2046_CLK 25
#define XPT2046_CS 33
#define TFT_BL 21

TFT_eSPI tft = TFT_eSPI();
SPIClass touchSPI = SPIClass(VSPI);
XPT2046_Touchscreen touch(XPT2046_CS, XPT2046_IRQ);

PetRenderer renderer;
AnimationManager anim;

#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 240

// --- SIDEBAR ---------------------------------------------------------------
static constexpr int SIDEBAR_W = 60;
static constexpr int SIDEBAR_BTN_COUNT = 5;
static constexpr int SIDEBAR_BTN_H = SCREEN_HEIGHT / SIDEBAR_BTN_COUNT;
static constexpr uint16_t C_ACCENT = 0xFC18;   // warm pink
static constexpr uint16_t C_PANEL = 0x18E3;
static constexpr uint16_t C_PANEL_DARK = 0x1082;
static constexpr uint16_t C_MUTED = 0x8410;

// --- MODES & TIMING --------------------------------------------------------
enum AppMode { PET_MODE, LEARNING_MODE, GAMES_MODE };
AppMode currentAppMode = PET_MODE;
AppMode modeBeforeGames = PET_MODE;

const uint32_t SLEEP_THRESHOLD = 300000;    // 5 min of no touch -> sleep
const uint32_t MOOD_INTERVAL = 10000;       // rotate the pet's idle expression
const uint32_t VALUE_INTERVAL = 3000;       // learning mode flashcard cadence
const uint32_t BACKGROUND_INTERVAL = 12000;
const uint32_t FRAME_MS = 50;               // 20 FPS preferred target
const int LEARNING_PET_SHIFT = -40;         // scene px lean in Learning Mode

uint32_t lastTouchTime = 0;
uint32_t lastMoodChange = 0;
uint32_t lastValueChange = 0;
uint32_t lastBackgroundChange = 0;
uint32_t animEndTime = 0;
uint32_t feedingStartTime = 0;

String currentLearningValue = "A";
int currentMood = 0;
int currentBackground = 0;
int cookieX = 0;
const int BACKGROUND_COUNT = 24;

bool isPetting = false;
bool isDizzy = false;
bool isFeeding = false;
bool isSleeping = false;
bool isHungry = false;

// Arcade input: refreshed on every touch poll so a tap between two render
// frames is still delivered to the games.
bool arcadeTouched = false;
bool arcadePressed = false;
bool arcadeReleased = false;
int arcadeX = 0;
int arcadeY = 0;
bool gameEntryHeld = false;  // the touch that opened the arcade must be released first
int lastSidebarBtn = -1;

// --- EXPRESSION MAPPING ----------------------------------------------------
// The 20-slot idle personality table maps the old random-mood counter onto the
// 16 original sticker expressions, so mood changes are now visible character
// acting rather than a recoloured circle.
//
// Slots 0-4 intentionally match the old face renderer's special cases
// (0 happy / 1 serious / 2 sad / 3 surprised / 4 glitchy) because the mood-3
// sound cue below is part of the original personality.
PetExpression moodExpression(int mood) {
  static const PetExpression kMoods[20] = {
      PetExpression::Happy,      PetExpression::Angry,
      PetExpression::Sad,        PetExpression::Shocked,
      PetExpression::Wink,       PetExpression::Cool,
      PetExpression::Peace,      PetExpression::Starstruck,
      PetExpression::Kiss,       PetExpression::Thinking,
      PetExpression::Bored,      PetExpression::Love,
      PetExpression::Excited,    PetExpression::KO,
      PetExpression::Wink,       PetExpression::Peace,
      PetExpression::Starstruck, PetExpression::Kiss,
      PetExpression::Thinking,   PetExpression::Cool,
  };
  return kMoods[mood % 20];
}

// Scene X of the pet's centre, including the Learning Mode lean.  Effects and
// the feeding cookie use this so they stay attached to the pet when it moves.
int petCenterX() {
  int x = PetRenderer::PET_X + PetRenderer::PET_W / 2;
  if (currentAppMode == LEARNING_MODE && !isSleeping) x += LEARNING_PET_SHIFT;
  return x;
}

// --- SIDEBAR DRAWING -------------------------------------------------------
void drawHeartShape(TFT_eSPI& g, int x, int y, int size, uint16_t color) {
  g.fillSmoothCircle(x - size / 2, y, size / 2, color);
  g.fillSmoothCircle(x + size / 2, y, size / 2, color);
  g.fillTriangle(x - size, y + size / 4, x + size, y + size / 4, x, y + size,
                 color);
}

// Little rear-view car used as the race button icon.
void drawCarIcon(TFT_eSPI& g, int cx, int cy, bool active) {
  const uint16_t body = active ? TFT_BLACK : 0x2D7F;
  const uint16_t roof = active ? TFT_BLACK : 0x1A5F;
  const uint16_t glass = active ? 0x4208 : 0x18E3;
  const uint16_t tire = TFT_BLACK;

  g.fillRect(cx - 12, cy + 4, 5, 6, tire);
  g.fillRect(cx + 7, cy + 4, 5, 6, tire);
  g.fillSmoothRoundRect(cx - 13, cy - 3, 26, 10, 3, body);
  g.fillSmoothRoundRect(cx - 9, cy - 11, 18, 10, 3, roof);
  g.fillSmoothRoundRect(cx - 7, cy - 9, 14, 5, 2, glass);
  g.fillRect(cx - 11, cy + 1, 4, 2, TFT_RED);
  g.fillRect(cx + 7, cy + 1, 4, 2, TFT_RED);
}

void drawSidebar(int activeBtn) {
  // Two subtle panels keep the dark column from looking flat.  Only redrawn
  // when the active button changes, so this never costs frame time.
  tft.fillRect(0, 0, SIDEBAR_W, 3 * SIDEBAR_BTN_H, C_PANEL);
  tft.fillRect(0, 3 * SIDEBAR_BTN_H, SIDEBAR_W,
               SCREEN_HEIGHT - 3 * SIDEBAR_BTN_H, C_PANEL_DARK);

  for (int i = 0; i < SIDEBAR_BTN_COUNT; i++) {
    const int y = i * SIDEBAR_BTN_H;
    const uint16_t bg = (i < 3) ? C_PANEL : C_PANEL_DARK;
    if (activeBtn == i + 1) {
      tft.fillSmoothRoundRect(5, y + 2, 50, 34, 11, C_ACCENT);
    } else {
      tft.drawSmoothRoundRect(5, y + 2, 11, 9, 50, 34, C_MUTED, bg);
    }
  }

  const uint16_t iconDark = TFT_BLACK;
  const uint16_t iconLight = TFT_WHITE;
  const int iconY = 18;  // offset inside each 48 px tile

  // 1. Pet / affection
  drawHeartShape(tft, 30, iconY, 8, activeBtn == 1 ? iconDark : TFT_RED);

  // 2. Feed
  {
    const int cy = SIDEBAR_BTN_H + iconY;
    tft.fillSmoothCircle(30, cy, 11, activeBtn == 2 ? iconDark : 0x9B24);
    tft.fillCircle(26, cy - 4, 2, activeBtn == 2 ? C_ACCENT : TFT_BLACK);
    tft.fillCircle(34, cy + 2, 2, activeBtn == 2 ? C_ACCENT : TFT_BLACK);
    tft.fillCircle(27, cy + 6, 2, activeBtn == 2 ? C_ACCENT : TFT_BLACK);
  }

  // 3. Shake
  {
    const int cy = 2 * SIDEBAR_BTN_H + iconY;
    const uint16_t c = activeBtn == 3 ? iconDark : iconLight;
    const uint16_t bg = C_PANEL;
    tft.drawSmoothArc(30, cy, 13, 11, 0, 270, c, bg);
    tft.drawSmoothArc(30, cy, 6, 4, 90, 360, c, bg);
    tft.drawFastHLine(30, cy - 12, 9, c);
  }

  // 4. Mode
  {
    const int cy = 3 * SIDEBAR_BTN_H + iconY;
    const uint16_t c = activeBtn == 4 ? iconDark : iconLight;
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(c);
    tft.setTextSize(2);
    tft.drawString(currentAppMode == LEARNING_MODE ? "X" : "1A", 30, cy);
  }

  // 5. Games
  drawCarIcon(tft, 30, 4 * SIDEBAR_BTN_H + iconY, activeBtn == 5);

  tft.setTextDatum(MC_DATUM);
  tft.setTextSize(1);
  const char* labels[5] = {"PET", "FEED", "SHAKE",
                           currentAppMode == LEARNING_MODE ? "PET" : "LEARN",
                           "GAMES"};
  for (int i = 0; i < SIDEBAR_BTN_COUNT; i++) {
    const int y = i * SIDEBAR_BTN_H;
    tft.setTextColor(activeBtn == i + 1 ? iconDark : 0xC618);
    tft.drawString(labels[i], 30, y + 41);
  }
  tft.setTextSize(1);
  tft.drawFastVLine(SIDEBAR_W, 0, SCREEN_HEIGHT, TFT_DARKGREY);
}

void setSidebar(int button) {
  if (lastSidebarBtn == button) return;
  lastSidebarBtn = button;
  drawSidebar(button);
}

// --- PARTICLES -------------------------------------------------------------
#define MAX_PARTICLES 20
struct Particle {
  float x, y;
  float vx, vy;
  float life;     // measured in "old 20 ms frames", so motion is paced by dt
  int maxLife;
  uint16_t color;
  int type;  // 0 heart, 1 sweat, 2 Zzz
  bool active;
};
Particle particles[MAX_PARTICLES];

void spawnParticle(float x, float y, int type, uint16_t color) {
  for (int i = 0; i < MAX_PARTICLES; i++) {
    if (particles[i].active) continue;

    Particle& p = particles[i];
    p.x = x;
    p.y = y;
    p.type = type;
    p.color = color;
    p.active = true;

    if (type == 0) {  // heart
      p.vx = random(-10, 11) / 10.0f;
      p.vy = random(-22, -8) / 10.0f;
      p.maxLife = random(34, 62);
    } else if (type == 1) {  // sweat
      p.vx = random(-4, 5) / 10.0f;
      p.vy = random(6, 15) / 10.0f;
      p.maxLife = random(20, 38);
    } else {  // sleep Z
      p.vx = random(4, 13) / 10.0f;
      p.vy = random(-14, -6) / 10.0f;
      p.maxLife = random(45, 85);
    }
    p.life = p.maxLife;
    break;
  }
}

// `pk` is elapsed time in units of the original 20 ms loop, so the particle
// constants (tuned when the app ran at ~50 FPS) keep their real-world speed at
// any frame rate.  At the preferred 20 FPS, pk is 2.5.
void updateAndDrawParticles(float pk) {
  for (int i = 0; i < MAX_PARTICLES; i++) {
    Particle& p = particles[i];
    if (!p.active) continue;

    p.x += p.vx * pk;
    p.y += p.vy * pk;
    p.vy += ((p.type == 0) ? -0.01f : 0.02f) * pk;
    p.life -= pk;
    if (p.life <= 0) {
      p.active = false;
      continue;
    }

    const float fade = p.life / p.maxLife;
    const int size = max(1, (int)(6 * fade));

    if (p.type == 0) {
      renderer.drawHeart((int)p.x, (int)p.y, size * 2, p.color);
    } else if (p.type == 1) {
      renderer.fillSmoothCircle((int)p.x, (int)p.y, size, TFT_CYAN);
      renderer.fillTriangle((int)p.x - size, (int)p.y, (int)p.x + size,
                            (int)p.y, (int)p.x, (int)p.y - size * 2, TFT_CYAN);
    } else {
      renderer.drawText("Z", (int)p.x, (int)p.y, size > 2 ? 2 : 1, TFT_WHITE);
    }
  }
}

// --- PET TEXT OVERLAYS -----------------------------------------------------
void drawOverlayText(const char* text, int x, int y, uint8_t size,
                     uint16_t color) {
  renderer.drawText(text, x + 1, y + 2, size, TFT_BLACK);
  renderer.drawText(text, x, y, size, color);
}

void drawLearningCard() {
  // The flashcard sits over the right column while the pet leans left.  Straddles
  // the strip seam, so it is drawn through the renderer's both-strip helpers.
  const int cx = 220;
  const int cy = 120;
  renderer.fillRoundRect(cx - 38, cy - 38, 76, 76, 16, 0xCE79);
  renderer.fillRoundRect(cx - 35, cy - 35, 70, 70, 14, 0xFFDE);
  renderer.fillRect(cx - 18, cy + 26, 36, 3, C_ACCENT);
  renderer.drawText(currentLearningValue.c_str(), cx, cy - 2,
                    currentLearningValue.length() > 1 ? 1 : 2, 0x6300, 4);
}

// --- LEARNING MODE AUDIO ---------------------------------------------------
void generateRandomValue() {
  if (random(0, 100) < 50) {
    currentLearningValue = String(random(0, 11));
  } else {
    currentLearningValue = String((char)random(65, 91));
  }

  String path = "/";
  if (currentLearningValue.length() == 1 &&
      isAlpha(currentLearningValue.charAt(0))) {
    path += String((char)tolower(currentLearningValue.charAt(0)));
  } else {
    path += currentLearningValue;
  }
  path += ".mp3";
  audio_play(path.c_str());
}

// --- FEEDING ---------------------------------------------------------------
void updateFeeding(uint32_t now) {
  if (!isFeeding) return;
  const uint32_t elapsed = now - feedingStartTime;
  const int mouthX = petCenterX();

  if (elapsed < 900) {
    cookieX = 6 + (int)((mouthX - 6) * (elapsed / 900.0f));
  } else {
    cookieX = mouthX;
  }

  // The original kept the chewing loop for at least five seconds; keep that
  // feel but let the real audio duration win as soon as it is longer.
  if (elapsed > 4500 && !audio_is_playing()) isFeeding = false;
  if (elapsed > 12000) isFeeding = false;  // safety if the player never reports
}

void drawFeeding(uint32_t now) {
  if (!isFeeding) return;
  const uint32_t elapsed = now - feedingStartTime;
  const int mouthX = petCenterX();
  const int mouthY = 138;

  if (elapsed < 1700) {
    int radius = 10;
    if (elapsed >= 900) {
      radius = 10 - (int)((elapsed - 900) * 8 / 800);
      if (radius < 2) radius = 2;
    }
    renderer.fillSmoothCircle(cookieX, mouthY - 6, radius, 0xFD20);
    if (radius > 4) {
      renderer.fillCircle(cookieX - radius / 3, mouthY - 6 - radius / 3, 2,
                          0x4208);
      renderer.fillCircle(cookieX + radius / 3, mouthY - 6 + radius / 3, 2,
                          0x4208);
    }
  } else {
    drawOverlayText("Yumm !", mouthX + 44, mouthY - 8, 2, TFT_WHITE);
  }
}

// --- TOUCH / GAME STATE ----------------------------------------------------
void leaveArcade(uint32_t now) {
  currentAppMode = (modeBeforeGames == GAMES_MODE) ? PET_MODE : modeBeforeGames;
  lastTouchTime = now;
  lastMoodChange = now;
  lastBackgroundChange = now;
  lastValueChange = now;
  arcadeTouched = false;
  arcadePressed = false;
  arcadeReleased = false;
  tft.fillRect(SIDEBAR_W, 0, SCREEN_WIDTH - SIDEBAR_W, SCREEN_HEIGHT,
               TFT_BLACK);
  setSidebar(0);
  Serial.println("[arcade] exit");
}

void handleGamesTouch(uint32_t now) {
  static bool wasTouching = false;

  if (touch.touched()) {
    if (isSleeping) isSleeping = false;
    lastTouchTime = now;

    TS_Point p = touch.getPoint();
    const int tx = map(p.x, 200, 3700, 0, SCREEN_WIDTH);
    const int ty = map(p.y, 240, 3800, 0, SCREEN_HEIGHT);

    arcadeTouched = false;

    if (tx < SIDEBAR_W) {
      if (ty >= 4 * SIDEBAR_BTN_H) {
        // The same press that opened the arcade must be released before the
        // button will close it again.
        if (!gameEntryHeld) {
          gameEntryHeld = true;  // suppress re-entry until this touch ends
          leaveArcade(now);
        }
      } else {
        setSidebar(5);
      }
    } else {
      arcadeX = tx - SIDEBAR_W;
      arcadeY = ty;
      arcadeTouched = true;
      // A fresh touch-down is a tap; only report it once per contact.
      if (!wasTouching) arcadePressed = true;
      setSidebar(5);
    }
    wasTouching = true;
  } else {
    if (wasTouching) arcadeReleased = true;
    wasTouching = false;
    gameEntryHeld = false;
    arcadeTouched = false;
    setSidebar(currentAppMode == GAMES_MODE ? 5 : 0);
  }
}

void handlePetTouch(uint32_t now) {
  static bool wasPetting = false;
  static bool wasDizzy = false;
  static bool wasFeeding = false;
  static bool modeHeld = false;

  if (!touch.touched()) {
    wasPetting = false;
    wasDizzy = false;
    wasFeeding = false;
    modeHeld = false;
    gameEntryHeld = false;
    setSidebar(0);
    return;
  }

  if (isSleeping) isSleeping = false;
  lastTouchTime = now;

  TS_Point p = touch.getPoint();
  const int tx = map(p.x, 200, 3700, 0, SCREEN_WIDTH);
  const int ty = map(p.y, 240, 3800, 0, SCREEN_HEIGHT);
  if (tx >= SIDEBAR_W) return;

  if (ty < SIDEBAR_BTN_H) {
    isPetting = true;
    isDizzy = false;
    animEndTime = now + 3000;
    if (!wasPetting) audio_play("/ailveunina.mp3");
    wasPetting = true;
    setSidebar(1);
  } else if (ty < 2 * SIDEBAR_BTN_H) {
    if (!isFeeding) {
      isFeeding = true;
      isHungry = false;
      isPetting = false;  // food is the stronger reaction
      isDizzy = false;
      cookieX = 6;
      feedingStartTime = now;
      if (!wasFeeding) audio_play("/yumtasty.mp3");
      wasFeeding = true;
    }
    setSidebar(2);
  } else if (ty < 3 * SIDEBAR_BTN_H) {
    isDizzy = true;
    isPetting = false;
    animEndTime = now + 3000;
    if (!wasDizzy) audio_play("/awishap.mp3");
    wasDizzy = true;
    setSidebar(3);
  } else if (ty < 4 * SIDEBAR_BTN_H) {
    if (!modeHeld) {
      modeHeld = true;
      currentAppMode =
          (currentAppMode == PET_MODE) ? LEARNING_MODE : PET_MODE;
      if (currentAppMode == LEARNING_MODE) {
        generateRandomValue();
        lastValueChange = now;
      }
      // Clear the old overlay immediately; the next frame repaints the
      // playfield, so nothing stale is left behind on the panel.
      tft.fillRect(SIDEBAR_W, 0, SCREEN_WIDTH - SIDEBAR_W, SCREEN_HEIGHT,
                   TFT_BLACK);
    }
    setSidebar(4);
  } else {
    if (!gameEntryHeld) {
      gameEntryHeld = true;
      modeBeforeGames = currentAppMode;
      currentAppMode = GAMES_MODE;
      isPetting = false;
      isDizzy = false;
      isFeeding = false;
      isSleeping = false;
      isHungry = false;
      arcadeTouched = false;
      arcadePressed = false;
      arcadeReleased = false;
      tft.fillRect(SIDEBAR_W, 0, SCREEN_WIDTH - SIDEBAR_W, SCREEN_HEIGHT,
                   TFT_BLACK);
      audio_stop();
      arcade::start(now);
      setSidebar(5);
      Serial.println("[arcade] start");
      return;  // the arcade branch of loop() takes over on the next pass
    }
    setSidebar(5);
  }
}

void handleTouch(uint32_t now) {
  if (currentAppMode == GAMES_MODE) {
    handleGamesTouch(now);
  } else {
    handlePetTouch(now);
  }
}

void updateReactions(uint32_t now) {
  if (now > animEndTime && !audio_is_playing()) {
    isPetting = false;
    isDizzy = false;
  }
}

void updateSleep(uint32_t now) {
  if (!isSleeping && (now - lastTouchTime > SLEEP_THRESHOLD)) {
    isSleeping = true;
    isPetting = false;
    isDizzy = false;
  }
}

void updateMood(uint32_t now) {
  if (isSleeping || currentAppMode != PET_MODE || isPetting || isDizzy ||
      isFeeding || audio_is_playing()) {
    return;
  }
  if (now - lastMoodChange < MOOD_INTERVAL) return;

  // 10% chance to ask for food instead of a normal personality change.  While
  // hungry the interval keeps ticking, exactly like the original loop, so a
  // freshly fed pet does not immediately change mood again.
  static int lastMoodForSound = -1;
  if (!isHungry) {
    if (random(0, 100) < 10) {
      isHungry = true;
    } else {
      int next = random(0, 20);
      if (next == currentMood) next = (next + 1) % 20;
      currentMood = next;
    }
  }
  lastMoodChange = now;

  if (currentMood == 3 && lastMoodForSound != 3 && !isHungry) {
    audio_play("/onorain.mp3");
  }
  lastMoodForSound = currentMood;
}

void updateLearning(uint32_t now) {
  if (currentAppMode != LEARNING_MODE || isSleeping) return;
  if (now - lastValueChange > VALUE_INTERVAL) {
    generateRandomValue();
    lastValueChange = now;
  }
}

void updateBackground(uint32_t now) {
  if (now - lastBackgroundChange < BACKGROUND_INTERVAL) return;
  // Never repeat the current scene: a new backdrop should feel like a cut.
  currentBackground = (currentBackground + random(1, BACKGROUND_COUNT)) %
                      BACKGROUND_COUNT;
  lastBackgroundChange = now;
}

// Frame-rate and heap telemetry, shared by the pet and race branches.
void logFrameStats(uint32_t now) {
  static uint32_t fpsStart = 0;
  static uint32_t fpsFrames = 0;
  static uint32_t lastStats = 0;
  if (fpsStart == 0) {
    fpsStart = now;
    lastStats = now;
  }
  ++fpsFrames;
  if (now - fpsStart >= 5000) {
    const float fps = fpsFrames * 1000.0f / (now - fpsStart);
    Serial.printf("[loop] %.1f fps  frame=%ums  heap8=%u max8=%u\n", fps,
                  (unsigned)renderer.lastFrameMs(),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    fpsStart = now;
    fpsFrames = 0;
  }
  if (now - lastStats >= 30000) {
    renderer.logStatus();
    lastStats = now;
  }
}

// --- SETUP / LOOP ----------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(50);
  Serial.println("\n[boot] NinaGotchi sprite build");

  randomSeed(esp_random());

  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  tft.init();
  tft.setRotation(1);
  tft.invertDisplay(true);
  tft.fillScreen(TFT_BLACK);

  touchSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
  touch.begin(touchSPI);
  touch.setRotation(1);

  // Reserve the large graphics buffers before the audio task and its strings
  // fragment the heap; both strips and the pet cache need contiguous blocks.
  LittleFS.begin(false);
  renderer.begin(&tft);
  anim.begin(millis());

  audio_begin();
  audio_play_once("/henina.mp3");

  drawSidebar(0);
  lastSidebarBtn = 0;

  const uint32_t now = millis();
  lastTouchTime = now;
  lastMoodChange = now;
  lastValueChange = now;
  lastBackgroundChange = now;
  currentBackground = random(0, BACKGROUND_COUNT);
  currentMood = random(0, 20);
}

void loop() {
  static uint32_t lastFrame = 0;

  const uint32_t now = millis();
  audio_loop();

  // Poll input every pass so touch stays responsive even while the renderer is
  // waiting for the next 20 FPS slot.  No long blocking delay anywhere.
  handleTouch(now);

  if (now - lastFrame < FRAME_MS) {
    delay(2);
    return;
  }

  // Elapsed time in units of the original 20 ms loop, used to keep particle
  // motion and emission rate independent of the achieved frame rate.
  float pk = (lastFrame == 0) ? 2.5f : (now - lastFrame) / 20.0f;
  if (pk < 0.5f) pk = 0.5f;
  if (pk > 6.0f) pk = 6.0f;
  lastFrame = now;

  if (currentAppMode == GAMES_MODE) {
    arcade::Input in;
    in.touched = arcadeTouched;
    in.pressed = arcadePressed;
    in.released = arcadeReleased;
    in.x = arcadeX;
    in.y = arcadeY;

    renderer.markFrameStart();
    arcade::update(now, renderer, in);
    arcadePressed = false;
    arcadeReleased = false;
    renderer.endFrame();
    logFrameStats(now);
    return;
  }

  updateReactions(now);
  updateSleep(now);
  updateFeeding(now);
  updateMood(now);
  updateLearning(now);
  updateBackground(now);

  // ---- Decide what the pet is doing -------------------------------------
  PetExpression base = moodExpression(currentMood);
  PetMotion motion = PetMotion::Idle;
  bool allowBlink = true;

  if (isSleeping) {
    base = PetExpression::Sleepy;
    motion = PetMotion::Sleep;
    allowBlink = false;
  } else if (isDizzy) {
    base = PetExpression::Dizzy;
    motion = PetMotion::Shake;
    allowBlink = false;
  } else if (isPetting) {
    base = PetExpression::Love;
    motion = PetMotion::Happy;
    allowBlink = false;
  } else if (isFeeding) {
    const uint32_t elapsed = now - feedingStartTime;
    if (elapsed < 1000) {
      base = PetExpression::Excited;
    } else {
      base = ((now / 350) % 2) ? PetExpression::Kiss : PetExpression::Happy;
    }
    motion = PetMotion::Eat;
    allowBlink = false;
  } else if (isHungry) {
    base = PetExpression::Sad;
    motion = PetMotion::Idle;
    allowBlink = false;
  } else if (currentAppMode == LEARNING_MODE) {
    base = PetExpression::Thinking;
  }

  const PetExpression expression = anim.expression(now, base, allowBlink);
  MotionOffset offset = anim.motion(now, motion);

  // Learning mode moves the pet left so the flashcard owns the right column.
  // The pet art has a transparent margin, and the blitter clips horizontally,
  // so the idle sway can safely cross the scene edge by a pixel or two.
  if (currentAppMode == LEARNING_MODE && !isSleeping)
    offset.dx += LEARNING_PET_SHIFT;

  // ---- Compose one flicker-free frame ------------------------------------
  renderer.beginFrame(now, currentBackground);
  renderer.drawPet(expression, offset.dx, offset.dy);

  const int sleepChance = min(95, (int)(4 * pk));
  const int heartChance = min(95, (int)(22 * pk));
  const int sweatChance = min(95, (int)(16 * pk));
  const int petX = petCenterX();
  if (isSleeping) {
    if (random(0, 100) < sleepChance) {
      spawnParticle(petX + PetRenderer::PET_W / 2 - 26, 50, 2, TFT_WHITE);
    }
  } else if (isPetting) {
    if (random(0, 100) < heartChance) {
      spawnParticle(petX + random(-34, 35), 92 + random(-26, 26), 0, C_ACCENT);
    }
  } else if (isDizzy) {
    if (random(0, 100) < sweatChance) {
      spawnParticle(petX + random(-52, 53), 76, 1, TFT_CYAN);
    }
  }

  updateAndDrawParticles(pk);

  if (isHungry) drawOverlayText("Hungry...", petX, 46, 2, TFT_WHITE);
  if (isDizzy) {
    const int rise = (int)((now - (animEndTime - 3000)) / 28);
    drawOverlayText("Aghhhh !!!", petX, 58 - min(rise, 34), 2,
                    rise < 18 ? TFT_WHITE : 0xC618);
  }
  drawFeeding(now);
  if (currentAppMode == LEARNING_MODE && !isSleeping) drawLearningCard();

  renderer.endFrame();
  logFrameStats(now);
}
