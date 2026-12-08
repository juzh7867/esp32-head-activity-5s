#pragma once
#include <stdint.h>
#include <math.h>

// Conservative initial thresholds in g and degrees/s, informed by the
// observed handheld stationary reading; slow movements may also qualify.
inline bool isStationaryWindow(float accelStd, float gyroMean, float gyroStd) {
  return isfinite(accelStd) && isfinite(gyroMean) && isfinite(gyroStd) &&
         accelStd >= 0.0f && accelStd < 0.02f &&
         gyroMean >= 0.0f && gyroMean < 8.0f &&
         gyroStd >= 0.0f && gyroStd < 5.0f;
}

inline bool updateStationaryCount(bool quiet, uint8_t &count) {
  if (!quiet) { count = 0; return false; }
  if (count < 3) ++count;
  return count >= 3;
}
