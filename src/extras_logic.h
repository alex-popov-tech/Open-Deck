#pragma once
// Personal build: pure logic of the battery and weather cards (no Arduino, tested on the
// computer with test/host/run.sh).
#include <stddef.h>
#include <stdint.h>

// ---- Solarman V5 (Wi-Fi stick of Deye inverters, TCP port 8899) + Modbus ----
uint16_t modbus_crc(const uint8_t* d, size_t n);
// read request for holding registers (Modbus function 3); returns the frame length, 0 if max is too small
size_t v5_build_read(uint8_t* out, size_t max, uint32_t loggerSerial, uint16_t seq, uint16_t startReg,
                     uint16_t count);
// answer to v5_build_read: count register values into regs; false for errors and broken frames
bool v5_parse_read(const uint8_t* in, size_t len, uint16_t* regs, uint16_t count);

// ---- Deye single-phase hybrid: registers 182..191 ----
struct BatteryReading {
  int   soc = 0;          // %
  int   powerW = 0;       // + discharge, - charge
  float currentA = 0;     // + discharge, - charge
  float voltageV = 0;
  float tempC = 0;
  // grid as the inverter sees it (registers 79, 150, 169, 178); gridKnown false if not read
  bool  gridKnown = false;
  float gridV = 0, gridHz = 0;
  int   gridW = 0, loadW = 0;
};
bool battery_decode(const uint16_t* regs182to191, BatteryReading& out);

enum BatteryMode { BAT_IDLE, BAT_CHARGING, BAT_DISCHARGING };
BatteryMode battery_mode(int powerW);   // more than 20 W either way
// minutes until full (charging) or empty (discharging) at this current; -1 when not meaningful
int battery_minutes(int soc, float currentA, BatteryMode m, int capacityAh);
// mean battery current of the last readings; starts over when the battery changes direction
struct CurrentAvg {
  float   h[6] = {};
  uint8_t n = 0, i = 0;
  int8_t  mode = -1;   // BatteryMode of the samples
};
float current_avg_add(CurrentAvg& a, float currentA, BatteryMode m);   // returns the new mean
void  current_avg_reset(CurrentAvg& a);
void fmt_battery_time(int minutes, char* out, size_t n);   // "2h 40m", "45m", "> 48h"
void fmt_power(int w, char* out, size_t n);   // "330 W", "1.6 kW", "12 kW" (without sign)
void fmt_deg(float t, char* out, size_t n);   // whole degrees, "14°", "-3°", never "-0°"

// ---- Weather (WMO weather codes as Open-Meteo sends them) ----
enum WxIcon { WX_CLEAR, WX_PARTLY, WX_CLOUDY, WX_FOG, WX_DRIZZLE, WX_RAIN, WX_SNOW, WX_STORM };
WxIcon      wx_icon(int wmoCode);
const char* wx_text(int wmoCode);

// ---- Grid: printers in display order + widget cards (ids first..first+nw-1) at saved positions ----
// widgetPos[i] = wanted index of widget i; too big = at the end (in widget order on a tie)
// enabled: bit i = widget i is shown (hidden widgets keep their saved position)
uint8_t grid_merge(const uint8_t* order, uint8_t orderCount, const uint8_t* widgetPos, uint8_t nw, uint8_t first,
                   uint8_t* out, uint8_t enabled = 0xFF);
// stable sort by group: low ranks first, the given order stays within a rank (rank: by id)
void grid_rank(uint8_t* list, uint8_t n, const uint8_t* rank);
void grid_split(const uint8_t* grid, uint8_t n, uint8_t nw, uint8_t first, uint8_t* order, uint8_t& orderCount,
                uint8_t* widgetPos);

// ---- Power (DTEK schedule from Alex's dtek app, Kyiv local time) ----
enum PowerSt : uint8_t { PW_ON, PW_OFF, PW_MAYBE, PW_NONE };
struct PowerRange {
  int16_t from, to;   // minutes from today's 00:00; tomorrow is +1440
  PowerSt st;
};
int  hhmm_minutes(const char* s);                          // "04:30" -> 270, "24:00" -> 1440, else -1
int  iso_minutes(const char* iso, const char* todayYmd);   // ISO time -> minutes from today's 00:00, INT16_MIN if bad
int  power_merge(PowerRange* r, int n);                    // joins touching ranges with the same status
// the period that contains nowMin (from <= now < to) and the status after it (PW_NONE: unknown)
bool power_period(const PowerRange* r, int n, int nowMin, PowerRange& cur, PowerSt& next);
void fmt_clock(int minutes, char* out, size_t n);   // "04:30"; 1440 -> "24:00", other days wrap around
// what is happening now: a reported outage wins over the schedule, also past its expected end
struct PowerNow {
  bool       live = false;      // DTEK reports an outage now
  bool       overdue = false;   // ... and its expected end has passed
  bool       have = false;      // cur / next are known (ring, countdown)
  PowerRange cur = {0, 0, PW_NONE};
  PowerSt    next = PW_NONE;
};
// now = minutes from the data's 00:00, INT16_MIN when the clock is not set
PowerNow power_now(const PowerRange* r, int n, bool hasToday, bool outage, bool outTimes, int outFrom, int outTo,
                   int now);
// same, but the inverter's own grid reading wins: no grid while DTEK says nothing = outage
PowerNow power_now_grid(const PowerRange* r, int n, bool hasToday, bool outage, bool outTimes, int outFrom,
                        int outTo, int now, bool gridKnown, bool gridOn);
bool grid_present(float volts, float hz);                  // inverter sees the grid (>= 180 V, >= 45 Hz)
int  day_offset(const char* dayYmd, const char* todayYmd); // 0 / 1440 / -1440, INT16_MIN otherwise
void fmt_clock_day(int minutes, char* out, size_t n);      // like fmt_clock, " +1" / " -1" for another day

// first minute after now where the power is on (wantOn) or (maybe) off; -1 if none in the data
int power_next_start(const PowerRange* r, int n, int now, bool wantOn);

// ---- What the grid actually did today (from the inverter), 5-minute slots ----
enum GridSlot : uint8_t { GD_UNKNOWN, GD_ON, GD_OFF };
struct GridDay {
  char    date[11] = "";
  uint8_t s[288] = {};
};
bool gridday_mark(GridDay& d, const char* todayYmd, int minuteOfDay, GridSlot st);   // true if something changed
int  gridday_runs(const GridDay& d, PowerRange* out, int max);   // known slots as on / off ranges
