#pragma once

#include "graphics/PetRenderer.h"

// Shared input for the arcade games.  Coordinates are in playfield space:
// (0,0) is the top-left of the 259x240 scene, right of the 60 px sidebar.
namespace arcade {

struct Input {
  bool touched = false;   // finger is currently down
  bool pressed = false;   // fresh touch-down this frame
  bool released = false;  // finger lifted this frame
  int x = 0;
  int y = 0;
};

// Small overlay button, drawn by Arcade after each game so every game has the
// same way back to the menu.
constexpr int MENU_W = 40;
constexpr int MENU_H = 16;
constexpr int MENU_X = PetRenderer::SCENE_W - MENU_W - 4;
constexpr int MENU_Y = 4;

inline bool onMenuButton(const Input& in) {
  return in.x >= MENU_X && in.x < MENU_X + MENU_W && in.y >= MENU_Y &&
         in.y < MENU_Y + MENU_H;
}

}  // namespace arcade
