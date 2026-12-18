// Works out one pull's numbers from its recorded force samples.
// Plain C++ (no Arduino), so it can be tested on a computer.
#pragma once
#include <stdint.h>

#define MAX_CURVE_PTS 300   // 12 s at 25 points per second

struct TestResult {
  bool  ok;              // false = no usable plateau (problem says why)
  const char* problem;   // "" when ok
  float avg;             // grip average over the averaging window
  float peak;            // breakaway peak (highest force in the first 1.5 s)
  float variation;       // standard deviation inside the window
  float winStart, winEnd;// averaging window, seconds from the start of the pull
  float duration;        // seconds from start to back-home
  float zeroOffset;      // auto-zero minus calibrated zero, in counts (drift watch)
  int   nCurve;          // points in curve[]
  float curve[MAX_CURVE_PTS];  // force at CURVE_RATE_HZ, starting at the pull's start
};

// v[] = force samples (zeroed), n = count, rate = samples per second,
// startIdx = index where the pull started (after the pre-trigger samples),
// settleMs / trimMs / dropFrac / minWindowMs = averaging rules, curveRate = points per second for curve[].
void analyzePull(const float* v, int n, float rate, int startIdx,
                 int settleMs, int trimMs, float dropFrac, int minWindowMs,
                 int curveRate, TestResult& out);

// Mean and standard deviation of a[0..n-1].
void meanSd(const float* a, int n, float& mean, float& sd);
