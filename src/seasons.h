#pragma once
#include <Arduino.h>
#include <FastLED.h>
#include "effects.h"

struct DateRange {
  uint8_t startMonth;
  uint8_t startDay;
  uint8_t endMonth;
  uint8_t endDay;
};

struct Season {
  DateRange range;
  const TProgmemRGBPalette16 *palette;
  const EffectId *effects; // cycles through these, one at a time
  uint8_t numEffects;
  const char *name; // for status reporting
};

// True if (month, day) falls within range, handling ranges that wrap the
// new year (e.g. Dec 31 - Jan 2).
bool dateInRange(uint8_t month, uint8_t day, const DateRange &range);

// Season tables live in flash (PROGMEM) to save scarce RAM, so seasons are
// read through these helpers instead of being dereferenced directly.

// Index of the season for (month, day). Always valid: when today doesn't
// fall inside any defined range (including before the real date has been
// fetched, i.e. month == 0), the default season's index is returned.
uint8_t activeSeasonIndex(uint8_t month, uint8_t day);

// Enumerate every season (the dated ones in calendar order, then the default
// season last) so the simulator can step through all the palettes.
uint8_t seasonCount();

// Copies season `index` out of flash into `out`. `out.effects` and
// `out.name` still point into flash: use seasonEffect()/seasonName().
void getSeason(uint8_t index, Season &out);

EffectId seasonEffect(const Season &season, uint8_t i);

// Copies the season's name into buf (empty if it has none).
void seasonName(const Season &season, char *buf, uint8_t size);

extern const TProgmemRGBPalette16 DefaultPalette;
