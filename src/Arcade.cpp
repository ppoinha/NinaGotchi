#include "Arcade.h"

#include <stdio.h>
#include <string.h>

#include "BreakoutGame.h"
#include "HighScores.h"
#include "Match3Game.h"
#include "MoleGame.h"
#include "PinballGame.h"
#include "RaceGame.h"
#include "ShooterGame.h"
#include "SimonGame.h"
#include "TowerGame.h"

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
constexpr uint16_t C_GOLD = rgb565(255, 214, 90);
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

// Simon pad colours.
constexpr uint16_t C_PAD_R = rgb565(232, 68, 78);
constexpr uint16_t C_PAD_G = rgb565(78, 202, 116);
constexpr uint16_t C_PAD_B = rgb565(72, 150, 240);
constexpr uint16_t C_PAD_Y = rgb565(244, 200, 70);

// Pinball icon.
constexpr uint16_t C_PB_BUMP = rgb565(236, 84, 120);
constexpr uint16_t C_PB_FLIP = rgb565(240, 120, 60);
constexpr uint16_t C_PB_RAIL = rgb565(120, 160, 220);

// Match-three icon.
constexpr uint16_t C_GEM_R = rgb565(236, 70, 92);
constexpr uint16_t C_GEM_G = rgb565(84, 206, 120);
constexpr uint16_t C_GEM_B = rgb565(72, 160, 240);

// Tower icon.
constexpr uint16_t C_TOWER[4] = {
    rgb565(88, 200, 122), rgb565(74, 160, 236), rgb565(246, 210, 78),
    rgb565(232, 84, 96),
};

// Eight cards in two columns.  Each card is 120x42, so a 7-character size-2
// title still fits beside the 24 px icon well.
constexpr int CARD_COUNT = 8;
constexpr int CARD_COLS = 2;
constexpr int CARD_W = 120;
constexpr int CARD_H = 42;
constexpr int CARD_GAP_X = 5;
constexpr int CARD_GAP_Y = 6;
constexpr int CARD_X0 = 6;
constexpr int CARD_Y0 = 30;

// The little "HI" pill opens the high-score table from the menu.
constexpr int HI_X = 6;
constexpr int HI_Y = 1;
constexpr int HI_W = 44;
constexpr int HI_H = 22;

enum class Screen {
  Menu,
  Scores,
  Race,
  Breakout,
  Mole,
  Shooter,
  Simon,
  Pinball,
  Match3,
  Tower
};
Screen screen_ = Screen::Menu;

int textWidth(const char* s, uint8_t size) {
  return (int)strlen(s) * 6 * size;
}

void textLeft(PetRenderer& r, const char* s, int x, int y, uint8_t size,
              uint16_t color) {
  r.drawText(s, x + textWidth(s, size) / 2, y, size, color);
}

void textRight(PetRenderer& r, const char* s, int x, int y, uint8_t size,
               uint16_t color) {
  r.drawText(s, x - textWidth(s, size) / 2, y, size, color);
}

int cardX(int index) {
  return CARD_X0 + (index % CARD_COLS) * (CARD_W + CARD_GAP_X);
}

int cardY(int index) {
  return CARD_Y0 + (index / CARD_COLS) * (CARD_H + CARD_GAP_Y);
}

bool inCard(int index, int x, int y) {
  const int cx = cardX(index);
  const int cy = cardY(index);
  return x >= cx && x < cx + CARD_W && y >= cy && y < cy + CARD_H;
}

bool onHiButton(const Input& in) {
  return in.x >= HI_X && in.x < HI_X + HI_W && in.y >= HI_Y &&
         in.y < HI_Y + HI_H;
}

// ---- Card icons -----------------------------------------------------------
void drawRaceIcon(PetRenderer& r, int cx, int cy) {
  r.fillRoundRect(cx - 9, cy + 3, 6, 5, 2, C_ICON_TIRE);
  r.fillRoundRect(cx + 3, cy + 3, 6, 5, 2, C_ICON_TIRE);
  r.fillRoundRect(cx - 10, cy - 2, 20, 7, 2, C_ICON_BODY);
  r.fillRoundRect(cx - 7, cy - 8, 14, 7, 2, C_ICON_ROOF);
  r.fillRoundRect(cx - 5, cy - 6, 10, 3, 1, C_ICON_GLASS);
  r.fillRect(cx - 8, cy + 1, 3, 2, C_ACCENT);
  r.fillRect(cx + 5, cy + 1, 3, 2, C_ACCENT);
}

void drawBreakoutIcon(PetRenderer& r, int cx, int cy) {
  const uint16_t top[3] = {rgb565(236, 82, 92), rgb565(244, 158, 58),
                           rgb565(250, 214, 74)};
  for (int i = 0; i < 3; i++) {
    r.fillRect(cx - 11 + i * 8, cy - 8, 6, 3, top[i]);
  }
  for (int i = 0; i < 2; i++) {
    r.fillRect(cx - 7 + i * 8, cy - 3, 6, 3, rgb565(88, 202, 120));
  }
  r.fillRoundRect(cx - 9, cy + 6, 18, 3, 1, C_ICON_PADDLE);
  r.fillSmoothCircle(cx + 4, cy + 2, 2, TFT_WHITE);
}

void drawMoleIcon(PetRenderer& r, int cx, int cy) {
  r.fillEllipse(cx, cy + 7, 11, 4, C_MOLE_RIM);
  r.fillEllipse(cx, cy + 7, 8, 3, C_MOLE_HOLE);
  r.fillSmoothCircle(cx - 6, cy - 4, 3, C_MOLE);
  r.fillSmoothCircle(cx + 6, cy - 4, 3, C_MOLE);
  r.fillEllipse(cx, cy, 8, 9, C_MOLE);
  r.fillEllipse(cx, cy + 3, 5, 3, C_MOLE_LIGHT);
  r.fillSmoothCircle(cx - 3, cy - 2, 1, C_EYE);
  r.fillSmoothCircle(cx + 3, cy - 2, 1, C_EYE);
  r.fillSmoothCircle(cx, cy + 1, 1, C_NOSE);
}

void drawShooterIcon(PetRenderer& r, int cx, int cy) {
  r.fillTriangle(cx, cy - 2, cx - 5, cy + 7, cx + 5, cy + 7, C_SHIP);
  r.fillTriangle(cx, cy, cx - 2, cy + 5, cx + 2, cy + 5, C_SHIP_GLASS);
  r.fillTriangle(cx - 4, cy + 4, cx - 10, cy + 8, cx - 3, cy + 7,
                 C_SHIP_DARK);
  r.fillTriangle(cx + 4, cy + 4, cx + 10, cy + 8, cx + 3, cy + 7,
                 C_SHIP_DARK);
  r.fillRect(cx - 1, cy - 10, 2, 5, C_FLAME);
  r.fillTriangle(cx - 6, cy - 7, cx + 6, cy - 7, cx, cy - 2, C_ALIEN);
  r.fillSmoothCircle(cx - 2, cy - 6, 1, C_ALIEN_LIGHT);
  r.fillSmoothCircle(cx + 2, cy - 6, 1, C_ALIEN_LIGHT);
}

void drawSimonIcon(PetRenderer& r, int cx, int cy) {
  const uint16_t c[4] = {C_PAD_R, C_PAD_G, C_PAD_B, C_PAD_Y};
  const int px[4] = {cx - 9, cx + 1, cx - 9, cx + 1};
  const int py[4] = {cy - 9, cy - 9, cy + 1, cy + 1};
  for (int i = 0; i < 4; i++) {
    r.fillRoundRect(px[i], py[i], 8, 8, 2, c[i]);
    r.fillRect(px[i] + 1, py[i] + 1, 3, 2, TFT_WHITE);
  }
}

void drawPinballIcon(PetRenderer& r, int cx, int cy) {
  r.fillRect(cx - 10, cy + 8, 20, 2, C_PB_RAIL);
  r.fillSmoothCircle(cx + 5, cy - 5, 5, C_PB_BUMP);
  r.fillSmoothCircle(cx + 3, cy - 7, 2, rgb565(255, 176, 198));
  r.fillSmoothCircle(cx - 5, cy - 2, 3, TFT_WHITE);
  r.fillTriangle(cx - 10, cy + 7, cx - 2, cy + 9, cx - 9, cy + 10,
                 C_PB_FLIP);
  r.fillTriangle(cx + 2, cy + 9, cx + 10, cy + 7, cx + 9, cy + 10,
                 C_PB_FLIP);
}

void drawMatch3Icon(PetRenderer& r, int cx, int cy) {
  r.fillSmoothCircle(cx - 8, cy + 1, 4, C_GEM_R);
  r.fillSmoothCircle(cx - 9, cy, 1, rgb565(255, 170, 182));
  r.fillRoundRect(cx - 4, cy - 3, 8, 8, 2, C_GEM_G);
  r.fillRect(cx - 3, cy - 2, 3, 2, rgb565(188, 250, 202));
  r.fillTriangle(cx + 8, cy - 4, cx + 3, cy + 5, cx + 13, cy + 5, C_GEM_B);
  r.fillTriangle(cx + 8, cy - 2, cx + 6, cy + 1, cx + 9, cy + 1, TFT_WHITE);
}

void drawTowerIcon(PetRenderer& r, int cx, int cy) {
  const int widths[4] = {18, 14, 10, 6};
  for (int i = 0; i < 4; i++) {
    const int w = widths[i];
    r.fillRoundRect(cx - w / 2, cy + 6 - i * 5, w, 4, 1, C_TOWER[i]);
  }
}

// ---- Menu -----------------------------------------------------------------
void drawCard(PetRenderer& r, int index, const char* title,
              const char* subtitle, bool hot) {
  const int x = cardX(index);
  const int y = cardY(index);
  r.fillRoundRect(x + 2, y + 2, CARD_W, CARD_H, 10, C_SHADOW);
  r.fillRoundRect(x, y, CARD_W, CARD_H, 10, hot ? C_CARD_HI : C_CARD);
  r.fillRoundRect(x, y, 4, CARD_H, 2, hot ? C_ACCENT : C_ACCENT_DIM);

  r.fillRoundRect(x + 5, y + 9, 24, 24, 7, C_ICON_BG);
  const int icx = x + 17;
  const int icy = y + 21;
  switch (index) {
    case 0: drawRaceIcon(r, icx, icy); break;
    case 1: drawBreakoutIcon(r, icx, icy); break;
    case 2: drawMoleIcon(r, icx, icy); break;
    case 3: drawShooterIcon(r, icx, icy); break;
    case 4: drawSimonIcon(r, icx, icy); break;
    case 5: drawPinballIcon(r, icx, icy); break;
    case 6: drawMatch3Icon(r, icx, icy); break;
    default: drawTowerIcon(r, icx, icy); break;
  }

  textLeft(r, title, x + 33, y + 9, 2, C_TEXT);
  textLeft(r, subtitle, x + 33, y + 27, 1, C_MUTED);
}

void drawHiButton(PetRenderer& r) {
  r.fillRoundRect(HI_X, HI_Y, HI_W, HI_H, 8, C_MENU_BG);
  r.fillRoundRect(HI_X + 1, HI_Y + 1, HI_W - 2, HI_H - 2, 7,
                  rgb565(28, 40, 64));
  r.drawFastHLine(HI_X + 8, HI_Y + HI_H - 3, HI_W - 16, C_MENU_LINE);
  r.drawText("HI", HI_X + HI_W / 2, HI_Y + HI_H / 2 - 1, 2, C_TEXT);
}

void drawScores(PetRenderer& r) {
  r.clearScene(C_BG);
  r.fillRect(0, 0, W, 62, C_BG);
  r.fillRect(0, 62, W, 62, C_BG2);
  r.fillRect(0, 124, W, H - 124, C_BG);

  r.drawText("HI SCORES", CX, 12, 2, C_TEXT);
  r.fillRect(10, 28, W - 20, 1, C_MENU_LINE);

  static const char* const kNames[CARD_COUNT] = {
      "RACE",   "BRICKS",  "MOLE",    "SHOOTER",
      "SIMON",  "PINBALL", "MATCH 3", "TOWER",
  };
  static const highscores::Game kIds[CARD_COUNT] = {
      highscores::Race,   highscores::Breakout, highscores::Mole,
      highscores::Shooter, highscores::Simon,   highscores::Pinball,
      highscores::Match3, highscores::Tower,
  };
  static const uint16_t kDots[CARD_COUNT] = {
      C_ICON_BODY, C_ACCENT,   C_MOLE_LIGHT, C_SHIP,
      C_PAD_R,     C_PB_BUMP,  C_GEM_G,      C_TOWER[0],
  };

  char buf[16];
  for (int i = 0; i < CARD_COUNT; i++) {
    const int y = 32 + i * 23;
    if (i & 1) r.fillRoundRect(6, y, W - 12, 21, 6, C_BG2);
    r.fillSmoothCircle(17, y + 10, 3, kDots[i]);
    textLeft(r, kNames[i], 27, y + 6, 1, C_TEXT);
    const uint32_t score = highscores::get(kIds[i]);
    if (score > 0) {
      snprintf(buf, sizeof(buf), "%05lu", (unsigned long)score);
      textRight(r, buf, W - 14, y + 6, 1, C_GOLD);
    } else {
      textRight(r, "---", W - 14, y + 6, 1, C_MUTED);
    }
  }

  r.drawText("TAP TO RETURN", CX, 228, 1, C_MUTED);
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
  drawHiButton(r);

  char sub[8][20];
  if (race::best() > 0) {
    snprintf(sub[0], sizeof(sub[0]), "HI %05luM",
             (unsigned long)race::best());
  } else {
    strcpy(sub[0], "DODGE TRAFFIC");
  }
  if (breakout::best() > 0) {
    snprintf(sub[1], sizeof(sub[1]), "HI %05lu",
             (unsigned long)breakout::best());
  } else {
    strcpy(sub[1], "CLEAR THE WALL");
  }
  if (mole::best() > 0) {
    snprintf(sub[2], sizeof(sub[2]), "HI %05lu", (unsigned long)mole::best());
  } else {
    strcpy(sub[2], "TAP THE MOLES");
  }
  if (shooter::best() > 0) {
    snprintf(sub[3], sizeof(sub[3]), "HI %05lu",
             (unsigned long)shooter::best());
  } else {
    strcpy(sub[3], "AUTO-FIRE");
  }
  if (simon::best() > 0) {
    snprintf(sub[4], sizeof(sub[4]), "HI %05lu", (unsigned long)simon::best());
  } else {
    strcpy(sub[4], "REPEAT PADS");
  }
  if (pinball::best() > 0) {
    snprintf(sub[5], sizeof(sub[5]), "HI %05lu",
             (unsigned long)pinball::best());
  } else {
    strcpy(sub[5], "KEEP IT ALIVE");
  }
  if (match3::best() > 0) {
    snprintf(sub[6], sizeof(sub[6]), "HI %05lu",
             (unsigned long)match3::best());
  } else {
    strcpy(sub[6], "SWAP THE GEMS");
  }
  if (tower::best() > 0) {
    snprintf(sub[7], sizeof(sub[7]), "HI %05lu",
             (unsigned long)tower::best());
  } else {
    strcpy(sub[7], "STACK HIGH");
  }

  static const char* const kTitles[CARD_COUNT] = {
      "RACE",   "BRICKS",  "MOLE",    "SHOOTER",
      "SIMON",  "PINBALL", "MATCH 3", "TOWER",
  };
  for (int i = 0; i < CARD_COUNT; i++) {
    drawCard(r, i, kTitles[i], sub[i], in.touched && inCard(i, in.x, in.y));
  }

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
  switch (index) {
    case 0:
      race::start(now);
      screen_ = Screen::Race;
      Serial.println("[arcade] race");
      break;
    case 1:
      breakout::start(now);
      screen_ = Screen::Breakout;
      Serial.println("[arcade] breakout");
      break;
    case 2:
      mole::start(now);
      screen_ = Screen::Mole;
      Serial.println("[arcade] mole");
      break;
    case 3:
      shooter::start(now);
      screen_ = Screen::Shooter;
      Serial.println("[arcade] shooter");
      break;
    case 4:
      simon::start(now);
      screen_ = Screen::Simon;
      Serial.println("[arcade] simon");
      break;
    case 5:
      pinball::start(now);
      screen_ = Screen::Pinball;
      Serial.println("[arcade] pinball");
      break;
    case 6:
      match3::start(now);
      screen_ = Screen::Match3;
      Serial.println("[arcade] match3");
      break;
    default:
      tower::start(now);
      screen_ = Screen::Tower;
      Serial.println("[arcade] tower");
      break;
  }
}

}  // namespace

void start(uint32_t now) {
  (void)now;
  highscores::begin();
  screen_ = Screen::Menu;
  Serial.println("[arcade] menu");
}

void update(uint32_t now, PetRenderer& r, const Input& in) {
  highscores::tick(now);

  // The in-game MENU pill wins over steering/taps, and returns to the cards
  // rather than all the way out to the pet.
  if (screen_ != Screen::Menu && in.pressed && onMenuButton(in)) {
    highscores::flush();
    screen_ = Screen::Menu;
    Serial.println("[arcade] menu");
    drawMenu(r, in);
    return;
  }

  switch (screen_) {
    case Screen::Menu:
      if (in.pressed) {
        if (onHiButton(in)) {
          screen_ = Screen::Scores;
          drawScores(r);
          return;
        }
        for (int i = 0; i < CARD_COUNT; i++) {
          if (inCard(i, in.x, in.y)) {
            selectGame(i, now);
            return;
          }
        }
      }
      drawMenu(r, in);
      break;

    case Screen::Scores:
      if (in.pressed) {
        screen_ = Screen::Menu;
        drawMenu(r, in);
      } else {
        drawScores(r);
      }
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

    case Screen::Simon:
      simon::update(now, r, in);
      drawMenuButton(r);
      break;

    case Screen::Pinball:
      pinball::update(now, r, in);
      drawMenuButton(r);
      break;

    case Screen::Match3:
      match3::update(now, r, in);
      drawMenuButton(r);
      break;

    case Screen::Tower:
      tower::update(now, r, in);
      drawMenuButton(r);
      break;
  }
}

}  // namespace arcade
