#pragma once
#include <math.h>
#include "head_motion_reference.h"

// Direction of current rotation, not held head pose. Thresholds are provisional.
inline int classifyHeadMotion(float x, float y, float z, float &score) {
  const float magnitude = sqrtf(x*x + y*y + z*z);
  score = 0;
  if (!isfinite(magnitude)) return -2;
  if (magnitude < 8.0f) return -1;
  float best = -2, second = -2;
  int winner = -2;
  for (int i = 0; i < 4; ++i) {
    const float value = (x*HEAD_MOTION_REFERENCE[i][0] + y*HEAD_MOTION_REFERENCE[i][1] + z*HEAD_MOTION_REFERENCE[i][2]) / magnitude;
    if (value > best) { second = best; best = value; winner = i; }
    else if (value > second) second = value;
  }
  score = best;
  return best >= 0.75f && best - second >= 0.15f ? winner : -2;
}
