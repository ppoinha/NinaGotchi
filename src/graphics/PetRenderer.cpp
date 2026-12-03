#include "PetRenderer.h"

#include <LittleFS.h>
#include <PNGdec.h>
#include <math.h>

#include "Background.h"

namespace {

PNG s_png;
uint8_t* s_cache = nullptr;   // palette indices, one byte per pixel
int s_cacheW = 0;
int s_decodedRows = 0;
uint16_t s_palette[256];      // RGB565 lookup for the current frame
uint16_t s_ground = 0x4D69;   // current scene ground colour (contact shadow)

// Reserved at compile time, not on the heap.  Once the two display strips and
// the frame cache are allocated, the largest free block can be too fragmented
// for even a 16 KB request, which is exactly what broke the sprite decode on
// hardware.  A static buffer makes decoding independent of heap state; the
// cost is ~17 KB of DRAM (still well under a third of the chip).
uint8_t s_fileBuf[PetRenderer::FILE_BUF_BYTES];

// PNGdec's callback is a plain C function.  Our sprites are 8-bit indexed PNGs,
// so pPixels already holds one palette index per pixel.  Copying indices keeps
// the cache at 38 KB instead of 76 KB for RGB565, which is what makes the frame
// fit alongside the two display strips on a PSRAM-less ESP32.  The palette is
// converted to RGB565 once per frame on the first row.
int pngDraw(PNGDRAW* pDraw) {
  if (pDraw->y == 0) {
    Serial.printf("[render] png type=%d bpp=%d w=%d pal=%p alpha=%d\n",
                  pDraw->iPixelType, pDraw->iBpp, pDraw->iWidth,
                  (void*)pDraw->pPalette, pDraw->iHasAlpha);
  }
  if (pDraw->iPixelType != PNG_PIXEL_INDEXED || pDraw->iBpp != 8) return 0;
  if (pDraw->iWidth > PetRenderer::PET_W) return 0;
  if (pDraw->y < 0 || pDraw->y >= PetRenderer::PET_H) return 1;

  if (pDraw->y == 0 && pDraw->pPalette) {
    const uint8_t* pal = pDraw->pPalette;
    for (int i = 0; i < 256; i++) {
      const uint8_t r = pal[i * 3 + 0];
      const uint8_t g = pal[i * 3 + 1];
      const uint8_t b = pal[i * 3 + 2];
      s_palette[i] = (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) |
                                (b >> 3));
    }
  }

  const int w = (pDraw->iWidth < s_cacheW) ? pDraw->iWidth : s_cacheW;
  memcpy(&s_cache[pDraw->y * s_cacheW], pDraw->pPixels, w);
  ++s_decodedRows;
  return 1;
}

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

}  // namespace

bool PetRenderer::begin(TFT_eSPI* tft) {
  tft_ = tft;

  // The PNG read buffer is statically reserved (s_fileBuf) so decoding never
  // depends on heap fragmentation.
  fileBuf_ = s_fileBuf;

  // Two smaller allocations are far more reliable than one 124.8 KB block.
  // Start with the fewest strips and fall back to smaller ones if the heap is
  // too fragmented for all of them: on a real CYD two 62 KB strips failed even
  // with 244 KB free because no second >=62 KB block remained.  Total buffer
  // memory is the same for every count.
  for (int count = 2; count <= MAX_STRIPS; count++) {
    if (SCENE_H % count != 0) continue;
    const int h = SCENE_H / count;
    bool ok = true;
    for (int i = 0; i < count; i++) {
      strips_[i] = new TFT_eSprite(tft_);
      if (!strips_[i]) {
        ok = false;
        break;
      }
      strips_[i]->setColorDepth(16);
      if (strips_[i]->createSprite(SCENE_W, h) == nullptr) {
        Serial.printf(
            "[render] strip %d/%d (%dx%d) failed: heap=%u maxAlloc=%u\n",
            i + 1, count, SCENE_W, h, (unsigned)ESP.getFreeHeap(),
            (unsigned)ESP.getMaxAllocHeap());
        ok = false;
        break;
      }
    }
    if (ok) {
      stripCount_ = count;
      stripH_ = h;
      break;
    }
    for (int i = 0; i < count; i++) {
      if (strips_[i]) {
        strips_[i]->deleteSprite();
        delete strips_[i];
        strips_[i] = nullptr;
      }
    }
  }
  stripsOk_ = stripCount_ > 0;

  // One palette-indexed frame: 38 KB instead of 76 KB for RGB565.  Even after
  // the two 62 KB strips, the largest free block is ~69 KB, which fits this.
  cache_ = (uint8_t*)malloc((size_t)PET_W * PET_H);
  if (!cache_) {
    Serial.printf("[render] pet frame cache allocation failed (%u bytes)\n",
                  (unsigned)(PET_W * PET_H));
  }

  // The filesystem is normally mounted by setup(); mounting again is harmless
  // and keeps the renderer usable in isolation.
  if (!LittleFS.begin(false)) {
    Serial.println("[render] LittleFS mount failed (no filesystem image?)");
  }
  assetsReady_ = LittleFS.exists("/pet/happy.png");
  if (assetsReady_) {
    auto f = LittleFS.open("/pet/happy.png", "r");
    Serial.printf("[render] /pet/happy.png present (%u bytes)\n",
                  f ? (unsigned)f.size() : 0u);
    if (f) f.close();
  } else {
    Serial.printf("[render] /pet/happy.png missing (/pet exists=%d): flash the"
                  " filesystem with 'pio run -e esp32dev -t uploadfs'\n",
                  (int)LittleFS.exists("/pet"));
  }

  int missing = 0;
  for (int i = 0; i < (int)PetExpression::Count; i++) {
    char p[32];
    snprintf(p, sizeof(p), "/pet/%s.png",
             petExpressionName((PetExpression)i));
    if (!LittleFS.exists(p)) {
      Serial.printf("[render] missing %s\n", p);
      ++missing;
    }
  }
  Serial.printf("[render] sprite files %d/%d present\n",
                (int)PetExpression::Count - missing,
                (int)PetExpression::Count);

  ready_ = true;
  Serial.printf("[render] strips=%s (%dx%d rows) cache=%s assets=%s heap=%u maxAlloc=%u\n",
                stripsOk_ ? "ok" : "FAIL", stripCount_, stripH_,
                cache_ ? "ok" : "FAIL", assetsReady_ ? "ok" : "FAIL",
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
  return ready_;
}

bool PetRenderer::decode(PetExpression e) {
  if (!cache_ || !assetsReady_) return false;

  char path[32];
  snprintf(path, sizeof(path), "/pet/%s.png", petExpressionName(e));

  auto f = LittleFS.open(path, "r");
  if (!f) {
    Serial.printf("[render] cannot open %s\n", path);
    failedFor_ = e;
    failedAt_ = millis();
    return false;
  }
  const size_t size = f.size();
  if (size == 0 || size > 200000) {
    Serial.printf("[render] invalid size %s (%u)\n", path, (unsigned)size);
    f.close();
    failedFor_ = e;
    failedAt_ = millis();
    return false;
  }

  // Prefer the reusable buffer; only fall back to a one-off allocation for a
  // file larger than any current sprite.
  bool ownedBuf = false;
  uint8_t* buf = nullptr;
  if (fileBuf_ && size <= FILE_BUF_BYTES) {
    buf = fileBuf_;
  } else {
    buf = (uint8_t*)malloc(size);
    ownedBuf = true;
  }
  if (!buf) {
    Serial.printf("[render] no buffer %s (%u bytes) heap=%u maxAlloc=%u\n",
                  path, (unsigned)size, (unsigned)ESP.getFreeHeap(),
                  (unsigned)ESP.getMaxAllocHeap());
    f.close();
    failedFor_ = e;
    failedAt_ = millis();
    return false;
  }
  f.read(buf, size);
  f.close();

  // Zero the cache so a short/corrupt frame cannot leave stale indices below
  // the decoded rows; the row counter rejects partial decodes outright.
  memset(cache_, 0, (size_t)PET_W * PET_H);
  s_decodedRows = 0;

  s_cache = cache_;
  s_cacheW = PET_W;
  bool ok = false;
  int openRc = s_png.openRAM(buf, size, pngDraw);
  if (openRc == PNG_SUCCESS) {
    const int decodeRc = s_png.decode(nullptr, 0);
    ok = (decodeRc == PNG_SUCCESS && s_decodedRows >= PET_H);
    s_png.close();
    if (ok) {
      // Corner pixel is the magenta key; look it up through the palette.
      key_ = s_palette[cache_[0]];
      int opaque = 0;
      for (int i = 0; i < PET_W * PET_H; i++) {
        if (s_palette[cache_[i]] != key_) ++opaque;
      }
      Serial.printf("[render] decoded %s rows=%d idx0=%u key=%04X opaque=%d heap=%u\n",
                    petExpressionName(e), s_decodedRows, cache_[0], key_,
                    opaque, (unsigned)ESP.getFreeHeap());
      if (opaque == 0) {
        Serial.println("[render] ERROR: frame is fully transparent");
      }
    } else {
      Serial.printf("[render] decode failed: %s (%u bytes, rc=%d, rows=%d, heap=%u)\n",
                    path, (unsigned)size, decodeRc, s_decodedRows,
                    (unsigned)ESP.getFreeHeap());
    }
  } else {
    Serial.printf("[render] openRAM failed: %s (%u bytes, rc=%d, heap=%u)\n", path,
                  (unsigned)size, openRc, (unsigned)ESP.getFreeHeap());
  }
  // The reusable buffer must outlive blitPet(); only free a one-off overflow
  // buffer.  Freeing fileBuf_ here would leave a dangling pointer and corrupt
  // the heap on the next decode.
  if (ownedBuf) free(buf);

  if (ok) {
    cached_ = e;
    cachedOk_ = true;
    failedFor_ = PetExpression::Count;
  } else {
    // The cache was zeroed for this attempt, so it no longer holds a usable
    // frame: drop it instead of blitting zeros with a stale palette.
    cachedOk_ = false;
    failedFor_ = e;
    failedAt_ = millis();
  }
  return ok;
}

void PetRenderer::beginFrame(uint32_t now, int backgroundIndex) {
  frameStartMs_ = millis();
  s_ground = scene::groundColor(backgroundIndex);
  if (stripsOk_) {
    for (int i = 0; i < stripCount_; i++) {
      scene::draw(*strips_[i], backgroundIndex, now, 0, -i * stripH_);
    }
  } else if (tft_) {
    scene::draw(*tft_, backgroundIndex, now, SCENE_X, 0);
  }
}

void PetRenderer::drawPet(PetExpression expression, int dx, int dy) {
  // Retry a failed sprite occasionally (a transient allocation failure should
  // heal), but never once per frame: that floods the serial log and wastes the
  // loop budget while the player sees the fallback pet.
  const bool retryDue =
      failedFor_ == expression && millis() - failedAt_ > 10000;
  if (cached_ != expression && (failedFor_ != expression || retryDue)) {
    decode(expression);
  }

  if (cachedOk_) {
    if (stripsOk_) {
      blitPet(dx, dy);
    } else {
      blitPetDirect(dx, dy);
    }
  } else {
    static PetExpression lastFallback = PetExpression::Count;
    if (lastFallback != expression) {
      Serial.printf("[render] fallback pet for %s\n",
                    petExpressionName(expression));
      lastFallback = expression;
    }
    drawFallbackPet(dx, dy);
  }
}

void PetRenderer::blitPet(int dx, int dy) {
  const int px = PET_X + dx;
  const int py = PET_Y + dy;

  // Clip instead of bailing out: the learning-mode shift plus idle sway can
  // legitimately put the canvas a pixel or two past the scene edge, and the
  // transparent margin means clipping is invisible.
  const int x0 = max(0, -px);
  const int x1 = min(PET_W, SCENE_W - px);
  if (x0 >= x1) return;

  int written = 0;
  for (int s = 0; s < stripCount_; s++) {
    const int top = s * stripH_;
    const int y0 = max(py, max(top, 0));
    const int y1 = min(py + PET_H, min(top + stripH_, SCENE_H));
    if (y1 <= y0) continue;

    // Shadow first, so it sits under the feet but over the background.  It
    // stays on the ground while the body bobs or hops above it.
    if (s == stripCount_ - 1) {
      const int sx = px + PET_W / 2;
      const int sy = PET_Y + PET_H - 6;
      TFT_eSprite& g = *strips_[s];
      const int ly = sy - top;
      g.fillEllipse(sx, ly, 50, 9, blend565(s_ground, 0x0000, 0.12f));
      g.fillEllipse(sx, ly, 38, 7, blend565(s_ground, 0x0000, 0.20f));
      g.fillEllipse(sx, ly, 26, 5, blend565(s_ground, 0x0000, 0.30f));
    }

    TFT_eSprite& g = *strips_[s];
    uint16_t* dst = (uint16_t*)g.getPointer();
    if (!dst) continue;

    for (int sy = y0; sy < y1; sy++) {
      const uint8_t* src = &cache_[(sy - py) * PET_W + x0];
      uint16_t* row = &dst[(sy - top) * SCENE_W + px + x0];
      for (int x = 0; x < x1 - x0; x++) {
        const uint16_t p = s_palette[src[x]];
        if (p == key_) continue;
        row[x] = (uint16_t)((p << 8) | (p >> 8));
        ++written;
      }
    }
  }

  static bool loggedBlit = false;
  if (!loggedBlit) {
    Serial.printf("[render] blit px=%d py=%d wrote=%d key=%04X\n", px, py,
                  written, key_);
    loggedBlit = true;
  }
}

void PetRenderer::blitPetDirect(int dx, int dy) {
  if (!tft_) return;
  const int px = SCENE_X + PET_X + dx;
  const int py = PET_Y + dy;
  const int groundY = PET_Y + PET_H - 6;
  tft_->fillEllipse(px + PET_W / 2, groundY, 50, 9,
                    blend565(s_ground, 0x0000, 0.12f));
  tft_->fillEllipse(px + PET_W / 2, groundY, 38, 7,
                    blend565(s_ground, 0x0000, 0.20f));

  // Direct mode has no framebuffer, so expand one indexed row at a time.  It is
  // slower than the strip path but only used when the strips failed to allocate.
  uint16_t row[PET_W];
  const bool sw = tft_->getSwapBytes();
  tft_->setSwapBytes(true);
  for (int y = 0; y < PET_H; y++) {
    const uint8_t* src = &cache_[y * PET_W];
    for (int x = 0; x < PET_W; x++) row[x] = s_palette[src[x]];
    tft_->pushImage(px, py + y, PET_W, 1, row, key_);
  }
  tft_->setSwapBytes(sw);
}

void PetRenderer::drawFallbackPet(int dx, int dy) {
  // Visible fallback if the LittleFS sprites are missing: a tiny round friend,
  // not a blank playfield.  It uses the same scene-coordinate helpers.
  const int cx = PET_X + PET_W / 2 + dx;
  const int cy = PET_Y + PET_H / 2 + dy;
  fillSmoothCircle(cx, cy, 70, 0xFD20);
  fillSmoothCircle(cx, cy + 20, 55, 0xFFEB);
  fillSmoothCircle(cx - 26, cy - 12, 9, 0xFFFF);
  fillSmoothCircle(cx + 26, cy - 12, 9, 0xFFFF);
  fillSmoothCircle(cx - 26, cy - 12, 5, 0x0000);
  fillSmoothCircle(cx + 26, cy - 12, 5, 0x0000);
  fillRoundRect(cx - 12, cy + 22, 24, 6, 3, 0x0000);
}

void PetRenderer::endFrame() {
  if (stripsOk_) {
    for (int s = 0; s < stripCount_; s++) {
      strips_[s]->pushSprite(SCENE_X, SCENE_Y + s * stripH_);
    }
  }
  lastFrameMs_ = millis() - frameStartMs_;
}

// Every overlay primitive is issued to ALL strips.  Each sprite clips whatever
// falls outside its row window, so an object straddling a seam is simply painted
// in pieces instead of being cut in half by a single-target choice.
#define FOR_EACH_STRIP(BODY)                     \
  do {                                           \
    if (stripsOk_) {                             \
      for (int s_ = 0; s_ < stripCount_; s_++) { \
        TFT_eSPI* g_ = strips_[s_];              \
        const int oy_ = s_ * stripH_;            \
        (void)oy_;                               \
        BODY;                                    \
      }                                          \
    } else if (tft_) {                           \
      TFT_eSPI* g_ = tft_;                       \
      const int oy_ = 0;                         \
      (void)oy_;                                 \
      BODY;                                      \
    }                                            \
  } while (0)

void PetRenderer::fillCircle(int x, int y, int r, uint16_t color) {
  FOR_EACH_STRIP(g_->fillCircle(x + sceneX(), y - oy_, r, color));
}

void PetRenderer::fillSmoothCircle(int x, int y, int r, uint16_t color) {
  FOR_EACH_STRIP(g_->fillSmoothCircle(x + sceneX(), y - oy_, r, color));
}

void PetRenderer::fillRect(int x, int y, int w, int h, uint16_t color) {
  FOR_EACH_STRIP(g_->fillRect(x + sceneX(), y - oy_, w, h, color));
}

void PetRenderer::fillRoundRect(int x, int y, int w, int h, int radius,
                                uint16_t color) {
  FOR_EACH_STRIP(
      g_->fillSmoothRoundRect(x + sceneX(), y - oy_, w, h, radius, color));
}

void PetRenderer::drawFastHLine(int x, int y, int w, uint16_t color) {
  FOR_EACH_STRIP(g_->drawFastHLine(x + sceneX(), y - oy_, w, color));
}

void PetRenderer::fillTriangle(int x1, int y1, int x2, int y2, int x3, int y3,
                               uint16_t color) {
  FOR_EACH_STRIP(g_->fillTriangle(x1 + sceneX(), y1 - oy_, x2 + sceneX(),
                                  y2 - oy_, x3 + sceneX(), y3 - oy_, color));
}

void PetRenderer::drawHeart(int x, int y, int size, uint16_t color) {
  FOR_EACH_STRIP({
    const int px_ = x + sceneX();
    const int ly_ = y - oy_;
    g_->fillSmoothCircle(px_ - size / 2, ly_, size / 2, color);
    g_->fillSmoothCircle(px_ + size / 2, ly_, size / 2, color);
    g_->fillTriangle(px_ - size, ly_ + size / 4, px_ + size, ly_ + size / 4,
                     px_, ly_ + size, color);
  });
}

void PetRenderer::drawText(const char* text, int x, int y, uint8_t size,
                           uint16_t color, uint8_t font) {
  FOR_EACH_STRIP({
    g_->setTextDatum(MC_DATUM);
    g_->setTextColor(color);
    g_->setTextFont(font);
    g_->setTextSize(size);
    g_->drawString(text, x + sceneX(), y - oy_);
    g_->setTextFont(1);
    g_->setTextSize(1);
  });
}

void PetRenderer::logStatus() const {
  Serial.printf("[render] heap=%u maxAlloc=%u strips=%s(%dx%d) assets=%s frame=%ums\n",
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap(),
                stripsOk_ ? "ok" : "FAIL", stripCount_, stripH_,
                assetsReady_ ? "ok" : "FAIL", (unsigned)lastFrameMs_);
}
