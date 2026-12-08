#include <cstdio>
#include "../src/impact_candidate.h"
int main(){ImpactCandidate c;float x,y,z,gx,gy,gz;unsigned long t;while(std::scanf("%f %f %f %f %f %f %lu",&x,&y,&z,&gx,&gy,&gz,&t)==7){c.sample(x,y,z,gx,gy,gz,static_cast<uint32_t>(t));std::printf("%d %d\n",c.active(static_cast<uint32_t>(t))?1:0,c.pulseHit?1:0);} }
