#pragma once

#include <Arduino.h>
#include <TFT_eSPI.h>

#include "PetExpressions.h"

// Draws the animated playfield into a stack of off-screen strips and pushes each
// strip atomically.  This is the CYD-friendly version of a compositing band: a
// 259x240 RGB565 framebuffer would be one 124,800-byte allocation, which is
// above the ESP32's usual largest free block.  The renderer picks the fewest
// strips that all fit (2 x 62 KB when the heap is clean, more/smaller when it is
// fragmented) and falls back to direct panel drawing if none can be created.
//
// Sprites live in LittleFS (data/pet/*.png) as 8-bit indexed PNGs, are decoded
// on demand with PNGdec, and cached as one palette-indexed frame.  The cache is
// PET_W * PET_H bytes (38 KB) plus a 256-entry RGB565 lookup; a full RGB565
// cache would be 76 KB and does not fit in the largest free heap block once the
// display strips are allocated.  Compositing uses the magenta key (0xF81F).
// If the sprites or an allocation are unavailable the renderer degrades to
// direct panel drawing instead of going blank.
class PetRenderer {
 public:
  static constexpr int SCENE_X = 61;   // right of the 60 px sidebar
  static constexpr int SCENE_Y = 0;
  static constexpr int SCENE_W = 259;
  static constexpr int SCENE_H = 240;
  // The scene is composed in N stacked strips.  N is chosen at runtime: as few
  // as possible, but small enough that every strip allocation succeeds on a
  // fragmented heap (two 62 KB strips do not always fit, even with 240 KB free).
  static constexpr int MAX_STRIPS = 8;
  static constexpr int PET_W = 176;    // must match tools/prep_pet_sprites.py
  static constexpr int PET_H = 216;
  static constexpr int PET_X = (SCENE_W - PET_W) / 2;
  static constexpr int PET_Y = SCENE_H - PET_H - 2;

  bool begin(TFT_eSPI* tft);

  // Paint the background for one frame (clears both strips first).
  void beginFrame(uint32_t now, int backgroundIndex);

  // Fill the whole playfield (strips or panel) with one colour.  Used by
  // full-screen modes such as the race game that draw their own scene.
  void clearScene(uint16_t color);

  // Start-of-frame timestamp for modes that bypass beginFrame().
  void markFrameStart() { frameStartMs_ = millis(); }

  // Composite the pet and its contact shadow at a small animation offset.
  void drawPet(PetExpression expression, int dx, int dy);

  // Push both finished strips to the panel.
  void endFrame();

  bool ready() const { return ready_; }
  bool spritesReady() const { return assetsReady_; }
  bool stripped() const { return stripsOk_; }

  // Drawing helpers in SCENE coordinates (0,0 = top-left of the playfield).
  int sceneX() const { return stripsOk_ ? 0 : SCENE_X; }

  void fillCircle(int x, int y, int r, uint16_t color);
  void fillSmoothCircle(int x, int y, int r, uint16_t color);
  void fillEllipse(int x, int y, int rx, int ry, uint16_t color);
  void fillRect(int x, int y, int w, int h, uint16_t color);
  void fillRoundRect(int x, int y, int w, int h, int radius, uint16_t color);
  void fillTriangle(int x1, int y1, int x2, int y2, int x3, int y3,
                    uint16_t color);
  void drawFastHLine(int x, int y, int w, uint16_t color);
  void drawHeart(int x, int y, int size, uint16_t color);
  void drawText(const char* text, int x, int y, uint8_t size, uint16_t color,
                uint8_t font = 1);

  // Serial diagnostics: heap, allocation result, decode and frame timings.
  void logStatus() const;
  uint32_t lastFrameMs() const { return lastFrameMs_; }

 private:
  bool decode(PetExpression e);
  void blitPet(int dx, int dy);
  void blitPetDirect(int dx, int dy);
  void drawFallbackPet(int dx, int dy);

  TFT_eSPI* tft_ = nullptr;
  TFT_eSprite* strips_[MAX_STRIPS] = {};
  int stripCount_ = 0;              // chosen at runtime; 0 = unavailable
  int stripH_ = 0;                  // rows per strip
  bool stripsOk_ = false;
  bool ready_ = false;
  bool assetsReady_ = false;

  uint8_t* cache_ = nullptr;        // one decoded frame, PET_W * PET_H indices
  uint16_t key_ = 0;                // magenta key, from the decoded frame's corner
  PetExpression cached_ = PetExpression::Count;
  PetExpression failedFor_ = PetExpression::Count;
  uint32_t failedAt_ = 0;
  bool cachedOk_ = false;

  uint32_t lastFrameMs_ = 0;
  uint32_t frameStartMs_ = 0;
};
