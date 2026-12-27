// Personal build: reads the home battery (Deye inverter over its Solarman Wi-Fi stick,
// read-only Modbus) every 10 s and the weather (Open-Meteo, plain HTTP) every 15 min.
#include "model.h"
#include <WiFi.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <freertos/idf_additions.h>

BatteryState g_battery;
WeatherState g_weather;
PowerState   g_power;

#define BAT_POLL_MS   10000
#define WX_POLL_MS    (15 * 60 * 1000UL)
#define WX_RETRY_MS   60000
static CurrentAvg avg;
static uint32_t   lastGoodMs = 0;
static uint16_t   seq = 1;

// one read of holding registers over the Solarman stick (read-only Modbus function 3)
static bool readRegs(uint16_t start, uint16_t count, uint16_t* regs) {
  uint8_t req[48], rx[128];
  size_t n = v5_build_read(req, sizeof(req), SOLARMAN_SERIAL, seq++, start, count);
  WiFiClient c;
  if (!c.connect(SOLARMAN_IP, 8899, 3000)) return false;
  c.write(req, n);
  size_t got = 0, want = 25 + 5 + count * 2u + 2;
  uint32_t deadline = millis() + 3000;
  while (millis() < deadline && got < sizeof(rx)) {
    int a = c.available();
    if (a > 0) {
      int r = c.read(rx + got, min((size_t)a, sizeof(rx) - got));
      if (r <= 0) break;
      got += r;
      if (got >= want && rx[got - 1] == 0x15) break;   // whole answer
    } else {
      if (!c.connected()) break;
      vTaskDelay(pdMS_TO_TICKS(20));
    }
  }
  c.stop();
  return v5_parse_read(rx, got, regs, count);
}

static bool readBattery(BatteryReading& b) {
  uint16_t regs[10];
  if (!readRegs(182, 10, regs) || !battery_decode(regs, b)) return false;
  // grid: frequency, voltage, grid power + house load; any failure = grid unknown
  uint16_t hz, v, g[10];
  if (readRegs(79, 1, &hz) && readRegs(150, 1, &v) && readRegs(169, 10, g)) {
    b.gridKnown = true;
    b.gridHz = hz / 100.0f;
    b.gridV = v / 10.0f;
    b.gridW = (int16_t)g[0];
    b.loadW = (int16_t)g[9];   // 178 = house load (175 is the inverter's output)
  }
  return true;
}

GridDay  g_gridDay;
uint32_t g_gridDayVer = 0;

// remembers what the grid did in 5-minute slots; saved every 15 min so a restart keeps the day
static void recordGrid(bool on) {
  static uint32_t lastSave = 0;
  static GridDay copy;
  time_t now = time(nullptr);
  if (now < 1700000000) return;   // clock not set yet
  struct tm t;
  localtime_r(&now, &t);
  char ymd[11];
  strftime(ymd, sizeof(ymd), "%Y-%m-%d", &t);
  bool newDay, changed;
  LOCK();
  newDay = strcmp(g_gridDay.date, ymd) != 0;
  changed = gridday_mark(g_gridDay, ymd, t.tm_hour * 60 + t.tm_min, on ? GD_ON : GD_OFF);
  if (changed) g_gridDayVer++;
  bool save = changed && (newDay || millis() - lastSave > 15 * 60000UL || !lastSave);
  if (save) copy = g_gridDay;
  UNLOCK();
  if (save) {
    lastSave = millis();
    storage_save_gridday(copy);
    int known = 0;
    for (uint8_t v : copy.s) known += v != GD_UNKNOWN;
    Serial.printf("[extras] grid history %s saved: %d slots of 5 min known, now %s\n", copy.date, known, on ? "on" : "off");
  }
}

static void pollBattery() {
  BatteryReading b;
  static bool lastOk = true;
  if (!readBattery(b)) {
    if (lastOk) Serial.println("[extras] battery: no answer from the Solarman stick");
    lastOk = false;
    return;
  }
  if (!lastOk || !g_battery.ok) Serial.printf("[extras] battery %d%% %d W %.2f A %.1f V %.1f C\n", b.soc, b.powerW,
                                              b.currentA, b.voltageV, b.tempC);
  lastOk = true;
  static int lastGrid = -2;   // -1 unknown, 0 off, 1 on
  int grid = b.gridKnown ? grid_present(b.gridV, b.gridHz) : -1;
  if (grid != lastGrid) {
    lastGrid = grid;
    Serial.printf("[extras] grid %s: %.1f V %.2f Hz, grid %d W, load %d W\n",
                  grid < 0 ? "unknown" : grid ? "on" : "OFF", b.gridV, b.gridHz, b.gridW, b.loadW);
  }
  if (millis() - lastGoodMs > 30000) current_avg_reset(avg);   // after a gap: old samples no longer count
  lastGoodMs = millis();
  float mean = current_avg_add(avg, b.currentA, battery_mode(b.powerW));
  LOCK();
  g_battery.r = b;
  g_battery.avgCurrentA = mean;
  g_battery.ok = true;
  g_battery.lastOkMs = millis();
  g_battery.version++;
  UNLOCK();
  if (b.gridKnown) recordGrid(grid_present(b.gridV, b.gridHz));
}

static bool pollWeather() {
  static uint8_t body[2048];
  char path[320];
  snprintf(path, sizeof(path),
           "/v1/forecast?latitude=%.4f&longitude=%.4f&current=temperature_2m,apparent_temperature,"
           "relative_humidity_2m,weather_code,wind_speed_10m,is_day&daily=temperature_2m_max,temperature_2m_min"
           "&forecast_days=1&timezone=auto",
           (double)WEATHER_LAT, (double)WEATHER_LON);
  size_t len = 0;
  int st = http_request("api.open-meteo.com", 80, "GET", path, nullptr, nullptr, body, sizeof(body) - 1, &len,
                        nullptr, 0, 8000);
  if (st != 200) {
    Serial.printf("[extras] weather: HTTP %d\n", st);
    return false;
  }
  body[len] = 0;
  JsonDocument d;
  if (deserializeJson(d, (const char*)body, len)) {
    Serial.println("[extras] weather: bad JSON");
    return false;
  }
  JsonObjectConst cur = d["current"];
  if (cur["temperature_2m"].isNull()) return false;
  WeatherState w;
  w.temp = cur["temperature_2m"] | 0.0f;
  w.feels = cur["apparent_temperature"] | w.temp;
  w.humidity = cur["relative_humidity_2m"] | 0;
  w.code = cur["weather_code"] | 3;
  w.wind = cur["wind_speed_10m"] | 0.0f;
  w.day = (cur["is_day"] | 1) != 0;
  w.tmin = d["daily"]["temperature_2m_min"][0] | w.temp;
  w.tmax = d["daily"]["temperature_2m_max"][0] | w.temp;
  Serial.printf("[extras] weather %.1f C code %d wind %.0f km/h\n", w.temp, w.code, w.wind);
  LOCK();
  w.version = g_weather.version + 1;
  w.ok = true;
  w.lastOkMs = millis();
  g_weather = w;
  UNLOCK();
  return true;
}

#define PW_POLL_MS    (5 * 60 * 1000UL)
#define AL_POLL_MS    30000UL   // the service asks for at most one request per 30 s

AlertState        g_alert;
volatile uint8_t  g_alertTest = 0;
volatile uint32_t g_alertTestUntil = 0;

static bool pollAlert() {
  WiFiClientSecure tls;
  tls.setInsecure();
  tls.setHandshakeTimeout(8);
  tls.setTimeout(8000);
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(8000);
  if (!http.begin(tls, "https://siren.pp.ua/api/v3/alerts/" ALERT_REGION_ID)) return false;
  int st = http.GET();
  if (st != 200) {
    Serial.printf("[extras] alert: HTTP %d\n", st);
    http.end();
    return false;
  }
  String body = http.getString();
  http.end();
  AlertStatus a;
  if (!parseAlerts(body.c_str(), a)) {
    Serial.println("[extras] alert: bad answer");
    return false;
  }
  bool changed;
  LOCK();
  changed = !g_alert.ok || g_alert.level != a.level || g_alert.since != a.since;
  g_alert.ok = true;
  g_alert.lastOkMs = millis();
  g_alert.level = a.level;
  g_alert.since = a.since;
  if (changed) g_alert.version++;
  UNLOCK();
  if (changed) Serial.printf("[extras] alert: level %d since %u\n", (int)a.level, (unsigned)a.since);
  return true;
}

static PowerSt powerSt(const char* s) {
  if (!s) return PW_NONE;
  if (!strcmp(s, "on")) return PW_ON;
  if (!strcmp(s, "off")) return PW_OFF;
  if (!strcmp(s, "maybe")) return PW_MAYBE;
  return PW_NONE;
}

static void addDay(PowerState& p, JsonVariantConst day, int offset) {
  for (JsonObjectConst r : day["ranges"].as<JsonArrayConst>()) {
    int f = hhmm_minutes(r["from"] | ""), t = hhmm_minutes(r["to"] | "");
    PowerSt st = powerSt(r["status"] | "");
    if (f < 0 || t <= f || st == PW_NONE || p.n >= 48) continue;
    p.r[p.n++] = { (int16_t)(f + offset), (int16_t)(t + offset), st };
  }
}

static bool pollPower() {
  WiFiClientSecure tls;
  tls.setInsecure();   // own server, read-only data
  tls.setHandshakeTimeout(8);   // seconds; the default 120 s would stall the battery readings
  tls.setTimeout(8000);
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(8000);
  if (!http.begin(tls, "https://" DTEK_HOST "/api/a/" DTEK_CODE)) return false;
  int st = http.GET();
  if (st != 200) {
    Serial.printf("[extras] power: HTTP %d\n", st);
    http.end();
    return false;
  }
  String body = http.getString();
  http.end();
  JsonDocument d;
  if (deserializeJson(d, body) || !d["fetchedAt"].is<const char*>()) {   // not an address report
    Serial.println("[extras] power: bad answer");
    return false;
  }
  PowerState p;
  // minutes count from the display's own date (Kyiv), or the schedule's if the clock is not set yet
  time_t now = time(nullptr);
  struct tm t;
  if (now > 1700000000 && localtime_r(&now, &t)) strftime(p.date, sizeof(p.date), "%Y-%m-%d", &t);
  JsonVariantConst today = d["schedule"]["today"];
  if (!p.date[0]) strlcpy(p.date, today["date"] | "", sizeof(p.date));
  // each day at its own offset from the display's date (server and display can be on
  // different sides of midnight for a moment)
  for (const char* key : { "today", "tomorrow" }) {
    JsonVariantConst day = d["schedule"][key];
    if (day.isNull()) continue;
    int off = day_offset(day["date"] | "", p.date);
    if (off == INT16_MIN) continue;
    if (off == 0) p.hasToday = true;
    addDay(p, day, off);
  }
  p.n = power_merge(p.r, p.n);
  JsonVariantConst out = d["outage"];
  if (!out.isNull()) {
    p.outage = true;   // shown even if its times cannot be read
    int f = iso_minutes(out["from"] | "", p.date), to = iso_minutes(out["to"] | "", p.date);
    if (f != INT16_MIN && to != INT16_MIN && to > f) {
      p.outTimes = true;
      p.outFrom = f;
      p.outTo = to;
    }
  }
  Serial.printf("[extras] power: %s, %u ranges, outage %s\n", p.date, p.n, p.outage ? "yes" : "no");
  LOCK();
  p.version = g_power.version + 1;
  p.ok = true;
  p.lastOkMs = millis();
  g_power = p;
  UNLOCK();
  return true;
}

static void extrasTask(void*) {
  uint32_t lastBat = 0, nextWx = 0, nextPw = 0, nextAl = 0;
  bool batFirst = true;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(500));
    if (WiFi.status() != WL_CONNECTED) continue;
    if (batFirst || millis() - lastBat >= BAT_POLL_MS) {
      batFirst = false;
      lastBat = millis();
      pollBattery();
    }
    if (SHOW_WEATHER && (int32_t)(millis() - nextWx) >= 0) nextWx = millis() + (pollWeather() ? WX_POLL_MS : WX_RETRY_MS);
    if ((int32_t)(millis() - nextAl) >= 0) {
      pollAlert();
      nextAl = millis() + AL_POLL_MS;
    }
    if ((int32_t)(millis() - nextPw) >= 0) nextPw = millis() + (pollPower() ? PW_POLL_MS : WX_RETRY_MS);
  }
}

void extras_start() {
  storage_load_gridday(g_gridDay);
  if (xTaskCreatePinnedToCoreWithCaps(extrasTask, "extras", 8192, nullptr, 1, nullptr, 0, MALLOC_CAP_SPIRAM) != pdPASS)
    xTaskCreatePinnedToCore(extrasTask, "extras", 8192, nullptr, 1, nullptr, 0);
}
