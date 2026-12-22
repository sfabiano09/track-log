#include "ui.h"
#include "config.h"
#include "measure.h"
#include "cloud.h"
#include "board.h"
#include <lvgl.h>
#include <time.h>
#include <math.h>

using Store::S;

// Colors (light theme, high contrast for daylight)
#define C_BG     lv_color_hex(0xF3F4F6)
#define C_CARD   lv_color_hex(0xFFFFFF)
#define C_TEXT   lv_color_hex(0x111827)
#define C_MUTED  lv_color_hex(0x4B5563)
#define C_LINE   lv_color_hex(0xD1D5DB)
#define C_BLUE   lv_color_hex(0x1D5FD6)
#define C_PREV   lv_color_hex(0xB6BCC6)
#define C_ORANGE lv_color_hex(0xC2410C)
#define C_GREEN  lv_color_hex(0x15803D)
#define C_AMBER  lv_color_hex(0xB45309)
#define C_RED    lv_color_hex(0xB91C1C)

static lv_obj_t *lblTrack, *lblDate, *lblClock, *lblStatus, *pnlMenu;
static lv_obj_t *btnLane[NUM_LANES], *btnLoc[NUM_LOCS];
static lv_obj_t *chart; static lv_chart_series_t *serPrev, *serWin, *serCur;
static lv_obj_t *lblAvg, *lblDelta, *lblPeak, *lblVar, *lblWin, *lblLive, *lblWarn;
static lv_obj_t *pnlCheck, *lblChkVal, *lblChkMsg;
static lv_obj_t *pnlCmp, *lblCmp;
static lv_obj_t *pnlRec, *lstRec, *lblRecMsg, *btnRecDel, *btnRecUp;
static lv_obj_t *pnlSet, *ddTrack, *ddSettle, *swRound, *swAuto, *lblCal, *lblNet, *btnStep2, *lblRef, *ddKeg, *ddTrim;
static lv_obj_t *lblToast; static uint32_t toastUntil = 0;
static bool noSensor = false;

static float prevCurve[MAX_CURVE_PTS]; static int prevN = 0;
static float prevAvg = NAN;
static float lastAvgs[10]; static int nAvgs = 0;     // for Compare

// ---------- helpers ----------
static float shown(float x) { return S.round10 ? roundf(x / 10) * 10 : roundf(x); }
static lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0); lv_obj_set_style_text_color(l, color, 0); lv_label_set_text(l, text);
  return l;
}
static lv_obj_t* card(lv_obj_t* parent) {
  lv_obj_t* c = lv_obj_create(parent);
  lv_obj_set_style_bg_color(c, C_CARD, 0); lv_obj_set_style_border_color(c, C_LINE, 0);
  lv_obj_set_style_radius(c, 10, 0); lv_obj_set_style_pad_all(c, 10, 0);
  lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  return c;
}
static lv_obj_t* button(lv_obj_t* parent, const char* text, lv_event_cb_t cb, bool primary = false) {
  lv_obj_t* b = lv_btn_create(parent);
  lv_obj_set_height(b, 52);
  lv_obj_set_style_bg_color(b, primary ? C_BLUE : C_CARD, 0);
  lv_obj_set_style_border_width(b, primary ? 0 : 1, 0); lv_obj_set_style_border_color(b, lv_color_hex(0x9CA3AF), 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_t* l = label(b, &lv_font_montserrat_20, primary ? lv_color_white() : C_TEXT, text); lv_obj_center(l);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
  return b;
}
// A big tap button that stays filled while picked (LV_STATE_CHECKED).
static lv_obj_t* pick(lv_obj_t* parent, const char* text, lv_event_cb_t cb, int index) {
  lv_obj_t* b = lv_btn_create(parent);
  lv_obj_set_style_radius(b, 10, 0); lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_color(b, C_CARD, 0); lv_obj_set_style_border_width(b, 2, 0); lv_obj_set_style_border_color(b, C_LINE, 0);
  lv_obj_set_style_bg_color(b, C_BLUE, LV_STATE_CHECKED); lv_obj_set_style_border_color(b, C_BLUE, LV_STATE_CHECKED);
  lv_obj_set_style_text_color(b, C_TEXT, 0); lv_obj_set_style_text_color(b, lv_color_white(), LV_STATE_CHECKED);
  lv_obj_t* l = lv_label_create(b); lv_label_set_text(l, text); lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0); lv_obj_center(l);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void*)(intptr_t)index);
  return b;
}
static lv_obj_t* dropdown(lv_obj_t* parent, const char* options, int sel, lv_event_cb_t cb) {
  lv_obj_t* d = lv_dropdown_create(parent);
  lv_dropdown_set_options(d, options); lv_dropdown_set_selected(d, sel);
  lv_obj_set_style_text_font(d, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_font(lv_dropdown_get_list(d), &lv_font_montserrat_20, 0);
  lv_obj_set_height(d, 48);
  lv_obj_add_event_cb(d, cb, LV_EVENT_VALUE_CHANGED, nullptr);
  return d;
}
static lv_obj_t* panel() {   // full-screen overlay, hidden until opened
  lv_obj_t* p = lv_obj_create(lv_scr_act());
  lv_obj_set_size(p, 800, 480); lv_obj_set_pos(p, 0, 0);
  lv_obj_set_style_bg_color(p, C_BG, 0); lv_obj_set_style_radius(p, 0, 0); lv_obj_set_style_border_width(p, 0, 0);
  lv_obj_set_style_pad_all(p, 16, 0); lv_obj_add_flag(p, LV_OBJ_FLAG_HIDDEN);
  return p;
}
static String optionsOf(const char* const* items, int n) { String s; for (int i = 0; i < n; i++) { if (i) s += "\n"; s += items[i]; } return s; }

// ---------- events ----------
// Lane and location buttons: the picked one is filled blue.
static void markPicked() {
  for (int i = 0; i < NUM_LANES; i++) { if (i == S.lane) lv_obj_add_state(btnLane[i], LV_STATE_CHECKED); else lv_obj_clear_state(btnLane[i], LV_STATE_CHECKED); }
  for (int i = 0; i < NUM_LOCS; i++)  { if (i == S.loc)  lv_obj_add_state(btnLoc[i],  LV_STATE_CHECKED); else lv_obj_clear_state(btnLoc[i],  LV_STATE_CHECKED); }
}
static void onLanePick(lv_event_t* e) { S.lane = (uint8_t)(intptr_t)lv_event_get_user_data(e); Store::saveSettings(); markPicked(); }
static void onLocPick(lv_event_t* e)  { S.loc  = (uint8_t)(intptr_t)lv_event_get_user_data(e); Store::saveSettings(); markPicked(); }
static void onMenuOpen(lv_event_t*)  { lv_obj_clear_flag(pnlMenu, LV_OBJ_FLAG_HIDDEN); }
static void onMenuClose(lv_event_t*) { lv_obj_add_flag(pnlMenu, LV_OBJ_FLAG_HIDDEN); }
static void onZero(lv_event_t*) { UI::toast(Meas::zeroNow() ? "Zeroed" : "Hold it still, then press Zero again"); }
static void onMenuZero(lv_event_t* e) { lv_obj_add_flag(pnlMenu, LV_OBJ_FLAG_HIDDEN); onZero(e); }

static void onCheckOpen(lv_event_t*) { Meas::setPaused(true); lv_obj_add_flag(pnlMenu, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(pnlCheck, LV_OBJ_FLAG_HIDDEN); }
static void onCheckClose(lv_event_t*) { Meas::setPaused(false); lv_obj_add_flag(pnlCheck, LV_OBJ_FLAG_HIDDEN); }

static void fillCompare() {
  if (nAvgs == 0) { lv_label_set_text(lblCmp, "No pulls yet.\n\nMake up to 10 pulls; their averages show here."); return; }
  float m = 0, sd = 0; meanSd(lastAvgs, nAvgs, m, sd);
  String s = "Last " + String(nAvgs) + " pulls (newest last):\n";
  for (int i = 0; i < nAvgs; i++) { s += String((int)shown(lastAvgs[i])); s += (i % 5 == 4) ? "\n" : "    "; }
  s += "\n\nAverage  " + String((int)shown(m)) + "\nSpread (std dev)  +/- " + String(sd, 1);
  lv_label_set_text(lblCmp, s.c_str());
}
static void onCmpOpen(lv_event_t*) { lv_obj_add_flag(pnlMenu, LV_OBJ_FLAG_HIDDEN); fillCompare(); lv_obj_clear_flag(pnlCmp, LV_OBJ_FLAG_HIDDEN); }
static void onCmpClose(lv_event_t*) { lv_obj_add_flag(pnlCmp, LV_OBJ_FLAG_HIDDEN); }
static void onCmpClear(lv_event_t*) { nAvgs = 0; fillCompare(); }

static void onSetOpen(lv_event_t*) { Meas::setPaused(true); lv_obj_add_flag(pnlMenu, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(pnlSet, LV_OBJ_FLAG_HIDDEN); }
static void onSetClose(lv_event_t*) { Meas::setPaused(false); lv_obj_add_flag(pnlSet, LV_OBJ_FLAG_HIDDEN); }
static void onTrack(lv_event_t*) {
  S.track = lv_dropdown_get_selected(ddTrack); Store::saveSettings();
  Cloud::setTimeZone(TRACKS[S.track].tz);
  lv_label_set_text(lblTrack, TRACKS[S.track].name);
}
static void onKeg(lv_event_t*) { S.kegNum = 1 + lv_dropdown_get_selected(ddKeg); Store::saveSettings(); }
static void onTrim(lv_event_t*) { S.trimMs = 100 * lv_dropdown_get_selected(ddTrim); Store::saveSettings(); }
static void onSettle(lv_event_t*) { S.settleMs = 200 + 100 * lv_dropdown_get_selected(ddSettle); Store::saveSettings(); }
static void onRound(lv_event_t*) { S.round10 = lv_obj_has_state(swRound, LV_STATE_CHECKED); Store::saveSettings(); }
static void onAuto(lv_event_t*) { S.autoZero = lv_obj_has_state(swAuto, LV_STATE_CHECKED); Store::saveSettings(); }
static void onCalZero(lv_event_t*) {
  lv_label_set_text(lblCal, Meas::zeroNow() ? "Step 1 done. Now stand the tester on end, let it settle, press Step 2."
                                             : "Not steady yet. Keep it still and press Step 1 again.");
}
static void onCalRef(lv_event_t*) {
  lv_label_set_text(lblCal, Meas::calibrateReference() ? "Calibrated. Lay it down: it should read about 0."
                                                       : "Nothing on the load cell. Stand the tester on end first.");
}

static uint32_t clearArmedUntil = 0;
static void onClearPending(lv_event_t* e) {
  lv_obj_t* lbl = lv_obj_get_child(lv_event_get_target(e), 0);
  int n = Store::pendingCount();
  if (millis() < clearArmedUntil) {
    clearArmedUntil = 0; int k = Store::clearPending();
    lv_label_set_text(lbl, "Delete waiting pulls");
    String m = "Deleted " + String(k) + " waiting pull" + (k == 1 ? "" : "s"); UI::toast(m.c_str());
  } else if (n == 0) {
    UI::toast("Nothing waiting to upload");
  } else {
    clearArmedUntil = millis() + 4000;
    String m = "Tap again to delete " + String(n); lv_label_set_text(lbl, m.c_str());
  }
}

// ---------- On-end target ----------
static void showRef() {
  char t[40];
  snprintf(t, sizeof t, "%d", (int)S.calRef); lv_label_set_text(lblRef, t);
  snprintf(t, sizeof t, "Step 2: on end = %d", (int)S.calRef); lv_label_set_text(lv_obj_get_child(btnStep2, 0), t);
}
static void changeRef(float to) {
  if (to < 1000) to = 1000; if (to > 9000) to = 9000;
  if (S.calibrated && S.calRef > 0) S.scale *= to / S.calRef;   // same as redoing Step 2 with the new target
  S.calRef = to; Store::saveSettings(); showRef();
  lv_label_set_text(lblCal, S.calibrated ? "Target changed; calibration adjusted to match. Check it with Daily check."
                                         : "Target changed. Now do Step 1 and Step 2.");
}
static void onRefM10(lv_event_t*) { changeRef(S.calRef - 10); }
static void onRefM1(lv_event_t*)  { changeRef(S.calRef - 1); }
static void onRefP1(lv_event_t*)  { changeRef(S.calRef + 1); }
static void onRefP10(lv_event_t*) { changeRef(S.calRef + 10); }
static void onRefReset(lv_event_t*) { changeRef(CAL_REFERENCE); }

// ---------- Recent pulls ----------
static Store::Row recRows[25]; static int recN = 0, recSel = -1;
static uint32_t recDelArmedUntil = 0;
static lv_style_t stRow, stRowChk, stCol[5], stSent, stWait; static bool recStyles = false;
static void initRecStyles() {
  if (recStyles) return; recStyles = true;
  lv_style_init(&stRow);
  lv_style_set_width(&stRow, lv_pct(100)); lv_style_set_height(&stRow, 48);
  lv_style_set_radius(&stRow, 8); lv_style_set_shadow_width(&stRow, 0);
  lv_style_set_bg_color(&stRow, C_CARD); lv_style_set_border_width(&stRow, 1); lv_style_set_border_color(&stRow, C_LINE);
  lv_style_set_text_color(&stRow, C_TEXT); lv_style_set_text_font(&stRow, &lv_font_montserrat_20);
  lv_style_set_layout(&stRow, LV_LAYOUT_FLEX); lv_style_set_flex_flow(&stRow, LV_FLEX_FLOW_ROW);
  lv_style_set_flex_cross_place(&stRow, LV_FLEX_ALIGN_CENTER); lv_style_set_flex_track_place(&stRow, LV_FLEX_ALIGN_CENTER);
  lv_style_set_pad_column(&stRow, 0);
  lv_style_init(&stRowChk);
  lv_style_set_bg_color(&stRowChk, lv_color_hex(0xDBEAFE)); lv_style_set_border_color(&stRowChk, C_BLUE); lv_style_set_border_width(&stRowChk, 3);
  static const lv_coord_t w[5] = {250, 60, 160, 120, 110};
  for (int c = 0; c < 5; c++) { lv_style_init(&stCol[c]); lv_style_set_width(&stCol[c], w[c]); }
  lv_style_init(&stSent); lv_style_set_text_color(&stSent, C_GREEN); lv_style_set_text_font(&stSent, &lv_font_montserrat_14);
  lv_style_init(&stWait); lv_style_set_text_color(&stWait, C_AMBER); lv_style_set_text_font(&stWait, &lv_font_montserrat_14);
}
static const char* locLabel(const char* code) {
  for (int i = 0; i < NUM_LOCS; i++) if (!strcmp(LOCS[i].code, code)) return LOCS[i].label;
  return code;
}
static void onRecRow(lv_event_t* e);
static void fillRecent() {
  initRecStyles();
  recN = Store::recent(recRows, 25); recSel = -1; recDelArmedUntil = 0;
  lv_obj_clean(lstRec);
  int waiting = 0;
  for (int i = 0; i < recN; i++) {
    const Store::Row& r = recRows[i];
    if (!r.sent) waiting++;
    char when[24] = "no time";
    if (r.hasClock && strlen(r.time) >= 5) {
      int hh = atoi(r.time), mm = atoi(r.time + 3); int h12 = hh % 12 ? hh % 12 : 12;
      int mo = atoi(r.date + 5), dd = atoi(r.date + 8);
      snprintf(when, sizeof when, "%s %d/%d  %d:%02d %s", r.day, mo, dd, h12, mm, hh < 12 ? "AM" : "PM");
    }
    char avg[12]; if (r.ok) snprintf(avg, sizeof avg, "%d", (int)shown(r.avg)); else strcpy(avg, "no avg");
    // Rows use shared styles (not per-object styles): 25 rows fit in LVGL's small memory pool.
    lv_obj_t* row = lv_btn_create(lstRec);
    if (!row) break;                                   // out of LVGL memory: show what fits
    lv_obj_add_style(row, &stRow, 0); lv_obj_add_style(row, &stRowChk, LV_STATE_CHECKED);
    const char* cols[5] = {when, r.lane, locLabel(r.loc), avg, r.sent ? "Uploaded" : "Waiting"};
    for (int c = 0; c < 5; c++) {
      lv_obj_t* l = lv_label_create(row); if (!l) break;
      lv_obj_add_style(l, &stCol[c], 0);
      lv_label_set_text(l, cols[c]);
      if (c == 4) lv_obj_add_style(l, r.sent ? &stSent : &stWait, 0);
    }
    lv_obj_add_event_cb(row, onRecRow, LV_EVENT_CLICKED, (void*)(intptr_t)i);
  }
  if (recN == 0) label(lstRec, &lv_font_montserrat_20, C_MUTED, "No pulls yet.");
  lv_label_set_text(lv_obj_get_child(btnRecDel, 0), "Delete");
  String up = waiting ? "Upload " + String(waiting) : String("Upload");
  lv_label_set_text(lv_obj_get_child(btnRecUp, 0), up.c_str());
  lv_label_set_text(lblRecMsg, recN ? "Tap a pull to pick it." : "");
}
static void onRecRow(lv_event_t* e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  recSel = (recSel == i) ? -1 : i; recDelArmedUntil = 0;
  lv_label_set_text(lv_obj_get_child(btnRecDel, 0), "Delete");
  uint32_t n = lv_obj_get_child_cnt(lstRec);
  for (uint32_t k = 0; k < n; k++) {
    lv_obj_t* c = lv_obj_get_child(lstRec, k);
    if ((int)k == recSel) lv_obj_add_state(c, LV_STATE_CHECKED); else lv_obj_clear_state(c, LV_STATE_CHECKED);
  }
  if (recSel < 0) { lv_label_set_text(lblRecMsg, "Tap a pull to pick it."); return; }
  lv_label_set_text(lblRecMsg, recRows[recSel].sent ? "Picked (already uploaded: Delete also removes it from Track Log at the next Upload)." : "Picked.");
}
static void onRecDelete(lv_event_t*) {
  if (recSel < 0) { lv_label_set_text(lblRecMsg, "Tap a pull first, then Delete."); return; }
  if (millis() > recDelArmedUntil) {                                  // first tap: ask to confirm
    recDelArmedUntil = millis() + 4000;
    lv_label_set_text(lv_obj_get_child(btnRecDel, 0), "Tap again");
    lv_label_set_text(lblRecMsg, "Tap Delete again within 4 s to delete the picked pull.");
    return;
  }
  bool ok = Store::deletePull(recRows[recSel]);
  fillRecent();
  lv_label_set_text(lblRecMsg, ok ? "Deleted." : "Could not delete that pull.");
}
static void onRecUpload(lv_event_t*) {
  if (Store::pendingCount() == 0) { lv_label_set_text(lblRecMsg, "Nothing waiting to upload."); return; }
  Cloud::requestUpload();
  lv_label_set_text(lblRecMsg, Cloud::wifiUp() ? "Uploading..." : "Will upload when Wi-Fi connects.");
}
static void onRecOpen(lv_event_t*) { lv_obj_add_flag(pnlMenu, LV_OBJ_FLAG_HIDDEN); fillRecent(); lv_obj_clear_flag(pnlRec, LV_OBJ_FLAG_HIDDEN); }
static void onRecClose(lv_event_t*) { lv_obj_add_flag(pnlRec, LV_OBJ_FLAG_HIDDEN); }

// ---------- build ----------
void UI::begin() {
  lv_obj_t* scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, C_BG, 0);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  // ---- Layout (Sam's sketch, Dec 18): track/date/time top left, lane buttons top middle,
  // location buttons down the right side with Menu at the bottom, stats row over a big chart,
  // grip average in a box on the chart.
  lblTrack = label(scr, &lv_font_montserrat_28, C_TEXT, TRACKS[S.track].name); lv_obj_set_pos(lblTrack, 10, 4);
  lblDate  = label(scr, &lv_font_montserrat_20, C_TEXT, "--"); lv_obj_set_pos(lblDate, 10, 40);
  lblClock = label(scr, &lv_font_montserrat_20, C_TEXT, ""); lv_obj_set_pos(lblClock, 10, 66);
  lblStatus = label(scr, &lv_font_montserrat_14, C_MUTED, ""); lv_obj_set_width(lblStatus, 290); lv_obj_set_pos(lblStatus, 10, 94);

  // Lane buttons: L 1 3 on top, R 2 4 underneath
  static const int laneCol[NUM_LANES] = {0, 0, 1, 1, 2, 2}, laneRow[NUM_LANES] = {0, 1, 0, 1, 0, 1};
  for (int i = 0; i < NUM_LANES; i++) {
    lv_obj_t* b = pick(scr, LANES[i], onLanePick, i);
    lv_obj_set_size(b, 76, 50); lv_obj_set_pos(b, 318 + laneCol[i] * 86, 6 + laneRow[i] * 58);
    btnLane[i] = b;
  }

  // Location buttons down the right side, Menu at the bottom
  for (int i = 0; i < NUM_LOCS; i++) {
    lv_obj_t* b = pick(scr, LOCS[i].label, onLocPick, i);
    lv_obj_set_size(b, 150, 50); lv_obj_set_pos(b, 642, 6 + i * 58);
    btnLoc[i] = b;
  }
  lv_obj_t* b = button(scr, "Menu", onMenuOpen, true); lv_obj_set_size(b, 150, 50); lv_obj_set_pos(b, 642, 424);
  markPicked();

  // Stats row and messages
  lblPeak = label(scr, &lv_font_montserrat_20, C_TEXT, "Peak  --"); lv_obj_set_pos(lblPeak, 10, 124);
  lblVar  = label(scr, &lv_font_montserrat_20, C_TEXT, "Variation  --"); lv_obj_set_pos(lblVar, 200, 124);
  lblWin  = label(scr, &lv_font_montserrat_20, C_TEXT, "Window  --"); lv_obj_set_pos(lblWin, 420, 124);

  // Chart
  chart = lv_chart_create(scr);
  lv_obj_set_size(chart, 562, 316); lv_obj_set_pos(chart, 66, 154);
  lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
  lv_chart_set_div_line_count(chart, 5, 5);
  lv_obj_set_style_size(chart, 0, LV_PART_INDICATOR);            // lines only, no dots
  lv_obj_set_style_line_width(chart, 3, LV_PART_ITEMS);
  lv_obj_set_style_bg_color(chart, C_CARD, 0);
  lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_Y, 6, 3, 5, 1, true, 60);
  serPrev = lv_chart_add_series(chart, C_PREV, LV_CHART_AXIS_PRIMARY_Y);
  serWin  = lv_chart_add_series(chart, C_ORANGE, LV_CHART_AXIS_PRIMARY_Y);
  serCur  = lv_chart_add_series(chart, C_BLUE, LV_CHART_AXIS_PRIMARY_Y);
  lv_chart_set_point_count(chart, 125);
  lv_chart_set_all_value(chart, serPrev, LV_CHART_POINT_NONE);
  lv_chart_set_all_value(chart, serWin, LV_CHART_POINT_NONE);
  lv_chart_set_all_value(chart, serCur, LV_CHART_POINT_NONE);
  lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, 0, 500);

  // Grip average box on the chart (lower middle, under the plateau)
  lv_obj_t* box = card(scr); lv_obj_set_size(box, 230, 128); lv_obj_set_pos(box, 240, 334);
  lv_obj_set_style_border_width(box, 2, 0); lv_obj_set_style_border_color(box, C_TEXT, 0);
  lv_obj_set_style_pad_all(box, 6, 0);
  lv_obj_t* cap = label(box, &lv_font_montserrat_14, C_MUTED, "GRIP AVERAGE"); lv_obj_align(cap, LV_ALIGN_TOP_MID, 0, 0);
  lblAvg = label(box, &lv_font_montserrat_48, C_TEXT, "--"); lv_obj_align(lblAvg, LV_ALIGN_CENTER, 0, -6);
  lblDelta = label(box, &lv_font_montserrat_14, C_MUTED, ""); lv_obj_align(lblDelta, LV_ALIGN_BOTTOM_MID, 0, -18);
  lblLive = label(box, &lv_font_montserrat_14, C_MUTED, "Live  0"); lv_obj_align(lblLive, LV_ALIGN_BOTTOM_MID, 0, 0);

  // Warnings sit on the chart's top-left corner, on a white strip, only when there is one
  lblWarn = label(scr, &lv_font_montserrat_14, C_RED, ""); lv_obj_set_pos(lblWarn, 76, 158);   // sized to its text, so it vanishes when empty
  lv_obj_set_style_bg_color(lblWarn, C_CARD, 0); lv_obj_set_style_bg_opa(lblWarn, LV_OPA_80, 0);

  // Menu panel: the tools that used to be along the bottom
  pnlMenu = panel();
  label(pnlMenu, &lv_font_montserrat_28, C_TEXT, "Menu");
  b = button(pnlMenu, "Recent pulls / Upload", onRecOpen, true); lv_obj_set_size(b, 750, 70); lv_obj_set_pos(b, 0, 50);
  b = button(pnlMenu, "Zero", onMenuZero);      lv_obj_set_size(b, 360, 70); lv_obj_set_pos(b, 0, 140);
  b = button(pnlMenu, "Daily check", onCheckOpen); lv_obj_set_size(b, 360, 70); lv_obj_set_pos(b, 390, 140);
  b = button(pnlMenu, "Compare", onCmpOpen);   lv_obj_set_size(b, 360, 70); lv_obj_set_pos(b, 0, 230);
  b = button(pnlMenu, "Settings", onSetOpen);  lv_obj_set_size(b, 360, 70); lv_obj_set_pos(b, 390, 230);
  b = button(pnlMenu, "Close", onMenuClose, true); lv_obj_set_width(b, 200); lv_obj_align(b, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

  // Check panel: stand the tester on end and compare with the reference
  pnlCheck = panel();
  label(pnlCheck, &lv_font_montserrat_28, C_TEXT, "Daily check");
  lv_obj_t* l = label(pnlCheck, &lv_font_montserrat_20, C_MUTED, "Stand the tester on end on a flat surface and let it settle.");
  lv_obj_set_pos(l, 0, 44);
  lblChkVal = label(pnlCheck, &lv_font_montserrat_48, C_TEXT, "--"); lv_obj_set_pos(lblChkVal, 0, 110);
  lblChkMsg = label(pnlCheck, &lv_font_montserrat_28, C_MUTED, ""); lv_obj_set_pos(lblChkMsg, 0, 190);
  b = button(pnlCheck, "Close", onCheckClose, true); lv_obj_set_width(b, 200); lv_obj_align(b, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

  // Compare panel: last 10 averages, for the side-by-side with the DFI2
  pnlCmp = panel();
  label(pnlCmp, &lv_font_montserrat_28, C_TEXT, "Compare");
  lblCmp = label(pnlCmp, &lv_font_montserrat_28, C_TEXT, ""); lv_obj_set_pos(lblCmp, 0, 50);
  b = button(pnlCmp, "Clear", onCmpClear);         lv_obj_set_width(b, 200); lv_obj_align(b, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  b = button(pnlCmp, "Close", onCmpClose, true);   lv_obj_set_width(b, 200); lv_obj_align(b, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

  // Recent pulls panel: last 25, newest first; pick one to delete; Upload sends what's waiting
  pnlRec = panel();
  label(pnlRec, &lv_font_montserrat_28, C_TEXT, "Recent pulls");
  lstRec = lv_obj_create(pnlRec);
  lv_obj_set_size(lstRec, 768, 318); lv_obj_set_pos(lstRec, 0, 40);
  lv_obj_set_flex_flow(lstRec, LV_FLEX_FLOW_COLUMN); lv_obj_set_style_pad_row(lstRec, 6, 0); lv_obj_set_style_pad_all(lstRec, 6, 0);
  lv_obj_set_style_bg_color(lstRec, C_BG, 0); lv_obj_set_style_border_width(lstRec, 0, 0);
  lv_obj_set_scroll_dir(lstRec, LV_DIR_VER);
  lblRecMsg = label(pnlRec, &lv_font_montserrat_14, C_MUTED, ""); lv_obj_set_width(lblRecMsg, 768); lv_obj_set_pos(lblRecMsg, 0, 364);
  btnRecDel = button(pnlRec, "Delete", onRecDelete);     lv_obj_set_width(btnRecDel, 200); lv_obj_align(btnRecDel, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  btnRecUp  = button(pnlRec, "Upload", onRecUpload, true); lv_obj_set_width(btnRecUp, 240); lv_obj_align(btnRecUp, LV_ALIGN_BOTTOM_MID, 0, 0);
  b = button(pnlRec, "Close", onRecClose);                lv_obj_set_width(b, 200); lv_obj_align(b, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

  // Settings panel
  pnlSet = panel();
  label(pnlSet, &lv_font_montserrat_28, C_TEXT, "Settings");
  l = label(pnlSet, &lv_font_montserrat_20, C_MUTED, "Track this week"); lv_obj_set_pos(l, 0, 52);
  const char* trackNames[NUM_TRACKS]; for (int i = 0; i < NUM_TRACKS; i++) trackNames[i] = TRACKS[i].name;
  ddTrack = dropdown(pnlSet, optionsOf(trackNames, NUM_TRACKS).c_str(), S.track, onTrack);
  lv_obj_set_width(ddTrack, 220); lv_obj_set_pos(ddTrack, 0, 80);
  l = label(pnlSet, &lv_font_montserrat_20, C_MUTED, "Skip after peak"); lv_obj_set_pos(l, 236, 52);
  ddSettle = dropdown(pnlSet, "0.2 s\n0.3 s\n0.4 s\n0.5 s\n0.6 s\n0.7 s\n0.8 s\n0.9 s\n1.0 s", (S.settleMs - 200) / 100, onSettle);
  lv_obj_set_width(ddSettle, 130); lv_obj_set_pos(ddSettle, 236, 80);
  l = label(pnlSet, &lv_font_montserrat_20, C_MUTED, "End early"); lv_obj_set_pos(l, 400, 52);
  ddTrim = dropdown(pnlSet, "0.0 s\n0.1 s\n0.2 s\n0.3 s\n0.4 s\n0.5 s\n0.6 s\n0.7 s\n0.8 s\n0.9 s\n1.0 s", S.trimMs / 100, onTrim);
  lv_obj_set_width(ddTrim, 130); lv_obj_set_pos(ddTrim, 400, 80);
  l = label(pnlSet, &lv_font_montserrat_20, C_MUTED, "Round 10"); lv_obj_set_pos(l, 548, 52);
  swRound = lv_switch_create(pnlSet); lv_obj_set_size(swRound, 80, 44); lv_obj_set_pos(swRound, 548, 82);
  if (S.round10) lv_obj_add_state(swRound, LV_STATE_CHECKED);
  lv_obj_add_event_cb(swRound, onRound, LV_EVENT_VALUE_CHANGED, nullptr);
  l = label(pnlSet, &lv_font_montserrat_20, C_MUTED, "Auto-zero"); lv_obj_set_pos(l, 664, 52);
  swAuto = lv_switch_create(pnlSet); lv_obj_set_size(swAuto, 80, 44); lv_obj_set_pos(swAuto, 672, 82);
  if (S.autoZero) lv_obj_add_state(swAuto, LV_STATE_CHECKED);
  lv_obj_add_event_cb(swAuto, onAuto, LV_EVENT_VALUE_CHANGED, nullptr);

  l = label(pnlSet, &lv_font_montserrat_20, C_TEXT, "Calibrate"); lv_obj_set_pos(l, 0, 150);
  b = button(pnlSet, "Step 1: lying flat", onCalZero); lv_obj_set_width(b, 300); lv_obj_set_pos(b, 0, 182);
  btnStep2 = button(pnlSet, "Step 2: on end", onCalRef);
  lv_obj_set_width(btnStep2, 300); lv_obj_set_pos(btnStep2, 320, 182);
  l = label(pnlSet, &lv_font_montserrat_20, C_MUTED, "This display"); lv_obj_set_pos(l, 640, 150);
  ddKeg = dropdown(pnlSet, "KEG 1\nKEG 2\nKEG 3\nKEG 4", S.kegNum - 1, onKeg);
  lv_obj_set_width(ddKeg, 128); lv_obj_set_pos(ddKeg, 640, 182);
  // On-end target for this tester (what its DFI2 reads standing on end); default CAL_REFERENCE
  l = label(pnlSet, &lv_font_montserrat_20, C_TEXT, "On-end target"); lv_obj_set_pos(l, 0, 258);
  b = button(pnlSet, "-10", onRefM10); lv_obj_set_size(b, 64, 52); lv_obj_set_pos(b, 160, 244);
  b = button(pnlSet, "-1", onRefM1);   lv_obj_set_size(b, 64, 52); lv_obj_set_pos(b, 232, 244);
  lblRef = label(pnlSet, &lv_font_montserrat_28, C_TEXT, ""); lv_obj_set_width(lblRef, 100); lv_obj_set_pos(lblRef, 304, 254);
  lv_obj_set_style_text_align(lblRef, LV_TEXT_ALIGN_CENTER, 0);
  b = button(pnlSet, "+1", onRefP1);   lv_obj_set_size(b, 64, 52); lv_obj_set_pos(b, 412, 244);
  b = button(pnlSet, "+10", onRefP10); lv_obj_set_size(b, 64, 52); lv_obj_set_pos(b, 484, 244);
  char rs[24]; snprintf(rs, sizeof rs, "Reset %d", (int)CAL_REFERENCE);
  b = button(pnlSet, rs, onRefReset);  lv_obj_set_size(b, 150, 52); lv_obj_set_pos(b, 560, 244);
  showRef();
  lblCal = label(pnlSet, &lv_font_montserrat_20, C_MUTED, "Lay the tester flat, press Step 1. Stand it on end, press Step 2.");
  lv_obj_set_width(lblCal, 760); lv_obj_set_pos(lblCal, 0, 306);
  lblNet = label(pnlSet, &lv_font_montserrat_14, C_MUTED, ""); lv_obj_set_width(lblNet, 760); lv_obj_set_pos(lblNet, 0, 340);
  b = button(pnlSet, "Delete waiting pulls", onClearPending); lv_obj_set_width(b, 300); lv_obj_align(b, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  b = button(pnlSet, "Done", onSetClose, true); lv_obj_set_width(b, 200); lv_obj_align(b, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

  lblToast = label(scr, &lv_font_montserrat_20, lv_color_white(), "");
  lv_obj_set_style_bg_color(lblToast, C_TEXT, 0); lv_obj_set_style_bg_opa(lblToast, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_all(lblToast, 10, 0); lv_obj_set_style_radius(lblToast, 8, 0);
  lv_obj_align(lblToast, LV_ALIGN_BOTTOM_MID, 0, -76); lv_obj_add_flag(lblToast, LV_OBJ_FLAG_HIDDEN);
}

void UI::toast(const char* msg) {
  lv_label_set_text(lblToast, msg); lv_obj_clear_flag(lblToast, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(lblToast); toastUntil = millis() + 2500;
}

void UI::sensorMissing() { noSensor = true; }

// ---------- drawing ----------
static void drawCurves(const float* cur, int nCur, const TestResult* r) {
  int n = nCur > prevN ? nCur : prevN; if (n < 100) n = 100;
  float ymax = 100;
  for (int i = 0; i < nCur; i++) if (cur[i] > ymax) ymax = cur[i];
  for (int i = 0; i < prevN; i++) if (prevCurve[i] > ymax) ymax = prevCurve[i];
  lv_chart_set_point_count(chart, n);
  lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, 0, (lv_coord_t)(ceilf(ymax * 1.15f / 50) * 50));
  lv_coord_t* yc = lv_chart_get_y_array(chart, serCur);
  lv_coord_t* yp = lv_chart_get_y_array(chart, serPrev);
  lv_coord_t* yw = lv_chart_get_y_array(chart, serWin);
  int ws = r ? (int)(r->winStart * CURVE_RATE_HZ) : -1, we = r ? (int)(r->winEnd * CURVE_RATE_HZ) : -1;
  for (int i = 0; i < n; i++) {
    yc[i] = i < nCur ? (lv_coord_t)lroundf(cur[i] < 0 ? 0 : cur[i]) : LV_CHART_POINT_NONE;
    yp[i] = i < prevN ? (lv_coord_t)lroundf(prevCurve[i] < 0 ? 0 : prevCurve[i]) : LV_CHART_POINT_NONE;
    yw[i] = (r && r->ok && i >= ws && i <= we) ? (lv_coord_t)lroundf(r->avg) : LV_CHART_POINT_NONE;
  }
  lv_chart_refresh(chart);
}

static TestResult lastShown; static bool haveShown = false;

void UI::showResult(const TestResult& r, const SavedPull& p) {
  drawCurves(r.curve, r.nCurve, &r);
  lastShown = r; haveShown = true;
  char buf[64];
  if (r.ok) {
    snprintf(buf, sizeof buf, "%d", (int)shown(r.avg)); lv_label_set_text(lblAvg, buf);
    if (!isnan(prevAvg)) {
      float d = shown(r.avg) - shown(prevAvg);
      snprintf(buf, sizeof buf, "%+d vs previous (%d)", (int)d, (int)shown(prevAvg)); lv_label_set_text(lblDelta, buf);
    } else lv_label_set_text(lblDelta, "");
    snprintf(buf, sizeof buf, "Variation  +/- %.0f", r.variation); lv_label_set_text(lblVar, buf);
    snprintf(buf, sizeof buf, "Window  %.1f-%.1f s", r.winStart, r.winEnd); lv_label_set_text(lblWin, buf);
    prevAvg = r.avg;
    if (nAvgs == 10) { for (int i = 1; i < 10; i++) lastAvgs[i - 1] = lastAvgs[i]; nAvgs = 9; }
    lastAvgs[nAvgs++] = r.avg;
    lv_label_set_text(lblWarn, p.hasClock ? "" : "Clock not set: connect to Wi-Fi to stamp this pull.");
  } else {
    lv_label_set_text(lblAvg, "--"); lv_label_set_text(lblDelta, "");
    snprintf(buf, sizeof buf, "No average: %s. Saved anyway.", r.problem); lv_label_set_text(lblWarn, buf);
  }
  snprintf(buf, sizeof buf, "Peak  %d", (int)shown(r.peak)); lv_label_set_text(lblPeak, buf);
  // this pull becomes "previous" for the next one
  for (int i = 0; i < r.nCurve; i++) prevCurve[i] = r.curve[i];
  prevN = r.nCurve;
}

void UI::tick() {
  // Safety net: re-align the screen every 3 s in case a shift slipped through (invisible when not needed).
  static uint32_t resyncAt = 0; if (millis() - resyncAt > 3000) { resyncAt = millis(); Board::resyncScreen(); }
  static float live[MAX_CURVE_PTS];
  char buf[96];
  // Date and time: "FRI 12/18/26" and "12:15 PM"
  time_t now = time(nullptr);
  if (Cloud::clockSet()) {
    struct tm t; localtime_r(&now, &t);
    static const char* D[] = {"SUN","MON","TUE","WED","THU","FRI","SAT"};
    int h = t.tm_hour % 12; if (h == 0) h = 12;
    snprintf(buf, sizeof buf, "%s %d/%d/%02d", D[t.tm_wday], t.tm_mon + 1, t.tm_mday, t.tm_year % 100);
    lv_label_set_text(lblDate, buf);
    snprintf(buf, sizeof buf, "%d:%02d %s", h, t.tm_min, t.tm_hour < 12 ? "AM" : "PM");
    lv_label_set_text(lblClock, buf);
  } else { lv_label_set_text(lblDate, "Clock not set"); lv_label_set_text(lblClock, "(needs Wi-Fi)"); }

  // Upload status
  static int pending = 0; static uint32_t countedAt = 0;   // counting files is slow-ish: every 2 s
  if (millis() - countedAt > 2000) { pending = Store::pendingCount(); countedAt = millis(); }
  String st;
  if (Cloud::uploadRequested()) st = Cloud::status();                       // uploading now (or its error)
  else if (pending > 0) st = String(pending) + " waiting (Menu > Recent pulls)";
  else st = Cloud::wifiUp() ? "Nothing waiting" : "No Wi-Fi";
  lv_label_set_text(lblStatus, st.c_str());
  lv_obj_set_style_text_color(lblStatus, pending == 0 ? C_GREEN : C_AMBER, 0);
  // Keep the Recent pulls page's Upload button and "Waiting" tags current while it's open
  static bool wasUploading = false;
  bool upNow = Cloud::uploadRequested();
  if (wasUploading && !upNow && !lv_obj_has_flag(pnlRec, LV_OBJ_FLAG_HIDDEN)) {
    fillRecent(); lv_label_set_text(lblRecMsg, Cloud::status().c_str());
  }
  wasUploading = upNow;

  // Live number and the curve drawing as the pull happens
  snprintf(buf, sizeof buf, "Live  %d%s", (int)shown(Meas::live()), Meas::sensorOk() ? "" : "   (no sensor)");
  lv_label_set_text(lblLive, buf);
  if (Meas::sensorOk()) noSensor = false;
  static bool ampWarn = false;                               // clear the warning once it answers again
  if (noSensor || !Meas::sensorOk()) { lv_label_set_text(lblWarn, "Amplifier not answering: retrying. If it stays, check the 4 I2C wires."); ampWarn = true; }
  else if (!S.calibrated) lv_label_set_text(lblWarn, "Not calibrated yet: open Settings > Calibrate.");
  else if (ampWarn) { lv_label_set_text(lblWarn, ""); ampWarn = false; }
  if (Meas::recording()) { int n = Meas::liveCurve(live, MAX_CURVE_PTS); drawCurves(live, n, nullptr); }

  // Check panel
  if (!lv_obj_has_flag(pnlCheck, LV_OBJ_FLAG_HIDDEN)) {
    float m; bool st2 = Meas::steady(m);
    snprintf(buf, sizeof buf, "%d   (target %d)", (int)shown(Meas::absolute()), (int)S.calRef); lv_label_set_text(lblChkVal, buf);
    if (!st2) { lv_label_set_text(lblChkMsg, "Settling..."); lv_obj_set_style_text_color(lblChkMsg, C_MUTED, 0); }
    else if (fabsf(m - S.calRef) <= CHECK_TOLERANCE) { lv_label_set_text(lblChkMsg, "GOOD: within +/- 20"); lv_obj_set_style_text_color(lblChkMsg, C_GREEN, 0); }
    else { snprintf(buf, sizeof buf, "CHECK: off by %+d", (int)(m - S.calRef)); lv_label_set_text(lblChkMsg, buf); lv_obj_set_style_text_color(lblChkMsg, C_AMBER, 0); }
  }
  // Settings panel network line
  if (!lv_obj_has_flag(pnlSet, LV_OBJ_FLAG_HIDDEN)) {
    String net = String("Wi-Fi: ") + (Cloud::wifiUp() ? "connected" : "not connected") + "    Upload: " + Cloud::status()
               + "    Waiting: " + String(pending);
    String err = Cloud::lastError(); if (err.length()) net += "\nLast error: " + err;
    static String diag; static uint32_t diagAt = 0;
    if (!Meas::sensorOk() && millis() - diagAt > 3000) { diagAt = millis(); diag = Board::i2cDiag(); }
    if (!Meas::sensorOk()) net += "\n" + diag;
    lv_label_set_text(lblNet, net.c_str());
  }
  if (Meas::takeBumped()) {                    // a bump while moving the tester: put the last pull back
    if (haveShown) drawCurves(lastShown.curve, lastShown.nCurve, &lastShown);
    else drawCurves(nullptr, 0, nullptr);
  }
  if (Meas::takeTooLong()) {
    UI::toast("Ignored: over 12 s, not a pull (not saved)");
    if (haveShown) drawCurves(lastShown.curve, lastShown.nCurve, &lastShown);
  }
  if (clearArmedUntil && millis() > clearArmedUntil) clearArmedUntil = 0;
  if (toastUntil && millis() > toastUntil) { lv_obj_add_flag(lblToast, LV_OBJ_FLAG_HIDDEN); toastUntil = 0; }
}
