// Host tests for src/extras_logic.cpp: test/host/run.sh
#include "extras_logic.h"
#include "alert_parse.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <climits>

static bool near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) < eps; }

static std::vector<uint8_t> hex(const char* h) {
  std::vector<uint8_t> v;
  for (size_t i = 0; h[i] && h[i + 1]; i += 2) {
    unsigned b;
    sscanf(h + i, "%2x", &b);
    v.push_back((uint8_t)b);
  }
  return v;
}

// reply as the stick sends it: 25 header bytes, Modbus frame, checksum, 0x15
static std::vector<uint8_t> reply(std::vector<uint8_t> mb, bool fixCrc = true) {
  if (fixCrc) {
    uint16_t c = modbus_crc(mb.data(), mb.size());
    mb.push_back(c & 0xFF);
    mb.push_back(c >> 8);
  }
  std::vector<uint8_t> r(25, 0);
  r[0] = 0xA5;
  r.insert(r.end(), mb.begin(), mb.end());
  r.push_back(0);
  r.push_back(0x15);
  return r;
}

static void test_crc() {
  uint8_t req[] = {0x01, 0x03, 0x00, 0xB6, 0x00, 0x0A};
  assert(modbus_crc(req, sizeof(req)) == 0x2B24);
}

static void test_build() {
  uint8_t buf[64];
  size_t n = v5_build_read(buf, sizeof(buf), 1234567890UL, 1, 182, 10);
  auto want = hex("a5170010450100d2029649020000000000000000000000000000010300b6000a242b3515");
  assert(n == 36);
  assert(want.size() == 36);
  assert(!memcmp(buf, want.data(), n));
  assert(v5_build_read(buf, 20, 1234567890UL, 1, 182, 10) == 0);
}

static void test_parse_ok() {
  auto r = reply({0x01, 0x03, 0x04, 0x00, 0x64, 0xFF, 0xDF});
  uint16_t regs[2] = {};
  assert(v5_parse_read(r.data(), r.size(), regs, 2));
  assert(regs[0] == 100 && regs[1] == 0xFFDF);
}

static void test_parse_rejects_short_and_bad() {
  uint16_t regs[2];
  uint8_t shortBuf[10] = {0xA5};
  assert(!v5_parse_read(shortBuf, sizeof(shortBuf), regs, 2));
  auto err = reply({0x01, 0x83, 0x02});
  assert(!v5_parse_read(err.data(), err.size(), regs, 2));
  auto wrongCount = reply({0x01, 0x03, 0x02, 0x00, 0x64});
  assert(!v5_parse_read(wrongCount.data(), wrongCount.size(), regs, 2));
  auto badCrc = reply({0x01, 0x03, 0x04, 0x00, 0x64, 0xFF, 0xDF, 0x00, 0x00}, false);
  assert(!v5_parse_read(badCrc.data(), badCrc.size(), regs, 2));
}

static void test_decode() {
  uint16_t r[10] = {1253, 5749, 100, 22, 0, 0, 0, 0, 65503, 65478};
  BatteryReading b;
  assert(battery_decode(r, b));
  assert(b.soc == 100);
  assert(b.powerW == -33);
  assert(near(b.currentA, -0.58f));
  assert(near(b.voltageV, 57.49f));
  assert(near(b.tempC, 25.3f));
}

static void test_mode() {
  assert(battery_mode(-33) == BAT_CHARGING);
  assert(battery_mode(15) == BAT_IDLE);
  assert(battery_mode(-20) == BAT_IDLE);
  assert(battery_mode(21) == BAT_DISCHARGING);
}

static void test_estimate() {
  assert(battery_minutes(62, -30.0f, BAT_CHARGING, 280) == 213);
  assert(battery_minutes(50, 20.0f, BAT_DISCHARGING, 280) == 420);
}

static void test_estimate_zero_current() {
  assert(battery_minutes(62, -0.3f, BAT_CHARGING, 280) == -1);
  assert(battery_minutes(62, -30.0f, BAT_IDLE, 280) == -1);
  assert(battery_minutes(100, -30.0f, BAT_CHARGING, 280) == 0);
}

static void test_fmt_power() {
  char b[16];
  fmt_power(330, b, sizeof(b));
  assert(!strcmp(b, "330 W"));
  fmt_power(-1600, b, sizeof(b));
  assert(!strcmp(b, "1.6 kW"));
  fmt_power(12000, b, sizeof(b));
  assert(!strcmp(b, "12 kW"));
}

static void test_avg_resets_on_direction_change() {
  CurrentAvg a;
  current_avg_add(a, -30.0f, BAT_CHARGING);
  current_avg_add(a, -30.0f, BAT_CHARGING);
  assert(near(current_avg_add(a, -27.0f, BAT_CHARGING), -29.0f));
  // grid gone: battery now discharges, old charging samples must not count
  assert(near(current_avg_add(a, 3.0f, BAT_DISCHARGING), 3.0f));
  assert(near(current_avg_add(a, 5.0f, BAT_DISCHARGING), 4.0f));
  current_avg_reset(a);
  assert(near(current_avg_add(a, 7.0f, BAT_DISCHARGING), 7.0f));
}

static void test_battery_time_text() {
  char b[16];
  fmt_battery_time(160, b, sizeof(b));
  assert(!strcmp(b, "2h 40m"));
  fmt_battery_time(45, b, sizeof(b));
  assert(!strcmp(b, "45m"));
  fmt_battery_time(48 * 60, b, sizeof(b));
  assert(!strcmp(b, "48h 00m"));
  fmt_battery_time(48 * 60 + 1, b, sizeof(b));
  assert(!strcmp(b, "> 48h"));
}

static void test_hhmm() {
  assert(hhmm_minutes("04:30") == 270);
  assert(hhmm_minutes("00:00") == 0);
  assert(hhmm_minutes("24:00") == 1440);
  assert(hhmm_minutes("4:5") == -1);
  assert(hhmm_minutes("") == -1);
  assert(hhmm_minutes(nullptr) == -1);
}

static void test_iso_minutes() {
  assert(iso_minutes("2026-12-17T14:00:00+02:00", "2026-12-17") == 840);
  assert(iso_minutes("2026-12-18T02:00:00+02:00", "2026-12-17") == 1560);
  assert(iso_minutes("2026-12-16T22:30:00+02:00", "2026-12-17") == -90);
  assert(iso_minutes("2027-01-01T00:00:00+02:00", "2026-12-31") == 1440);   // year boundary
  assert(iso_minutes("14:00 17.12.2026", "2026-12-17") == INT16_MIN);       // not parsed by the server
}

static void test_power_merge() {
  PowerRange r[] = {{0, 270, PW_OFF}, {270, 600, PW_ON}, {600, 1440, PW_ON}, {1440, 1500, PW_ON}, {1500, 2880, PW_OFF}};
  int n = power_merge(r, 5);
  assert(n == 3);
  assert(r[0].from == 0 && r[0].to == 270 && r[0].st == PW_OFF);
  assert(r[1].from == 270 && r[1].to == 1500 && r[1].st == PW_ON);
  assert(r[2].from == 1500 && r[2].to == 2880 && r[2].st == PW_OFF);
}

static void test_power_period_boundary() {
  PowerRange r[] = {{270, 840, PW_ON}, {840, 1020, PW_OFF}, {1020, 1440, PW_MAYBE}};
  PowerRange cur;
  PowerSt next;
  assert(power_period(r, 3, 820, cur, next));
  assert(cur.from == 270 && cur.to == 840 && cur.st == PW_ON && next == PW_OFF);
  assert(power_period(r, 3, 840, cur, next));   // exactly on the boundary: the later period
  assert(cur.st == PW_OFF && cur.to == 1020 && next == PW_MAYBE);
  assert(power_period(r, 3, 1439, cur, next));  // last period, no tomorrow
  assert(cur.to == 1440 && next == PW_NONE);
  assert(!power_period(r, 3, 100, cur, next));  // before the first range
}

static void test_power_now() {
  PowerRange r[] = {{0, 600, PW_ON}, {600, 900, PW_OFF}, {900, 1440, PW_ON}};
  // no outage: the schedule
  PowerNow p = power_now(r, 3, true, false, false, 0, 0, 300);
  assert(p.have && !p.live && p.cur.st == PW_ON && p.cur.to == 600 && p.next == PW_OFF);
  // live outage inside its times: outage period, back to power after
  p = power_now(r, 3, true, true, true, 250, 400, 300);
  assert(p.have && p.live && !p.overdue && p.cur.st == PW_OFF && p.cur.from == 250 && p.cur.to == 400 && p.next == PW_ON);
  // still reported after the expected end: stays an outage, marked overdue
  p = power_now(r, 3, true, true, true, 250, 400, 450);
  assert(p.live && p.overdue && p.have && p.cur.to == 400);
  // outage with unreadable times: outage without a period
  p = power_now(r, 3, true, true, false, 0, 0, 300);
  assert(p.live && !p.have);
  // clock not set: outage still shown
  p = power_now(r, 3, true, true, true, 250, 400, INT16_MIN);
  assert(p.live && !p.have);
  // outage announced for later: the schedule until then
  p = power_now(r, 3, true, true, true, 1000, 1100, 300);
  assert(!p.live && p.have && p.cur.st == PW_ON);
  // no schedule, no outage
  p = power_now(r, 0, false, false, false, 0, 0, 300);
  assert(!p.live && !p.have);
}

static void test_grid_present() {
  assert(grid_present(230.0f, 50.0f));
  assert(!grid_present(2.6f, 0.0f));
  assert(!grid_present(230.0f, 0.0f));
  assert(!grid_present(179.0f, 50.0f));
}

static void test_power_now_grid() {
  PowerRange r[] = {{0, 600, PW_ON}, {600, 1440, PW_OFF}};
  // inverter sees no grid while DTEK says nothing: outage, no countdown
  PowerNow p = power_now_grid(r, 2, true, false, false, 0, 0, 300, true, false);
  assert(p.live && !p.have);
  // grid present or unknown: unchanged
  p = power_now_grid(r, 2, true, false, false, 0, 0, 300, true, true);
  assert(!p.live && p.have && p.cur.st == PW_ON);
  p = power_now_grid(r, 2, true, false, false, 0, 0, 300, false, false);
  assert(!p.live && p.have);
  // DTEK outage with times keeps its countdown
  p = power_now_grid(r, 2, true, true, true, 250, 400, 300, true, false);
  assert(p.live && p.have && p.cur.to == 400);
}

static void test_day_offset() {
  assert(day_offset("2026-12-17", "2026-12-17") == 0);
  assert(day_offset("2026-12-18", "2026-12-17") == 1440);
  assert(day_offset("2026-12-16", "2026-12-17") == -1440);
  assert(day_offset("2026-12-20", "2026-12-17") == INT16_MIN);
  assert(day_offset("", "2026-12-17") == INT16_MIN);
}

static void test_fmt_clock_day() {
  char b[16];
  fmt_clock_day(270, b, sizeof(b));
  assert(!strcmp(b, "04:30"));
  fmt_clock_day(1440, b, sizeof(b));
  assert(!strcmp(b, "24:00"));
  fmt_clock_day(1560, b, sizeof(b));
  assert(!strcmp(b, "02:00 +1"));
  fmt_clock_day(-90, b, sizeof(b));
  assert(!strcmp(b, "22:30 -1"));
}

static void test_fmt_clock() {
  char b[8];
  fmt_clock(270, b, sizeof(b));
  assert(!strcmp(b, "04:30"));
  fmt_clock(1440, b, sizeof(b));
  assert(!strcmp(b, "24:00"));
  fmt_clock(1560, b, sizeof(b));
  assert(!strcmp(b, "02:00"));
  fmt_clock(-90, b, sizeof(b));
  assert(!strcmp(b, "22:30"));
}

static void test_fmt_deg() {
  char b[16];
  fmt_deg(-0.2f, b, sizeof(b));
  assert(!strcmp(b, "0\xC2\xB0"));
  fmt_deg(-2.6f, b, sizeof(b));
  assert(!strcmp(b, "-3\xC2\xB0"));
  fmt_deg(14.4f, b, sizeof(b));
  assert(!strcmp(b, "14\xC2\xB0"));
}

static void test_wx() {
  assert(wx_icon(0) == WX_CLEAR && !strcmp(wx_text(0), "Clear"));
  assert(wx_icon(2) == WX_PARTLY && !strcmp(wx_text(2), "Partly cloudy"));
  assert(wx_icon(3) == WX_CLOUDY && !strcmp(wx_text(3), "Cloudy"));
  assert(wx_icon(45) == WX_FOG);
  assert(wx_icon(53) == WX_DRIZZLE);
  assert(wx_icon(63) == WX_RAIN && wx_icon(81) == WX_RAIN);
  assert(wx_icon(73) == WX_SNOW && wx_icon(86) == WX_SNOW);
  assert(wx_icon(95) == WX_STORM);
  assert(wx_icon(999) == WX_CLOUDY && !strcmp(wx_text(999), "\xE2\x80\x94"));
}

static void test_grid_merge() {
  uint8_t order[] = {2, 0, 5}, out[10];
  uint8_t pos[2] = {1, 9};
  uint8_t n = grid_merge(order, 3, pos, 2, 8, out);
  uint8_t want[] = {2, 8, 0, 5, 9};
  assert(n == 5 && !memcmp(out, want, 5));
  uint8_t pos0[2] = {0, 0};
  n = grid_merge(order, 3, pos0, 2, 8, out);
  uint8_t want0[] = {8, 9, 2, 0, 5};
  assert(n == 5 && !memcmp(out, want0, 5));
  uint8_t none[1];
  n = grid_merge(none, 0, pos, 2, 8, out);   // no printers: widgets only
  assert(n == 2 && out[0] == 8 && out[1] == 9);
}

static void test_grid_rank() {
  uint8_t list[] = {2, 0, 8, 1, 10};
  uint8_t same[11] = {};
  grid_rank(list, 5, same);   // all equal: nothing moves
  uint8_t want0[] = {2, 0, 8, 1, 10};
  assert(!memcmp(list, want0, 5));
  uint8_t rank[11] = {};
  rank[2] = 2; rank[0] = 3; rank[8] = 2; rank[1] = 0; rank[10] = 1;
  grid_rank(list, 5, rank);
  uint8_t want[] = {1, 10, 2, 8, 0};   // 2 stays before 8
  assert(!memcmp(list, want, 5));
  grid_rank(list, 0, rank);
}

static void test_grid_three_widgets() {
  uint8_t order[] = {1, 0}, out[11];
  uint8_t pos[3] = {254, 0, 255};   // weather first, battery and power at the end
  uint8_t n = grid_merge(order, 2, pos, 3, 8, out);
  uint8_t want[] = {9, 1, 0, 8, 10};
  assert(n == 5 && !memcmp(out, want, 5));
  uint8_t o2[8], oc = 0, p2[3];
  grid_split(out, n, 3, 8, o2, oc, p2);
  assert(oc == 2 && o2[0] == 1 && o2[1] == 0);
  assert(p2[0] == 3 && p2[1] == 0 && p2[2] == 4);
}

static void test_grid_split() {
  uint8_t grid[] = {8, 2, 0, 9, 5}, order[8], oc = 0, pos[2];
  grid_split(grid, 5, 2, 8, order, oc, pos);
  uint8_t wantOrder[] = {2, 0, 5};
  assert(oc == 3 && !memcmp(order, wantOrder, 3));
  assert(pos[0] == 0 && pos[1] == 3);
  uint8_t again[10];
  assert(grid_merge(order, oc, pos, 2, 8, again) == 5 && !memcmp(again, grid, 5));
}

static void test_grid_hidden_widgets() {
  uint8_t order[] = {1, 0}, out[11];
  uint8_t pos[3] = {253, 0, 255};   // weather saved first, but hidden
  uint8_t n = grid_merge(order, 2, pos, 3, 8, out, 0x01);   // only widget 0 (home)
  uint8_t want[] = {1, 0, 8};
  assert(n == 3 && !memcmp(out, want, 3));
  // a drag must not lose the hidden widgets' saved positions
  uint8_t o2[8], oc = 0, p2[3] = {253, 0, 255};
  uint8_t g[] = {8, 1, 0};
  grid_split(g, 3, 3, 8, o2, oc, p2);
  assert(oc == 2 && p2[0] == 0 && p2[1] == 0 && p2[2] == 255);
}

static void test_gridday_mark_and_runs() {
  GridDay d;
  gridday_mark(d, "2026-12-17", 0, GD_ON);
  gridday_mark(d, "2026-12-17", 4, GD_ON);      // same 5-minute slot
  gridday_mark(d, "2026-12-17", 150, GD_OFF);   // slot 30
  gridday_mark(d, "2026-12-17", 160, GD_OFF);   // slot 32
  PowerRange r[16];
  int n = gridday_runs(d, r, 16);
  // slots 0 on, 30 and 32 off (31 unknown in between is not bridged)
  assert(n == 3);
  assert(r[0].from == 0 && r[0].to == 5 && r[0].st == PW_ON);
  assert(r[1].from == 150 && r[1].to == 155 && r[1].st == PW_OFF);
  assert(r[2].from == 160 && r[2].to == 165 && r[2].st == PW_OFF);
  gridday_mark(d, "2026-12-17", 155, GD_OFF);   // fills slot 31: one run
  n = gridday_runs(d, r, 16);
  assert(n == 2 && r[1].from == 150 && r[1].to == 165);
  // a new day starts empty
  gridday_mark(d, "2026-12-18", 60, GD_ON);
  n = gridday_runs(d, r, 16);
  assert(n == 1 && r[0].from == 60 && r[0].to == 65 && !strcmp(d.date, "2026-12-18"));
  assert(gridday_mark(d, "2026-12-18", 61, GD_ON) == false);   // nothing changed
  assert(gridday_mark(d, "2026-12-18", 66, GD_ON) == true);
}

static void test_next_start() {
  PowerRange r[] = {{0, 240, PW_ON}, {240, 690, PW_OFF}, {690, 870, PW_ON}, {870, 1320, PW_MAYBE}, {1320, 1440, PW_ON}};
  // next time the power is (maybe) off after 02:24
  assert(power_next_start(r, 5, 144, false) == 240);
  // next time it is on, during the 04:00-11:30 outage
  assert(power_next_start(r, 5, 300, true) == 690);
  // maybe counts as off
  assert(power_next_start(r, 5, 700, false) == 870);
  // nothing ahead
  assert(power_next_start(r, 5, 1330, false) == -1);
  // already in the wanted state: now
  assert(power_next_start(r, 5, 144, true) == 144);
}

static void test_alerts() {
  AlertStatus a = {ALERT_RED, 1};
  assert(parseAlerts(R"([{"regionId":"1","lastUpdate":"2026-12-17T06:29:21.153356Z","activeAlerts":[]}])", a));
  assert(a.level == ALERT_NONE && a.since == 0);
  assert(parseAlerts(R"([{"regionId":"1","activeAlerts":[{"type":"AIR","lastUpdate":"2026-12-10T20:47:12.237359Z","activeAlertLevels":[{"alertLevel":"Yellow","reason":"","createdAt":"2026-12-10T20:47:12.410291Z"}]}]}])", a));
  assert(a.level == ALERT_YELLOW && a.since == 1796935632u);
  assert(parseAlerts(R"([{"activeAlerts":[{"activeAlertLevels":[{"alertLevel":"Yellow"},{"alertLevel":"Red","createdAt":"2026-12-10T20:48:34.766799Z"}]}]}])", a));
  assert(a.level == ALERT_RED && a.since == 1796935714u);
  assert(!parseAlerts("<html>502</html>", a));
  assert(!strcmp(alert_text(ALERT_RED), "MISSILE DANGER"));
  assert(!strcmp(alert_text(ALERT_YELLOW), "DRONE THREAT"));
  assert(!strcmp(alert_text(ALERT_OTHER), "AIR ALERT"));
}

int main() {
  test_crc();
  test_build();
  test_parse_ok();
  test_parse_rejects_short_and_bad();
  test_decode();
  test_mode();
  test_estimate();
  test_estimate_zero_current();
  test_fmt_power();
  test_avg_resets_on_direction_change();
  test_battery_time_text();
  test_hhmm();
  test_iso_minutes();
  test_power_merge();
  test_power_period_boundary();
  test_power_now();
  test_grid_present();
  test_power_now_grid();
  test_day_offset();
  test_fmt_clock_day();
  test_fmt_clock();
  test_fmt_deg();
  test_wx();
  test_grid_merge();
  test_grid_split();
  test_grid_hidden_widgets();
  test_gridday_mark_and_runs();
  test_next_start();
  test_alerts();
  test_grid_three_widgets();
  test_grid_rank();
  puts("OK");
  return 0;
}
