#pragma once
#include <math.h>
#include "auritus_activity_cnn_weights.h"

// Input order: acc mean/std/variance, gyro mean/std/variance.
// Conv1D: 2 input channels, kernel width 2, 12 filters, two positions;
// then ReLU, flatten and dense softmax over the four activity levels.
inline bool evaluateActivityCnn(const float *features, float *scores,
                                float *normalized = nullptr, float *activations = nullptr) {
  float x[6];
  for (int i = 0; i < 6; ++i) {
    if (!isfinite(features[i])) return false;
    x[i] = (features[i] - CNN_MEAN[i]) / CNN_SCALE[i];
    if (normalized) normalized[i] = x[i];
  }
  float hidden[24];
  for (int pos = 0; pos < 2; ++pos) {
    for (int filter = 0; filter < 12; ++filter) {
      float z = CNN_CONV_B[filter];
      for (int channel = 0; channel < 2; ++channel)
        for (int k = 0; k < 2; ++k)
          z += x[channel * 3 + pos + k] * CNN_CONV_W[(channel * 2 + k) * 12 + filter];
      hidden[pos * 12 + filter] = z > 0 ? z : 0;
      if (activations) activations[pos * 12 + filter] = hidden[pos * 12 + filter];
    }
  }
  float maximum = -INFINITY;
  for (int cls = 0; cls < 4; ++cls) {
    float z = CNN_DENSE_B[cls];
    for (int j = 0; j < 24; ++j) z += hidden[j] * CNN_DENSE_W[j * 4 + cls];
    scores[cls] = z;
    if (!isfinite(z)) return false;
    if (z > maximum) maximum = z;
  }
  float total = 0;
  for (int cls = 0; cls < 4; ++cls) total += (scores[cls] = expf(scores[cls] - maximum));
  if (!isfinite(total) || total <= 0) return false;
  for (int cls = 0; cls < 4; ++cls) scores[cls] /= total;
  return true;
}
