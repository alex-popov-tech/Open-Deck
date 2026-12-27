#include "extras_logic.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

uint16_t modbus_crc(const uint8_t* d, size_t n) {
  uint16_t c = 0xFFFF;
  for (size_t i = 0; i < n; i++) {
    c ^= d[i];
    for (int b = 0; b < 8; b++) c = (c & 1) ? (c >> 1) ^ 0xA001 : c >> 1;
  }
  return c;
}

static void le16(uint8_t* p, uint16_t v) { p[0] = v & 0xFF; p[1] = v >> 8; }

// A5 | payload length | control 0x4510 | seq | logger serial | payload | checksum | 15
// payload: frame type 2, sensor type 0, 3 x 4 time bytes (0), Modbus RTU frame
size_t v5_build_read(uint8_t* out, size_t max, uint32_t loggerSerial, uint16_t seq, uint16_t startReg,
                     uint16_t count) {
  const size_t payloadLen = 15 + 8, total = 11 + payloadLen + 2;
  if (max < total) return 0;
  memset(out, 0, total);
  out[0] = 0xA5;
  le16(out + 1, payloadLen);
  le16(out + 3, 0x4510);
  le16(out + 5, seq);
  le16(out + 7, loggerSerial & 0xFFFF);
  le16(out + 9, loggerSerial >> 16);
  uint8_t* p = out + 11;
  p[0] = 0x02;
  uint8_t* mb = p + 15;
  mb[0] = 0x01;
  mb[1] = 0x03;
  mb[2] = startReg >> 8;
  mb[3] = startReg & 0xFF;
  mb[4] = count >> 8;
  mb[5] = count & 0xFF;
  le16(mb + 6, modbus_crc(mb, 6));
  uint8_t sum = 0;
  for (size_t i = 1; i < 11 + payloadLen; i++) sum += out[i];
  out[11 + payloadLen] = sum;
  out[total - 1] = 0x15;
  return total;
}

bool v5_parse_read(const uint8_t* in, size_t len, uint16_t* regs, uint16_t count) {
  const size_t mbOff = 25;
  if (len < mbOff + 5 + 2 || in[0] != 0xA5 || in[len - 1] != 0x15) return false;
  const uint8_t* mb = in + mbOff;
  size_t mbLen = len - mbOff - 2;
  if (mb[1] != 0x03 || mb[2] != count * 2 || mbLen < 3u + count * 2u + 2u) return false;
  size_t body = 3 + count * 2;
  if (modbus_crc(mb, body) != (uint16_t)(mb[body] | mb[body + 1] << 8)) return false;
  for (uint16_t i = 0; i < count; i++) regs[i] = (uint16_t)(mb[3 + i * 2] << 8 | mb[4 + i * 2]);
  return true;
}

bool battery_decode(const uint16_t* r, BatteryReading& b) {
  if (r[2] > 100) return false;   // not a battery SOC: wrong registers
  b.tempC = ((int)r[0] - 1000) / 10.0f;
  b.voltageV = r[1] / 100.0f;
  b.soc = r[2];
  b.powerW = (int16_t)r[8];
  b.currentA = (int16_t)r[9] / 100.0f;
  return true;
}

BatteryMode battery_mode(int w) {
  if (w < -20) return BAT_CHARGING;
  if (w > 20) return BAT_DISCHARGING;
  return BAT_IDLE;
}

int battery_minutes(int soc, float currentA, BatteryMode m, int capacityAh) {
  if (m == BAT_IDLE) return -1;
  float pct = m == BAT_CHARGING ? 100 - soc : soc;
  if (pct <= 0) return 0;
  float a = fabsf(currentA);
  if (a < 0.5f) return -1;
  return (int)lroundf(pct / 100.0f * capacityAh / a * 60.0f);
}

void current_avg_reset(CurrentAvg& a) { a = CurrentAvg(); }

float current_avg_add(CurrentAvg& a, float currentA, BatteryMode m) {
  if (a.mode != (int8_t)m) current_avg_reset(a);
  a.mode = (int8_t)m;
  const uint8_t N = sizeof(a.h) / sizeof(a.h[0]);
  a.h[a.i] = currentA;
  a.i = (a.i + 1) % N;
  if (a.n < N) a.n++;
  float sum = 0;
  for (uint8_t k = 0; k < a.n; k++) sum += a.h[k];
  return sum / a.n;
}

void fmt_battery_time(int m, char* out, size_t n) {
  if (m > 48 * 60) snprintf(out, n, "> 48h");
  else if (m >= 60) snprintf(out, n, "%dh %02dm", m / 60, m % 60);
  else snprintf(out, n, "%dm", m);
}

void fmt_power(int w, char* out, size_t n) {
  int a = w < 0 ? -w : w;
  if (a < 1000) snprintf(out, n, "%d W", a);
  else if (a < 10000) snprintf(out, n, "%.1f kW", a / 1000.0f);
  else snprintf(out, n, "%d kW", (a + 500) / 1000);
}

void fmt_deg(float t, char* out, size_t n) { snprintf(out, n, "%ld\xC2\xB0", lroundf(t)); }

WxIcon wx_icon(int c) {
  if (c == 0 || c == 1) return WX_CLEAR;
  if (c == 2) return WX_PARTLY;
  if (c == 45 || c == 48) return WX_FOG;
  if (c >= 51 && c <= 57) return WX_DRIZZLE;
  if ((c >= 61 && c <= 67) || (c >= 80 && c <= 82)) return WX_RAIN;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return WX_SNOW;
  if (c >= 95 && c <= 99) return WX_STORM;
  return WX_CLOUDY;
}

const char* wx_text(int c) {
  if (c == 3) return "Cloudy";
  if (c == 1) return "Mainly clear";
  switch (wx_icon(c)) {
    case WX_CLEAR:   return "Clear";
    case WX_PARTLY:  return "Partly cloudy";
    case WX_FOG:     return "Fog";
    case WX_DRIZZLE: return "Drizzle";
    case WX_RAIN:    return c >= 80 ? "Showers" : "Rain";
    case WX_SNOW:    return "Snow";
    case WX_STORM:   return "Thunderstorm";
    default:         return "\xE2\x80\x94";   // unknown code: dash
  }
}

uint8_t grid_merge(const uint8_t* order, uint8_t oc, const uint8_t* pos, uint8_t nw, uint8_t first, uint8_t* out,
                   uint8_t enabled) {
  uint8_t w[8], nv = 0;   // shown widgets sorted by position (stable: widget order on a tie)
  for (uint8_t i = 0; i < nw; i++) {
    if (!(enabled >> i & 1)) continue;
    uint8_t k = nv++;
    while (k && pos[w[k - 1]] > pos[i]) { w[k] = w[k - 1]; k--; }
    w[k] = i;
  }
  uint8_t total = oc + nv, p = 0, done = 0;
  for (uint8_t i = 0; i < total; i++) {
    if (done < nv && (pos[w[done]] <= i || p >= oc)) out[i] = first + w[done++];
    else out[i] = order[p++];
  }
  return total;
}

void grid_rank(uint8_t* list, uint8_t n, const uint8_t* rank) {
  for (uint8_t i = 1; i < n; i++) {
    uint8_t id = list[i], k = i;
    while (k && rank[list[k - 1]] > rank[id]) { list[k] = list[k - 1]; k--; }
    list[k] = id;
  }
}

void grid_split(const uint8_t* grid, uint8_t n, uint8_t nw, uint8_t first, uint8_t* order, uint8_t& oc,
                uint8_t* pos) {
  oc = 0;
  for (uint8_t i = 0; i < n; i++) {
    if (grid[i] >= first && grid[i] < first + nw) pos[grid[i] - first] = i;
    else order[oc++] = grid[i];
  }
}

static bool digits(const char* s, int n) {
  for (int i = 0; i < n; i++)
    if (s[i] < '0' || s[i] > '9') return false;
  return true;
}
static int num(const char* s, int n) {
  int v = 0;
  for (int i = 0; i < n; i++) v = v * 10 + (s[i] - '0');
  return v;
}

int hhmm_minutes(const char* s) {
  if (!s || strlen(s) < 5 || !digits(s, 2) || s[2] != ':' || !digits(s + 3, 2)) return -1;
  int h = num(s, 2), m = num(s + 3, 2);
  if (h > 24 || m > 59 || (h == 24 && m)) return -1;
  return h * 60 + m;
}

// days since 1970-01-01 of a calendar date (Howard Hinnant's days_from_civil)
static long dayNumber(int y, int m, int d) {
  y -= m <= 2;
  long era = (y >= 0 ? y : y - 399) / 400;
  long yoe = y - era * 400;
  long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}
static bool ymd(const char* s, long& day) {
  if (!s || strlen(s) < 10 || !digits(s, 4) || s[4] != '-' || !digits(s + 5, 2) || s[7] != '-' || !digits(s + 8, 2))
    return false;
  day = dayNumber(num(s, 4), num(s + 5, 2), num(s + 8, 2));
  return true;
}

int iso_minutes(const char* iso, const char* today) {
  long d, t;
  if (!ymd(iso, d) || !ymd(today, t) || iso[10] != 'T') return INT16_MIN;
  int m = hhmm_minutes(iso + 11);
  if (m < 0) return INT16_MIN;
  long r = (d - t) * 1440 + m;
  if (r < -30000 || r > 30000) return INT16_MIN;
  return (int)r;
}

int power_merge(PowerRange* r, int n) {
  int k = 0;
  for (int i = 0; i < n; i++) {
    if (k && r[k - 1].to == r[i].from && r[k - 1].st == r[i].st) r[k - 1].to = r[i].to;
    else r[k++] = r[i];
  }
  return k;
}

bool power_period(const PowerRange* r, int n, int now, PowerRange& cur, PowerSt& next) {
  for (int i = 0; i < n; i++) {
    if (r[i].from <= now && now < r[i].to) {
      cur = r[i];
      next = (i + 1 < n && r[i + 1].from == r[i].to) ? r[i + 1].st : PW_NONE;
      return true;
    }
  }
  return false;
}

void fmt_clock(int m, char* out, size_t n) {
  if (m != 1440) m = ((m % 1440) + 1440) % 1440;
  snprintf(out, n, "%02d:%02d", m / 60, m % 60);
}

PowerNow power_now(const PowerRange* r, int n, bool hasToday, bool outage, bool outTimes, int outFrom, int outTo,
                   int now) {
  PowerNow p;
  bool clock = now != INT16_MIN;
  if (outage && (!outTimes || !clock || now >= outFrom)) {
    p.live = true;
    if (outTimes && clock) {
      p.have = true;
      p.cur = { (int16_t)outFrom, (int16_t)outTo, PW_OFF };
      p.next = PW_ON;
      p.overdue = now >= outTo;
    }
    return p;
  }
  if (clock && hasToday) p.have = power_period(r, n, now, p.cur, p.next);
  return p;
}

bool grid_present(float v, float hz) { return v >= 180.0f && hz >= 45.0f; }

PowerNow power_now_grid(const PowerRange* r, int n, bool hasToday, bool outage, bool outTimes, int outFrom,
                        int outTo, int now, bool gridKnown, bool gridOn) {
  PowerNow p = power_now(r, n, hasToday, outage, outTimes, outFrom, outTo, now);
  if (gridKnown && !gridOn && !p.live) {
    p = PowerNow();
    p.live = true;
  }
  return p;
}

int day_offset(const char* day, const char* today) {
  long d, t;
  if (!ymd(day, d) || !ymd(today, t)) return INT16_MIN;
  long o = (d - t) * 1440;
  return (o >= -1440 && o <= 1440) ? (int)o : INT16_MIN;
}

void fmt_clock_day(int m, char* out, size_t n) {
  char c[8];
  fmt_clock(m, c, sizeof(c));
  if (m > 1440) snprintf(out, n, "%s +1", c);
  else if (m < 0) snprintf(out, n, "%s -1", c);
  else snprintf(out, n, "%s", c);
}

int power_next_start(const PowerRange* r, int n, int now, bool wantOn) {
  for (int i = 0; i < n; i++) {
    bool on = r[i].st == PW_ON;
    if (r[i].to <= now || on != wantOn) continue;
    return r[i].from > now ? r[i].from : now;
  }
  return -1;
}

bool gridday_mark(GridDay& d, const char* today, int minute, GridSlot st) {
  bool changed = false;
  if (strcmp(d.date, today)) {
    memset(d.s, 0, sizeof(d.s));
    strncpy(d.date, today, sizeof(d.date) - 1);
    d.date[sizeof(d.date) - 1] = 0;
    changed = true;
  }
  if (minute < 0 || minute >= 1440) return changed;
  uint8_t& slot = d.s[minute / 5];
  if (slot != st) {
    slot = st;
    changed = true;
  }
  return changed;
}

int gridday_runs(const GridDay& d, PowerRange* out, int max) {
  int n = 0;
  for (int i = 0; i < 288; i++) {
    if (d.s[i] == GD_UNKNOWN) continue;
    PowerSt st = d.s[i] == GD_ON ? PW_ON : PW_OFF;
    if (n && out[n - 1].to == i * 5 && out[n - 1].st == st) out[n - 1].to = (int16_t)(i * 5 + 5);
    else if (n < max) out[n++] = { (int16_t)(i * 5), (int16_t)(i * 5 + 5), st };
  }
  return n;
}
