#include "Match3Game.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "HighScores.h"

namespace match3 {
namespace {

// ---- Geometry -------------------------------------------------------------
constexpr int W = PetRenderer::SCENE_W;
constexpr int H = PetRenderer::SCENE_H;
constexpr int TOP = 24;  // HUD bar
constexpr int COLS = 8;
constexpr int ROWS = 8;
constexpr int CELL = 24;
constexpr int GRID_W = COLS * CELL;
constexpr int GRID_H = ROWS * CELL;
constexpr int GRID_X = (W - GRID_W) / 2;
constexpr int GRID_Y = 30;
constexpr uint8_t EMPTY = 255;
constexpr uint32_t CLEAR_MS = 160;
constexpr uint32_t INVALID_MS = 180;

// ---- Palette (RGB565) -----------------------------------------------------
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t C_BG = rgb565(20, 14, 30);
constexpr uint16_t C_BG2 = rgb565(30, 20, 44);
constexpr uint16_t C_PANEL = rgb565(12, 10, 20);
constexpr uint16_t C_CELL = rgb565(34, 26, 48);
constexpr uint16_t C_CELL2 = rgb565(44, 34, 60);
constexpr uint16_t C_HUD = rgb565(8, 8, 18);
constexpr uint16_t C_HUD_LINE = rgb565(72, 62, 100);
constexpr uint16_t C_TEXT = TFT_WHITE;
constexpr uint16_t C_MUTED = rgb565(164, 152, 186);
constexpr uint16_t C_ACCENT = rgb565(255, 96, 148);
constexpr uint16_t C_GOLD = rgb565(255, 214, 90);
constexpr uint16_t C_SHADOW = rgb565(4, 4, 10);
constexpr uint16_t C_SEL = TFT_WHITE;
constexpr uint16_t C_BAD = rgb565(255, 90, 90);

constexpr uint16_t GEM[6] = {
    rgb565(236, 70, 92),   rgb565(246, 150, 58),  rgb565(248, 214, 76),
    rgb565(84, 206, 120),  rgb565(72, 160, 240),  rgb565(178, 108, 236),
};
constexpr uint16_t GEM_HI[6] = {
    rgb565(255, 170, 182), rgb565(255, 212, 154), rgb565(255, 246, 178),
    rgb565(188, 250, 202), rgb565(180, 216, 255), rgb565(226, 188, 255),
};
constexpr uint16_t GEM_LO[6] = {
    rgb565(154, 34, 54),   rgb565(164, 84, 24),   rgb565(166, 130, 24),
    rgb565(36, 122, 62),   rgb565(28, 86, 152),   rgb565(102, 52, 160),
};

// ---- State ----------------------------------------------------------------
enum class Phase { Idle, Clear };
Phase phase_ = Phase::Idle;

uint8_t board_[ROWS * COLS];
bool clearMask_[ROWS * COLS];
int sel_ = -1;
int combo_ = 1;
uint32_t score_ = 0;
uint32_t best_ = 0;
uint32_t phaseAt_ = 0;
uint32_t invalidAt_ = 0;
int invalidA_ = -1;
int invalidB_ = -1;

// ---- Small helpers --------------------------------------------------------
int textWidth(const char* s, uint8_t size) {
  return (int)strlen(s) * 6 * size;
}

void textLeft(PetRenderer& r, const char* s, int x, int y, uint8_t size,
              uint16_t color) {
  r.drawText(s, x + textWidth(s, size) / 2, y, size, color);
}

int cellX(int c) { return GRID_X + c * CELL; }
int cellY(int r) { return GRID_Y + r * CELL; }

int cellAt(int x, int y) {
  if (x < GRID_X || x >= GRID_X + GRID_W) return -1;
  if (y < GRID_Y || y >= GRID_Y + GRID_H) return -1;
  return ((y - GRID_Y) / CELL) * COLS + (x - GRID_X) / CELL;
}

bool adjacent(int a, int b) {
  const int ra = a / COLS, ca = a % COLS;
  const int rb = b / COLS, cb = b % COLS;
  return abs(ra - rb) + abs(ca - cb) == 1;
}

void swapCells(int a, int b) {
  const uint8_t t = board_[a];
  board_[a] = board_[b];
  board_[b] = t;
}

int countMask() {
  int n = 0;
  for (int i = 0; i < ROWS * COLS; i++) {
    if (clearMask_[i]) ++n;
  }
  return n;
}

// ---- Match logic ----------------------------------------------------------
bool findMatches(bool out[ROWS * COLS]) {
  memset(out, 0, sizeof(bool) * ROWS * COLS);
  bool any = false;

  for (int r = 0; r < ROWS; r++) {
    int c = 0;
    while (c < COLS) {
      const uint8_t v = board_[r * COLS + c];
      if (v == EMPTY) {
        ++c;
        continue;
      }
      int e = c + 1;
      while (e < COLS && board_[r * COLS + e] == v) ++e;
      if (e - c >= 3) {
        for (int k = c; k < e; k++) out[r * COLS + k] = true;
        any = true;
      }
      c = e;
    }
  }

  for (int c = 0; c < COLS; c++) {
    int r = 0;
    while (r < ROWS) {
      const uint8_t v = board_[r * COLS + c];
      if (v == EMPTY) {
        ++r;
        continue;
      }
      int e = r + 1;
      while (e < ROWS && board_[e * COLS + c] == v) ++e;
      if (e - r >= 3) {
        for (int k = r; k < e; k++) out[k * COLS + c] = true;
        any = true;
      }
      r = e;
    }
  }
  return any;
}

void fillNoMatch() {
  for (int r = 0; r < ROWS; r++) {
    for (int c = 0; c < COLS; c++) {
      uint8_t v;
      int guard = 0;
      do {
        v = (uint8_t)random(0, 6);
        ++guard;
      } while (guard < 24 &&
               ((c >= 2 && board_[r * COLS + c - 1] == v &&
                 board_[r * COLS + c - 2] == v) ||
                (r >= 2 && board_[(r - 1) * COLS + c] == v &&
                 board_[(r - 2) * COLS + c] == v)));
      board_[r * COLS + c] = v;
    }
  }
}

bool hasMove() {
  bool tmp[ROWS * COLS];
  for (int r = 0; r < ROWS; r++) {
    for (int c = 0; c < COLS; c++) {
      const int a = r * COLS + c;
      if (c + 1 < COLS) {
        swapCells(a, a + 1);
        const bool ok = findMatches(tmp);
        swapCells(a, a + 1);
        if (ok) return true;
      }
      if (r + 1 < ROWS) {
        swapCells(a, a + COLS);
        const bool ok = findMatches(tmp);
        swapCells(a, a + COLS);
        if (ok) return true;
      }
    }
  }
  return false;
}

void refill() {
  for (int c = 0; c < COLS; c++) {
    int write = ROWS - 1;
    for (int r = ROWS - 1; r >= 0; r--) {
      const uint8_t v = board_[r * COLS + c];
      if (v != EMPTY) {
        board_[write * COLS + c] = v;
        --write;
      }
    }
    for (int r = write; r >= 0; r--) {
      board_[r * COLS + c] = (uint8_t)random(0, 6);
    }
  }
}

void beginClear(uint32_t now) {
  bool m[ROWS * COLS];
  if (findMatches(m)) {
    memcpy(clearMask_, m, sizeof(clearMask_));
    score_ += (uint32_t)countMask() * 10u * (uint32_t)combo_;
    if (score_ > best_) {
      best_ = score_;
      highscores::submit(highscores::Match3, best_);
    }
    phase_ = Phase::Clear;
    phaseAt_ = now;
  } else {
    phase_ = Phase::Idle;
    combo_ = 1;
  }
}

void trySwap(int a, int b, uint32_t now) {
  swapCells(a, b);
  bool m[ROWS * COLS];
  if (findMatches(m)) {
    combo_ = 1;
    beginClear(now);
  } else {
    swapCells(a, b);
    invalidA_ = a;
    invalidB_ = b;
    invalidAt_ = now;
  }
}

// ---- Drawing --------------------------------------------------------------
void drawGem(PetRenderer& r, int x, int y, uint8_t v, bool flash) {
  const int cx = x + CELL / 2;
  const int cy = y + CELL / 2;
  if (v == EMPTY) {
    r.fillRoundRect(x + 2, y + 2, CELL - 4, CELL - 4, 5, C_CELL);
    return;
  }
  if (flash) {
    r.fillSmoothCircle(cx, cy, 11, C_TEXT);
    r.fillSmoothCircle(cx, cy, 7, GEM_HI[v]);
    return;
  }

  const uint16_t base = GEM[v];
  const uint16_t hi = GEM_HI[v];
  const uint16_t lo = GEM_LO[v];

  switch (v % 3) {
    case 0:  // round candy
      r.fillSmoothCircle(cx, cy, 10, base);
      r.fillSmoothCircle(cx - 3, cy - 3, 4, hi);
      r.fillSmoothCircle(cx + 4, cy + 4, 2, lo);
      break;
    case 1: {  // diamond
      r.fillTriangle(cx, cy - 11, cx - 11, cy, cx, cy + 11, base);
      r.fillTriangle(cx, cy - 11, cx + 11, cy, cx, cy + 11, base);
      r.fillTriangle(cx, cy - 7, cx - 4, cy - 1, cx + 2, cy - 3, hi);
      r.fillTriangle(cx, cy + 7, cx - 3, cy + 2, cx + 3, cy + 2, lo);
      break;
    }
    default:  // rounded square
      r.fillRoundRect(cx - 10, cy - 10, 20, 20, 6, base);
      r.fillRoundRect(cx - 7, cy - 7, 8, 6, 3, hi);
      r.fillRect(cx - 7, cy + 5, 14, 3, lo);
      break;
  }
}

void draw(PetRenderer& r, uint32_t now) {
  r.clearScene(C_BG);
  r.fillRect(0, TOP, W, 62, C_BG);
  r.fillRect(0, TOP + 62, W, 62, C_BG2);
  r.fillRect(0, TOP + 124, W, H - TOP - 124, C_BG);

  // Board frame.
  r.fillRoundRect(GRID_X - 5, GRID_Y - 5, GRID_W + 10, GRID_H + 10, 10,
                  C_SHADOW);
  r.fillRoundRect(GRID_X - 4, GRID_Y - 4, GRID_W + 8, GRID_H + 8, 9,
                  C_PANEL);
  for (int i = 0; i < ROWS * COLS; i++) {
    const int x = cellX(i % COLS);
    const int y = cellY(i / COLS);
    const bool lit = phase_ == Phase::Clear && clearMask_[i];
    r.fillRoundRect(x + 1, y + 1, CELL - 2, CELL - 2, 4,
                    ((i / COLS + i % COLS) & 1) ? C_CELL : C_CELL2);
    drawGem(r, x, y, board_[i], lit);
  }

  // Selection and invalid-swap borders.
  if (sel_ >= 0) {
    const int x = cellX(sel_ % COLS);
    const int y = cellY(sel_ / COLS);
    r.fillRect(x + 1, y + 1, CELL - 2, 2, C_SEL);
    r.fillRect(x + 1, y + CELL - 3, CELL - 2, 2, C_SEL);
    r.fillRect(x + 1, y + 1, 2, CELL - 2, C_SEL);
    r.fillRect(x + CELL - 3, y + 1, 2, CELL - 2, C_SEL);
  }
  if (now - invalidAt_ < INVALID_MS) {
    const int ids[2] = {invalidA_, invalidB_};
    for (int k = 0; k < 2; k++) {
      if (ids[k] < 0) continue;
      const int x = cellX(ids[k] % COLS);
      const int y = cellY(ids[k] / COLS);
      r.fillRect(x + 1, y + 1, CELL - 2, 2, C_BAD);
      r.fillRect(x + 1, y + CELL - 3, CELL - 2, 2, C_BAD);
      r.fillRect(x + 1, y + 1, 2, CELL - 2, C_BAD);
      r.fillRect(x + CELL - 3, y + 1, 2, CELL - 2, C_BAD);
    }
  }

  // HUD.
  r.fillRect(0, 0, W, TOP, C_HUD);
  r.drawFastHLine(0, TOP - 1, W, C_HUD_LINE);
  char buf[28];
  snprintf(buf, sizeof(buf), "SCORE %05lu", (unsigned long)score_);
  textLeft(r, buf, 6, 12, 1, C_TEXT);

  if (combo_ > 1 && phase_ == Phase::Clear) {
    snprintf(buf, sizeof(buf), "COMBO x%d", combo_);
    r.drawText(buf, 120, 12, 1, C_GOLD);
  } else {
    snprintf(buf, sizeof(buf), "HI %lu", (unsigned long)best_);
    r.drawText(buf, 120, 12, 1, C_MUTED);
  }

  r.drawText("TAP TWO GEMS", W / 2, H - 9, 1, C_MUTED);
}

}  // namespace

void start(uint32_t now) {
  if (score_ > best_) {
    best_ = score_;
    highscores::submit(highscores::Match3, best_);
  }
  best_ = highscores::get(highscores::Match3);
  do {
    fillNoMatch();
  } while (!hasMove());
  memset(clearMask_, 0, sizeof(clearMask_));
  sel_ = -1;
  combo_ = 1;
  score_ = 0;
  invalidA_ = -1;
  invalidB_ = -1;
  invalidAt_ = 0;
  phase_ = Phase::Idle;
  phaseAt_ = now;
}

void update(uint32_t now, PetRenderer& r, const arcade::Input& in) {
  if (phase_ == Phase::Clear) {
    if (now - phaseAt_ >= CLEAR_MS) {
      for (int i = 0; i < ROWS * COLS; i++) {
        if (clearMask_[i]) board_[i] = EMPTY;
      }
      memset(clearMask_, 0, sizeof(clearMask_));
      refill();
      ++combo_;
      beginClear(now);
      if (phase_ == Phase::Idle) {
        if (!hasMove()) {
          do {
            fillNoMatch();
          } while (!hasMove());
        }
      }
    }
  } else if (in.pressed) {
    const int idx = cellAt(in.x, in.y);
    if (idx >= 0) {
      if (sel_ < 0) {
        sel_ = idx;
      } else if (sel_ == idx) {
        sel_ = -1;
      } else if (adjacent(sel_, idx)) {
        trySwap(sel_, idx, now);
        sel_ = -1;
      } else {
        sel_ = idx;
      }
    }
  }

  draw(r, now);
}

uint32_t best() { return highscores::get(highscores::Match3); }

}  // namespace match3
