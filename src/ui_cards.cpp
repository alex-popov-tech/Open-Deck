// Printer cards, 4 per row (scroll for more). Each active state gets a colored card edge;
// the ring, the state symbols and the state word use the same color.
//   printing / preparing : ring with percent + model image; time left below the ring
//   paused               : ring + pause symbol, "Resume" button below
//   failed               : full red ring + warning, "Dismiss" button below
//   finished             : model image + check mark + finish time, "Dismiss" button
//   wrong access code    : lock symbol, "Edit printer" button
//   idle / offline       : drawing of the printer / WiFi symbol, temperatures
// Finished / failed stay until dismissed; the printer then counts as idle.
// Drag: press and hold the 6 dots at the top of a card. New printers: Settings.
#include "ui.h"
#include "printer_art.h"

#define GRID_X   PX(12)
#define GRID_Y   PX(8)
#define GAP      PX(10)
#define CARD_W   ((CONTENT_W - 2 * GRID_X - 3 * GAP) / 4)
#define CARD_H   PX(404)
#define RING     PX(160)
#define RING_Y   PX(92)
#define RCX      (CARD_W / 2)                 // ring center
#define BELOW_Y  (RING_Y + RING + PX(10))         // area below the ring
#define TEMPS_Y  (CARD_H - PX(72))

struct Card {
  lv_obj_t *card = nullptr, *name, *state, *wifi, *more, *handle;
  lv_obj_t *ring, *ringBox, *img, *art, *pct, *sym, *symTxt, *symSub;
  lv_obj_t *remV, *remL, *eta;
  lv_obj_t *act, *actLbl;
  lv_obj_t *finImg, *finBadge, *finTitle, *finTime;
  lv_obj_t *temps, *noz, *bed, *amsDot, *amsV;
  lv_obj_t *nozIco, *bedIco, *nozCap, *bedCap, *amsCap;   // resin printers: other icons and captions
  int8_t   resin = -1;                                    // what the cells show now (-1 not set)
  int8_t   pos = -1;
  lv_obj_t *bar = nullptr, *bar2 = nullptr, *barNow = nullptr;   // home card: plan / actual today
  uint32_t bar2Ver = 0;
  uint32_t barVer = 0;
};

static Card      cards[GRID_MAX];      // printers by slot, then the widget cards (W_HOME, W_WEATHER)
static uint8_t   gridList[GRID_MAX];  // what the grid shows, in order: printer slots and widget ids
static uint8_t   gridCount = 0;
static lv_obj_t* grid = nullptr;
static lv_obj_t *alertBand = nullptr, *alertLbl = nullptr;   // over the cards' drag dots during an air alert
static int8_t    alertShown = -1;
static int8_t    dragSlot = -1;
static lv_point_t grabOff;
static void show(lv_obj_t* o, bool on);

// Smart order: cards are grouped by how much is going on; within a group the order is the one
// arranged by dragging.
enum CardRank : uint8_t { RANK_ACTIVE, RANK_NORMAL, RANK_INFO, RANK_QUIET, RANK_OFF };   // INFO: weather, before idle cards
static uint8_t cardRank[GRID_MAX];              // group used for the layout now (all 0 at start: as arranged)
static uint8_t homeRank = RANK_NORMAL;          // set by updateHome

// ---------------------------------------------------------------------
//  Progress ring as an image. The panel pixels are 7 % wider than high, so a circle has
//  to be drawn as an ellipse (TW(RING) x RING) to look round. LVGL can only draw circular
//  arcs; squeezing them with a transform was slow (every frame), so the ring is computed
//  here only when the percentage or color changes, with smooth edges and round ends.
// ---------------------------------------------------------------------
#define RING_W PX(8)
static uint8_t*       ringBuf[GRID_MAX];
static lv_image_dsc_t ringDsc[GRID_MAX];
static int16_t        ringPct[GRID_MAX];
static uint32_t       ringCol[GRID_MAX];

static void renderRing(uint8_t s, int pct, lv_color_t col) {
  const int W = TW(RING), H = RING;
  if (!ringBuf[s]) {
    ringBuf[s] = (uint8_t*)heap_caps_calloc(W * H, 4, MALLOC_CAP_SPIRAM);
    if (!ringBuf[s]) return;
    ringDsc[s].header.magic = LV_IMAGE_HEADER_MAGIC;
    ringDsc[s].header.cf = LV_COLOR_FORMAT_ARGB8888;
    ringDsc[s].header.w = W;
    ringDsc[s].header.h = H;
    ringDsc[s].header.stride = W * 4;
    ringDsc[s].data_size = W * H * 4;
    ringDsc[s].data = ringBuf[s];
  }
  ringPct[s] = pct;
  ringCol[s] = lv_color_to_u32(col);
  const float cx = (W - 1) * 0.5f, cy = (H - 1) * 0.5f;
  const float half = RING_W * 0.5f, rm = H * 0.5f - half - 0.5f;
  const float sweep = constrain(pct, 0, 100) / 100.0f * 6.2831853f;
  // round ends of the indicator (start at the top, end at the sweep angle)
  const float c0u = 0, c0v = -rm, c1u = rm * sinf(sweep), c1v = -rm * cosf(sweep);
  const lv_color_t trk = C_PANEL2;
  uint8_t* p = ringBuf[s];
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++, p += 4) {
      float u = (x - cx) / PIX_ASPECT, v = y - cy;
      float r = sqrtf(u * u + v * v);
      float cov = half + 0.5f - fabsf(r - rm);
      if (cov <= 0) { p[3] = 0; continue; }
      if (cov > 1) cov = 1;
      float ind = 0;
      if (pct > 0) {
        float a = atan2f(u, -v);
        if (a < 0) a += 6.2831853f;
        if (a <= sweep || pct >= 100) ind = 1;
        else {
          float d0 = sqrtf((u - c0u) * (u - c0u) + (v - c0v) * (v - c0v));
          float d1 = sqrtf((u - c1u) * (u - c1u) + (v - c1v) * (v - c1v));
          float cap = half + 0.5f - min(d0, d1);
          if (cap > 0) ind = cap > 1 ? 1 : cap;
        }
      }
      lv_color_t m = lv_color_mix(col, trk, (uint8_t)(ind * 255));
      p[0] = m.blue;
      p[1] = m.green;
      p[2] = m.red;
      p[3] = (uint8_t)(cov * 255);
    }
  }
}

// Rows with fewer than 4 printers are centered (also the last row).
static int slotX(int pos) {
  int row = pos / 4;
  int inRow = min(4, (int)gridCount - row * 4);
  if (inRow < 1) inRow = 1;
  int rowW = inRow * CARD_W + (inRow - 1) * GAP;
  return (CONTENT_W - rowW) / 2 + (pos % 4) * (CARD_W + GAP);
}
static int slotY(int pos) { return GRID_Y + (pos / 4) * (CARD_H + GAP); }

static void animTo(lv_obj_t* o, int x, int y) {
  lv_anim_delete(o, nullptr);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, o);
  lv_anim_set_duration(&a, 160);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)lv_obj_set_x);
  lv_anim_set_values(&a, lv_obj_get_x(o), x);
  lv_anim_start(&a);
  lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)lv_obj_set_y);
  lv_anim_set_values(&a, lv_obj_get_y(o), y);
  lv_anim_start(&a);
}

static void layoutAll(bool animate, int8_t skipSlot) {
  for (uint8_t p = 0; p < gridCount; p++) {
    uint8_t s = gridList[p];
    Card& c = cards[s];
    if (!c.card) continue;
    c.pos = p;
    if (s == skipSlot) continue;
    if (animate) animTo(c.card, slotX(p), slotY(p));
    else lv_obj_set_pos(c.card, slotX(p), slotY(p));
  }
}

// ---------------------------------------------------------------------
//  Events
// ---------------------------------------------------------------------
static void cardClick(lv_event_t* e) {
  if (dragSlot >= 0) return;
  detail_open((uint8_t)(intptr_t)lv_event_get_user_data(e));
}
static void amsClick(lv_event_t* e) { ui_show_filament((uint8_t)(intptr_t)lv_event_get_user_data(e)); }
static void moreClick(lv_event_t* e) {
  printer_menu((uint8_t)(intptr_t)lv_event_get_user_data(e), (lv_obj_t*)lv_event_get_target(e));
}
// button below the ring: Resume / Dismiss / Edit printer, depending on the state
static void actClick(lv_event_t* e) {
  uint8_t s = (uint8_t)(intptr_t)lv_event_get_user_data(e);
  JobState j = ui_job(s);
  if (j == ST_PAUSE) cmd_pause_resume(s);
  else if (j == ST_FINISH || j == ST_FAILED) ui_dismiss(s);
  else if (g_snap[s].conn == CONN_AUTH) setup_printer_form(s, nullptr);
}

static void handleEvent(lv_event_t* e) {
  lv_event_code_t code = lv_event_get_code(e);
  uint8_t s = (uint8_t)(intptr_t)lv_event_get_user_data(e);
  Card& c = cards[s];
  lv_indev_t* indev = lv_indev_active();
  if (!indev) return;
  lv_point_t p;
  lv_indev_get_point(indev, &p);
  lv_area_t ga;
  lv_obj_get_coords(grid, &ga);
  int sy = lv_obj_get_scroll_y(grid);

  if (code == LV_EVENT_LONG_PRESSED) {
    dragSlot = s;
    grabOff.x = p.x - ga.x1 - lv_obj_get_x(c.card);
    grabOff.y = p.y - ga.y1 + sy - lv_obj_get_y(c.card);
    lv_obj_move_foreground(c.card);
    lv_obj_set_style_border_color(c.card, C_TEXT, 0);
    lv_obj_set_style_border_width(c.card, PX(2), 0);
    lv_obj_remove_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
  } else if (code == LV_EVENT_PRESSING && dragSlot == s) {
    int x = p.x - ga.x1 - grabOff.x;
    int y = p.y - ga.y1 + sy - grabOff.y;
    lv_obj_set_pos(c.card, x, y);
    // nearest grid position to the card center (rows can be centered, so compare centers)
    int cx = x + CARD_W / 2, cy = y + CARD_H / 2;
    int target = 0;
    long best = LONG_MAX;
    for (int p = 0; p < gridCount; p++) {
      long dx = cx - (slotX(p) + CARD_W / 2), dy = cy - (slotY(p) + CARD_H / 2);
      long d = dx * dx + dy * dy;
      if (d < best) { best = d; target = p; }
    }
    if (target != c.pos && target >= 0) {
      uint8_t tmp[GRID_MAX];
      uint8_t n = 0;
      for (uint8_t i = 0; i < gridCount; i++)
        if (gridList[i] != s) tmp[n++] = gridList[i];
      uint8_t k = 0;
      for (uint8_t i = 0; i < gridCount; i++) gridList[i] = (i == target) ? s : tmp[k++];
      // the printer order stays printers only; the widget cards keep their own positions
      LOCK();
      grid_split(gridList, gridCount, N_WIDGETS, W_BATTERY, g_order, g_orderCount, g_widgetPos);
      UNLOCK();
      layoutAll(true, s);
    }
  } else if ((code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) && dragSlot == s) {
    dragSlot = -1;
    lv_obj_add_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
    layoutAll(true, -1);
    storage_save_order();
    storage_save_widgets();
    if (s < MAX_PRINTERS) cards_update(s);   // restore the state edge
    else cards_update_widgets();
  }
}

// ---------------------------------------------------------------------
//  Build
// ---------------------------------------------------------------------
static lv_obj_t* centered(lv_obj_t* parent, const lv_font_t* f, lv_color_t col, const char* t, int dy) {
  lv_obj_t* l = ui_label(parent, f, col, t);
  lv_obj_align(l, LV_ALIGN_TOP_MID, 0, dy);
  return l;
}

static lv_obj_t* tempCell(lv_obj_t* parent, int x, int w, ArtIcon icon, const char* cap, lv_obj_t** ico,
                          lv_obj_t** capLbl) {
  lv_obj_t* i = lv_image_create(parent);   // drawn icon (nozzle / bed)
  lv_image_set_src(i, icon_art(icon, PX(22), C_DIM));
  lv_obj_align(i, LV_ALIGN_TOP_MID, x + w / 2 - CARD_W / 2, PX(5));
  lv_obj_t* v = ui_label(parent, S14, C_TEXT, "");
  lv_obj_align(v, LV_ALIGN_TOP_MID, x + w / 2 - CARD_W / 2, PX(30));
  lv_obj_t* c = ui_label(parent, F11, C_DIM, cap);
  lv_obj_align(c, LV_ALIGN_TOP_MID, x + w / 2 - CARD_W / 2, PX(49));
  *ico = i;
  *capLbl = c;
  return v;
}

// value cell of a widget card: icon, value, caption (same places as tempCell)
static lv_obj_t* valueCell(lv_obj_t* parent, int x, int w, const char* icon, const char* cap) {
  lv_obj_t* i = ui_label(parent, I20, C_DIM, icon);
  lv_obj_align(i, LV_ALIGN_TOP_MID, x + w / 2 - CARD_W / 2, PX(6));
  lv_obj_t* v = ui_label(parent, S14, C_TEXT, "");
  lv_obj_align(v, LV_ALIGN_TOP_MID, x + w / 2 - CARD_W / 2, PX(30));
  lv_obj_t* c = ui_label(parent, F11, C_DIM, cap);
  lv_obj_align(c, LV_ALIGN_TOP_MID, x + w / 2 - CARD_W / 2, PX(49));
  return v;
}

static void buildCard(uint8_t s, int pos) {
  Card& c = cards[s];
  c = Card();
  c.pos = pos;
  void* u = (void*)(intptr_t)s;
  lv_obj_t* k = ui_panel(grid, slotX(pos), slotY(pos), CARD_W, CARD_H);
  lv_obj_set_style_radius(k, PX(g_theme.radius), 0);
  c.card = k;
  lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(k, cardClick, LV_EVENT_CLICKED, u);

  // drag handle top middle
  c.handle = ui_drag_dots(k, C_FAINT);
  lv_obj_set_pos(c.handle, CARD_W / 2 - PX(13), PX(6));
  lv_obj_add_flag(c.handle, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_ext_click_area(c.handle, PX(16));
  lv_obj_remove_flag(c.handle, LV_OBJ_FLAG_SCROLL_CHAIN);
  lv_obj_remove_flag(c.handle, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_add_event_cb(c.handle, handleEvent, LV_EVENT_ALL, u);

  c.name = ui_label(k, B20, C_TEXT, "");
  lv_obj_set_pos(c.name, PX(16), PX(30));
  lv_obj_set_width(c.name, CARD_W - PX(84));
  lv_label_set_long_mode(c.name, LV_LABEL_LONG_DOT);
  lv_obj_set_height(c.name, lv_font_get_line_height(lv_obj_get_style_text_font(c.name, LV_PART_MAIN)));   // one line, "..."
  c.state = ui_label(k, S14, C_DIM, "");
  lv_obj_set_pos(c.state, PX(16), PX(58));
  lv_obj_set_width(c.state, CARD_W - PX(32));
  lv_label_set_long_mode(c.state, LV_LABEL_LONG_DOT);
  c.wifi = ui_label(k, I20, C_TEXT, ICO_WIFI);
  lv_obj_set_pos(c.wifi, CARD_W - PX(64), PX(32));
  c.more = ui_icon_button(k, ICO_MORE_VERT, I24, C_TEXT);
  lv_obj_set_pos(c.more, CARD_W - PX(42), PX(22));
  lv_obj_set_size(c.more, PX(36), PX(40));
  lv_obj_add_event_cb(c.more, moreClick, LV_EVENT_CLICKED, u);

  // ring: drawn by renderRing() as an image (elliptical so it looks round on the panel)
  c.ring = lv_image_create(k);
  lv_obj_set_size(c.ring, TW(RING), RING);
  lv_obj_set_pos(c.ring, RCX - TW(RING) / 2, RING_Y);
  lv_obj_remove_flag(c.ring, LV_OBJ_FLAG_CLICKABLE);
  ringPct[s] = -1;
  c.ringBox = ui_box(k, RCX - RING / 2, RING_Y, RING, RING);   // contents of the ring
  lv_obj_remove_flag(c.ringBox, LV_OBJ_FLAG_CLICKABLE);
  c.pct = centered(c.ringBox, B24, C_TEXT, "", PX(16));
  c.img = lv_image_create(c.ringBox);
  lv_image_set_inner_align(c.img, LV_IMAGE_ALIGN_CENTER);
  lv_obj_set_size(c.img, THUMB_S, THUMB_S);
  lv_obj_align(c.img, LV_ALIGN_TOP_MID, 0, PX(50));
  lv_obj_remove_flag(c.img, LV_OBJ_FLAG_CLICKABLE);
  c.art = lv_image_create(c.ringBox);   // printer drawing when idle
  lv_image_set_inner_align(c.art, LV_IMAGE_ALIGN_CENTER);
  lv_obj_set_size(c.art, THUMB_S, THUMB_S);
  lv_obj_align(c.art, LV_ALIGN_TOP_MID, 0, PX(18));
  lv_obj_remove_flag(c.art, LV_OBJ_FLAG_CLICKABLE);
  c.sym = centered(c.ringBox, I48, C_DIM, "", PX(34));
  c.symTxt = centered(c.ringBox, S16, C_DIM, "", PX(88));
  c.symSub = centered(c.ringBox, F12, C_DIM, "", PX(110));

  // below the ring: time left (printing) or an action button
  c.remV = centered(k, B20, C_TEXT, "", BELOW_Y + PX(4));
  c.remL = centered(k, F11, C_DIM, "REMAINING", BELOW_Y + PX(30));
  c.eta = centered(k, F12, C_DIM, "", BELOW_Y + PX(46));
  c.act = lv_button_create(k);
  lv_obj_remove_style_all(c.act);
  lv_obj_set_size(c.act, CARD_W - PX(40), PX(42));
  lv_obj_align(c.act, LV_ALIGN_TOP_MID, 0, BELOW_Y + PX(8));
  lv_obj_set_style_radius(c.act, PX(10), 0);
  lv_obj_set_style_bg_color(c.act, C_PANEL2, 0);
  lv_obj_set_style_bg_opa(c.act, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(c.act, C_PRESSED, LV_STATE_PRESSED);
  lv_obj_remove_flag(c.act, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_add_event_cb(c.act, actClick, LV_EVENT_CLICKED, u);
  c.actLbl = ui_label(c.act, S16, C_TEXT, "");
  lv_obj_center(c.actLbl);

  // finished view (no ring)
  c.finImg = lv_image_create(k);
  lv_image_set_inner_align(c.finImg, LV_IMAGE_ALIGN_CENTER);
  lv_obj_set_size(c.finImg, THUMB_F, THUMB_F);
  lv_obj_set_pos(c.finImg, RCX - THUMB_F / 2, RING_Y);
  lv_obj_remove_flag(c.finImg, LV_OBJ_FLAG_CLICKABLE);
  c.finBadge = ui_box(k, RCX - TW(PX(40)) / 2, RING_Y + THUMB_F + PX(12), TW(PX(40)), PX(40));
  lv_obj_set_style_radius(c.finBadge, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(c.finBadge, C_PANEL, 0);
  lv_obj_set_style_bg_opa(c.finBadge, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(c.finBadge, C_BLUE, 0);
  lv_obj_set_style_border_width(c.finBadge, PX(2), 0);
  lv_obj_t* chk = ui_label(c.finBadge, I24, C_BLUE, ICO_CHECK);
  lv_obj_center(chk);
  c.finTitle = centered(k, S16, C_TEXT, "Finished", RING_Y + THUMB_F + PX(60));
  c.finTime = centered(k, F14, C_DIM, "", RING_Y + THUMB_F + PX(82));

  // temperatures + active filament
  c.temps = ui_box(k, 0, TEMPS_Y, CARD_W, PX(72));
  lv_obj_t* line = ui_box(c.temps, PX(12), 0, CARD_W - PX(24), PX(1));
  lv_obj_set_style_bg_color(line, C_BORDER, 0);
  lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
  int cw = (CARD_W - PX(16)) / 3;
  c.noz = tempCell(c.temps, PX(8), cw, ART_NOZZLE, "NOZZLE", &c.nozIco, &c.nozCap);
  c.bed = tempCell(c.temps, PX(8) + cw, cw, ART_BED, "BED", &c.bedIco, &c.bedCap);
  // AMS cell: tap -> Filament page of this printer
  lv_obj_t* ams = lv_button_create(c.temps);
  lv_obj_remove_style_all(ams);
  lv_obj_set_pos(ams, PX(8) + 2 * cw, PX(2));
  lv_obj_set_size(ams, cw, PX(68));
  lv_obj_set_style_radius(ams, PX(10), 0);
  lv_obj_set_style_bg_color(ams, C_PRESSED, 0);
  lv_obj_set_style_bg_opa(ams, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_add_event_cb(ams, amsClick, LV_EVENT_CLICKED, u);
  lv_obj_remove_flag(ams, LV_OBJ_FLAG_EVENT_BUBBLE);
  c.amsDot = ui_box(ams, cw / 2 - TW(PX(18)) / 2, PX(6), TW(PX(18)), PX(18));
  lv_obj_set_style_radius(c.amsDot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(c.amsDot, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(c.amsDot, C_FAINT, 0);
  lv_obj_set_style_border_width(c.amsDot, PX(1), 0);
  c.amsV = ui_label(ams, S14, C_TEXT, "");
  lv_obj_align(c.amsV, LV_ALIGN_TOP_MID, 0, PX(28));
  lv_obj_t* al = ui_label(ams, F11, C_DIM, "AMS");
  lv_obj_align(al, LV_ALIGN_TOP_MID, 0, PX(47));
  c.amsCap = al;

  cards_update(s);
  cards_update_thumb(s);
}

// ---------------------------------------------------------------------
//  Widget cards (personal build): home battery and weather. Same panel, drag dots,
//  name and state line as a printer card; no detail page, no menu.
// ---------------------------------------------------------------------
static void buildWidgetCard(uint8_t id, int pos) {
  Card& c = cards[id];
  c = Card();
  c.pos = pos;
  void* u = (void*)(intptr_t)id;
  lv_obj_t* k = ui_panel(grid, slotX(pos), slotY(pos), CARD_W, CARD_H);
  lv_obj_set_style_radius(k, PX(g_theme.radius), 0);
  c.card = k;

  c.handle = ui_drag_dots(k, C_FAINT);
  lv_obj_set_pos(c.handle, CARD_W / 2 - PX(13), PX(6));
  lv_obj_add_flag(c.handle, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_ext_click_area(c.handle, PX(16));
  lv_obj_remove_flag(c.handle, LV_OBJ_FLAG_SCROLL_CHAIN);
  lv_obj_remove_flag(c.handle, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_add_event_cb(c.handle, handleEvent, LV_EVENT_ALL, u);

  c.name = ui_label(k, B20, C_TEXT, id == W_HOME ? "Home" : id == W_CLAUDE ? "Claude" : WEATHER_NAME);
  lv_obj_set_pos(c.name, PX(16), PX(30));
  lv_obj_set_width(c.name, CARD_W - PX(32));
  lv_label_set_long_mode(c.name, LV_LABEL_LONG_DOT);
  c.state = ui_label(k, S14, C_DIM, "");
  lv_obj_set_pos(c.state, PX(16), PX(58));
  lv_obj_set_width(c.state, CARD_W - PX(32));
  lv_label_set_long_mode(c.state, LV_LABEL_LONG_DOT);

  if (id == W_HOME) {
    // ring = battery charge, its power inside
    c.ring = lv_image_create(k);
    lv_obj_set_size(c.ring, TW(RING), RING);
    lv_obj_set_pos(c.ring, RCX - TW(RING) / 2, RING_Y);
    lv_obj_remove_flag(c.ring, LV_OBJ_FLAG_CLICKABLE);
    ringPct[id] = -1;
    c.ringBox = ui_box(k, RCX - RING / 2, RING_Y, RING, RING);
    lv_obj_remove_flag(c.ringBox, LV_OBJ_FLAG_CLICKABLE);
    c.pct = centered(c.ringBox, B36, C_TEXT, "", PX(52));
    c.symSub = centered(c.ringBox, F12, C_DIM, "", PX(100));
    // below: how long the battery lasts / when it is full, and what DTEK expects
    c.remV = centered(k, B20, C_TEXT, "", BELOW_Y + PX(4));
    c.remL = centered(k, S14, C_DIM, "", BELOW_Y + PX(34));

    // bottom: today 0-24 h, DTEK's plan above, what the grid actually did below
    c.temps = ui_box(k, 0, TEMPS_Y, CARD_W, PX(72));
    lv_obj_t* line = ui_box(c.temps, PX(12), 0, CARD_W - PX(24), PX(1));
    lv_obj_set_style_bg_color(line, C_BORDER, 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    int bw = CARD_W - PX(32);
    lv_obj_t** bars[2] = { &c.bar, &c.bar2 };
    for (int i = 0; i < 2; i++) {
      lv_obj_t* b = ui_box(c.temps, PX(16), PX(12) + i * PX(16), bw, PX(12));
      lv_obj_set_style_radius(b, PX(3), 0);
      lv_obj_set_style_clip_corner(b, true, 0);
      lv_obj_set_style_bg_color(b, C_PANEL2, 0);   // same as the ring's empty part
      lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
      lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
      *bars[i] = b;
    }
    static const char* const hours[] = { "0", "6", "12", "18", "24" };
    for (int i = 0; i < 5; i++) {
      lv_obj_t* l = ui_label(c.temps, F11, C_DIM, hours[i]);
      lv_obj_update_layout(l);
      lv_obj_set_pos(l, PX(16) + bw * i / 4 - lv_obj_get_width(l) / 2, PX(46));
    }
    c.barNow = ui_box(c.temps, 0, PX(8), PX(3), PX(36));
    lv_obj_set_style_radius(c.barNow, PX(1), 0);
    lv_obj_set_style_bg_color(c.barNow, C_TEXT, 0);
    lv_obj_set_style_bg_opa(c.barNow, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(c.barNow, C_PANEL, 0);
    lv_obj_set_style_border_width(c.barNow, PX(1), 0);
    return;
  }

  if (id == W_CLAUDE) {
    // ring = 5-hour limit, below it the reset time; bottom: the week as a bar
    c.ring = lv_image_create(k);
    lv_obj_set_size(c.ring, TW(RING), RING);
    lv_obj_set_pos(c.ring, RCX - TW(RING) / 2, RING_Y);
    lv_obj_remove_flag(c.ring, LV_OBJ_FLAG_CLICKABLE);
    ringPct[id] = -1;
    c.ringBox = ui_box(k, RCX - RING / 2, RING_Y, RING, RING);
    lv_obj_remove_flag(c.ringBox, LV_OBJ_FLAG_CLICKABLE);
    c.pct = centered(c.ringBox, B36, C_TEXT, "", PX(52));
    c.symSub = centered(c.ringBox, F12, C_DIM, "5h limit left", PX(100));
    c.remV = centered(k, B20, C_TEXT, "", BELOW_Y + PX(4));
    c.remL = centered(k, S14, C_DIM, "", BELOW_Y + PX(34));

    c.temps = ui_box(k, 0, TEMPS_Y, CARD_W, PX(72));
    lv_obj_t* line = ui_box(c.temps, PX(12), 0, CARD_W - PX(24), PX(1));
    lv_obj_set_style_bg_color(line, C_BORDER, 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    lv_obj_t* wk = ui_label(c.temps, S14, C_DIM, "Week left");
    lv_obj_set_pos(wk, PX(16), PX(8));
    c.noz = ui_label(c.temps, S14, C_TEXT, "");
    lv_obj_align(c.noz, LV_ALIGN_TOP_RIGHT, PX(-16), PX(8));
    c.bar = ui_box(c.temps, PX(16), PX(30), CARD_W - PX(32), PX(12));
    lv_obj_set_style_radius(c.bar, PX(3), 0);
    lv_obj_set_style_clip_corner(c.bar, true, 0);
    lv_obj_set_style_bg_color(c.bar, C_PANEL2, 0);
    lv_obj_set_style_bg_opa(c.bar, LV_OPA_COVER, 0);
    lv_obj_remove_flag(c.bar, LV_OBJ_FLAG_CLICKABLE);
    c.bed = centered(c.temps, F12, C_DIM, "", PX(48));
    return;
  }

  // weather: big icon and temperature where a printer has its ring
  c.sym = centered(k, I72, C_TEXT, "", RING_Y + PX(4));
  c.pct = centered(k, B36, C_TEXT, "", RING_Y + PX(92));
  c.symTxt = centered(k, S14, C_TEXT, "", RING_Y + PX(140));
  c.symSub = centered(k, F12, C_DIM, "", RING_Y + PX(162));

  // bottom row: 3 values, same look as the temperatures of a printer
  c.temps = ui_box(k, 0, TEMPS_Y, CARD_W, PX(72));
  lv_obj_t* line = ui_box(c.temps, PX(12), 0, CARD_W - PX(24), PX(1));
  lv_obj_set_style_bg_color(line, C_BORDER, 0);
  lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
  int cw = (CARD_W - PX(16)) / 3;
  c.noz = valueCell(c.temps, PX(8), cw, ICO_WX_WIND, "WIND");
  c.bed = valueCell(c.temps, PX(8) + cw, cw, ICO_WX_HUMIDITY, "HUMIDITY");
  c.amsV = valueCell(c.temps, PX(8) + 2 * cw, cw, ICO_THERMO, "TODAY");
}

// latest data on the widget cards (Printers tab only)
static void updateWeather(Card& c, const WeatherState& w) {
  static const char* const icons[] = { ICO_WX_SUN, ICO_WX_PARTLY, ICO_WX_CLOUD, ICO_WX_FOG,
                                       ICO_WX_DRIZZLE, ICO_WX_RAIN, ICO_WX_SNOW, ICO_WX_STORM };
  char t[48];
  bool fresh = w.ok && millis() - w.lastOkMs < 3600000UL;
  lv_color_t tc = fresh ? C_TEXT : C_FAINT;
  ui_set_text(c.state, fresh ? "" : "NO DATA");
  lv_obj_set_style_text_color(c.state, C_FAINT, 0);
  if (dragSlot != W_WEATHER) lv_obj_set_style_border_width(c.card, 0, 0);

  WxIcon ic = w.ok ? wx_icon(w.code) : WX_CLOUDY;
  const char* sym = icons[ic];
  if (!w.day && (ic == WX_CLEAR || ic == WX_PARTLY)) sym = ICO_WX_MOON;
  ui_set_text(c.sym, sym);
  lv_obj_set_style_text_color(c.sym, fresh && ic == WX_CLEAR && w.day ? C_YELLOW : tc, 0);

  if (w.ok) fmt_deg(w.temp, t, sizeof(t));
  else strcpy(t, "\xE2\x80\x94");
  ui_set_text(c.pct, t);
  lv_obj_set_style_text_color(c.pct, tc, 0);
  ui_set_text(c.symTxt, w.ok ? wx_text(w.code) : "");
  lv_obj_set_style_text_color(c.symTxt, tc, 0);
  t[0] = 0;
  if (w.ok && fabsf(w.feels - w.temp) >= 2) {
    char d[12];
    fmt_deg(w.feels, d, sizeof(d));
    snprintf(t, sizeof(t), "Feels like %s", d);
  }
  ui_set_text(c.symSub, t);

  if (w.ok) snprintf(t, sizeof(t), "%.0f km/h", w.wind);
  else strcpy(t, "\xE2\x80\x94");
  ui_set_text(c.noz, t);
  if (w.ok) snprintf(t, sizeof(t), "%d%%", w.humidity);
  else strcpy(t, "\xE2\x80\x94");
  ui_set_text(c.bed, t);
  if (w.ok) snprintf(t, sizeof(t), "%ld / %ld\xC2\xB0", lroundf(w.tmin), lroundf(w.tmax));
  else strcpy(t, "\xE2\x80\x94");
  ui_set_text(c.amsV, t);
}

static lv_color_t powerColor(PowerSt s) {
  return s == PW_ON ? C_RUN : s == PW_OFF ? C_RED : s == PW_MAYBE ? C_YELLOW : C_PANEL2;
}

static void barSegment(lv_obj_t* bar, int from, int to, lv_color_t col) {
  int bw = lv_obj_get_width(bar);
  from = max(0, from);
  to = min(1440, to);
  if (to <= from) return;
  int x0 = from * bw / 1440, x1 = to * bw / 1440;
  lv_obj_t* seg = ui_box(bar, x0, 0, max(1, x1 - x0), lv_obj_get_height(bar));
  lv_obj_set_style_bg_color(seg, col, 0);
  lv_obj_set_style_bg_opa(seg, LV_OPA_COVER, 0);
}

static void updateHome(Card& c, const BatteryState& b, const PowerState& p, const GridDay& gd, uint32_t gdVer) {
  char t[64], a[16];
  bool batOn = b.ok && millis() - b.lastOkMs < 60000;
  bool dtek = p.ok && millis() - p.lastOkMs < 15 * 60000UL;
  BatteryMode m = battery_mode(b.r.powerW);
  bool gridKnown = batOn && b.r.gridKnown;
  bool gridOn = gridKnown && grid_present(b.r.gridV, b.r.gridHz);

  // minutes since the start of the schedule's day (also right after midnight); local day without data
  int now = INT16_MIN, nowLocal = -1;
  time_t tn = time(nullptr);
  if (tn > 1700000000) {
    struct tm tm;
    localtime_r(&tn, &tm);
    nowLocal = tm.tm_hour * 60 + tm.tm_min;
    strftime(t, sizeof(t), "%Y-%m-%dT%H:%M", &tm);
    now = p.date[0] ? iso_minutes(t, p.date) : nowLocal;
  }

  // ---- bars: DTEK plan (top), actual grid (bottom) ----
  if (c.barVer != p.version || !lv_obj_get_child_count(c.bar)) {
    c.barVer = p.version;
    lv_obj_clean(c.bar);
    if (p.hasToday)
      for (uint8_t i = 0; i < p.n; i++) barSegment(c.bar, p.r[i].from, p.r[i].to, powerColor(p.r[i].st));
    if (p.outage && p.outTimes) barSegment(c.bar, p.outFrom, p.outTo, C_RED);
    if (!lv_obj_get_child_count(c.bar)) ui_box(c.bar, 0, 0, 1, 1);   // marks "built"
  }
  lv_obj_set_style_opa(c.bar, dtek ? LV_OPA_COVER : LV_OPA_40, 0);
  if (c.bar2Ver != gdVer || !lv_obj_get_child_count(c.bar2)) {
    c.bar2Ver = gdVer;
    lv_obj_clean(c.bar2);
    static PowerRange runs[96];
    int n = gridday_runs(gd, runs, 96);
    for (int i = 0; i < n; i++) barSegment(c.bar2, runs[i].from, runs[i].to, powerColor(runs[i].st));
    if (!lv_obj_get_child_count(c.bar2)) ui_box(c.bar2, 0, 0, 1, 1);
  }
  show(c.barNow, nowLocal >= 0);
  if (nowLocal >= 0) lv_obj_set_x(c.barNow, PX(16) + nowLocal * (CARD_W - PX(32)) / 1440 - PX(1));

  // ---- DTEK: when the power comes back / goes next ----
  PowerNow pn = power_now(p.r, p.n, p.hasToday, p.outage, p.outTimes, p.outFrom, p.outTo, now);
  bool gridOff = gridKnown ? !gridOn : (dtek && pn.live);
  int back = -1, nextOff = -1;   // minutes on the schedule's clock
  if (dtek && now != INT16_MIN) {
    if (pn.live && p.outTimes) back = p.outTo;
    else if (p.hasToday) back = power_next_start(p.r, p.n, now, true);
    if (p.hasToday) nextOff = power_next_start(p.r, p.n, now, false);
  }

  // ---- battery: how long it lasts / when it is full ----
  int mins = batOn ? battery_minutes(b.r.soc, b.avgCurrentA, m, BATTERY_AH) : -1;
  int lastsUntil = m == BAT_DISCHARGING && mins > 0 && now != INT16_MIN ? now + mins : -1;
  int fullAt = m == BAT_CHARGING && mins > 0 && now != INT16_MIN ? now + mins : -1;
  // grid on: the inverter tops up a full battery and uses it a little all the time, that is still "full"
  bool idleFull = batOn && gridOn && b.r.soc >= 99;
  bool full = idleFull || (batOn && b.r.soc >= 100 && m != BAT_DISCHARGING);

  // ---- verdict: does the battery bridge the outage / get full before the next one ----
  int verdict = 0;   // 1 fine, -1 problem, 0 unknown
  if (gridOff && back > now && lastsUntil > 0) verdict = lastsUntil >= back ? 1 : -1;
  else if (!gridOff && nextOff > now) verdict = full || (fullAt > 0 && fullAt <= nextOff) ? 1 : (m == BAT_CHARGING ? -1 : 0);

  // ---- state line, edge, ring ----
  lv_color_t col;
  const char* state;
  if (!batOn) { state = "OFFLINE"; col = C_FAINT; }
  else if (gridOff) { state = "GRID OFF \xC2\xB7 ON BATTERY"; col = verdict < 0 ? C_RED : C_ORANGE; }
  else if (idleFull) { state = "GRID ON \xC2\xB7 FULL"; col = C_DIM; }
  else if (m == BAT_CHARGING) { state = gridKnown ? "GRID ON \xC2\xB7 CHARGING" : "CHARGING"; col = C_RUN; }
  else if (m == BAT_DISCHARGING) { state = gridKnown ? "GRID ON \xC2\xB7 DISCHARGING" : "DISCHARGING"; col = C_ORANGE; }
  else { state = gridKnown ? "GRID ON" : "IDLE"; col = C_DIM; }
  ui_set_text(c.state, state);
  lv_obj_set_style_text_color(c.state, col, 0);
  lv_color_t edge = lv_color_eq(col, C_DIM) ? C_TEXT : col;   // idle: white edge like a printer
  if (dragSlot != W_HOME) {
    lv_obj_set_style_border_width(c.card, batOn ? PX(2) : 0, 0);
    lv_obj_set_style_border_color(c.card, edge, 0);
  }
  int pct = b.ok ? b.r.soc : 0;
  lv_color_t rc = batOn ? edge : C_FAINT;
  if (ringPct[W_HOME] != pct || ringCol[W_HOME] != lv_color_to_u32(rc) || lv_image_get_src(c.ring) != &ringDsc[W_HOME]) {
    renderRing(W_HOME, pct, rc);
    lv_image_set_src(c.ring, &ringDsc[W_HOME]);
    lv_obj_invalidate(c.ring);
  }
  if (b.ok) snprintf(t, sizeof(t), "%d%%", b.r.soc);
  else strcpy(t, "\xE2\x80\x94");
  ui_set_text(c.pct, t);
  lv_obj_set_style_text_color(c.pct, batOn ? C_TEXT : C_FAINT, 0);
  t[0] = 0;
  if (batOn && m != BAT_IDLE) {
    fmt_power(b.r.powerW, a, sizeof(a));
    snprintf(t, sizeof(t), "%s %s", a, m == BAT_CHARGING ? "in" : "out");
  } else if (batOn) {
    snprintf(t, sizeof(t), "%.1f V", b.r.voltageV);
  }
  ui_set_text(c.symSub, t);

  // ---- smart order ----
  if (!batOn && !dtek) homeRank = RANK_OFF;
  else if (gridOff || (nextOff > now && nextOff - now <= 60)) homeRank = RANK_ACTIVE;
  else if (!batOn || b.r.soc >= 99) homeRank = RANK_QUIET;   // full: the inverter keeps switching to the battery and back
  else homeRank = RANK_NORMAL;

  // ---- line 1: battery ----
  t[0] = 0;
  if (full) strcpy(t, "Battery full");
  else if (lastsUntil > 0) {
    if (mins > 48 * 60) strcpy(t, "Lasts > 48h");
    else { fmt_clock_day(lastsUntil, a, sizeof(a)); snprintf(t, sizeof(t), "Lasts until %s", a); }
  } else if (fullAt > 0) {
    if (mins > 48 * 60) strcpy(t, "Full in > 48h");
    else { fmt_clock_day(fullAt, a, sizeof(a)); snprintf(t, sizeof(t), "Full by %s", a); }
  }
  ui_set_text(c.remV, t);

  // ---- line 2: DTEK + verdict ----
  t[0] = 0;
  const char* mark = verdict > 0 ? "  " ICO_CHECK : verdict < 0 ? "  " ICO_WARNING : "";
  if (!dtek) strcpy(t, "DTEK: no data");
  else if (gridOff) {
    if (back > now) { fmt_clock_day(back, a, sizeof(a)); snprintf(t, sizeof(t), "Power back %s%s", a, mark); }
    else strcpy(t, "Not in the DTEK schedule");
  } else {
    if (nextOff > now) { fmt_clock_day(nextOff, a, sizeof(a)); snprintf(t, sizeof(t), "Next off %s%s", a, mark); }
    else if (p.hasToday) strcpy(t, "No outage planned");
  }
  ui_set_text(c.remL, t);
  lv_obj_set_style_text_color(c.remL, verdict > 0 ? C_RUN : verdict < 0 ? C_YELLOW : C_DIM, 0);
}

#define C_CLAUDE lv_color_hex(0xD97757)   // Claude's terracotta
// the card shows what is left; u.h5 / u.wk and this color are about what is used
static lv_color_t usageColor(int pct) { return pct >= 90 ? C_RED : pct >= 75 ? C_YELLOW : C_CLAUDE; }

static void updateClaude(Card& c, const ClaudeUsage& u) {
  char t[48], a[16];
  time_t now = time(nullptr);
  bool ok = u.updated && now > 1700000000;
  long age = ok ? max(0L, (long)(now - (time_t)u.updated)) / 60 : 0;   // minutes
  bool fresh = ok && age < 20;
  // after its reset a window starts again at an unknown value: no old percentage
  bool h5 = ok && now < (time_t)u.h5Reset, wk = ok && now < (time_t)u.wkReset;

  if (!ok) strcpy(t, "NO DATA");
  else if (age < 1) strcpy(t, "UPDATED JUST NOW");
  else if (age < 60) snprintf(t, sizeof(t), "UPDATED %ld MIN AGO", age);
  else if (age < 48 * 60) snprintf(t, sizeof(t), "UPDATED %ld H AGO", age / 60);
  else snprintf(t, sizeof(t), "UPDATED %ld DAYS AGO", age / 1440);
  ui_set_text(c.state, t);
  lv_obj_set_style_text_color(c.state, !ok ? C_FAINT : fresh ? C_DIM : C_YELLOW, 0);
  if (dragSlot != W_CLAUDE) {   // edge: the higher of the two limits
    lv_obj_set_style_border_width(c.card, fresh ? PX(2) : 0, 0);
    lv_obj_set_style_border_color(c.card, usageColor(max(h5 ? u.h5 : 0, wk ? u.wk : 0)), 0);
  }

  int pct = h5 ? 100 - u.h5 : 0;
  lv_color_t rc = fresh ? usageColor(h5 ? u.h5 : 0) : C_FAINT;
  if (ringPct[W_CLAUDE] != pct || ringCol[W_CLAUDE] != lv_color_to_u32(rc) || lv_image_get_src(c.ring) != &ringDsc[W_CLAUDE]) {
    renderRing(W_CLAUDE, pct, rc);
    lv_image_set_src(c.ring, &ringDsc[W_CLAUDE]);
    lv_obj_invalidate(c.ring);
  }
  if (h5) snprintf(t, sizeof(t), "%d%%", 100 - u.h5);
  else strcpy(t, "\xE2\x80\x94");
  ui_set_text(c.pct, t);
  lv_obj_set_style_text_color(c.pct, fresh ? C_TEXT : C_FAINT, 0);

  struct tm tm;
  time_t r = u.h5Reset;
  t[0] = 0;
  if (h5) { localtime_r(&r, &tm); strftime(t, sizeof(t), "Resets %H:%M", &tm); }
  else if (ok) strcpy(t, "Window ended");
  ui_set_text(c.remV, t);
  t[0] = 0;
  if (h5) { fmt_battery_time((int)((r - now + 59) / 60), a, sizeof(a)); snprintf(t, sizeof(t), "in %s", a); }
  else if (ok) strcpy(t, "Waiting for an update");
  ui_set_text(c.remL, t);

  if (wk) snprintf(t, sizeof(t), "%d%%", 100 - u.wk);
  else strcpy(t, "\xE2\x80\x94");
  ui_set_text(c.noz, t);
  lv_obj_set_style_text_color(c.noz, fresh ? C_TEXT : C_FAINT, 0);
  lv_obj_update_layout(c.bar);
  lv_obj_clean(c.bar);
  if (wk) barSegment(c.bar, 0, (100 - u.wk) * 1440 / 100, fresh ? usageColor(u.wk) : C_FAINT);
  r = u.wkReset;
  t[0] = 0;
  if (wk) {
    int m = (int)((r - now + 59) / 60);
    if (m >= 1440) snprintf(a, sizeof(a), "%dd %dh", m / 1440, m % 1440 / 60);
    else fmt_battery_time(m, a, sizeof(a));
    snprintf(t, sizeof(t), "Resets in %s", a);
  }
  ui_set_text(c.bed, t);
}

void cards_update_widgets() {
  static BatteryState b;
  static WeatherState w;
  static PowerState p;   // big: not on the UI task's stack
  static GridDay gd;
  uint32_t gdVer;
  LOCK();
  b = g_battery;
  w = g_weather;
  p = g_power;
  gd = g_gridDay;
  gdVer = g_gridDayVer;
  UNLOCK();
  if (cards[W_HOME].card) updateHome(cards[W_HOME], b, p, gd, gdVer);
  if (cards[W_WEATHER].card) updateWeather(cards[W_WEATHER], w);
  if (cards[W_CLAUDE].card) updateClaude(cards[W_CLAUDE], g_claude);
}

static CardRank wantedRank(uint8_t id) {
  time_t now = time(nullptr);
  if (id == W_HOME) return (CardRank)homeRank;
  if (id == W_WEATHER) return g_weather.ok && millis() - g_weather.lastOkMs < 3600000UL ? RANK_INFO : RANK_OFF;
  if (id == W_CLAUDE) {
    if (!g_claude.updated || now - (time_t)g_claude.updated > 20 * 60) return RANK_OFF;
    bool high = (g_claude.h5 >= 75 && now < (time_t)g_claude.h5Reset) || (g_claude.wk >= 75 && now < (time_t)g_claude.wkReset);
    return high ? RANK_ACTIVE : RANK_NORMAL;
  }
  if (!ui_online(id)) return RANK_OFF;
  JobState j = ui_job(id);
  return j == ST_IDLE || j == ST_UNKNOWN ? RANK_QUIET : RANK_ACTIVE;
}

void cards_sort_tick() {
  static uint8_t  pending[GRID_MAX];
  static uint32_t since[GRID_MAX];
  if (!g_set.smartOrder || !gridCount || dragSlot >= 0) return;
  // up after 5 s, down only after a minute: a short dropout or a small change moves nothing
  for (uint8_t i = 0; i < gridCount; i++) {
    uint8_t id = gridList[i], w = wantedRank(id);
    if (w != pending[id]) { pending[id] = w; since[id] = millis(); }
    else if (w != cardRank[id] && millis() - since[id] >= (w < cardRank[id] ? 5000 : 60000)) cardRank[id] = w;
  }
  if (lv_display_get_inactive_time(nullptr) < 10000) return;   // never move a card under a finger
  uint8_t list[GRID_MAX];
  LOCK();
  uint8_t n = grid_merge(g_order, g_orderCount, g_widgetPos, N_WIDGETS, W_BATTERY, list, WIDGETS_SHOWN);
  UNLOCK();
  if (n != gridCount) return;   // the page is about to be rebuilt
  grid_rank(list, n, cardRank);
  if (!memcmp(list, gridList, n)) return;
  memcpy(gridList, list, n);
  layoutAll(true, -1);
}

static void openSettings(lv_event_t*) { ui_show_tab(TAB_SETTINGS); }

void cards_build(lv_obj_t* parent) {
  for (auto& c : cards) c = Card();
  gridCount = 0;
  grid = parent;
  alertBand = alertLbl = nullptr;
  alertShown = -1;
  dragSlot = -1;
  if (!g_orderCount) {   // printers are added in the settings
    lv_obj_t* ico = ui_label(parent, I48, C_FAINT, ICO_PRINT);
    lv_obj_align(ico, LV_ALIGN_CENTER, 0, PX(-70));
    lv_obj_t* t = ui_label(parent, B20, C_TEXT, "No printers yet");
    lv_obj_align(t, LV_ALIGN_CENTER, 0, PX(-18));
    lv_obj_t* s = ui_label(parent, F14, C_DIM, "Add your printers in the settings.");
    lv_obj_align(s, LV_ALIGN_CENTER, 0, PX(12));
    lv_obj_t* b = ui_button(parent, ICO_SETTINGS " Open Settings", C_GREEN, true);
    lv_obj_align(b, LV_ALIGN_CENTER, 0, PX(66));
    lv_obj_add_event_cb(b, openSettings, LV_EVENT_CLICKED, nullptr);
    return;
  }
  gridCount = grid_merge(g_order, g_orderCount, g_widgetPos, N_WIDGETS, W_BATTERY, gridList, WIDGETS_SHOWN);
  if (g_set.smartOrder) grid_rank(gridList, gridCount, cardRank);
  for (uint8_t p = 0; p < gridCount; p++) {
    if (gridList[p] < MAX_PRINTERS) buildCard(gridList[p], p);
    else buildWidgetCard(gridList[p], p);
  }
  cards_update_widgets();

  // air alert band: across the row at the height of the drag dots, hidden when all is clear
  alertBand = ui_box(parent, GRID_X, GRID_Y + PX(2), CONTENT_W - 2 * GRID_X, PX(26));
  lv_obj_set_style_radius(alertBand, PX(6), 0);
  lv_obj_set_style_bg_opa(alertBand, LV_OPA_COVER, 0);
  lv_obj_set_style_shadow_width(alertBand, PX(12), 0);
  lv_obj_set_style_shadow_opa(alertBand, LV_OPA_50, 0);
  lv_obj_remove_flag(alertBand, LV_OBJ_FLAG_CLICKABLE);
  alertLbl = ui_label(alertBand, S16, C_BG, "");
  lv_obj_center(alertLbl);
  lv_obj_add_flag(alertBand, LV_OBJ_FLAG_HIDDEN);
  cards_update_alert();
}

void cards_update_alert() {
  if (!alertBand) return;
  AlertState a;
  LOCK();
  a = g_alert;
  UNLOCK();
  AlertLevel level = a.ok && millis() - a.lastOkMs < 180000UL ? a.level : ALERT_NONE;   // no news for 3 min: hide
  bool test = level == ALERT_NONE && g_alertTest && (int32_t)(g_alertTestUntil - millis()) > 0;
  if (test) level = (AlertLevel)g_alertTest;
  if (level == ALERT_NONE) {
    if (alertShown != 0) lv_obj_add_flag(alertBand, LV_OBJ_FLAG_HIDDEN);
    alertShown = 0;
    return;
  }
  char t[96], since[24] = "";
  if (test) strcpy(since, "  \xC2\xB7  TEST");
  else if (a.since) {
    time_t s = a.since;
    struct tm tm;
    localtime_r(&s, &tm);
    strftime(since, sizeof(since), "  \xC2\xB7  since %H:%M", &tm);
  }
  snprintf(t, sizeof(t), ICO_WARNING "  %s%s", alert_text(level), since);
  ui_set_text(alertLbl, t);
  lv_color_t col = level == ALERT_YELLOW ? C_YELLOW : C_RED;
  lv_obj_set_style_bg_color(alertBand, col, 0);
  lv_obj_set_style_shadow_color(alertBand, col, 0);
  lv_obj_remove_flag(alertBand, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(alertBand);
  alertShown = 1;
}

// ---------------------------------------------------------------------
//  Update
// ---------------------------------------------------------------------
void cards_update_thumb(uint8_t s) {
  Card& c = cards[s];
  if (!c.card) return;
  lv_image_set_src(c.img, g_hasThumb[s] ? &g_thS[s] : nullptr);
  lv_image_set_src(c.finImg, g_hasThumb[s] ? &g_thF[s] : nullptr);
  cards_update(s);
}

static void show(lv_obj_t* o, bool on) {
  if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

void cards_update(uint8_t s) {
  Card& c = cards[s];
  if (!c.card) return;
  const PrinterState& st = g_snap[s];
  JobState j = ui_job(s);
  bool on = ui_online(s);
  bool job = jobActive(j) && j != ST_PAUSE;   // printing or preparing
  bool fin = j == ST_FINISH;
  bool auth = !on && st.conn == CONN_AUTH;
  lv_color_t col = ui_state_color(s);
  char b[48];

  ui_set_text(c.name, g_snapCfg[s].name);
  ui_set_text(c.state, ui_state_text(s));
  lv_obj_set_style_text_color(c.state, col, 0);
  ui_set_text(c.wifi, ui_wifi_icon(s));
  lv_obj_set_style_text_color(c.wifi, ui_wifi_color(s), 0);

  // colored card edge: every state except offline (white when idle)
  bool edge = job || j == ST_PAUSE || j == ST_FAILED || fin || j == ST_IDLE || auth;
  if (dragSlot != s) {
    lv_obj_set_style_border_width(c.card, edge ? PX(2) : 0, 0);
    lv_obj_set_style_border_color(c.card, j == ST_IDLE ? C_TEXT : col, 0);
  }

  // ---- finished: image, check mark, finish time, dismiss ----
  show(c.ring, !fin);
  show(c.ringBox, !fin);
  show(c.finImg, fin && g_hasThumb[s]);
  show(c.finBadge, fin);
  show(c.finTitle, fin);
  show(c.finTime, fin);
  // printer details only for printing / idle / offline (simpler otherwise)
  show(c.temps, !(fin || j == ST_PAUSE || j == ST_FAILED || auth));

  // action button: paused -> Resume, finished / failed -> Dismiss, wrong code -> Edit
  const char* act = nullptr;
  if (j == ST_PAUSE) act = ICO_PLAY " Resume";
  else if (fin || j == ST_FAILED) act = ICO_CHECK " Dismiss";
  else if (auth) act = ICO_EDIT " Edit printer";
  show(c.act, act != nullptr);
  if (act) {
    ui_set_text(c.actLbl, act);
    lv_obj_align(c.act, LV_ALIGN_TOP_MID, 0, fin ? CARD_H - PX(54) : BELOW_Y + PX(8));
  }

  // time left below the ring (printing / preparing only)
  show(c.remV, job);
  show(c.remL, job);
  show(c.eta, job);
  if (job) {
    ui_fmt_duration(st.remainingMin, b, sizeof(b));
    ui_set_text(c.remV, b);
    time_t now = time(nullptr);
    b[0] = 0;
    if (st.remainingMin >= 0 && now > 1700000000) {
      time_t f = now + (time_t)st.remainingMin * 60;
      struct tm t;
      localtime_r(&f, &t);
      strftime(b, sizeof(b), "Done at %H:%M", &t);
    }
    ui_set_text(c.eta, b);
  }

  if (fin) {
    lv_obj_set_y(c.finBadge, g_hasThumb[s] ? RING_Y + THUMB_F + PX(12) : RING_Y + PX(40));
    b[0] = 0;
    if (st.finishedAt) {
      struct tm t, n;
      time_t now = time(nullptr);
      localtime_r(&st.finishedAt, &t);
      localtime_r(&now, &n);
      if (t.tm_yday == n.tm_yday && t.tm_year == n.tm_year) strftime(b, sizeof(b), "Today %H:%M", &t);
      else strftime(b, sizeof(b), "%d.%m. %H:%M", &t);
    }
    ui_set_text(c.finTime, b);
    return;
  }

  // ring value and color
  int pct = 0;
  if (jobActive(j)) pct = st.percent;
  else if (j == ST_FAILED) pct = 100;
  if (ringPct[s] != pct || ringCol[s] != lv_color_to_u32(col) || lv_image_get_src(c.ring) != &ringDsc[s]) {
    renderRing(s, pct, col);
    lv_image_set_src(c.ring, &ringDsc[s]);
    lv_obj_invalidate(c.ring);
  }

  // inside the ring: percent + model while printing, otherwise a symbol
  bool imageInRing = job && g_hasThumb[s];
  show(c.pct, job);
  show(c.img, imageInRing);
  if (job) {
    snprintf(b, sizeof(b), "%d%%", st.percent);
    ui_set_text(c.pct, b);
    lv_obj_align(c.pct, LV_ALIGN_TOP_MID, 0, imageInRing ? PX(16) : PX(58));
  }

  const char *sym = nullptr, *txt = "", *sub = "";
  lv_color_t sc = col;
  if (j == ST_PAUSE)        { sym = ICO_PAUSE;   txt = "PAUSED"; }
  else if (j == ST_FAILED)  { sym = ICO_WARNING; txt = "FAILED"; sub = "Check printer"; }
  else if (j == ST_IDLE)    { sym = ICO_PRINT;   txt = "READY";  sc = C_DIM; }
  else if (!on)             { sym = auth ? ICO_LOCK : ICO_WIFI_OFF;
                              txt = auth ? ui_state_text(s) : (st.conn == CONN_CONNECTING ? "CONNECTING" : "OFFLINE");
                              if (auth && printer_brand(s) == BRAND_ANYCUBIC) sub = "Turn on at printer"; }
  // idle: drawing of the printer instead of the symbol
  bool art = j == ST_IDLE;
  show(c.art, art);
  if (art) lv_image_set_src(c.art, printer_pic(g_art[s], g_snapCfg[s].model, THUMB_S, printer_brand(s)));
  show(c.sym, sym != nullptr && !art);
  show(c.symTxt, sym != nullptr);
  show(c.symSub, sym != nullptr && sub[0]);
  if (sym) {
    lv_obj_align(c.symTxt, LV_ALIGN_TOP_MID, 0, art ? PX(116) : PX(90));
    ui_set_text(c.sym, sym);
    lv_obj_set_style_text_color(c.sym, sc, 0);
    ui_set_text(c.symTxt, txt);
    lv_obj_set_style_text_color(c.symTxt, sc, 0);
    ui_set_text(c.symSub, sub);
  }

  // resin printer: UV LED, vat temperature and layer instead of nozzle, bed and filament
  bool resin = ui_resin(s);
  if (c.resin != (int8_t)resin) {
    c.resin = resin;
    lv_image_set_src(c.nozIco, icon_art(resin ? ART_UV : ART_NOZZLE, PX(22), C_DIM));
    lv_label_set_text(c.nozCap, resin ? "UV LED" : "NOZZLE");
    lv_label_set_text(c.bedCap, resin ? "VAT" : "BED");
    lv_label_set_text(c.amsCap, resin ? "LAYER" : "AMS");
    show(c.amsDot, !resin);
  }
  if (resin) {
    ui_fmt_temp(on ? st.uvLed : NAN, b, sizeof(b));
    ui_set_text(c.noz, b);
    ui_fmt_temp(on ? st.vat : NAN, b, sizeof(b));
    ui_set_text(c.bed, b);
    if (on && st.layer >= 0 && st.totalLayers > 0 && jobActive(j)) snprintf(b, sizeof(b), "%d/%d", st.layer, st.totalLayers);
    else strcpy(b, "\xE2\x80\x94");
    ui_set_text(c.amsV, b);
    return;
  }
  // temperatures + active filament
  ui_fmt_temp(on ? st.nozzle : NAN, b, sizeof(b));
  ui_set_text(c.noz, b);
  ui_fmt_temp(on ? st.bed : NAN, b, sizeof(b));
  ui_set_text(c.bed, b);
  uint32_t tc;
  bool ok;
  ui_tray_text(st, b, sizeof(b), tc, ok);
  if (!on) ok = false;
  ui_set_text(c.amsV, ok ? b : "\xE2\x80\x94");
  lv_obj_set_style_bg_color(c.amsDot, ok ? lv_color_hex(tc) : C_PANEL, 0);
}
