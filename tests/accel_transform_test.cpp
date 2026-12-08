#include <cassert>
#include <cmath>
#include "../src/accel_transform.h"
int main() {
  const float samples[6][3] = {{.0542f,-.0078f,1.7852f},{2.0745f,-.0635f,-.2549f},{.0308f,-.115f,-2.2236f},{-1.9475f,.0088f,-.2026f},{.0776f,1.9862f,-.2847f},{.08315f,-2.0278f,-.2197f}};
  for (auto &row : samples) {
    float v[3]; for (int j=0;j<3;++j) v[j]=calibratedAcceleration(row[j],j);
    float norm = sqrtf(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
    assert(fabsf(norm-1.0f)<.02f);
  }
}
