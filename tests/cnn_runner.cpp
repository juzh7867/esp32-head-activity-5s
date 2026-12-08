#include <cstdio>
#include "../src/auritus_activity_cnn.h"
int main() {
  float f[6], s[4];
  while (std::scanf("%f %f %f %f %f %f", &f[0], &f[1], &f[2], &f[3], &f[4], &f[5]) == 6) {
    if (!evaluateActivityCnn(f, s)) return 1;
    std::printf("%.9g %.9g %.9g %.9g\n", s[0], s[1], s[2], s[3]);
  }
}
