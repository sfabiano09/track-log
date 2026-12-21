// Reads the load cell 320 times a second in its own task, spots each pull, and works out its numbers.
#pragma once
#include "analysis.h"

namespace Meas {
  bool  begin();               // starts the sensor and the reading task; false if the amplifier isn't found
  bool  sensorOk();            // still getting readings
  float live();                // force now (smoothed), relative to the working zero
  float absolute();            // force now relative to the calibrated zero (for Check)
  bool  steady(float& mean);   // absolute force has been steady for the last half second
  bool  recording();           // a pull is in progress
  int   liveCurve(float* out, int max);  // the pull so far, CURVE_RATE_HZ points
  bool  takeResult(TestResult& r);       // true once for each finished pull
  bool  takeBumped();          // true once after a short bump (moving the tester) that was ignored
  bool  takeTooLong();         // true once after a 'pull' that ran past MAX_TEST_MS (ignored, not saved)
  void  setPaused(bool p);     // pause pull detection and auto-zero (Check / calibration screens)
  bool  zeroNow();             // Zero button / calibration step 1 (tester lying flat)
  bool  calibrateReference();  // calibration step 2 (tester standing on end = Settings target S.calRef)
}
