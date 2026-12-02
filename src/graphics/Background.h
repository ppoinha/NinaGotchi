#pragma once

#include <Arduino.h>
#include <TFT_eSPI.h>

// The animated playfield (everything to the right of the 60 px sidebar).
//
// Coordinates inside this module are LOCAL to the playfield: (0,0) is the
// top-left of the 259x240 scene, not the screen.  The renderer draws the scene
// in horizontal strips (two off-screen sprites) so no single allocation has to
// be a full 150 KiB framebuffer; `ox`/`oy` translate local coordinates into the
// target surface (a strip, or the panel in the allocation-failure fallback).
namespace scene {

constexpr int W = 259;
constexpr int H = 240;

// Ground colour of a scene, used for the pet's contact shadow.
uint16_t groundColor(int index);

// Paint scene `index` at time `now`.  `ox`/`oy` are added to every coordinate
// (0,0 for the panel fallback; 0,-stripTop for an off-screen strip).
void draw(TFT_eSPI& g, int index, uint32_t now, int ox, int oy);

}  // namespace scene
