#include "effects.h"
#include "pixel_map.h"

static bool sameColor(const CRGB &a, const CRGB &b) {
  return a.r == b.r && a.g == b.g && a.b == b.b;
}

// 0 -> 255 -> 0 over one 0-255 cycle of t; a cheap smooth-ish oscillator.
static uint8_t triangle8(uint8_t t) {
  return t < 128 ? (uint8_t)(t * 2) : (uint8_t)((255 - t) * 2);
}

// Collects the palette indices (0, 16, ... 240) whose colors pass `test`,
// so effects can pick e.g. "the warm colors" from whatever palette the
// season uses. Falls back to every index if none pass. Returns the count.
typedef bool (*ColorTest)(const CRGB &c);
static uint8_t collectPaletteIndices(const TProgmemRGBPalette16 &palette, ColorTest test,
                                     uint8_t out[16]) {
  uint8_t n = 0;
  for (uint8_t k = 0; k < 16; k++) {
    if (test(ColorFromPalette(palette, k * 16))) {
      out[n++] = k * 16;
    }
  }
  if (n == 0) {
    for (uint8_t k = 0; k < 16; k++) {
      out[n++] = k * 16;
    }
  }
  return n;
}

static bool isWarm(const CRGB &c) { return c.r > c.b && c.r >= c.g; }
static bool isPurple(const CRGB &c) { return c.b > c.g && c.b >= c.r; }

// Linear blend from a to b; amount 0 = all a, 255 = (almost) all b.
static CRGB mixColor(const CRGB &a, const CRGB &b, uint8_t amount) {
  return CRGB((uint8_t)(a.r + (((int16_t)b.r - a.r) * amount >> 8)),
              (uint8_t)(a.g + (((int16_t)b.g - a.g) * amount >> 8)),
              (uint8_t)(a.b + (((int16_t)b.b - a.b) * amount >> 8)));
}

// Finds the palette's distinct colors and writes the palette index (0, 16,
// ... 240) of each one's first appearance to `out`, in random order. Palettes
// repeat colors -- the Christmas one is half red -- so picking by index would
// favor the repeated ones; this treats each color equally. Returns the count.
static uint8_t shuffledDistinctIndices(const TProgmemRGBPalette16 &palette, uint8_t out[16]) {
  uint8_t n = 0;
  for (uint8_t k = 0; k < 16; k++) {
    CRGB c = ColorFromPalette(palette, k * 16);
    bool seen = false;
    for (uint8_t d = 0; d < n; d++) {
      if (sameColor(ColorFromPalette(palette, out[d]), c)) {
        seen = true;
        break;
      }
    }
    if (!seen) {
      out[n++] = k * 16;
    }
  }
  for (uint8_t k = 0; k + 1 < n; k++) {
    uint8_t pick = k + random8(n - k); // Fisher-Yates shuffle
    uint8_t t = out[k];
    out[k] = out[pick];
    out[pick] = t;
  }
  return n;
}

// Picks up to three different colors from the palette at random, for the
// effects that use a small trio instead of the whole palette. If the palette
// has fewer than three distinct colors, returns however many it has. Returns
// the count.
static uint8_t pickThreeColors(const TProgmemRGBPalette16 &palette, CRGB out[3]) {
  uint8_t distinct[16];
  uint8_t numDistinct = shuffledDistinctIndices(palette, distinct);
  uint8_t n = numDistinct < 3 ? numDistinct : 3;
  for (uint8_t k = 0; k < n; k++) {
    out[k] = ColorFromPalette(palette, distinct[k]);
  }
  return n;
}

// ---- Per-effect state, shared ----
// Only one effect runs at a time, so they all keep their state in one
// union instead of each holding its own RAM -- the 32u4 has very little.
// Every effect must therefore set up all of its state when it starts
// (justStarted); nothing survives a switch to another effect.
#define MAX_CHASE_PIXELS 12
#define NUM_DRIPS 10
#define BULB_EVENT_SLOTS 8
#define SNOWFALL_NUM_FLAKES 12
#define SNOWFALL_NUM_SIDES (NUM_SHAPES * 2) // left, right of each opening
#define SNOWFALL_TOP_BYTES 40               // 4-bit flake counts, one per top-row pixel

struct ChasePixel {
  int16_t position; // fixed-point, 0..(numLeds-1)<<CHASE_POS_SHIFT
  int16_t velocity; // fixed-point units/frame; sign = direction
  uint8_t paletteIndex;
};

struct Drip {
  uint16_t ledIndex;
  int8_t direction;   // -1: down a left side, +1: down a right side
  uint8_t remaining;  // LEDs left to travel before reaching the bottom
  uint8_t speed;      // fraction of an LED per frame, out of 256
  uint8_t subStep;    // accumulates speed; steps one LED on overflow
  uint8_t paletteIndex;
  bool active;
};

struct WipeState {
  int16_t threshold;
  uint16_t holdCounter;
  uint8_t colorFromIndex;
  uint8_t colorToIndex;
  bool started;
};

struct StormState {
  uint8_t phase;
  uint16_t timer;    // frames to the next strike, or frames into the current phase
  uint16_t progress; // slime depth from the top, in 1/16ths of a row
  uint8_t flash;
};

struct HeartState {
  uint8_t period;
  uint8_t beatFrame;
  uint8_t flatline; // frames of darkness left; 0 while beating
};

struct GhostState {
  int16_t x;
  uint8_t subStep;
  int8_t direction;
  uint16_t waitFrames; // frames until the next crossing; 0 while crossing
};

struct BulbEvent {
  uint16_t bulb;      // bulb number, not LED index
  uint8_t framesLeft; // 0 = slot free
  bool blink;         // true: goes dark; false: brightness flickers
};

struct SnowFlake {
  uint8_t side;   // index into snowPiles
  uint8_t row;    // pixels fallen from the top of that side
  uint8_t speed;  // 1/256ths of a pixel per frame; 0 = slot free
  uint8_t subStep;
  uint8_t level;  // this flake's brightness
};

union EffectScratch {
  struct {
    ChasePixel pixels[MAX_CHASE_PIXELS];
    uint8_t count;
  } chase;
  struct {
    Drip drips[NUM_DRIPS];
  } sparkle;
  WipeState vertWipe;
  struct {
    WipeState wipe;
    int16_t max;
    uint8_t corner; // 0: BL->TR, 1: TR->BL, 2: BR->TL, 3: TL->BR
  } diagWipe;
  struct {
    uint16_t offset; // own counter, so it wraps cleanly at a stripe-cycle boundary
    uint8_t subStep;
    uint8_t speed;
    uint8_t targetSpeed;
    CRGB colors[3];
    uint8_t numColors;
  } stripes;
  struct {
    CRGB colors[3];
    uint8_t numColors;
    uint32_t angle; // 0..2^32 is one full turn
    int16_t speed;  // rotation, in 1/16 degree per second
  } gradient;
  StormState storm;
  HeartState heart;
  GhostState ghost;
  BulbEvent bulbEvents[BULB_EVENT_SLOTS];
  struct {
    SnowFlake flakes[SNOWFALL_NUM_FLAKES];
    uint8_t piles[SNOWFALL_NUM_SIDES]; // flakes piled on each side
    uint8_t top[SNOWFALL_TOP_BYTES];
    uint8_t melt;
    // Intensity drifts toward a random target one step at a time, so the
    // snow swells and tapers (down to a complete lull) without lurching.
    uint8_t intensity;
    uint8_t target;
    uint8_t stepCount;
  } snow;
};
static EffectScratch scratch;

// Short names for the pieces above, so each effect reads as if the state
// were its own. References to a static fold away at compile time.
static ChasePixel (&chasePixels)[MAX_CHASE_PIXELS] = scratch.chase.pixels;
static uint8_t &numChasePixels = scratch.chase.count;
static Drip (&drips)[NUM_DRIPS] = scratch.sparkle.drips;
static WipeState &vertWipe = scratch.vertWipe;
static WipeState &diagWipe = scratch.diagWipe.wipe;
static int16_t &diagWipeMax = scratch.diagWipe.max;
static uint8_t &diagWipeCorner = scratch.diagWipe.corner;
static StormState &storm = scratch.storm;
static HeartState &heart = scratch.heart;
static GhostState &ghost = scratch.ghost;
static BulbEvent (&bulbEvents)[BULB_EVENT_SLOTS] = scratch.bulbEvents;
static SnowFlake (&snowFlakes)[SNOWFALL_NUM_FLAKES] = scratch.snow.flakes;
static uint8_t (&snowPiles)[SNOWFALL_NUM_SIDES] = scratch.snow.piles;
static uint8_t (&snowTop)[SNOWFALL_TOP_BYTES] = scratch.snow.top;
static uint8_t &snowMelt = scratch.snow.melt;
static uint8_t &snowIntensity = scratch.snow.intensity;
static uint8_t &snowTarget = scratch.snow.target;
static uint8_t &snowStepCount = scratch.snow.stepCount;

// ---- Linear: multiple independent pixels chasing along the wire ----
// Each has its own fixed-point position/velocity (avoids float math on the
// 32u4) and bounces off both ends. When two land on the same LED in the
// same frame, their colors multiply together instead of one overwriting
// the other -- since these are discrete LEDs, "overlap" can only mean
// "same index, same frame," there's no partial/sub-pixel overlap to blend.
#define MIN_CHASE_PIXELS 4
#define CHASE_POS_SHIFT 4 // fixed-point: 16 sub-positions per LED

static void startChasePixels(uint16_t numLeds, const TProgmemRGBPalette16 &palette) {
  numChasePixels = MIN_CHASE_PIXELS + random8(MAX_CHASE_PIXELS - MIN_CHASE_PIXELS + 1);
  int16_t maxPos = (int16_t)((numLeds - 1) << CHASE_POS_SHIFT);
  // Each pixel gets its own palette color; there are more pixels than
  // distinct colors in some palettes, so a few may share one.
  uint8_t colorIndices[16];
  uint8_t numColors = shuffledDistinctIndices(palette, colorIndices);
  for (uint8_t k = 0; k < numChasePixels; k++) {
    ChasePixel &p = chasePixels[k];
    // Spread starting positions evenly so they don't all bunch up at spawn.
    p.position = (numChasePixels > 1)
                     ? (int16_t)((int32_t)maxPos * k / (numChasePixels - 1))
                     : 0;
    uint8_t speed = 4 + random8(21); // 0.25 - 1.5 px/frame
    p.velocity = random8(2) ? (int16_t)speed : (int16_t)(-speed);
    p.paletteIndex = colorIndices[k % numColors];
  }
}

static void renderChase(CRGB *leds, uint16_t numLeds,
                         const TProgmemRGBPalette16 &palette, bool justStarted) {
  if (justStarted) {
    startChasePixels(numLeds, palette);
  }

  fadeToBlackBy(leds, numLeds, 32);

  int16_t maxPos = (int16_t)((numLeds - 1) << CHASE_POS_SHIFT);

  for (uint8_t k = 0; k < numChasePixels; k++) {
    ChasePixel &p = chasePixels[k];
    uint16_t idx = (uint16_t)(p.position >> CHASE_POS_SHIFT);
    CRGB color = ColorFromPalette(palette, p.paletteIndex);

    // Add into whatever's already there -- another pixel's head drawn
    // earlier this frame, or a still-fading trail from a recent pass --
    // instead of overwriting it, so overlapping tails brighten/blend
    // together instead of one replacing the other. Saturates at 255 per
    // channel (CRGB::operator+=), so it can't wrap around and glitch.
    leds[idx] += color;

    p.position += p.velocity;
    if (p.position < 0) {
      p.position = -p.position;
      p.velocity = (int16_t)(-p.velocity);
    } else if (p.position > maxPos) {
      p.position = (int16_t)(2 * maxPos - p.position);
      p.velocity = (int16_t)(-p.velocity);
    }
  }
}

// ---- 2D: dripping sparkles ----
// Two layers on top of a fading background:
//  - Drips start at an opening's top corner and run down its left or right
//    side all the way to the bottom, flickering as they fall. They walk the
//    strip by LED index rather than (x, y): going down the left side is
//    index - 1, going down the right side is index + 1.
//  - Twinkles flash random LEDs anywhere on the strip and fade out. They
//    need no state -- the per-frame fade does the decay.
#define DRIP_SPAWN_CHANCE 8    // out of 256, per idle drip slot per frame
#define TWINKLES_PER_FRAME 3   // max new twinkles per frame
#define TWINKLE_CHANCE 160     // out of 256, per twinkle attempt

static void spawnDrip(Drip &d, uint8_t paletteIndex) {
  uint8_t shape = random8(NUM_SHAPES);
  uint16_t start = 0;
  for (uint8_t s = 0; s < shape; s++) {
    start += (uint16_t)shapeAt(s).leftCount + shapeAt(s).topCount + shapeAt(s).rightCount;
  }
  ShapeGeometry g = shapeAt(shape);
  if (random8(2)) {
    d.ledIndex = start + g.leftCount - 1; // top of the left side
    d.direction = -1;
    d.remaining = g.leftCount - 1;
  } else {
    d.ledIndex = start + g.leftCount + g.topCount; // top of the right side
    d.direction = 1;
    d.remaining = g.rightCount - 1;
  }
  d.speed = 128 + random8(128); // 0.5 - 1 LED/frame
  d.subStep = 0;
  d.paletteIndex = paletteIndex;
  d.active = true;
}

// Moves a drip down its side at its own speed; deactivates it at the bottom.
static void advanceDrip(Drip &d) {
  uint16_t acc = (uint16_t)d.subStep + d.speed;
  d.subStep = (uint8_t)acc;
  if (acc > 255) {
    if (d.remaining == 0) {
      d.active = false; // reached the bottom
    } else {
      d.ledIndex += d.direction;
      d.remaining--;
    }
  }
}

static void renderSparkles(CRGB *leds, uint16_t numLeds,
                            const TProgmemRGBPalette16 &palette, bool justStarted) {
  if (justStarted) {
    memset(drips, 0, sizeof(drips)); // all slots idle
  }
  fadeToBlackBy(leds, numLeds, 40);

  for (uint8_t k = 0; k < TWINKLES_PER_FRAME; k++) {
    if (random8() < TWINKLE_CHANCE) {
      leds[random16(numLeds)] = ColorFromPalette(palette, random8());
    }
  }

  for (uint8_t i = 0; i < NUM_DRIPS; i++) {
    Drip &d = drips[i];
    if (!d.active) {
      if (random8() < DRIP_SPAWN_CHANCE) {
        spawnDrip(d, random8());
      }
      continue;
    }
    // Random flicker instead of a steady fade, so it keeps sparkling all
    // the way down; the background fade leaves a short trail behind it.
    leds[d.ledIndex] = ColorFromPalette(palette, d.paletteIndex, 160 + random8(96));
    advanceDrip(d);
  }
}

// ---- Shared wipe state: step through the palette one color at a time ----
// Each wipe sweeps the next palette color over the previous one, so the
// sequence goes color[0] -> color[1] -> color[2] ... and wraps back to the
// start. Step 16 across the 0-255 index range lands exactly on each of the
// palette's 16 defined colors in turn.
static const uint8_t WIPE_COLOR_STEP = 16;

// Advances to the next palette color, skipping entries identical to the
// current one -- several palettes repeat a color back to back (Red, Red,
// Orange, Orange, ...), and wiping a color over itself just looks stalled.
static void advanceWipeColors(WipeState &w, const TProgmemRGBPalette16 &palette) {
  w.colorFromIndex = w.colorToIndex;
  CRGB from = ColorFromPalette(palette, w.colorFromIndex);
  for (uint8_t tries = 0; tries < 16; tries++) {
    w.colorToIndex += WIPE_COLOR_STEP;
    if (!sameColor(ColorFromPalette(palette, w.colorToIndex), from)) {
      break;
    }
  }
  w.threshold = 0;
  w.holdCounter = 0;
}

// ---- 2D: hard-edge wipe up the y-axis ----
static const uint16_t VERTICAL_WIPE_HOLD_FRAMES = 40; // hold at the top before the next wipe

static void renderVerticalWipe(CRGB *leds, uint16_t numLeds,
                                const TProgmemRGBPalette16 &palette, uint16_t frame,
                                bool justStarted) {
  if (justStarted) {
    memset(&vertWipe, 0, sizeof(vertWipe));
  }
  if (!vertWipe.started) {
    vertWipe.started = true;
    advanceWipeColors(vertWipe, palette);
  }

  int16_t height = mappedHeight();
  CRGB colorFrom = ColorFromPalette(palette, vertWipe.colorFromIndex);
  CRGB colorTo = ColorFromPalette(palette, vertWipe.colorToIndex);
  for (uint16_t i = 0; i < numLeds; i++) {
    Point p = ledIndexToXY(i);
    leds[i] = (p.y <= vertWipe.threshold) ? colorTo : colorFrom;
  }

  if (vertWipe.threshold < height) {
    if (frame & 1) { // one row every other frame
      vertWipe.threshold++;
    }
  } else if (vertWipe.holdCounter < VERTICAL_WIPE_HOLD_FRAMES) {
    vertWipe.holdCounter++;
  } else {
    advanceWipeColors(vertWipe, palette);
  }
}

// ---- 2D: hard-edge wipe along a 45-degree diagonal, corner to corner ----
// Each wipe starts from a randomly chosen corner and sweeps to the opposite
// one, then holds briefly before picking a new corner and advancing to the
// next palette color.
static const uint16_t DIAGONAL_WIPE_HOLD_FRAMES = 20;


// Distance from `p` to the wipe's starting corner, measured along the
// chosen 45-degree diagonal -- 0 at the start corner, diagWipeMax at the
// opposite one.
static int16_t diagonalDistance(const Point &p, uint8_t cornerIndex,
                                 int16_t maxWidth, int16_t maxHeight) {
  switch (cornerIndex) {
  case 0:
    return p.x + p.y; // bottom-left -> top-right
  case 1:
    return (maxWidth - p.x) + (maxHeight - p.y); // top-right -> bottom-left
  case 2:
    return (maxWidth - p.x) + p.y; // bottom-right -> top-left
  default:
    return p.x + (maxHeight - p.y); // top-left -> bottom-right
  }
}

static void startNextDiagonalWipe(const TProgmemRGBPalette16 &palette) {
  diagWipeCorner = random8(4);
  diagWipeMax = mappedCompressedWidth() + mappedHeight();
  advanceWipeColors(diagWipe, palette);
}

static void renderDiagonalWipe(CRGB *leds, uint16_t numLeds,
                                const TProgmemRGBPalette16 &palette, uint16_t frame,
                                bool justStarted) {
  (void)frame; // progress is tracked in diagWipe, not the global frame clock
  if (justStarted) {
    memset(&diagWipe, 0, sizeof(diagWipe));
  }
  if (!diagWipe.started) {
    diagWipe.started = true;
    startNextDiagonalWipe(palette);
  }

  CRGB colorFrom = ColorFromPalette(palette, diagWipe.colorFromIndex);
  CRGB colorTo = ColorFromPalette(palette, diagWipe.colorToIndex);
  // Compressed x -- the wipe treats the three openings as one continuous
  // strip, without the physically real but unlit gaps between them eating
  // into the sweep's travel (see ledIndexToCompressedXY).
  int16_t maxWidth = mappedCompressedWidth();
  int16_t maxHeight = mappedHeight();
  for (uint16_t i = 0; i < numLeds; i++) {
    Point p = ledIndexToCompressedXY(i);
    int16_t d = diagonalDistance(p, diagWipeCorner, maxWidth, maxHeight);
    leds[i] = (d <= diagWipe.threshold) ? colorTo : colorFrom;
  }

  if (diagWipe.threshold < diagWipeMax) {
    diagWipe.threshold++;
  } else if (diagWipe.holdCounter < DIAGONAL_WIPE_HOLD_FRAMES) {
    diagWipe.holdCounter++;
  } else {
    startNextDiagonalWipe(palette);
  }
}

// ---- Linear: 10-pixel stripes chasing along the wire ----
// Each stripe is the next of three colors picked at random from the palette
// each time the effect starts, so every run uses a different trio. The
// picked colors are all different, so neighboring stripes never merge into
// one double-width stripe.
//
// Speed drifts: it eases toward a randomly chosen target by one small step
// per frame, and picks a new target once it arrives, so the stripes gently
// speed up and slow down without ever lurching. Speeds are in 1/256ths of
// an LED per frame.
static const uint8_t STRIPE_MIN_SPEED = 32;  // ~0.13 LED/frame, ~4 LEDs/s
static const uint8_t STRIPE_MAX_SPEED = 255; // 1 LED/frame, ~30 LEDs/s

static void renderStripes(CRGB *leds, uint16_t numLeds,
                           const TProgmemRGBPalette16 &palette, bool justStarted) {
  const uint16_t stripeWidth = 10;
  uint16_t &offset = scratch.stripes.offset;
  uint8_t &subStep = scratch.stripes.subStep;
  uint8_t &speed = scratch.stripes.speed;
  uint8_t &targetSpeed = scratch.stripes.targetSpeed;
  CRGB (&colors)[3] = scratch.stripes.colors;
  uint8_t &numColors = scratch.stripes.numColors;

  if (justStarted) {
    offset = 0;
    subStep = 0;
    speed = 128;
    targetSpeed = 128;
    numColors = pickThreeColors(palette, colors);
  }

  uint16_t cycleLength = numColors * stripeWidth;
  offset %= cycleLength;
  for (uint16_t i = 0; i < numLeds; i++) {
    uint16_t block = ((i + offset) % cycleLength) / stripeWidth;
    leds[i] = colors[block];
  }

  // One step per frame: a full min-to-max swing takes ~5 seconds.
  if (speed < targetSpeed) {
    speed++;
  } else if (speed > targetSpeed) {
    speed--;
  } else {
    targetSpeed = STRIPE_MIN_SPEED + random8(STRIPE_MAX_SPEED - STRIPE_MIN_SPEED + 1);
  }
  uint16_t acc = (uint16_t)subStep + speed;
  subStep = (uint8_t)acc;
  offset += acc >> 8;
}

// ---- 2D: slow-drifting gradient that slowly rotates ----
// Blends through three colors picked at random from the palette each time
// the effect starts, looping back from the last to the first so the drift
// never has a seam. The direction the colors run in rotates around the
// house: 0 degrees runs bottom to top, 90 left to right, and so on
// clockwise. The rotation speed itself wanders like a drunk walk, a little
// at a time, within +/- GRADIENT_SPEED_VARIATION of its starting speed.
#define GRADIENT_START_ANGLE 0      // degrees clockwise from "bottom to top"
#define GRADIENT_ROTATION_SPEED 0   // degrees/second: + clockwise, - counter-clockwise, 0 = none
#define GRADIENT_SPEED_VARIATION 60  // degrees/second the speed may wander either way; 0 = steady

#define GRADIENT_ANGLE_PER_DEGREE 11930465UL // 2^32 / 360
// Angle added per frame at 1/16 degree/second: 2^32/360/16 per second.
#define GRADIENT_ANGLE_STEP (745654L * FRAME_MS / 1000)
#define GRADIENT_WANDER_FRAMES MS_TO_FRAMES(120) // between nudges to the speed

// sin of a 16-bit angle (65536 = one turn) scaled to +/-256, interpolated from
// a quarter-wave table in flash. FastLED's sin16 keeps its table in RAM on
// AVR, which costs more than this table does.
static const uint16_t SIN_QUARTER[17] PROGMEM = {0, 25, 50, 74, 98, 121, 142, 162, 181, 198, 213, 226, 237, 245, 251, 255, 256};

static int16_t quarterSine(uint16_t w) { // w: 0..0x4000 -> 0..256
  uint8_t i = (uint8_t)(w >> 10);
  uint16_t a, b;
  memcpy_P(&a, &SIN_QUARTER[i], sizeof(a));
  memcpy_P(&b, &SIN_QUARTER[i + 1], sizeof(b));
  return (int16_t)(a + (((int32_t)b - a) * (w & 1023) >> 10));
}

static int16_t sin256(uint16_t theta) {
  uint16_t w = theta & 0x3FFF;
  int16_t v = quarterSine((theta & 0x4000) ? (uint16_t)(0x4000 - w) : w);
  return (theta & 0x8000) ? (int16_t)-v : v;
}

static void renderGradient(CRGB *leds, uint16_t numLeds,
                            const TProgmemRGBPalette16 &palette, uint16_t frame,
                            bool justStarted) {
  CRGB (&colors)[3] = scratch.gradient.colors;
  uint8_t &numColors = scratch.gradient.numColors;
  uint32_t &angle = scratch.gradient.angle;
  int16_t &speed = scratch.gradient.speed;
  if (justStarted) {
    numColors = pickThreeColors(palette, colors);
    angle = (uint32_t)(((GRADIENT_START_ANGLE % 360) + 360) % 360) * GRADIENT_ANGLE_PER_DEGREE;
    speed = GRADIENT_ROTATION_SPEED * 16;
  }

  // Rotate, and every few frames nudge the speed up or down a bit.
  const int16_t baseSpeed = GRADIENT_ROTATION_SPEED * 16;
  const int16_t range = GRADIENT_SPEED_VARIATION * 16;
  if (range > 0 && frame % GRADIENT_WANDER_FRAMES == 0) {
    int16_t nudge = range / 16 > 0 ? range / 16 : 1;
    speed += random8(2) ? nudge : -nudge;
    if (speed > baseSpeed + range) {
      speed = baseSpeed + range;
    } else if (speed < baseSpeed - range) {
      speed = baseSpeed - range;
    }
  }
  angle += (uint32_t)((int32_t)speed * GRADIENT_ANGLE_STEP);

  const uint16_t segment = 256; // position units per color-to-color blend
  uint16_t cycle = numColors * segment;
  int16_t width = mappedWidth();
  int16_t height = mappedHeight();

  // The colors run along direction (sin, cos) of the angle, measured from
  // the center of the house. Scale positions so one cycle spans the whole
  // house's extent along that direction: at 0 degrees that's exactly the
  // height, at 90 it's the width.
  uint16_t theta = (uint16_t)(angle >> 16);
  int32_t s = sin256(theta); // +/-256
  int32_t c = sin256(theta + 0x4000);
  int32_t half = (int32_t)(width / 2) * (s < 0 ? -s : s) + (int32_t)(height / 2) * (c < 0 ? -c : c);
  if (half < 1) {
    half = 1;
  }
  int32_t scale = ((int32_t)(cycle - 1) << 16) / (2 * half);

  // Drift ~30s per full cycle; 65536 frames is a whole number of cycles for
  // 3 colors, so the frame counter wrapping doesn't cause a jump.
  uint16_t phase = (uint16_t)((uint32_t)frame * cycle / 1024);
  for (uint16_t i = 0; i < numLeds; i++) {
    Point p = ledIndexToXY(i);
    int32_t proj = (int32_t)(p.x - width / 2) * s + (int32_t)(p.y - height / 2) * c;
    int32_t pos0 = ((proj + half) * scale) >> 16;
    if (pos0 < 0) {
      pos0 = 0;
    } else if (pos0 > cycle - 1) {
      pos0 = cycle - 1;
    }
    uint16_t pos = ((uint16_t)pos0 + phase) % cycle;
    uint8_t from = pos / segment;
    uint8_t to = (from + 1) % numColors;
    leds[i] = mixColor(colors[from], colors[to], (uint8_t)(pos % segment));
  }
}

// ---- 2D: haunted-house lightning storm ----
// Every LED flickers like candlelight in the palette's warm colors, each at
// its own pace. Then lightning strikes: a first flash, a moment of
// darkness, then a stronger second flash. Purple slime oozes down from the
// tops of the openings until it covers the whole strip, sits there for a
// few seconds, then slowly fades back into the candlelight. The next strike
// comes 10-30 seconds after that. The flash is literal white -- no palette
// color reads as lightning.
#define STORM_MIN_GAP_FRAMES SECONDS_TO_FRAMES(10)
#define STORM_MAX_GAP_FRAMES SECONDS_TO_FRAMES(30)
#define SLIME_SPEED 5             // 1/16ths of a row per frame: top to bottom in ~8s
#define SLIME_MAX_LAG 15          // rows some sides trail behind others, for an uneven drip
#define SLIME_HOLD_FRAMES SECONDS_TO_FRAMES(5) // fully covered
#define SLIME_FADE_FRAMES SECONDS_TO_FRAMES(4) // fading back to candlelight

// Flash brightness for each frame of a strike. After the last entry the
// flash decays smoothly instead.
static const uint8_t STRIKE_LEVELS[] = {180, 90, 0, 0, 0, 255};
static const uint8_t STRIKE_LENGTH = sizeof(STRIKE_LEVELS);

enum StormPhase : uint8_t { STORM_CANDLES, STORM_STRIKE, SLIME_FALL, SLIME_HOLD, SLIME_FADE };

static void renderStorm(CRGB *leds, uint16_t numLeds, const TProgmemRGBPalette16 &palette,
                        uint16_t frame, bool justStarted) {
  if (justStarted) {
    memset(&storm, 0, sizeof(storm));
    storm.phase = STORM_CANDLES;
    storm.timer = SECONDS_TO_FRAMES(3); // first strike after ~3s, so it shows up quickly
    storm.flash = 0;
  }

  bool blackout = false;
  switch (storm.phase) {
  case STORM_CANDLES:
    if (--storm.timer == 0) {
      storm.phase = STORM_STRIKE;
    }
    break;
  case STORM_STRIKE:
    storm.flash = STRIKE_LEVELS[storm.timer];
    blackout = (storm.flash == 0); // the dark gap between the two flashes
    if (++storm.timer == STRIKE_LENGTH) {
      storm.phase = SLIME_FALL;
      storm.progress = 0;
    }
    break;
  case SLIME_FALL:
    storm.progress += SLIME_SPEED;
    if (storm.progress >= (uint16_t)(mappedHeight() + SLIME_MAX_LAG + 1) * 16) {
      storm.phase = SLIME_HOLD;
      storm.timer = 0;
    }
    break;
  case SLIME_HOLD:
    if (++storm.timer == SLIME_HOLD_FRAMES) {
      storm.phase = SLIME_FADE;
      storm.timer = 0;
    }
    break;
  case SLIME_FADE:
    if (++storm.timer == SLIME_FADE_FRAMES) {
      storm.phase = STORM_CANDLES;
      storm.timer = STORM_MIN_GAP_FRAMES +
                    random16(STORM_MAX_GAP_FRAMES - STORM_MIN_GAP_FRAMES + 1);
    }
    break;
  }
  if (storm.phase != STORM_STRIKE) {
    storm.flash = (uint8_t)(((uint16_t)storm.flash * 220) >> 8);
  }

  bool slime = (storm.phase == SLIME_FALL || storm.phase == SLIME_HOLD ||
                storm.phase == SLIME_FADE);
  uint8_t fadeAmount = (storm.phase == SLIME_FADE)
                           ? (uint8_t)((uint32_t)storm.timer * 255 / SLIME_FADE_FRAMES)
                           : 0;
  int16_t height = mappedHeight();
  int16_t slimeRows = (int16_t)(storm.progress / 16);
  uint8_t warm[16];
  uint8_t numWarm = collectPaletteIndices(palette, isWarm, warm);
  uint8_t purples[16];
  uint8_t numPurples = collectPaletteIndices(palette, isPurple, purples);

  for (uint16_t i = 0; i < numLeds; i++) {
    // Cheap per-LED hash gives each LED its own fixed colors, flicker
    // speeds and phase, so no per-LED state is needed.
    uint8_t h = (uint8_t)(i * 167 + 71);
    CRGB candle = CRGB::Black;
    if (!blackout) {
      uint8_t flicker = 60 + triangle8((uint8_t)(frame * (3 + (h & 3))) + h) / 4 +
                        triangle8((uint8_t)(frame * (7 + (h >> 6))) + (uint8_t)(h * 3)) / 5;
      if (random8() < 3) {
        flicker /= 2; // occasional sputter
      }
      candle = ColorFromPalette(palette, warm[h % numWarm], flicker);
    }

    CRGB c = candle;
    if (slime) {
      Point p = ledIndexToXY(i);
      // Each vertical side (one x per side) gets its own lag, so the slime
      // runs down the sides unevenly instead of as one flat line.
      uint8_t lag = (uint8_t)((p.x * 37 + 11) % (SLIME_MAX_LAG + 1));
      int16_t reach = slimeRows - lag; // rows covered on this side
      int16_t depth = height - p.y;    // rows below the top
      if (depth <= reach) {
        // Slow wet shimmer; the leading edge is a brighter, heavier drop.
        uint8_t level = 150 + triangle8((uint8_t)(frame + h)) / 5;
        if (storm.phase == SLIME_FALL && reach - depth < 2) {
          level = 255;
        }
        CRGB goo = ColorFromPalette(palette, purples[h % numPurples], level);
        c = mixColor(goo, candle, fadeAmount);
      }
    }
    c += CRGB(storm.flash, storm.flash, storm.flash);
    leds[i] = c;
  }
}

// ---- 2D: heartbeat ----
// The whole house pulses in pure red (not a palette color) with a lub-dub
// rhythm that slowly speeds up, then flatlines into darkness for a few
// seconds before starting again.
#define HEART_START_PERIOD 45     // frames per beat at the start (~44 bpm)
#define HEART_END_PERIOD 16       // frames per beat at the end (~125 bpm)
#define HEART_DUB_DELAY 7         // frames from "lub" to "dub"
#define HEART_DECAY 35            // brightness lost per frame after each thump
#define HEART_GLOW 24             // resting brightness between beats
#define HEART_FLATLINE_FRAMES MS_TO_FRAMES(3600) // darkness before restarting

// Brightness `t` frames after a thump that peaked at `peak`.
static uint8_t thump(uint8_t t, uint8_t peak) {
  uint16_t drop = (uint16_t)t * HEART_DECAY;
  return drop < peak ? (uint8_t)(peak - drop) : 0;
}

static void renderHeartbeat(CRGB *leds, uint16_t numLeds, bool justStarted) {
  if (justStarted) {
    heart.period = HEART_START_PERIOD;
    heart.beatFrame = 0;
    heart.flatline = 0;
  }

  uint8_t level = 0;
  if (heart.flatline > 0) {
    if (--heart.flatline == 0) {
      heart.period = HEART_START_PERIOD;
      heart.beatFrame = 0;
    }
  } else {
    uint8_t t = heart.beatFrame;
    uint8_t lub = thump(t, 255);
    uint8_t dub = (t >= HEART_DUB_DELAY) ? thump(t - HEART_DUB_DELAY, 170) : 0;
    level = lub > dub ? lub : dub;
    if (level < HEART_GLOW) {
      level = HEART_GLOW;
    }
    if (++heart.beatFrame >= heart.period) {
      heart.beatFrame = 0;
      if (heart.period > HEART_END_PERIOD) {
        heart.period--; // each beat a little faster
      } else {
        heart.flatline = HEART_FLATLINE_FRAMES;
      }
    }
  }

  fill_solid(leds, numLeds, CRGB(level, 0, 0)); // CRGB::Red (255,0,0) scaled by level
}

// ---- 2D: passing ghost ----
// A soft pale glow drifts slowly across the house at its real (x, y), so it
// vanishes while crossing the unlit gaps between openings and reappears in
// the next one. It bobs up and down near the tops of the openings as it
// goes, then waits a few seconds and crosses again in a random direction.
// The house stays faintly lit in the palette's colors behind it.
#define GHOST_RADIUS 14     // LEDs
#define GHOST_SPEED 80      // 1/256ths of an LED per frame, ~14s to cross
#define GHOST_BACKGROUND 30 // brightness of the faint palette glow behind it

static void renderGhost(CRGB *leds, uint16_t numLeds, const TProgmemRGBPalette16 &palette,
                        uint16_t frame, bool justStarted) {
  int16_t width = mappedWidth();
  if (justStarted) {
    memset(&ghost, 0, sizeof(ghost));
    ghost.direction = 1;
    ghost.waitFrames = SECONDS_TO_FRAMES(1);
  }

  if (ghost.waitFrames > 0) {
    if (--ghost.waitFrames == 0) {
      ghost.direction = random8(2) ? 1 : -1;
      ghost.x = (ghost.direction > 0) ? -GHOST_RADIUS : width + GHOST_RADIUS;
      ghost.subStep = 0;
    }
  } else {
    uint16_t acc = (uint16_t)ghost.subStep + GHOST_SPEED;
    ghost.subStep = (uint8_t)acc;
    ghost.x += (acc >> 8) * ghost.direction;
    if (ghost.x < -GHOST_RADIUS || ghost.x > width + GHOST_RADIUS) {
      ghost.waitFrames = SECONDS_TO_FRAMES(1) + random16(SECONDS_TO_FRAMES(4)); // ~1-5s before the next pass
    }
  }

  int16_t ghostY = 44 + triangle8((uint8_t)(frame * 2)) / 16; // bobs over ~4s
  const int16_t radiusSq = GHOST_RADIUS * GHOST_RADIUS;
  bool visible = (ghost.waitFrames == 0);
  uint8_t wisp = 200 + random8(56); // slight shimmer

  for (uint16_t i = 0; i < numLeds; i++) {
    uint8_t h = (uint8_t)(i * 167 + 71);
    CRGB c = ColorFromPalette(palette, h, GHOST_BACKGROUND);
    if (visible) {
      Point p = ledIndexToXY(i);
      int16_t dx = p.x - ghost.x;
      int16_t dy = p.y - ghostY;
      if (dx > -GHOST_RADIUS && dx < GHOST_RADIUS && dy > -GHOST_RADIUS && dy < GHOST_RADIUS) {
        int16_t distSq = dx * dx + dy * dy;
        if (distSq < radiusSq) {
          uint8_t level = (uint8_t)(255 - (uint16_t)distSq * 255 / radiusSq);
          level = (uint8_t)(((uint16_t)level * level) >> 8); // soften the edge
          level = (uint8_t)(((uint16_t)level * wisp) >> 8);
          // Pale blue-white.
          c += CRGB((uint8_t)(((uint16_t)level * 200) >> 8),
                    (uint8_t)(((uint16_t)level * 220) >> 8), level);
        }
      }
    }
    leds[i] = c;
  }
}

// ---- Christmas lights: a multi-color string of bulbs, a few misbehaving ----
// Ignores the season's palette -- these are the classic bulb colors. Bulbs
// are spaced along the strip with 1 or 2 dark pixels (the "wire") between
// them; both the spacing and each bulb's color come from the bulb's number,
// so there's no per-LED state. All bulbs glow steadily except a handful of
// "misbehaving" ones tracked below, which either flicker (brightness
// jitters) or blink (briefly go dark) and then settle back.
#define NUM_BULB_COLORS 5
#define BULB_EVENT_CHANCE 2 // out of 256, per frame, when a slot is free

static CRGB bulbColor(uint16_t n) {
  // Stepping 3 through 5 colors (plus a shift per group of 5) means
  // neighboring bulbs never share a color.
  switch ((uint16_t)(n * 3 + n / 5) % NUM_BULB_COLORS) {
  case 0:
    return CRGB(255, 0, 0); // red
  case 1:
    return CRGB(0, 255, 0); // green
  case 2:
    return CRGB(0, 40, 255); // blue
  case 3:
    return CRGB(255, 90, 0); // amber
  default:
    return CRGB(255, 190, 20); // warm yellow
  }
}

// Dark pixels between bulb n and bulb n+1: 1 or 2, pseudo-random but fixed.
static uint8_t bulbGap(uint16_t n) {
  return 1 + ((uint8_t)(n * 167 + 71) >> 7);
}

static CRGB scaleColor(const CRGB &c, uint8_t level) {
  return CRGB((uint8_t)(((uint16_t)c.r * level) >> 8),
              (uint8_t)(((uint16_t)c.g * level) >> 8),
              (uint8_t)(((uint16_t)c.b * level) >> 8));
}

static void renderChristmasLights(CRGB *leds, uint16_t numLeds, bool justStarted) {
  if (justStarted) {
    for (uint8_t k = 0; k < BULB_EVENT_SLOTS; k++) {
      bulbEvents[k].framesLeft = 0;
    }
  }

  fill_solid(leds, numLeds, CRGB::Black);

  uint16_t n = 0; // bulbs placed so far
  for (uint16_t i = 0; i < numLeds; i += 1 + bulbGap(n), n++) {
    CRGB c = bulbColor(n);
    for (uint8_t k = 0; k < BULB_EVENT_SLOTS; k++) {
      const BulbEvent &e = bulbEvents[k];
      if (e.framesLeft == 0 || e.bulb != n) {
        continue;
      }
      if (e.blink) {
        c = CRGB::Black;
      } else {
        // Mostly near full with sudden dips, like a loose bulb.
        c = scaleColor(c, random8(3) ? (uint8_t)(180 + random8(76)) : (uint8_t)(20 + random8(100)));
      }
    }
    leds[i] = c;
  }

  for (uint8_t k = 0; k < BULB_EVENT_SLOTS; k++) {
    BulbEvent &e = bulbEvents[k];
    if (e.framesLeft > 0) {
      e.framesLeft--;
    } else if (random8() < BULB_EVENT_CHANCE) {
      e.bulb = random16(n);
      e.blink = random8(2);
      e.framesLeft = e.blink ? 4 + random8(10) : 10 + random8(25);
    }
  }
}

// ---- Snowfall: flakes fall, pile up, and melt away ----
// White only (not a palette color). Flakes drift down the sides of each
// opening and land on a pile that grows up from the bottom end of that side;
// every 4 flakes add one pixel of pile height, and the pixel at the top of a
// pile is dimmed to show a partial pixel (1-3 flakes). Other flakes land on
// top of the openings: each top-row pixel holds up to 4 flakes, shown as its
// brightness. The snowfall rate itself swells and tapers over time. Every flake in a pile melts independently, so a pile of N
// flakes loses one at N times the per-flake chance. The per-flake rate is
// picked each time the effect starts: a slow melt lets the piles grow tall,
// a fast one keeps them low.
#define SNOWFALL_FLAKES_PER_PIXEL 1
#define SNOWFALL_MAX_PILE 80       // flakes per side (20 pixels)
#define SNOWFALL_SPAWN_CHANCE 28   // out of 256, per frame per free slot, at full intensity
#define SNOWFALL_TOP_CHANCE 32     // out of 256, per frame a flake lands on a top row, at full intensity
#define SNOWFALL_INTENSITY_STEP MS_TO_FRAMES(120) // frames per step of intensity: a full swing takes ~30s
#define SNOWFALL_MIN_MELT 16       // out of 65536, per flake per frame (~2 min lifetime)
#define SNOWFALL_MELT_SPREAD 95    // up to +95 (~20s lifetime)

static uint8_t snowTopCount(uint8_t t) {
  return (snowTop[t >> 1] >> ((t & 1) * 4)) & 0x0F;
}

static void setSnowTopCount(uint8_t t, uint8_t count) {
  uint8_t shift = (t & 1) * 4;
  snowTop[t >> 1] = (snowTop[t >> 1] & ~(0x0F << shift)) | (count << shift);
}

// Brightness of a pile pixel holding `quarters` of a full pixel (1-4). The
// base level varies per LED so the pile has some texture.
static CRGB snowPixel(uint16_t ledIndex, uint8_t quarters) {
  uint8_t base = 150 +(uint8_t)(ledIndex * 167 + 71) % 90;
  uint8_t level = (uint8_t)(((uint16_t)base * quarters) >> 2);
  return CRGB(level, level, level);
}

static void renderSnowfall(CRGB *leds, uint16_t numLeds, bool justStarted) {
  if (justStarted) {
    memset(&scratch.snow, 0, sizeof(scratch.snow));
    snowMelt = SNOWFALL_MIN_MELT + random8(SNOWFALL_MELT_SPREAD + 1);
    snowIntensity = 128;
    snowTarget = random8();
  }

  if (++snowStepCount >= SNOWFALL_INTENSITY_STEP) {
    snowStepCount = 0;
    if (snowIntensity < snowTarget) {
      snowIntensity++;
    } else if (snowIntensity > snowTarget) {
      snowIntensity--;
    } else {
      snowTarget = random8();
    }
  }
  uint8_t spawnChance = (uint8_t)(((uint16_t)snowIntensity * SNOWFALL_SPAWN_CHANCE) >> 8);
  uint8_t topChance = (uint8_t)(((uint16_t)snowIntensity * SNOWFALL_TOP_CHANCE) >> 8);

  fill_solid(leds, numLeds, CRGB::Black);

  // Walk the openings once, drawing piles and top rows and recording where
  // each side's top LED is so flakes can be placed below.
  uint16_t sideTop[SNOWFALL_NUM_SIDES];   // LED index of the top of each side
  uint8_t sideLength[SNOWFALL_NUM_SIDES];
  uint16_t topStart[NUM_SHAPES];          // LED index of each top row's first pixel
  uint8_t topFirst[NUM_SHAPES];           // snowTop index of that pixel
  uint8_t topLength[NUM_SHAPES];
  uint16_t start = 0;
  uint8_t t = 0;
  for (uint8_t s = 0; s < NUM_SHAPES; s++) {
    ShapeGeometry g = shapeAt(s);
    sideTop[s * 2] = start + g.leftCount - 1;
    sideLength[s * 2] = g.leftCount;
    sideTop[s * 2 + 1] = start + g.leftCount + g.topCount;
    sideLength[s * 2 + 1] = g.rightCount;
    topStart[s] = start + g.leftCount;
    topFirst[s] = t;
    topLength[s] = g.topCount;
    t += g.topCount;
    start += (uint16_t)g.leftCount + g.topCount + g.rightCount;
  }

  // Piles: full pixels from the bottom end of the side, then a dimmer
  // partial pixel on top.
  for (uint8_t k = 0; k < SNOWFALL_NUM_SIDES; k++) {
    int8_t dir = (k & 1) ? 1 : -1; // direction down the strip
    uint16_t bottom = sideTop[k] + dir * (int16_t)(sideLength[k] - 1);
    uint8_t full = snowPiles[k] / SNOWFALL_FLAKES_PER_PIXEL;
    uint8_t part = snowPiles[k] % SNOWFALL_FLAKES_PER_PIXEL;
    for (uint8_t j = 0; j < full; j++) {
      uint16_t idx = bottom - dir * (int16_t)j;
      leds[idx] = snowPixel(idx, SNOWFALL_FLAKES_PER_PIXEL);
    }
    if (part) {
      uint16_t idx = bottom - dir * (int16_t)full;
      leds[idx] = snowPixel(idx, part);
    }
  }

  // Top rows.
  for (uint8_t s = 0; s < NUM_SHAPES; s++) {
    for (uint8_t j = 0; j < topLength[s]; j++) {
      uint8_t count = snowTopCount(topFirst[s] + j);
      if (count) {
        leds[topStart[s] + j] = snowPixel(topStart[s] + j, count);
      }
    }
  }

  // Melt: each flake in a pile has the same small chance per frame.
  for (uint8_t k = 0; k < SNOWFALL_NUM_SIDES; k++) {
    if (snowPiles[k] > 0 && random16() < (uint16_t)snowPiles[k] * snowMelt) {
      snowPiles[k]--;
    }
  }
  for (uint8_t j = 0; j < t; j++) {
    uint8_t count = snowTopCount(j);
    if (count > 0 && random16() < (uint16_t)count * snowMelt) {
      setSnowTopCount(j, count - 1);
    }
  }

  // A flake lands on a random top-row pixel; it flashes bright for a frame.
  if (random8() < topChance) {
    uint8_t pick = random8(t);
    uint8_t count = snowTopCount(pick);
    if (count < SNOWFALL_FLAKES_PER_PIXEL) {
      setSnowTopCount(pick, count + 1);
      uint8_t s = 0;
      while (s < NUM_SHAPES - 1 && pick >= topFirst[s + 1]) {
        s++;
      }
      leds[topStart[s] + (pick - topFirst[s])] = CRGB::White;
    }
  }

  // Falling flakes.
  for (uint8_t i = 0; i < SNOWFALL_NUM_FLAKES; i++) {
    SnowFlake &f = snowFlakes[i];
    if (f.speed == 0) {
      if (random8() < spawnChance) {
        f.side = random8(SNOWFALL_NUM_SIDES);
        f.row = 0;
        f.speed = 24 + random8(57); // ~0.1 - 0.3 pixel/frame
        f.subStep = 0;
        f.level = 120 + random8(136);
      }
      continue;
    }
    uint8_t piled = (snowPiles[f.side] + SNOWFALL_FLAKES_PER_PIXEL - 1) / SNOWFALL_FLAKES_PER_PIXEL;
    if (f.row + piled + 1 >= sideLength[f.side]) {
      // Reached the top of the pile: join it (or just vanish if it's full).
      if (snowPiles[f.side] < SNOWFALL_MAX_PILE) {
        snowPiles[f.side]++;
      }
      f.speed = 0;
      continue;
    }
    int8_t dir = (f.side & 1) ? 1 : -1;
    leds[sideTop[f.side] + dir * (int16_t)f.row] = CRGB(f.level, f.level, f.level);
    uint16_t acc = (uint16_t)f.subStep + f.speed;
    f.subStep = (uint8_t)acc;
    f.row += acc >> 8;
  }
}

// ---- Solid: flat color, no motion -- mainly for testing/calibration ----
static CRGB solidColor = CRGB::White;

void setSolidColor(CRGB color) {
  solidColor = color;
}

static void renderSolid(CRGB *leds, uint16_t numLeds) {
  fill_solid(leds, numLeds, solidColor);
}

void renderEffect(EffectId effect, CRGB *leds, uint16_t numLeds,
                   const TProgmemRGBPalette16 &palette, uint16_t frame) {
  static EffectId lastEffect = (EffectId)0xFF; // sentinel: no effect run yet
  bool justStarted = (effect != lastEffect);
  lastEffect = effect;

  switch (effect) {
  case EFFECT_CHASE:
    renderChase(leds, numLeds, palette, justStarted);
    break;
  case EFFECT_SPARKLE:
    renderSparkles(leds, numLeds, palette, justStarted);
    break;
  case EFFECT_VERTICAL_WIPE:
    renderVerticalWipe(leds, numLeds, palette, frame, justStarted);
    break;
  case EFFECT_DIAGONAL_WIPE:
    renderDiagonalWipe(leds, numLeds, palette, frame, justStarted);
    break;
  case EFFECT_STRIPES:
    renderStripes(leds, numLeds, palette, justStarted);
    break;
  case EFFECT_GRADIENT:
    renderGradient(leds, numLeds, palette, frame, justStarted);
    break;
  case EFFECT_STORM:
    renderStorm(leds, numLeds, palette, frame, justStarted);
    break;
  case EFFECT_HEARTBEAT:
    renderHeartbeat(leds, numLeds, justStarted);
    break;
  case EFFECT_GHOST:
    renderGhost(leds, numLeds, palette, frame, justStarted);
    break;
  case EFFECT_CHRISTMAS_LIGHTS:
    renderChristmasLights(leds, numLeds, justStarted);
    break;
  case EFFECT_SNOWFALL:
    renderSnowfall(leds, numLeds, justStarted);
    break;
  case EFFECT_SOLID:
    renderSolid(leds, numLeds);
    break;
  }
}
