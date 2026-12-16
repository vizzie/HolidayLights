#pragma once
#include <Arduino.h>
#include <FastLED.h>

// Time between frames, in milliseconds. main.cpp (and the simulator) pace
// the render loop with this, and effects that are specified in real time
// (seconds, degrees/second) convert through the macros below, so changing
// it keeps those durations right. Effects tuned in "per frame" units
// (speeds, spawn chances) will speed up or slow down with it.
#define FRAME_MS 30
#define MS_TO_FRAMES(ms) ((uint16_t)((ms) / FRAME_MS))
#define SECONDS_TO_FRAMES(s) MS_TO_FRAMES((s) * 1000UL)

enum EffectId : uint8_t {
  EFFECT_CHASE,
  EFFECT_SPARKLE,
  EFFECT_VERTICAL_WIPE,
  EFFECT_DIAGONAL_WIPE,
  EFFECT_STRIPES,
  EFFECT_GRADIENT,
  EFFECT_STORM,     // candlelight, lightning, then purple slime oozes down
  EFFECT_HEARTBEAT, // lub-dub pulse that speeds up, then flatlines
  EFFECT_GHOST,     // pale glow drifting across the openings
  EFFECT_CHRISTMAS_LIGHTS, // multi-color bulb string; built-in colors, random flicker/blink
  EFFECT_SNOWFALL,         // flakes pile up on the ground and window tops, then melt
  EFFECT_SOLID, // holds a single flat color -- mainly for testing
};

// Renders one frame of `effect` into `leds`. Effects that need two
// reference colors sample them from `palette`; `frame` is the animation
// clock and is expected to increment by 1 on every call.
void renderEffect(EffectId effect, CRGB *leds, uint16_t numLeds,
                   const TProgmemRGBPalette16 &palette, uint16_t frame);

// Sets the flat color EFFECT_SOLID holds (defaults to white). Takes a
// literal CRGB rather than a palette index -- for testing/calibration you
// usually want an exact, known color, not whatever a season's palette maps
// to.
void setSolidColor(CRGB color);
