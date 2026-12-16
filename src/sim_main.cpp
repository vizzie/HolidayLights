// Desktop simulator. Runs the exact same effects.cpp/pixel_map.cpp/
// seasons.cpp as the real firmware -- only the entry point differs: instead
// of driving a physical WS2812 strip, this opens a real window and draws a
// dot per LED at its real (x, y). Uses SDL2 (brew install sdl2) rather than
// a terminal, since terminal escape-code rendering turned out to be
// unreliable across terminal emulators (VSCode's integrated terminal in
// particular) -- a real window sidesteps that whole class of problems.
#include <SDL.h>
#include <cstdio>
#include "pixel_map.h"
#include "seasons.h"
#include "effects.h"

#define NUM_LEDS 390
#define DOT_SIZE 6 // pixels per LED, full resolution -- no compression needed like the terminal version
#define MARGIN 50  // pixels of blank space around the outside of the display

CRGB leds[NUM_LEDS];

// Change these to preview a different date without waiting for the
// calendar -- same idea as FAKE_DATE_MONTH/DAY in the real main.cpp.
static uint8_t simMonth = 9;
static uint8_t simDay = 15;

static Season activeSeason;
static const TProgmemRGBPalette16 *currentPalette = &DefaultPalette;
static EffectId currentEffect = EFFECT_CHASE;
static uint8_t effectIndex = 0;
static uint8_t seasonIndex = 0;

static void setSeason(uint8_t index) {
  seasonIndex = index;
  getSeason(index, activeSeason);
  currentPalette = activeSeason.palette;
  effectIndex = 0;
  currentEffect = seasonEffect(activeSeason, 0);
}

static void applySeasonForToday() {
  setSeason(activeSeasonIndex(simMonth, simDay));
}

// direction is +1 or -1; wraps around either end.
static void stepEffect(int8_t direction) {
  effectIndex = (effectIndex + direction + activeSeason.numEffects) % activeSeason.numEffects;
  currentEffect = seasonEffect(activeSeason, effectIndex);
}

static void stepSeason(int8_t direction) {
  setSeason((seasonIndex + direction + seasonCount()) % seasonCount());
}

static const char *effectName(EffectId effect) {
  switch (effect) {
  case EFFECT_CHASE:
    return "Chase";
  case EFFECT_SPARKLE:
    return "Sparkle";
  case EFFECT_VERTICAL_WIPE:
    return "Vertical Wipe";
  case EFFECT_DIAGONAL_WIPE:
    return "Diagonal Wipe";
  case EFFECT_STRIPES:
    return "Stripes";
  case EFFECT_GRADIENT:
    return "Gradient";
  case EFFECT_STORM:
    return "Lightning Storm";
  case EFFECT_HEARTBEAT:
    return "Heartbeat";
  case EFFECT_GHOST:
    return "Passing Ghost";
  case EFFECT_CHRISTMAS_LIGHTS:
    return "Christmas Lights";
  case EFFECT_SNOWFALL:
    return "Snowfall";
  case EFFECT_SOLID:
    return "Solid";
  }
  return "?";
}

static void updateWindowTitle(SDL_Window *window) {
  char title[128];
  snprintf(title, sizeof(title), "HolidayLights sim -- %s | season %d/%d (z/x effect, a/s season)",
           effectName(currentEffect), seasonIndex + 1, seasonCount());
  SDL_SetWindowTitle(window, title);
}

int main() {
  applySeasonForToday();

  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
    return 1;
  }

  int windowW = (mappedWidth() + 1) * DOT_SIZE + 2 * MARGIN;
  int windowH = (mappedHeight() + 1) * DOT_SIZE + 2 * MARGIN;

  SDL_Window *window = SDL_CreateWindow("HolidayLights sim", SDL_WINDOWPOS_CENTERED,
                                         SDL_WINDOWPOS_CENTERED, windowW, windowH, 0);
  SDL_Renderer *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
  updateWindowTitle(window);
  SDL_RaiseWindow(window); // launched from a build, it would otherwise open behind the IDE

  int16_t maxHeight = mappedHeight();
  uint16_t frame = 0;
  bool running = true;

  while (running) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_QUIT) {
        running = false;
      } else if (event.type == SDL_KEYDOWN) {
        switch (event.key.keysym.sym) {
        case SDLK_x:
          stepEffect(+1);
          break;
        case SDLK_z:
          stepEffect(-1);
          break;
        case SDLK_s:
          stepSeason(+1);
          break;
        case SDLK_a:
          stepSeason(-1);
          break;
        default:
          continue;
        }
        updateWindowTitle(window);
      }
    }

    renderEffect(currentEffect, leds, NUM_LEDS, *currentPalette, frame);

    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    // Dark-gray fill behind each opening's bounding box, so the window/door
    // shapes read as actual openings rather than just floating LED dots.
    SDL_SetRenderDrawColor(renderer, 30, 30, 30, 255);
    for (uint8_t s = 0; s < NUM_SHAPES; s++) {
      ShapeGeometry shape = shapeAt(s);
      SDL_Rect shapeRect;
      shapeRect.x = MARGIN + shape.xOffset * DOT_SIZE;
      shapeRect.y = MARGIN + (maxHeight - (shape.yOffset + shape.leftCount)) * DOT_SIZE;
      shapeRect.w = shape.topCount * DOT_SIZE;
      shapeRect.h = shape.leftCount * DOT_SIZE;
      SDL_RenderFillRect(renderer, &shapeRect);
    }

    for (uint16_t i = 0; i < NUM_LEDS; i++) {
      Point p = ledIndexToXY(i);
      if (p.x < 0 || p.y < 0) {
        continue;
      }
      SDL_Rect rect;
      rect.x = MARGIN + p.x * DOT_SIZE;
      rect.y = MARGIN + (maxHeight - p.y) * DOT_SIZE; // flip: p.y=0 is the floor, screen y=0 is the top
      rect.w = DOT_SIZE;
      rect.h = DOT_SIZE;
      CRGB c = leds[i];
      SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, 255);
      SDL_RenderFillRect(renderer, &rect);
    }
    SDL_RenderPresent(renderer);

    frame++;
    SDL_Delay(FRAME_MS); // same pacing as the real firmware
  }

  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
