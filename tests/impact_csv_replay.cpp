#include <cstdio>
#include "../src/impact_candidate.h"
// stdin: ax ay az gx gy gz virtual_ms gap_before; stdout: active flags
int main() {
  ImpactCandidate detector;
  float ax,ay,az,gx,gy,gz;
  unsigned long timestamp;
  int gap;
  while (std::scanf("%f %f %f %f %f %f %lu %d", &ax,&ay,&az,&gx,&gy,&gz,&timestamp,&gap)==8) {
    if (gap) detector.clearSampleHistory();
    detector.sample(ax,ay,az,gx,gy,gz,static_cast<uint32_t>(timestamp));
    std::printf("%d %u\n",detector.active(static_cast<uint32_t>(timestamp)) ? 1 : 0,
                static_cast<unsigned>(detector.triggerFlags));
  }
}
