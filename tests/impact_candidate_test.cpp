#include <cassert>
#include <cmath>
#include "../src/impact_candidate.h"
int main(){
 ImpactCandidate c;assert(!c.active(0));
 c.sample(0,1,3.49f,0,0,0,100);assert(!c.active(100));
 c.sample(NAN,0,4,0,0,0,200);assert(!c.active(200));
 c.sample(0,-3.95f,0,0,0,250,300);assert(c.active(300));
 assert(c.active(5299));assert(!c.active(5300));
 c.reset();for(int i=0;i<40;i++)c.sample(0,0,1,0,0,0,i*10);
 c.sample(3.6f,0,0,0,0,0,400);assert(!c.active(400));
 c.sample(3.6f,0,0,0,0,200,410);assert(c.active(410));assert(c.pulseHit);
 c.reset();for(int i=0;i<40;i++)c.sample(0,0,1.8f,0,0,250,i*10);
 assert(!c.active(390));
 c.reset();c.sample(4,0,0,0,0,0,0xfffffff0u);assert(!c.active(0x20u));
 c.sample(4,0,0,0,0,200,0x30u);assert(c.active(0x30u));c.reset();assert(!c.active(0x30u));
}
