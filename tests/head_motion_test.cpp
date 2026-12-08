#include <cassert>
#include <cmath>
#include "../src/head_motion.h"
int main() {
  float score = 0;
  assert(classifyHeadMotion(0, 0, 0, score) == -1);
  assert(classifyHeadMotion(0.2f,.18f,73.2f,score) == 0);
  assert(classifyHeadMotion(5.6f,-1.1f,-113.5f,score) == 1);
  assert(classifyHeadMotion(12.5f,-6.7f,3.3f,score) == 2);
  assert(classifyHeadMotion(-97.f,7.4f,-6.6f,score) == 3);
  assert(classifyHeadMotion(0,40,0,score) == -2);
  assert(classifyHeadMotion(NAN,0,0,score) == -2);
}
