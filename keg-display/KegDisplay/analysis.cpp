#include "analysis.h"
#include <stdlib.h>
#include <math.h>
#include <string.h>

void meanSd(const float* a, int n, float& mean, float& sd) {
  mean = 0; sd = 0;
  if (n <= 0) return;
  double s = 0; for (int i = 0; i < n; i++) s += a[i];
  mean = (float)(s / n);
  double q = 0; for (int i = 0; i < n; i++) { double d = a[i] - mean; q += d * d; }
  sd = n > 1 ? (float)sqrt(q / (n - 1)) : 0.0f;
}

// Median of a[lo..hi) without changing it (small copy, insertion sort is fine at these sizes).
static float medianOf(const float* a, int lo, int hi) {
  int n = hi - lo; if (n <= 0) return 0;
  static float tmp[400];
  if (n > 400) n = 400;
  memcpy(tmp, a + lo, n * sizeof(float));
  for (int i = 1; i < n; i++) { float x = tmp[i]; int j = i - 1; while (j >= 0 && tmp[j] > x) { tmp[j + 1] = tmp[j]; j--; } tmp[j + 1] = x; }
  return n % 2 ? tmp[n / 2] : 0.5f * (tmp[n / 2 - 1] + tmp[n / 2]);
}

// Average each 1/curveRate-second slice of v[startIdx..end).
static void fillCurve(const float* v, int n, float rate, int startIdx, int end, int curveRate, TestResult& r) {
  int per = (int)(rate / curveRate + 0.5f); if (per < 1) per = 1;
  if (end > n) end = n;
  r.nCurve = 0;
  for (int i = startIdx; i < end && r.nCurve < MAX_CURVE_PTS; i += per) {
    int e = i + per < end ? i + per : end; double s = 0;
    for (int k = i; k < e; k++) s += v[k];
    r.curve[r.nCurve++] = (float)(s / (e - i));
  }
}

void analyzePull(const float* v, int n, float rate, int startIdx,
                 int settleMs, int trimMs, float dropFrac, int minWindowMs,
                 int curveRate, TestResult& r) {
  r.ok = false; r.problem = "";
  r.avg = r.peak = r.variation = r.winStart = r.winEnd = r.duration = 0;
  r.nCurve = 0;
  if (startIdx < 0) startIdx = 0;
  if (n - startIdx < 4) { r.problem = "no pull recorded"; return; }

  const int sec = (int)rate;

  // Breakaway peak: the highest force in the first 1.5 s. Later spikes (lifting the tester
  // for the return stroke) are not the breakaway.
  int searchEnd = startIdx + (int)(1.5f * rate); if (searchEnd > n) searchEnd = n;
  int peakIdx = startIdx;
  for (int i = startIdx; i < searchEnd; i++) if (v[i] > v[peakIdx]) peakIdx = i;
  r.peak = v[peakIdx];

  // Averaging window: starts a settle time after the peak...
  int ws = peakIdx + (int)(settleMs * rate / 1000.0f);
  if (ws >= n) { r.problem = "pull too short"; fillCurve(v, n, rate, startIdx, n, curveRate, r); return; }

  // ...and ends where the plateau ends: the force falls below dropFrac of what it was 0.3 s
  // earlier (motor stopping / starting to retract), or jumps well above it (tester lifted).
  // A slow sag over the pull doesn't trip it; a step down does. The window then ends where
  // that fall began (0.3 s before it was seen).
  int smoothN = sec / 20 > 1 ? sec / 20 : 1;               // 50 ms moving average
  int look = (int)(0.3f * rate);
  static float* sm = nullptr;                               // 16 KB, malloc'd once (lands in PSRAM)
  if (!sm) sm = (float*)malloc(4000 * sizeof(float));
  int m = n < 4000 ? n : 4000;
  if (!sm) { r.problem = "out of memory"; return; }
  double run = 0;
  for (int i = 0; i < m; i++) { run += v[i]; if (i >= smoothN) run -= v[i - smoothN]; sm[i] = (float)(run / (i + 1 < smoothN ? i + 1 : smoothN)); }
  int drop = m, detect = m;
  for (int i = ws + look; i < m; i++) {
    float before = sm[i - look];
    float hi = 1.5f * before > r.peak ? 1.5f * before : r.peak;
    if (sm[i] < dropFrac * before || sm[i] > hi) { detect = i; drop = i - look; break; }
  }
  if (drop < ws) drop = ws;
  int we = drop - (int)(trimMs * rate / 1000.0f);
  r.duration = (drop - startIdx) / rate;
  r.winStart = (ws - startIdx) / rate;
  r.winEnd = (we - startIdx) / rate;

  // Curve for the screen and the upload: the pull up to half a second after it ends
  // (the lift and return stroke are left off).
  int curveEnd = detect + sec / 2; if (curveEnd > n) curveEnd = n;
  fillCurve(v, n, rate, startIdx, curveEnd, curveRate, r);

  if (we - ws < (int)(minWindowMs * rate / 1000.0f)) { r.problem = "steady part too short"; return; }
  meanSd(v + ws, we - ws, r.avg, r.variation);
  r.ok = true;
}
