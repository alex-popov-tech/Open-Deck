// Personal build: air alerts, taken from esp-mini_screen. Parsing of the siren.pp.ua alert response.
// Plain C++ without Arduino types, so it is tested on the computer too (test/host/run.sh).
#pragma once

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum AlertLevel : uint8_t { ALERT_NONE, ALERT_YELLOW, ALERT_RED, ALERT_OTHER };

struct AlertStatus {
  AlertLevel level;
  uint32_t since;   // start of the alert, seconds since 1970 UTC; 0 if the response does not say
};

// Seconds since 1970 for a UTC timestamp such as 2026-11-01T22:04:25.614087Z, or 0.
inline uint32_t parseIsoUtc(const char* text) {
  int year, month, day, hour, minute, second;
  if (sscanf(text, "%d-%d-%dT%d:%d:%d", &year, &month, &day, &hour, &minute, &second) != 6)
    return 0;
  if (year < 2020 || year > 2100 || month < 1 || month > 12 || day < 1 || day > 31)
    return 0;
  // Days since 1970-01-01 for a civil date.
  year -= month <= 2;
  long era = year / 400;
  long yoe = year - era * 400;
  long doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  long days = era * 146097 + doe - 719468;
  return (uint32_t)(days * 86400L + hour * 3600L + minute * 60L + second);
}

// Start time given right after `from`: the next "createdAt", else the next "lastUpdate".
inline uint32_t alertTimeAfter(const char* from) {
  static const char* const KEYS[] = {"\"createdAt\":\"", "\"lastUpdate\":\""};
  for (const char* key : KEYS) {
    const char* at = strstr(from, key);
    if (at) {
      uint32_t value = parseIsoUtc(at + strlen(key));
      if (value)
        return value;
    }
  }
  return 0;
}

// Response shape:
//   [{"regionId":"2", ..., "activeAlerts":[
//      {"regionId":"1","regionType":"District","type":"AIR","lastUpdate":"...",
//       "activeAlertLevels":[{"alertLevel":"Yellow","reason":"","createdAt":"..."}]}]}]
// An empty activeAlerts list means all clear. With several levels active, Red wins over
// Yellow. An alert without a known level is reported as ALERT_OTHER.
// Returns false if the response does not look like the expected JSON.
inline bool parseAlerts(const char* json, AlertStatus& out) {
  const char* list = strstr(json, "\"activeAlerts\"");
  list = list ? strchr(list, '[') : nullptr;
  if (!list)
    return false;

  const char* next = list + 1;
  while (*next && isspace((unsigned char)*next))
    next++;
  if (*next == ']' || *next == 0) {
    out.level = ALERT_NONE;
    out.since = 0;
    return true;
  }

  const char* red = strstr(list, "\"alertLevel\":\"Red\"");
  const char* yellow = strstr(list, "\"alertLevel\":\"Yellow\"");
  if (red) {
    out.level = ALERT_RED;
    out.since = alertTimeAfter(red);
  } else if (yellow) {
    out.level = ALERT_YELLOW;
    out.since = alertTimeAfter(yellow);
  } else {
    out.level = ALERT_OTHER;
    out.since = alertTimeAfter(list);
  }
  return true;
}

// Band text by level (the display's fonts are Latin only)
inline const char* alert_text(AlertLevel level) {
  return level == ALERT_RED ? "MISSILE DANGER" : level == ALERT_YELLOW ? "DRONE THREAT" : "AIR ALERT";
}
