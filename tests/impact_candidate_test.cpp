#include <cassert>
#include <cmath>
#include "../src/impact_candidate.h"
static void calm(ImpactCandidate &c) { for(int i=0;i<30;i++) c.sample(0,0,1.8f,0,0,0,i*10); }
int main() {
 ImpactCandidate c; calm(c);
 // A sustained sub-clipping movement with a gradual rise must not trigger.
 for(int i=0;i<80;i++) c.sample(0,0,1.8f+0.023f*i,0,0,250,300+i*10);
 assert(!c.active(1090));
 // A sharp impulse after quiet history requires two high samples and rotation.
 c.reset(); calm(c); c.sample(3.6f,0,0,0,0,200,300); assert(!c.active(300));
 c.sample(3.6f,0,0,0,0,0,310); assert(c.active(310)); assert(c.triggerFlags==2 && c.lastTriggerFlags==2);
 assert(c.active(5309)); assert(!c.active(5310));
 c.reset(); calm(c); c.sample(3.6f,0,0,0,0,0,300); c.sample(3.6f,0,0,0,0,0,310); assert(!c.active(310));
 c.reset(); c.sample(4,0,0,0,0,200,0xfffffff0u); assert(c.active(0x20u));
 c.reset(); calm(c); c.sample(NAN,0,0,0,0,0,300); c.sample(3.6f,0,0,0,0,200,310); c.sample(3.6f,0,0,0,0,0,320); assert(!c.active(320));
 // A discarded interval must not pair old rotation with new acceleration.
 c.reset(); calm(c); c.sample(0,0,1.8f,0,0,220,300); c.clearSampleHistory();
 c.sample(4,0,0,0,0,0,310); assert(!c.active(310));
 // A confirmed warning remains active across a gap for its original hold.
 c.reset(); c.sample(4,0,0,0,0,200,400); assert(c.active(400)); assert(c.triggerFlags==1 && c.lastTriggerFlags==1);
 c.clearSampleHistory(); assert(c.active(5399)); assert(!c.active(5400));
 // A gap must also discard a pending first high pulse sample.
 c.reset(); calm(c); c.sample(3.6f,0,0,0,0,200,300); c.clearSampleHistory();
 c.sample(3.6f,0,0,0,0,200,310); assert(!c.active(310));
}

