#include "Arcade.h"

#include <stdio.h>
#include <string.h>

#include "BreakoutGame.h"
#include "MoleGame.h"
#include "RaceGame.h"
#include "ShooterGame.h"

namespace arcade {
namespace {

constexpr int W = PetRenderer::SCENE_W;
constexpr int H = PetRenderer::SCENE_H;
constexpr int CX = W / 2;

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t C_BG = rgb565(12, 17, 30);
constexpr uint16_t C_BG2 = rgb565(18, 26, 44);
constexpr uint16_t C_CARD = rgb565(26, 36, 58);
constexpr uint16_t C_CARD_HI = rgb565(40, 56, 86);
constexpr uint16_t C_ICON_BG = rgb565(10, 15, 26);
constexpr uint16_t C_TEXT = TFT_WHITE;
constexpr uint16_t C_MUTED = rgb565(150, 164, 186);
constexpr uint16_t C_ACCENT = rgb565(255, 96, 148);
constexpr uint16_t C_ACCENT_DIM = rgb565(112, 50, 72);
constexpr uint16_t C_SHADOW = rgb565(5, 7, 12);
constexpr uint16_t C_MENU_BG = rgb565(18, 26, 44);
constexpr uint16_t C_MENU_LINE = rgb565(76, 100, 138);
constexpr uint16_t C_ICON_TIRE = rgb565(18, 20, 26);
constexpr uint16_t C_ICON_BODY = rgb565(24, 164, 214);
constexpr uint16_t C_ICON_ROOF = rgb565(16, 128, 176);
constexpr uint16_t C_ICON_GLASS = rgb565(34, 52, 76);
constexpr uint16_t C_ICON_PADDLE = rgb565(24, 170, 220);
constexpr uint16_t C_MOLE = rgb565(140, 88, 50);
constexpr uint16_t C_MOLE_LIGHT = rgb565(216, 168, 112);
constexpr uint16_t C_MOLE_RIM = rgb565(112, 74, 42);
constexpr uint16_t C_MOLE_HOLE = rgb565(42, 28, 20);
constexpr uint16_t C_NOSE = rgb565(238, 122, 142);
constexpr uint16_t C_EYE = rgb565(20, 16, 14);
constexpr uint16_t C_SHIP = rgb565(120, 226, 255);
constexpr uint16_t C_SHIP_DARK = rgb565(56, 146, 196);
constexpr uint16_t C_SHIP_GLASS = rgb565(240, 250, 255);
constexpr uint16_t C_FLAME = rgb565(255, 198, 82);
constexpr uint16_t C_ALIEN = rgb565(168, 96, 224);
constexpr uint16_t C_ALIEN_LIGHT = rgb565(214, 164, 250);

// Four cards share the column below the title.  A 43 px card keeps the icon,
// a size-2 title and a size-1 subtitle readable while still leaving room for the
// footer hint.
constexpr int CARD_X = 12;
constexpr int CARD_W = W - 24;
constexpr int CARD_H = 43;
constexpr int CARD_GAP = 6;
constexpr int CARD_Y0 = 30;
constexpr int CARD_COUNT = 4;

enum class Screen { Menu, Race, Breakout, Mole, Shooter };
Screen screen_ = Screen::Menu;

int textWidth(const char* s, uint8_t size) {
  return (int)strlen(s) * 6 * size;
}

void textLeft(PetRenderer& r, const char* s, int x, int y, uint8_t size,
              uint16_t color) {
  r.drawText(s, x + textWidth(s, size) / 2, y, size, color);
}

int cardY(int index) { return CARD_Y0 + index * (CARD_H + CARD_GAP); }

bool inCard(int index, int x, int y) {
  const int top = cardY(index);
  return x >= CARD_X && x < CARD_X + CARD_W && y >= top && y < top + CARD_H;
}

// ---- Card icons -----------------------------------------------------------
void drawRaceIcon(PetRenderer& r, int cx, int cy) {
  r.fillRoundRect(cx - 13, cy + 5, 7, 7, 2, C_ICON_TIRE);
  r.fillRoundRect(cx + 6, cy + 5, 7, 7, 2, C_ICON_TIRE);
  r.fillRoundRect(cx - 15, cy - 2, 30, 11, 3, C_ICON_BODY);
  r.fillRoundRect(cx - 10, cy - 11, 20, 10, 3, C_ICON_ROOF);
  r.fillRoundRect(cx - 8, cy - 9, 16, 5, 2, C_ICON_GLASS);
  r.fillRect(cx - 12, cy + 2, 5, 2, C_ACCENT);
  r.fillRect(cx + 7, cy + 2, 5, 2, C_ACCENT);
}

void drawBreakoutIcon(PetRenderer& r, int cx, int cy) {
  const uint16_t top[3] = {rgb565(236, 82, 92), rgb565(244, 158, 58),
                           rgb565(250, 214, 74)};
  for (int i = 0; i < 3; i++) {
    r.fillRect(cx - 16 + i * 11, cy - 9, 9, 4, top[i]);
  }
  for (int i = 0; i < 2; i++) {
    r.fillRect(cx - 11 + i * 11, cy - 3, 9, 4, rgb565(88, 202, 120));
  }
  r.fillRoundRect(cx - 13, cy + 9, 26, 4, 2, C_ICON_PADDLE);
  r.fillSmoothCircle(cx + 6, cy + 4, 3, TFT_WHITE);
}

void drawMoleIcon(PetRenderer& r, int cx, int cy) {
  r.fillEllipse(cx, cy + 10, 17, 7, C_MOLE_RIM);
  r.fillEllipse(cx, cy + 10, 13, 5, C_MOLE_HOLE);
  r.fillSmoothCircle(cx - 9, cy - 6, 4, C_MOLE);
  r.fillSmoothCircle(cx + 9, cy - 6, 4, C_MOLE);
  r.fillEllipse(cx, cy - 1, 11, 13, C_MOLE);
  r.fillEllipse(cx, cy + 4, 7, 5, C_MOLE_LIGHT);
  r.fillSmoothCircle(cx - 4, cy - 4, 2, C_EYE);
  r.fillSmoothCircle(cx + 4, cy - 4, 2, C_EYE);
  r.fillSmoothCircle(cx, cy + 2, 2, C_NOSE);
}

void drawShooterIcon(PetRenderer& r, int cx, int cy) {
  // A little interceptor pointing up, with an alien and a tracer above it.
  r.fillTriangle(cx, cy - 4, cx - 7, cy + 9, cx + 7, cy + 9, C_SHIP);
  r.fillTriangle(cx, cy - 1, cx - 3, cy + 7, cx + 3, cy + 7, C_SHIP_GLASS);
  r.fillTriangle(cx - 6, cy + 5, cx - 15, cy + 11, cx - 4, cy + 9,
                 C_SHIP_DARK);
  r.fillTriangle(cx + 6, cy + 5, cx + 15, cy + 11, cx + 4, cy + 9,
                 C_SHIP_DARK);
  r.fillRect(cx - 1, cy - 15, 2, 7, C_FLAME);
  r.fillTriangle(cx - 8, cy - 9, cx + 8, cy - 9, cx, cy - 2, C_ALIEN);
  r.fillSmoothCircle(cx - 3, cy - 7, 1, C_ALIEN_LIGHT);
  r.fillSmoothCircle(cx + 3, cy - 7, 1, C_ALIEN_LIGHT);
}

// ---- Menu -----------------------------------------------------------------
void drawCard(PetRenderer& r, int index, const char* title,
              const char* subtitle, bool hot) {
  const int y = cardY(index);
  r.fillRoundRect(CARD_X + 2, y + 2, CARD_W, CARD_H, 12, C_SHADOW);
  r.fillRoundRect(CARD_X, y, CARD_W, CARD_H, 12, hot ? C_CARD_HI : C_CARD);
  r.fillRoundRect(CARD_X, y, 5, CARD_H, 2, hot ? C_ACCENT : C_ACCENT_DIM);

  r.fillRoundRect(CARD_X + 8, y + 5, 42, CARD_H - 10, 8, C_ICON_BG);
  const int icx = CARD_X + 29;
  const int icy = y + CARD_H / 2;
  if (index == 0) {
    drawRaceIcon(r, icx, icy);
  } else if (index == 1) {
    drawBreakoutIcon(r, icx, icy);
  } else if (index == 2) {
    drawMoleIcon(r, icx, icy);
  } else {
    drawShooterIcon(r, icx, icy);
  }

  textLeft(r, title, CARD_X + 58, y + 11, 2, C_TEXT);
  textLeft(r, subtitle, CARD_X + 58, y + 30, 1, C_MUTED);
}

void drawMenu(PetRenderer& r, const Input& in) {
  r.clearScene(C_BG);
  r.fillRect(0, 0, W, 62, C_BG);
  r.fillRect(0, 62, W, 62, C_BG2);
  r.fillRect(0, 124, W, H - 124, C_BG);

  // A few fixed highlights so the flat background has some sparkle.
  r.fillRect(18, 12, 2, 2, C_MENU_LINE);
  r.fillRect(236, 18, 2, 2, C_MENU_LINE);
  r.fillRect(32, 228, 2, 2, C_MENU_LINE);
  r.fillRect(228, 226, 2, 2, C_MENU_LINE);

  r.drawText("ARCADE", CX + 1, 15, 2, C_SHADOW);
  r.drawText("ARCADE", CX, 14, 2, C_TEXT);

  char sub0[20];
  char sub1[20];
  char sub2[20];
  char sub3[20];
  if (race::best() > 0) {
    snprintf(sub0, sizeof(sub0), "BEST %05luM", (unsigned long)race::best());
  } else {
    strcpy(sub0, "DODGE TRAFFIC");
  }
  if (breakout::best() > 0) {
    snprintf(sub1, sizeof(sub1), "BEST %05lu",
             (unsigned long)breakout::best());
  } else {
    strcpy(sub1, "CLEAR THE WALL");
  }
  if (mole::best() > 0) {
    snprintf(sub2, sizeof(sub2), "BEST %05lu", (unsigned long)mole::best());
  } else {
    strcpy(sub2, "TAP THE MOLES");
  }
  if (shooter::best() > 0) {
    snprintf(sub3, sizeof(sub3), "BEST %05lu",
             (unsigned long)shooter::best());
  } else {
    strcpy(sub3, "AUTO-FIRE SPACE");
  }

  drawCard(r, 0, "RACE", sub0, in.touched && inCard(0, in.x, in.y));
  drawCard(r, 1, "BREAKOUT", sub1, in.touched && inCard(1, in.x, in.y));
  drawCard(r, 2, "WHACK-A-MOLE", sub2, in.touched && inCard(2, in.x, in.y));
  drawCard(r, 3, "SHOOTER", sub3, in.touched && inCard(3, in.x, in.y));

  r.drawText("TAP A CARD TO PLAY", CX, 228, 1, C_MUTED);
}

// ---- Shared in-game button ------------------------------------------------
void drawMenuButton(PetRenderer& r) {
  r.fillRoundRect(MENU_X, MENU_Y, MENU_W, MENU_H, 8, C_MENU_BG);
  r.fillRoundRect(MENU_X + 1, MENU_Y + 1, MENU_W - 2, MENU_H - 2, 7,
                  rgb565(28, 40, 64));
  r.drawFastHLine(MENU_X + 8, MENU_Y + MENU_H - 3, MENU_W - 16, C_MENU_LINE);
  r.drawText("MENU", MENU_X + MENU_W / 2, MENU_Y + MENU_H / 2 - 1, 2,
             C_TEXT);
}

void selectGame(int index, uint32_t now) {
  if (index == 0) {
    race::start(now);
    screen_ = Screen::Race;
    Serial.println("[arcade] race");
  } else if (index == 1) {
    breakout::start(now);
    screen_ = Screen::Breakout;
    Serial.println("[arcade] breakout");
  } else if (index == 2) {
    mole::start(now);
    screen_ = Screen::Mole;
    Serial.println("[arcade] mole");
  } else {
    shooter::start(now);
    screen_ = Screen::Shooter;
    Serial.println("[arcade] shooter");
  }
}

}  // namespace

void start(uint32_t now) {
  (void)now;
  screen_ = Screen::Menu;
  Serial.println("[arcade] menu");
}

void update(uint32_t now, PetRenderer& r, const Input& in) {
  // The in-game MENU pill wins over steering/taps, and returns to the cards
  // rather than all the way out to the pet.
  if (screen_ != Screen::Menu && in.pressed && onMenuButton(in)) {
    screen_ = Screen::Menu;
    Serial.println("[arcade] menu");
    drawMenu(r, in);
    return;
  }

  switch (screen_) {
    case Screen::Menu:
      if (in.pressed) {
        for (int i = 0; i < CARD_COUNT; i++) {
          if (inCard(i, in.x, in.y)) {
            selectGame(i, now);
            return;
          }
        }
      }
      drawMenu(r, in);
      break;

    case Screen::Race: {
      const bool left = in.touched && in.x < W / 2;
      const bool right = in.touched && in.x >= W / 2;
      race::update(now, r, left, right, in.pressed);
      drawMenuButton(r);
      break;
    }

    case Screen::Breakout:
      breakout::update(now, r, in);
      drawMenuButton(r);
      break;

    case Screen::Mole:
      mole::update(now, r, in);
      drawMenuButton(r);
      break;

    case Screen::Shooter: {
      const bool left = in.touched && in.x < W / 2;
      const bool right = in.touched && in.x >= W / 2;
      shooter::update(now, r, left, right, in.pressed);
      drawMenuButton(r);
      break;
    }
  }
}

}  // namespace arcade
