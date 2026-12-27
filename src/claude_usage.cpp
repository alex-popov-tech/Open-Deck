// Personal build: Claude plan usage (5-hour and weekly limit). A Mac sends it every few minutes
// (tools/claude_usage_push.sh); only percentages and reset times, no login data.
//   POST /claude   fiveHourPercent, fiveHourResetsAt, sevenDayPercent, sevenDayResetsAt (form fields)
//   GET  /claude   name of this device and the last values
//   GET  /screen   the picture on screen, for tools/screenshot_wifi.py (raw RGB565, X-Size: WxH)
// Runs in the UI task (loop), so the values need no lock.
#include <WebServer.h>
#include <WiFi.h>
#include "model.h"
#include "board.h"

ClaudeUsage g_claude;
uint32_t    g_claudeVer = 0;

static WebServer server(80);

static bool number(const char* name, long lo, long hi, long& v) {
  String s = server.arg(name);
  if (!s.length() || s.length() > 10) return false;
  for (size_t i = 0; i < s.length(); i++) if (!isDigit(s[i])) return false;
  v = s.toInt();
  return v >= lo && v <= hi;
}

static void handleGet() {
  char b[200];
  snprintf(b, sizeof(b),
           "{\"device\":\"open-deck\",\"fiveHourPercent\":%u,\"fiveHourResetsAt\":%lu,\"sevenDayPercent\":%u,"
           "\"sevenDayResetsAt\":%lu,\"updatedAt\":%lu}",
           g_claude.h5, (unsigned long)g_claude.h5Reset, g_claude.wk, (unsigned long)g_claude.wkReset,
           (unsigned long)g_claude.updated);
  server.send(200, "application/json", b);
}

static void handlePost() {
  long h5, h5r, wk, wkr;
  if (!number("fiveHourPercent", 0, 100, h5) || !number("sevenDayPercent", 0, 100, wk) ||
      !number("fiveHourResetsAt", 1700000000, INT32_MAX, h5r) ||
      !number("sevenDayResetsAt", 1700000000, INT32_MAX, wkr)) {
    server.send(400, "text/plain", "bad values\n");
    return;
  }
  time_t now = time(nullptr);
  if (now < 1700000000) { server.send(503, "text/plain", "clock not set yet\n"); return; }
  ClaudeUsage u;
  u.h5 = h5;
  u.wk = wk;
  u.h5Reset = h5r;
  u.wkReset = wkr;
  u.updated = now;
  // flash writes only for new values, or every 30 min to keep the age right after a restart
  static uint32_t savedAt = 0;
  bool changed = u.h5 != g_claude.h5 || u.wk != g_claude.wk || u.h5Reset != g_claude.h5Reset || u.wkReset != g_claude.wkReset;
  g_claude = u;
  g_claudeVer++;
  if (changed || u.updated - savedAt > 1800) {
    savedAt = u.updated;
    storage_save_claude(u);
  }
  Serial.printf("[claude] 5 h %u%%, week %u%%\n", u.h5, u.wk);
  server.send(200, "text/plain", "ok\n");
}

static void handleScreen() {
  const uint16_t* px = board_screen_pixels();
  const int stride = board_screen_stride();
  const size_t n = SCREEN_W * 2;
  char size[16];
  snprintf(size, sizeof(size), "%dx%d", SCREEN_W, SCREEN_H);
  server.sendHeader("X-Size", size);
  server.setContentLength((size_t)SCREEN_W * SCREEN_H * 2);
  server.send(200, "application/octet-stream", "");
  WiFiClient c = server.client();
  // straight from PSRAM (the network stack makes its own copy): internal RAM is scarce
  for (int y = 0; y < SCREEN_H; y++)
    if (c.write((const uint8_t*)(px + (size_t)y * stride), n) != n) break;   // the PC is gone
}

void claude_usage_poll() {
  static bool up = false;
  if (!up) {
    up = true;
    server.on("/claude", HTTP_GET, handleGet);
    server.on("/claude", HTTP_POST, handlePost);
    server.on("/screen", HTTP_GET, handleScreen);
    server.enableDelay(false);
    server.begin();
  }
  server.handleClient();
}
