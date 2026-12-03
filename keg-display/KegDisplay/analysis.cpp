#include "analysis.h"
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
  static float tmp[2700];
  if (n > 2700) n = 2700;
  memcpy(tmp, a + lo, n * sizeof(float));
  for (int i = 1; i < n; i++) { float x = tmp[i]; int j = i - 1; while (j >= 0 && tmp[j] > x) { tmp[j + 1] = tmp[j]; j--; } tmp[j + 1] = x; }
  return n % 2 ? tmp[n / 2] : 0.5f * (tmp[n / 2 - 1] + tmp[n / 2]);
}

void analyzePull(const float* v, int n, float rate, int startIdx,
                 int settleMs, int trimMs, float dropFrac, int minWindowMs,
                 int curveRate, TestResult& r) {
  r.ok = false; r.problem = "";
  r.avg = r.peak = r.variation = r.winStart = r.winEnd = r.duration = 0;
  r.nCurve = 0;
  if (startIdx < 0) startIdx = 0;
  if (n - startIdx < 4) { r.problem = "no pull recorded"; return; }

  // Breakaway peak: the highest force of the pull.
  int peakIdx = startIdx;
  for (int i = startIdx; i < n; i++) if (v[i] > v[peakIdx]) peakIdx = i;
  r.peak = v[peakIdx];
  r.duration = (n - startIdx) / rate;

  // Curve for the screen and the upload: average each 1/curveRate-second slice.
  int per = (int)(rate / curveRate + 0.5f); if (per < 1) per = 1;
  for (int i = startIdx; i < n && r.nCurve < MAX_CURVE_PTS; i += per) {
    int e = i + per < n ? i + per : n; double s = 0;
    for (int k = i; k < e; k++) s += v[k];
    r.curve[r.nCurve++] = (float)(s / (e - i));
  }

  // Averaging window: starts a settle time after the peak...
  int ws = peakIdx + (int)(settleMs * rate / 1000.0f);
  if (ws >= n) { r.problem = "pull too short"; return; }
  // ...and ends a trim time before the force drops off (motor retracting).
  float plateau = medianOf(v, ws, n);              // rough plateau level
  int drop = n;
  for (int i = ws; i < n; i++) if (v[i] < dropFrac * plateau) { drop = i; break; }
  int we = drop - (int)(trimMs * rate / 1000.0f);
  r.winStart = (ws - startIdx) / rate;
  r.winEnd = (we - startIdx) / rate;
  if (we - ws < (int)(minWindowMs * rate / 1000.0f)) { r.problem = "steady part too short"; return; }

  meanSd(v + ws, we - ws, r.avg, r.variation);
  r.ok = true;
}
