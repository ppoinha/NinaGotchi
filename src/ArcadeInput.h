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

// Overlay button, drawn by Arcade after each game so every game has the same way
// back to the menu.  It sits in the top-right corner, inside the 24 px HUD band
// that every game reserves, so it never covers gameplay.
constexpr int MENU_W = 60;
constexpr int MENU_H = 22;
constexpr int MENU_X = PetRenderer::SCENE_W - MENU_W - 4;
constexpr int MENU_Y = 1;

inline bool onMenuButton(const Input& in) {
  return in.x >= MENU_X && in.x < MENU_X + MENU_W && in.y >= MENU_Y &&
         in.y < MENU_Y + MENU_H;
}

}  // namespace arcade
