#include <cassert>
#include <cmath>
#include "../src/stationary_detection.h"
int main() {
  uint8_t count = 0;
  assert(isStationaryWindow(.002045f, 2.06293f, .032221f));
  assert(!updateStationaryCount(true, count));
  assert(!updateStationaryCount(true, count));
  assert(updateStationaryCount(true, count));
  assert(!updateStationaryCount(false, count) && count == 0);
  assert(!isStationaryWindow(.025f, 2, .03f));
  assert(!isStationaryWindow(.002f, 8, .03f));
  assert(isStationaryWindow(.013f, 5.20f, 3.05f));
  assert(!isStationaryWindow(NAN, 2, .03f));
}
