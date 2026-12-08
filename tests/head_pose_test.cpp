#include <cassert>
#include <cmath>
#include "../src/head_pose.h"
int main(){
 HeadPose p;
 for(int i=0;i<100;i++)p.feed(0,0,1,0,0,0);
 assert(p.setUpright());assert(!p.setDown());
 for(int i=0;i<100;i++)p.feed(.5f,0,.8660254f,0,0,0);
 assert(p.setDown());assert(p.ready);assert(fabsf(p.pitch-30)<.1f);
 for(int i=0;i<100;i++)p.feed(0,0,1,0,0,10);
 assert(fabsf(p.pitch)<.1f);assert(fabsf(p.yaw-10)<.1f);
 p.reset();assert(!p.ready);assert(!p.setDown());
 for(int i=0;i<100;i++)p.feed(0,0,1,0,0,30);
 assert(!p.setUpright());
}
