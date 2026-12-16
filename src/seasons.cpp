#include "seasons.h"

const TProgmemRGBPalette16 NewYearPalette PROGMEM = {
    CRGB::Gold,   CRGB::White,  CRGB::Silver, CRGB::Gold,
    CRGB::White,  CRGB::Gold,   CRGB::Silver, CRGB::White,
    CRGB::Gold,   CRGB::Silver, CRGB::White,  CRGB::Gold,
    CRGB::Silver, CRGB::Gold,   CRGB::White,  CRGB::Silver};

const TProgmemRGBPalette16 ValentinesPalette PROGMEM = {
    CRGB::Red,     CRGB::HotPink, CRGB::White,   CRGB::Crimson,
    CRGB::HotPink, CRGB::Red,     CRGB::Crimson, CRGB::White,
    CRGB::Red,     CRGB::White,   CRGB::HotPink, CRGB::Crimson,
    CRGB::White,   CRGB::Crimson, CRGB::Red,     CRGB::HotPink};

const TProgmemRGBPalette16 StPatricksPalette PROGMEM = {
    CRGB::Green,      CRGB::Gold,       CRGB::ForestGreen, CRGB::LimeGreen,
    CRGB::Gold,       CRGB::ForestGreen,CRGB::Green,       CRGB::LimeGreen,
    CRGB::ForestGreen,CRGB::LimeGreen,  CRGB::Gold,        CRGB::Green,
    CRGB::LimeGreen,  CRGB::Green,      CRGB::ForestGreen, CRGB::Gold};

// Easter's exact date moves every year and computing it needs a real
// calendar algorithm, which isn't worth it here -- this is a fixed
// "spring pastels" window that covers Easter most years instead.
const TProgmemRGBPalette16 SpringPalette PROGMEM = {
    CRGB::LightPink,  CRGB::LightYellow, CRGB::Lavender,   CRGB::PaleGreen,
    CRGB::LightYellow,CRGB::Lavender,    CRGB::PaleGreen,  CRGB::LightPink,
    CRGB::Lavender,   CRGB::PaleGreen,   CRGB::LightPink,  CRGB::LightYellow,
    CRGB::PaleGreen,  CRGB::LightPink,   CRGB::LightYellow,CRGB::Lavender};

const TProgmemRGBPalette16 IndependenceDayPalette PROGMEM = {
    CRGB::Red,      CRGB::White, CRGB::RoyalBlue, CRGB::Red,
    CRGB::White,    CRGB::Red,   CRGB::RoyalBlue, CRGB::White,
    CRGB::RoyalBlue,CRGB::Red,   CRGB::White,     CRGB::RoyalBlue,
    CRGB::Red,      CRGB::White, CRGB::RoyalBlue, CRGB::White};

const TProgmemRGBPalette16 HalloweenPalette PROGMEM = {
    CRGB::Orange,    CRGB::Orange,    CRGB::Orange,    CRGB::Orange,
    CRGB::White,     CRGB::Black,     CRGB::White,     CRGB::Black,
    CRGB::Green,     CRGB::Green,     CRGB::Green,     CRGB::Green,
    CRGB::Purple,    CRGB::Purple,    CRGB::Purple,    CRGB::Purple};

const TProgmemRGBPalette16 ThanksgivingPalette PROGMEM = {
    CRGB::OrangeRed,  CRGB::SaddleBrown, CRGB::Gold,       CRGB::DarkRed,
    CRGB::SaddleBrown,CRGB::Gold,        CRGB::DarkRed,    CRGB::OrangeRed,
    CRGB::Gold,       CRGB::DarkRed,     CRGB::OrangeRed,  CRGB::SaddleBrown,
    CRGB::DarkRed,    CRGB::OrangeRed,   CRGB::SaddleBrown,CRGB::Gold};

const TProgmemRGBPalette16 ChristmasPalette PROGMEM = {
    CRGB::Red,  CRGB::Red,   CRGB::Green, CRGB::Green,
    CRGB::Red,  CRGB::Red,  CRGB::Green, CRGB::Green,
    CRGB::Red,  CRGB::Red,   CRGB::Green,  CRGB::Green,
    CRGB::Red,  CRGB::Red, CRGB::Green,   CRGB::Green};

// Used whenever today doesn't fall inside any defined season below.
const TProgmemRGBPalette16 DefaultPalette PROGMEM = {
    CRGB::Red, CRGB::Red, CRGB::Orange, CRGB::Orange,
    CRGB::Yellow, CRGB::Yellow, CRGB::Green, CRGB::Green,
    CRGB::Cyan, CRGB::Cyan, CRGB::Blue, CRGB::Blue,
    CRGB::Purple, CRGB::Purple, CRGB::Magenta, CRGB::Magenta};

// Each season cycles through its own list of effects, one at a time --
// add/remove/reorder freely, order doesn't matter beyond that.
static const EffectId NewYearEffects[] PROGMEM = {EFFECT_SPARKLE, EFFECT_VERTICAL_WIPE, EFFECT_GRADIENT};
static const EffectId ValentinesEffects[] PROGMEM = {EFFECT_SPARKLE, EFFECT_GRADIENT};
static const EffectId StPatricksEffects[] PROGMEM = {EFFECT_CHASE, EFFECT_STRIPES};
static const EffectId SpringEffects[] PROGMEM = {EFFECT_GRADIENT, EFFECT_DIAGONAL_WIPE};
static const EffectId IndependenceEffects[] PROGMEM = {EFFECT_CHASE, EFFECT_SPARKLE, EFFECT_STRIPES, EFFECT_VERTICAL_WIPE, EFFECT_GRADIENT, EFFECT_DIAGONAL_WIPE};
static const EffectId HalloweenEffects[] PROGMEM = {EFFECT_STORM, EFFECT_HEARTBEAT, EFFECT_GHOST};
static const EffectId ThanksgivingEffects[] PROGMEM = {EFFECT_CHASE, EFFECT_GRADIENT};
static const EffectId ChristmasEffects[] PROGMEM = {EFFECT_SPARKLE, EFFECT_CHASE, EFFECT_VERTICAL_WIPE, EFFECT_SNOW, EFFECT_SNOWFALL, EFFECT_STRIPES, EFFECT_CHRISTMAS_LIGHTS, EFFECT_DIAGONAL_WIPE};
static const EffectId DefaultEffects[] PROGMEM = {EFFECT_CHASE, EFFECT_SPARKLE, EFFECT_STRIPES, EFFECT_VERTICAL_WIPE, EFFECT_GRADIENT, EFFECT_DIAGONAL_WIPE};

#define EFFECT_COUNT(arr) (sizeof(arr) / sizeof((arr)[0]))

// Names live in flash too; read them with seasonName().
static const char NewYearName[] PROGMEM = "New Year";
static const char ValentinesName[] PROGMEM = "Valentine's";
static const char StPatricksName[] PROGMEM = "St. Patrick's";
static const char SpringName[] PROGMEM = "Spring";
static const char IndependenceName[] PROGMEM = "Independence";
static const char HalloweenName[] PROGMEM = "Halloween";
static const char ThanksgivingName[] PROGMEM = "Thanksgiving";
static const char ChristmasName[] PROGMEM = "Christmas";
static const char DefaultName[] PROGMEM = "Default";

// Add more holidays/seasons here as needed -- each is just a date range, a
// palette, and which effects to cycle through. Kept in calendar order for
// readability; matching only depends on ranges not overlapping.
static const Season SEASONS[] PROGMEM = {
    {{12, 31, 1, 2},  &NewYearPalette,         NewYearEffects,       EFFECT_COUNT(NewYearEffects), NewYearName},
    {{2, 10, 2, 14},  &ValentinesPalette,      ValentinesEffects,    EFFECT_COUNT(ValentinesEffects), ValentinesName},
    {{3, 15, 3, 17},  &StPatricksPalette,      StPatricksEffects,    EFFECT_COUNT(StPatricksEffects), StPatricksName},
    {{3, 20, 4, 20},  &SpringPalette,          SpringEffects,        EFFECT_COUNT(SpringEffects), SpringName},
    {{6, 28, 7, 5},   &IndependenceDayPalette, IndependenceEffects,  EFFECT_COUNT(IndependenceEffects), IndependenceName},
    {{10, 1, 10, 31}, &HalloweenPalette,       HalloweenEffects,     EFFECT_COUNT(HalloweenEffects), HalloweenName},
    {{11, 1, 11, 30}, &ThanksgivingPalette,    ThanksgivingEffects,  EFFECT_COUNT(ThanksgivingEffects), ThanksgivingName},
    {{12, 1, 12, 30}, &ChristmasPalette,       ChristmasEffects,     EFFECT_COUNT(ChristmasEffects), ChristmasName},
};
static const uint8_t NUM_SEASONS = sizeof(SEASONS) / sizeof(SEASONS[0]);

static const Season DefaultSeason PROGMEM = {{0, 0, 0, 0}, &DefaultPalette, DefaultEffects, EFFECT_COUNT(DefaultEffects), DefaultName};

bool dateInRange(uint8_t month, uint8_t day, const DateRange &r) {
  uint16_t md = (uint16_t)month * 100 + day;
  uint16_t start = (uint16_t)r.startMonth * 100 + r.startDay;
  uint16_t end = (uint16_t)r.endMonth * 100 + r.endDay;
  if (start <= end) {
    return md >= start && md <= end;
  }
  return md >= start || md <= end; // range wraps the new year
}

uint8_t activeSeasonIndex(uint8_t month, uint8_t day) {
  if (month == 0) {
    return NUM_SEASONS; // no real date yet; a wrapping range would match 0
  }
  for (uint8_t i = 0; i < NUM_SEASONS; i++) {
    DateRange range;
    memcpy_P(&range, &SEASONS[i].range, sizeof(range));
    if (dateInRange(month, day, range)) {
      return i;
    }
  }
  return NUM_SEASONS;
}

uint8_t seasonCount() {
  return NUM_SEASONS + 1; // + the default season
}

void getSeason(uint8_t index, Season &out) {
  memcpy_P(&out, index < NUM_SEASONS ? &SEASONS[index] : &DefaultSeason,
           sizeof(Season));
}

EffectId seasonEffect(const Season &season, uint8_t i) {
  return (EffectId)pgm_read_byte(season.effects + i);
}

void seasonName(const Season &season, char *buf, uint8_t size) {
  if (season.name == nullptr) {
    buf[0] = '\0';
    return;
  }
  strncpy_P(buf, season.name, size - 1);
  buf[size - 1] = '\0';
}
