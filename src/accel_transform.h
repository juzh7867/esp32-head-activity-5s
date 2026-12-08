#pragma once
#include "accel_calibration.h"

// Calibration applies to activity features only. Capture/impact use nominal raw values.
inline float calibratedAcceleration(float nominalRawG, unsigned axis) {
  return (nominalRawG - ACCEL_OFFSET_G[axis]) * ACCEL_SCALE[axis];
}
