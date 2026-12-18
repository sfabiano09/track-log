#include "measure.h"
#include "nau7802.h"
#include "store.h"
#include "config.h"
#include <Arduino.h>
#include <math.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <esp_heap_caps.h>

using Store::S;

static const int RATE = SAMPLE_RATE_HZ;
static const int PRE_N = PRE_TRIGGER_MS * RATE / 1000;
static const int REC_MAX = PRE_N + MAX_TEST_MS * RATE / 1000;
static const int STAT_N = RATE / 2;                        // half a second of raw readings
static const int CURVE_PER = RATE / CURVE_RATE_HZ;

static SemaphoreHandle_t mtx;
static volatile bool paused = false, recordingNow = false, sensorGood = false, haveResult = false;
// Not armed until the force has rested (below END_THRESHOLD) for half a second: after power-on, after the
// Check/Settings screens, and after an over-long "pull" (tester stood on end or handled).
static volatile bool armed = false, tooLong = false, bumped = false;
static uint32_t ignoreUntil = 0;   // the return stroke after a pull is not a pull
static volatile float liveVal = 0, absVal = 0;
static volatile uint32_t lastReadMs = 0;
static bool inited = false; static uint32_t lastTryMs = 0;   // amplifier set up; when we last tried

static int32_t statRaw[STAT_N]; static int statPos = 0, statCount = 0;  // recent raw readings
static float workingZero = 0;                               // raw value treated as zero (auto-zero)
static float pre[PRE_N]; static int prePos = 0;             // force just before a pull starts
static float* rec = nullptr; static int recN = 0, recStart = 0;   // REC_MAX floats, in PSRAM (keeps internal RAM free for Wi-Fi/TLS)
static float curveLive[MAX_CURVE_PTS]; static volatile int curveN = 0;
static TestResult result;

static void rawStats(float& mean, float& spread) {
  int n = statCount; if (n == 0) { mean = 0; spread = 1e9; return; }
  double s = 0; int32_t lo = statRaw[0], hi = statRaw[0];
  for (int i = 0; i < n; i++) { s += statRaw[i]; if (statRaw[i] < lo) lo = statRaw[i]; if (statRaw[i] > hi) hi = statRaw[i]; }
  mean = (float)(s / n); spread = (float)(hi - lo);
}

static void finishPull() {
  TestResult r;
  analyzePull(rec, recN, (float)RATE, recStart, S.settleMs, END_TRIM_MS, DROP_FRACTION, MIN_WINDOW_MS, CURVE_RATE_HZ, r);
  r.zeroOffset = (workingZero - S.calZeroRaw) * S.scale;
  xSemaphoreTake(mtx, portMAX_DELAY); result = r; haveResult = true; xSemaphoreGive(mtx);
}

static void task(void*) {
  float avg4[4] = {0}; int a4 = 0;          // 4-reading moving average (about 12 ms)
  int above = 0, belowMs = 0, quietMs = 0; bool afterPeak = false; float peak = 0;
  for (;;) {
    int32_t raw;
    if (!inited || millis() - lastReadMs > 1000) {
      // Amplifier lost (loose wire, or it reset after a power blip): set it up again once a second.
      sensorGood = false;
      if (recordingNow) { recordingNow = false; above = 0; armed = false; quietMs = 0; }
      if (millis() - lastTryMs >= 1000) {
        lastTryMs = millis();
        inited = NAU7802::begin();
        if (inited) { lastReadMs = millis(); statCount = 0; armed = false; quietMs = 0; }
      }
      if (!inited) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
    }
    if (!NAU7802::available() || !NAU7802::read(raw)) {
      if (millis() - lastReadMs > 500) sensorGood = false;
      vTaskDelay(1); continue;
    }
    lastReadMs = millis(); sensorGood = true;
    statRaw[statPos] = raw; statPos = (statPos + 1) % STAT_N; if (statCount < STAT_N) statCount++;

    float zero = S.autoZero ? workingZero : (float)S.calZeroRaw;
    avg4[a4] = (raw - zero) * S.scale; a4 = (a4 + 1) % 4;
    float f = (avg4[0] + avg4[1] + avg4[2] + avg4[3]) / 4;
    liveVal = liveVal + 0.1f * (f - liveVal);                 // gentle smoothing for the number on screen
    absVal = absVal + 0.1f * ((raw - S.calZeroRaw) * S.scale - absVal);

    if (paused) { recordingNow = false; above = 0; continue; }

    if (!recordingNow) {
      // Auto-zero: while resting and steady near the calibrated zero, follow the slow drift.
      float m, sp; rawStats(m, sp);
      if (statCount == STAT_N && sp * S.scale < 15 && fabsf((m - S.calZeroRaw) * S.scale) < AUTOZERO_WINDOW && fabsf(f) < START_THRESHOLD / 2)
        workingZero = m;

      pre[prePos] = f; prePos = (prePos + 1) % PRE_N;
      if (!armed) {
        quietMs = f < END_THRESHOLD ? quietMs + 1000 / RATE : 0;   // resting: below the end level (lifted reads below 0, that counts)
        if (quietMs >= 500 && (int32_t)(millis() - ignoreUntil) >= 0) armed = true;
        above = 0; continue;
      }
      above = f > START_THRESHOLD ? above + 1 : 0;
      if (above >= START_HOLD_MS * RATE / 1000) {              // a pull has started
        recN = 0;
        for (int i = 0; i < PRE_N; i++) rec[recN++] = pre[(prePos + i) % PRE_N];
        recStart = recN - above < 0 ? 0 : recN - above; curveN = 0; peak = f; afterPeak = false; belowMs = 0;
        recordingNow = true;
      }
      continue;
    }

    // Recording a pull
    if (recN < REC_MAX) rec[recN++] = f;
    if (f > peak) peak = f;
    if (f < peak * 0.9f) afterPeak = true;
    int sinceStart = recN - recStart;
    if (sinceStart % CURVE_PER == 0 && curveN < MAX_CURVE_PTS) {
      float s = 0; for (int k = recN - CURVE_PER; k < recN; k++) s += rec[k];
      curveLive[curveN] = s / CURVE_PER; curveN = curveN + 1;
    }
    belowMs = (afterPeak && f < END_THRESHOLD) ? belowMs + 1000 / RATE : 0;
    if (belowMs >= END_HOLD_MS && (recN - recStart) < MIN_PULL_MS * RATE / 1000) {   // a bump, not a pull
      recordingNow = false; above = 0; armed = false; quietMs = 0; bumped = true;
    } else if (belowMs >= END_HOLD_MS) {                      // back home: a real pull
      recordingNow = false; above = 0;
      finishPull();
      armed = false; quietMs = 0; ignoreUntil = millis() + RETURN_IGNORE_MS;
    } else if (recN >= REC_MAX) {                             // longer than any motor run: not a pull
      recordingNow = false; above = 0; armed = false; quietMs = 0; tooLong = true;
    }
  }
}

bool Meas::begin() {
  mtx = xSemaphoreCreateMutex();
  workingZero = S.calZeroRaw;
  rec = (float*)heap_caps_malloc(REC_MAX * sizeof(float), MALLOC_CAP_SPIRAM);
  if (!rec) rec = (float*)malloc(REC_MAX * sizeof(float));
  inited = NAU7802::begin(); lastTryMs = millis(); lastReadMs = millis();
  // The task starts either way: if the amplifier isn't answering it keeps trying.
  xTaskCreatePinnedToCore(task, "meas", 8192, nullptr, 5, nullptr, 0);   // core 0, above Wi-Fi housekeeping
  return inited;
}

bool  Meas::sensorOk() { return sensorGood; }
float Meas::live() { return liveVal; }
float Meas::absolute() { return absVal; }
bool  Meas::recording() { return recordingNow; }
void  Meas::setPaused(bool p) { paused = p; if (!p) armed = false; }
bool  Meas::takeBumped() { if (!bumped) return false; bumped = false; return true; }
bool  Meas::takeTooLong() { if (!tooLong) return false; tooLong = false; return true; }

bool Meas::steady(float& mean) {
  float m, sp; rawStats(m, sp);
  mean = (m - S.calZeroRaw) * S.scale;
  return statCount == STAT_N && sp * S.scale < 15;
}

int Meas::liveCurve(float* out, int max) {
  int n = curveN; if (n > max) n = max;
  for (int i = 0; i < n; i++) out[i] = curveLive[i];
  return n;
}

bool Meas::takeResult(TestResult& r) {
  if (!haveResult) return false;
  xSemaphoreTake(mtx, portMAX_DELAY); r = result; haveResult = false; xSemaphoreGive(mtx);
  return true;
}

bool Meas::zeroNow() {
  float m, sp; rawStats(m, sp);
  if (statCount < STAT_N) return false;
  S.calZeroRaw = (int32_t)lroundf(m); workingZero = m;
  Store::saveSettings();
  return true;
}

bool Meas::calibrateReference() {
  float m, sp; rawStats(m, sp);
  float span = m - S.calZeroRaw;
  if (statCount < STAT_N || fabsf(span) < 1000) return false;   // nothing on the load cell: refuse
  S.scale = CAL_REFERENCE / span;
  S.calibrated = true;
  Store::saveSettings();
  return true;
}
