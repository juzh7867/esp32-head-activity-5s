#include <cassert>
#include "../src/output_validity.h"
int main() {
  assert(!activityOutputValid(false,false,true,true));
  assert(!activityOutputValid(true,true,true,true));
  assert(!activityOutputValid(true,false,false,false));
  assert(activityOutputValid(true,false,true,false));
  assert(activityOutputValid(true,false,false,true));
}
