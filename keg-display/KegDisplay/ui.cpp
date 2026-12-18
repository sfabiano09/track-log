#include "ui.h"
#include "config.h"
#include "measure.h"
#include "cloud.h"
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

static lv_obj_t *lblTrack, *lblClock, *ddLane, *ddLoc, *lblStatus;
static lv_obj_t *chart; static lv_chart_series_t *serPrev, *serWin, *serCur;
static lv_obj_t *lblAvg, *lblDelta, *lblPeak, *lblVar, *lblWin, *lblLive, *lblWarn;
static lv_obj_t *pnlCheck, *lblChkVal, *lblChkMsg;
static lv_obj_t *pnlCmp, *lblCmp;
static lv_obj_t *pnlSet, *ddTrack, *ddSettle, *swRound, *swAuto, *lblCal, *lblNet;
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
static void onLane(lv_event_t*) { S.lane = lv_dropdown_get_selected(ddLane); Store::saveSettings(); }
static void onLoc(lv_event_t*) { S.loc = lv_dropdown_get_selected(ddLoc); Store::saveSettings(); }
static void onZero(lv_event_t*) { UI::toast(Meas::zeroNow() ? "Zeroed" : "Hold it still, then press Zero again"); }

static void onCheckOpen(lv_event_t*) { Meas::setPaused(true); lv_obj_clear_flag(pnlCheck, LV_OBJ_FLAG_HIDDEN); }
static void onCheckClose(lv_event_t*) { Meas::setPaused(false); lv_obj_add_flag(pnlCheck, LV_OBJ_FLAG_HIDDEN); }

static void fillCompare() {
  if (nAvgs == 0) { lv_label_set_text(lblCmp, "No pulls yet.\n\nMake up to 10 pulls; their averages show here."); return; }
  float m = 0, sd = 0; meanSd(lastAvgs, nAvgs, m, sd);
  String s = "Last " + String(nAvgs) + " pulls (newest last):\n";
  for (int i = 0; i < nAvgs; i++) { s += String((int)shown(lastAvgs[i])); s += (i % 5 == 4) ? "\n" : "    "; }
  s += "\n\nAverage  " + String((int)shown(m)) + "\nSpread (std dev)  +/- " + String(sd, 1);
  lv_label_set_text(lblCmp, s.c_str());
}
static void onCmpOpen(lv_event_t*) { fillCompare(); lv_obj_clear_flag(pnlCmp, LV_OBJ_FLAG_HIDDEN); }
static void onCmpClose(lv_event_t*) { lv_obj_add_flag(pnlCmp, LV_OBJ_FLAG_HIDDEN); }
static void onCmpClear(lv_event_t*) { nAvgs = 0; fillCompare(); }

static void onSetOpen(lv_event_t*) { Meas::setPaused(true); lv_obj_clear_flag(pnlSet, LV_OBJ_FLAG_HIDDEN); }
static void onSetClose(lv_event_t*) { Meas::setPaused(false); lv_obj_add_flag(pnlSet, LV_OBJ_FLAG_HIDDEN); }
static void onTrack(lv_event_t*) {
  S.track = lv_dropdown_get_selected(ddTrack); Store::saveSettings();
  Cloud::setTimeZone(TRACKS[S.track].tz);
  lv_label_set_text(lblTrack, TRACKS[S.track].name);
}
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

// ---------- build ----------
void UI::begin() {
  lv_obj_t* scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, C_BG, 0);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  // Top bar: track + date/time, Lane, Location, upload status
  lv_obj_t* top = lv_obj_create(scr);
  lv_obj_set_size(top, 800, 64); lv_obj_set_pos(top, 0, 0);
  lv_obj_set_style_radius(top, 0, 0); lv_obj_set_style_border_width(top, 0, 0); lv_obj_set_style_bg_color(top, C_CARD, 0);
  lv_obj_set_style_pad_all(top, 8, 0); lv_obj_clear_flag(top, LV_OBJ_FLAG_SCROLLABLE);
  lblTrack = label(top, &lv_font_montserrat_20, C_TEXT, TRACKS[S.track].name); lv_obj_set_pos(lblTrack, 4, 0);
  lblClock = label(top, &lv_font_montserrat_14, C_MUTED, "--"); lv_obj_set_pos(lblClock, 4, 26);
  ddLane = dropdown(top, optionsOf(LANES, NUM_LANES).c_str(), S.lane, onLane);
  lv_obj_set_width(ddLane, 110); lv_obj_set_pos(ddLane, 300, 0);
  const char* locLabels[NUM_LOCS]; for (int i = 0; i < NUM_LOCS; i++) locLabels[i] = LOCS[i].label;
  ddLoc = dropdown(top, optionsOf(locLabels, NUM_LOCS).c_str(), S.loc, onLoc);
  lv_obj_set_width(ddLoc, 190); lv_obj_set_pos(ddLoc, 420, 0);
  lblStatus = label(top, &lv_font_montserrat_14, C_MUTED, ""); lv_obj_set_width(lblStatus, 160); lv_obj_set_pos(lblStatus, 620, 14);

  // Chart card
  lv_obj_t* cc = card(scr); lv_obj_set_size(cc, 540, 340); lv_obj_set_pos(cc, 10, 72);
  label(cc, &lv_font_montserrat_14, C_MUTED, "Force vs time   blue = this pull   gray = previous   orange = averaged");
  chart = lv_chart_create(cc);
  lv_obj_set_size(chart, 470, 280); lv_obj_set_pos(chart, 46, 24);
  lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
  lv_chart_set_div_line_count(chart, 5, 5);
  lv_obj_set_style_size(chart, 0, LV_PART_INDICATOR);            // lines only, no dots
  lv_obj_set_style_line_width(chart, 3, LV_PART_ITEMS);
  lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_Y, 6, 3, 5, 1, true, 60);
  serPrev = lv_chart_add_series(chart, C_PREV, LV_CHART_AXIS_PRIMARY_Y);
  serWin  = lv_chart_add_series(chart, C_ORANGE, LV_CHART_AXIS_PRIMARY_Y);
  serCur  = lv_chart_add_series(chart, C_BLUE, LV_CHART_AXIS_PRIMARY_Y);
  lv_chart_set_point_count(chart, 125);
  lv_chart_set_all_value(chart, serPrev, LV_CHART_POINT_NONE);
  lv_chart_set_all_value(chart, serWin, LV_CHART_POINT_NONE);
  lv_chart_set_all_value(chart, serCur, LV_CHART_POINT_NONE);
  lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, 0, 500);

  // Results card
  lv_obj_t* rc = card(scr); lv_obj_set_size(rc, 230, 340); lv_obj_set_pos(rc, 560, 72);
  label(rc, &lv_font_montserrat_14, C_MUTED, "GRIP AVERAGE");
  lblAvg = label(rc, &lv_font_montserrat_48, C_TEXT, "--"); lv_obj_set_pos(lblAvg, 0, 22);
  lblDelta = label(rc, &lv_font_montserrat_14, C_MUTED, ""); lv_obj_set_pos(lblDelta, 0, 80);
  lblPeak = label(rc, &lv_font_montserrat_20, C_TEXT, "Peak  --"); lv_obj_set_pos(lblPeak, 0, 120);
  lblVar  = label(rc, &lv_font_montserrat_20, C_TEXT, "Variation  --"); lv_obj_set_pos(lblVar, 0, 156);
  lblWin  = label(rc, &lv_font_montserrat_20, C_TEXT, "Window  --"); lv_obj_set_pos(lblWin, 0, 192);
  lblLive = label(rc, &lv_font_montserrat_14, C_MUTED, "Live  0"); lv_obj_set_pos(lblLive, 0, 240);
  lblWarn = label(rc, &lv_font_montserrat_14, C_RED, ""); lv_obj_set_width(lblWarn, 206); lv_obj_set_pos(lblWarn, 0, 266);

  // Bottom buttons
  lv_obj_t* b;
  b = button(scr, "Zero", onZero);         lv_obj_set_width(b, 180); lv_obj_set_pos(b, 10, 420);
  b = button(scr, "Check", onCheckOpen);   lv_obj_set_width(b, 180); lv_obj_set_pos(b, 205, 420);
  b = button(scr, "Compare", onCmpOpen);   lv_obj_set_width(b, 180); lv_obj_set_pos(b, 400, 420);
  b = button(scr, "Settings", onSetOpen);  lv_obj_set_width(b, 195); lv_obj_set_pos(b, 595, 420);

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

  // Settings panel
  pnlSet = panel();
  label(pnlSet, &lv_font_montserrat_28, C_TEXT, "Settings");
  l = label(pnlSet, &lv_font_montserrat_20, C_MUTED, "Track this week"); lv_obj_set_pos(l, 0, 52);
  const char* trackNames[NUM_TRACKS]; for (int i = 0; i < NUM_TRACKS; i++) trackNames[i] = TRACKS[i].name;
  ddTrack = dropdown(pnlSet, optionsOf(trackNames, NUM_TRACKS).c_str(), S.track, onTrack);
  lv_obj_set_width(ddTrack, 240); lv_obj_set_pos(ddTrack, 0, 80);
  l = label(pnlSet, &lv_font_montserrat_20, C_MUTED, "Skip after peak"); lv_obj_set_pos(l, 270, 52);
  ddSettle = dropdown(pnlSet, "0.2 s\n0.3 s\n0.4 s\n0.5 s\n0.6 s\n0.7 s\n0.8 s\n0.9 s\n1.0 s", (S.settleMs - 200) / 100, onSettle);
  lv_obj_set_width(ddSettle, 140); lv_obj_set_pos(ddSettle, 270, 80);
  l = label(pnlSet, &lv_font_montserrat_20, C_MUTED, "Round to 10"); lv_obj_set_pos(l, 440, 52);
  swRound = lv_switch_create(pnlSet); lv_obj_set_size(swRound, 80, 44); lv_obj_set_pos(swRound, 440, 82);
  if (S.round10) lv_obj_add_state(swRound, LV_STATE_CHECKED);
  lv_obj_add_event_cb(swRound, onRound, LV_EVENT_VALUE_CHANGED, nullptr);
  l = label(pnlSet, &lv_font_montserrat_20, C_MUTED, "Auto-zero"); lv_obj_set_pos(l, 590, 52);
  swAuto = lv_switch_create(pnlSet); lv_obj_set_size(swAuto, 80, 44); lv_obj_set_pos(swAuto, 590, 82);
  if (S.autoZero) lv_obj_add_state(swAuto, LV_STATE_CHECKED);
  lv_obj_add_event_cb(swAuto, onAuto, LV_EVENT_VALUE_CHANGED, nullptr);

  l = label(pnlSet, &lv_font_montserrat_20, C_TEXT, "Calibrate"); lv_obj_set_pos(l, 0, 150);
  b = button(pnlSet, "Step 1: lying flat", onCalZero); lv_obj_set_width(b, 300); lv_obj_set_pos(b, 0, 182);
  char step2[40]; snprintf(step2, sizeof step2, "Step 2: on end = %d", (int)CAL_REFERENCE);
  b = button(pnlSet, step2, onCalRef);
  lv_obj_set_width(b, 300); lv_obj_set_pos(b, 320, 182);
  lblCal = label(pnlSet, &lv_font_montserrat_20, C_MUTED, "Lay the tester flat, press Step 1. Stand it on end, press Step 2.");
  lv_obj_set_width(lblCal, 760); lv_obj_set_pos(lblCal, 0, 244);
  lblNet = label(pnlSet, &lv_font_montserrat_14, C_MUTED, ""); lv_obj_set_width(lblNet, 760); lv_obj_set_pos(lblNet, 0, 300);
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
  static float live[MAX_CURVE_PTS];
  char buf[96];
  // Clock: "Sat 3/14/2027  2:41:07 PM"
  time_t now = time(nullptr);
  if (Cloud::clockSet()) {
    struct tm t; localtime_r(&now, &t);
    static const char* D[] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
    int h = t.tm_hour % 12; if (h == 0) h = 12;
    snprintf(buf, sizeof buf, "%s %d/%d/%d   %d:%02d:%02d %s", D[t.tm_wday], t.tm_mon + 1, t.tm_mday, t.tm_year + 1900,
             h, t.tm_min, t.tm_sec, t.tm_hour < 12 ? "AM" : "PM");
    lv_label_set_text(lblClock, buf);
  } else lv_label_set_text(lblClock, "Clock not set (needs Wi-Fi)");

  // Upload status
  static int pending = 0; static uint32_t countedAt = 0;   // counting files is slow-ish: every 2 s
  if (millis() - countedAt > 2000) { pending = Store::pendingCount(); countedAt = millis(); }
  String st = Cloud::status();
  if (pending > 0) st = String(pending) + " waiting - " + st;
  lv_label_set_text(lblStatus, st.c_str());
  lv_obj_set_style_text_color(lblStatus, pending == 0 && Cloud::wifiUp() ? C_GREEN : C_AMBER, 0);

  // Live number and the curve drawing as the pull happens
  snprintf(buf, sizeof buf, "Live  %d%s", (int)shown(Meas::live()), Meas::sensorOk() ? "" : "   (no sensor)");
  lv_label_set_text(lblLive, buf);
  if (Meas::sensorOk()) noSensor = false;
  if (noSensor || !Meas::sensorOk()) lv_label_set_text(lblWarn, "Amplifier not answering: retrying. If it stays, check the 4 I2C wires.");
  else if (!S.calibrated) lv_label_set_text(lblWarn, "Not calibrated yet: open Settings > Calibrate.");
  if (Meas::recording()) { int n = Meas::liveCurve(live, MAX_CURVE_PTS); drawCurves(live, n, nullptr); }

  // Check panel
  if (!lv_obj_has_flag(pnlCheck, LV_OBJ_FLAG_HIDDEN)) {
    float m; bool st2 = Meas::steady(m);
    snprintf(buf, sizeof buf, "%d   (target %d)", (int)shown(Meas::absolute()), (int)CAL_REFERENCE); lv_label_set_text(lblChkVal, buf);
    if (!st2) { lv_label_set_text(lblChkMsg, "Settling..."); lv_obj_set_style_text_color(lblChkMsg, C_MUTED, 0); }
    else if (fabsf(m - CAL_REFERENCE) <= CHECK_TOLERANCE) { lv_label_set_text(lblChkMsg, "GOOD: within +/- 20"); lv_obj_set_style_text_color(lblChkMsg, C_GREEN, 0); }
    else { snprintf(buf, sizeof buf, "CHECK: off by %+d", (int)(m - CAL_REFERENCE)); lv_label_set_text(lblChkMsg, buf); lv_obj_set_style_text_color(lblChkMsg, C_AMBER, 0); }
  }
  // Settings panel network line
  if (!lv_obj_has_flag(pnlSet, LV_OBJ_FLAG_HIDDEN)) {
    String net = String("Wi-Fi: ") + (Cloud::wifiUp() ? "connected" : "not connected") + "    Upload: " + Cloud::status()
               + "    Waiting: " + String(pending);
    String err = Cloud::lastError(); if (err.length()) net += "\nLast error: " + err;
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
