#include <cassert>
#include "../src/imu_config_check.h"
int main() {
 assert(imuConfigurationMatches(0x78,0x40,9,4,8,8,1,0x10,0));
 assert(!imuConfigurationMatches(0xF8,0x40,9,4,8,8,1,0x10,0)); // temp would break frame layout
 assert(!imuConfigurationMatches(0x79,0x40,9,4,8,8,1,0x10,0)); // extra slave
 assert(!imuConfigurationMatches(0x78,0x00,9,4,8,8,1,0x10,0));
 assert(!imuConfigurationMatches(0x78,0x40,0,4,8,8,1,0x10,0));
 assert(!imuConfigurationMatches(0x78,0x40,9,3,8,8,1,0x10,0));
 assert(!imuConfigurationMatches(0x78,0x40,9,4,0,8,1,0x10,0));
 assert(!imuConfigurationMatches(0x78,0x40,9,4,8,0,1,0x10,0));
 assert(!imuConfigurationMatches(0x78,0x40,9,4,8,8,0x40,0x10,0));
 assert(!imuConfigurationMatches(0x78,0x40,9,4,8,8,1,0,0));
 assert(!imuConfigurationMatches(0x78,0x40,9,4,8,8,1,0x10,0x10));
}

