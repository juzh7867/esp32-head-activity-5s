#pragma once
// A detected warning may be reported during model warm-up, but an actual
// inference failure or unavailable sensor must never yield valid output.
inline bool activityOutputValid(bool sensorReady, bool inferenceFailed,
                                bool impactActive, bool fullModelReady) {
  return sensorReady && !inferenceFailed && (impactActive || fullModelReady);
}
