#include "current_date.h"
#include <Bridge.h>
#include <Process.h>

static uint32_t lastRefreshMs = 0;
static bool hasRunOnce = false;

void currentDateBegin() {
  Bridge.begin();
}

// The Yun has no battery-backed clock: at power-up it starts from a stale
// saved time until NTP syncs. Any date before the firmware's build day can't
// be real, so reject it (the check parses __DATE__, e.g. "Nov 16 2026", down
// to the day). A stale date that happens to fall on or after the build day
// gets through, but the hourly refresh in loop() corrects it once NTP syncs.
static uint32_t buildDateKey() {
  // No lookup table: on AVR a const array is copied into scarce RAM.
  uint8_t month = 0;
  switch (__DATE__[0]) {
    case 'J': month = __DATE__[1] == 'a' ? 1 : (__DATE__[2] == 'n' ? 6 : 7); break;
    case 'F': month = 2; break;
    case 'M': month = __DATE__[2] == 'r' ? 3 : 5; break;
    case 'A': month = __DATE__[1] == 'p' ? 4 : 8; break;
    case 'S': month = 9; break;
    case 'O': month = 10; break;
    case 'N': month = 11; break;
    case 'D': month = 12; break;
  }
  uint8_t day = (uint8_t)atoi(__DATE__ + 4);
  uint16_t year = (uint16_t)atoi(__DATE__ + 7);
  return (uint32_t)year * 10000UL + month * 100UL + day;
}

static bool queryLinuxDate(CurrentDate &out) {
  Process date;
  date.begin("date");
  date.addParameter("+%Y-%m-%d");
  date.run(); // blocks until the Linux-side process exits

  char buf[12]; // "YYYY-MM-DD" + newline + NUL
  uint8_t len = 0;
  while (date.available() && len < sizeof(buf) - 1) {
    buf[len++] = (char)date.read();
  }
  buf[len] = '\0';

  if (len < 10) {
    return false;
  }

  uint16_t year = (uint16_t)atoi(buf);
  uint8_t month = (uint8_t)atoi(buf + 5);
  uint8_t day = (uint8_t)atoi(buf + 8);
  uint32_t key = (uint32_t)year * 10000UL + month * 100UL + day;
  if (key < buildDateKey() || month < 1 || month > 12 || day < 1 || day > 31) {
    if (!out.valid) {
      // Keep the rejected read visible in the published status for debugging;
      // never overwrite a date that was already accepted.
      out.year = year;
      out.month = month;
      out.day = day;
    }
    return false;
  }
  out.year = year;
  out.month = month;
  out.day = day;
  out.valid = true;
  return true;
}

bool currentDateUpdate(CurrentDate &out, uint32_t refreshIntervalMs) {
  uint32_t now = millis();
  if (hasRunOnce && (now - lastRefreshMs < refreshIntervalMs)) {
    return false;
  }
  lastRefreshMs = now;
  hasRunOnce = true;
  return queryLinuxDate(out);
}
