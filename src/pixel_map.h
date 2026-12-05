#pragma once
#include <Arduino.h>

// One entry per opening, left to right: window 1, window 2, door.
// Counts follow the physical wiring order: up the left side, across the
// top, down the right side. Coordinates are in "LED pitch" units, not
// inches — the strip has uniform LED spacing, so index differences within
// a run are already proportional to real-world distance.
//
struct ShapeGeometry {
  uint8_t leftCount;
  uint8_t topCount;
  uint8_t rightCount;
  int16_t xOffset; // x position of the left edge
  int16_t yOffset; // y position of the bottom edge (usually 0)
};

static const uint8_t NUM_SHAPES = 3;

// The geometry table lives in flash (PROGMEM) to save RAM; this copies one
// entry out.
ShapeGeometry shapeAt(uint8_t index);

struct Point {
  int16_t x;
  int16_t y;
};

// Maps a physical LED index to its (x, y) position, computed on the fly
// from the shape geometry above rather than a stored per-LED table — 390
// LEDs x 4 bytes would eat more than half the 32u4's RAM on top of the LED
// buffer itself.
Point ledIndexToXY(uint16_t i);

// Same as ledIndexToXY, but with the gaps between openings squeezed out of
// x -- for effects that should treat the openings as one continuous strip
// rather than pausing while crossing physically real but unlit gap space.
Point ledIndexToCompressedXY(uint16_t i);

uint16_t totalMappedLeds();
int16_t mappedWidth();
int16_t mappedHeight();
int16_t mappedCompressedWidth();
