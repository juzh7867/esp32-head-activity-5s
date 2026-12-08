#pragma once
#include <math.h>
#include <stdint.h>

struct PoseVec { float x, y, z; };
inline float poseDot(PoseVec a, PoseVec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline PoseVec poseScale(PoseVec a,float s) { return {a.x*s,a.y*s,a.z*s}; }
inline PoseVec poseSub(PoseVec a,PoseVec b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline PoseVec poseCross(PoseVec a,PoseVec b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline float poseNorm(PoseVec a) { return sqrtf(poseDot(a,a)); }
inline bool poseUnit(PoseVec a,PoseVec &out) { const float n=poseNorm(a);if(!isfinite(n)||n<1e-5f)return false;out=poseScale(a,1/n);return true; }

// Personal installation calibration. Pitch/roll use gravity; yaw integrates
// gyro without a magnetometer and necessarily drifts. Angles are not medical.
struct HeadPose {
  static constexpr int WINDOW=100;
  PoseVec samples[WINDOW]{};
  float speeds[WINDOW]{};
  PoseVec up{}, forward{}, right{};
  float sx=0,sy=0,sz=0,speedSum=0;
  uint8_t index=0,count=0;
  bool upright=false,ready=false,frameGood=false;
  float pitch=0,roll=0,yaw=0;
  void reset() { *this = HeadPose(); }
  void feed(float ax,float ay,float az,float gx,float gy,float gz) {
    PoseVec a{ax,ay,az}; float speed=sqrtf(gx*gx+gy*gy+gz*gz);
    if(!isfinite(speed)||!isfinite(ax)||!isfinite(ay)||!isfinite(az)) { reset();return; }
    sx+=ax-samples[index].x;sy+=ay-samples[index].y;sz+=az-samples[index].z;
    speedSum+=speed-speeds[index];samples[index]=a;speeds[index]=speed;
    index=(index+1)%WINDOW;if(count<WINDOW)++count;
    frameGood=false;
    if(!ready)return;
    PoseVec g;
    const float n=poseNorm(a);
    if(n<.7f||n>1.3f||!poseUnit(a,g))return; // reject unreliable gravity during acceleration
    frameGood=true;
    const float u=poseDot(g,up), f=poseDot(g,forward), r=poseDot(g,right);
    constexpr float POSE_RAD_TO_DEG=57.2957795131f;
    pitch=atan2f(f,sqrtf(u*u+r*r))*POSE_RAD_TO_DEG;
    roll=atan2f(r,u)*POSE_RAD_TO_DEG;
    // Left-positive for the recorded device; relative only, no magnetic reference.
    yaw += (gx*g.x+gy*g.y+gz*g.z)*.01f;
    while(yaw>180)yaw-=360;while(yaw< -180)yaw+=360;
  }
  bool stableGravity(PoseVec &g) const {
    if(count<WINDOW||speedSum/WINDOW>8.0f)return false;
    PoseVec mean{sx/WINDOW,sy/WINDOW,sz/WINDOW}; const float n=poseNorm(mean);
    if(n<.8f||n>1.2f)return false;
    float variance=0;for(int i=0;i<WINDOW;i++){PoseVec d=poseSub(samples[i],mean);variance+=poseDot(d,d);}
    if(sqrtf(variance/WINDOW)>.05f)return false;
    return poseUnit(mean,g);
  }
  bool setUpright() { PoseVec g;if(!stableGravity(g))return false;up=g;upright=true;ready=false;yaw=0;return true; }
  bool setDown() {
    if(!upright)return false;PoseVec g;if(!stableGravity(g))return false;
    const float d=poseDot(g,up);if(d<.34f||d>.985f)return false; // approx 10–70 degrees
    if(!poseUnit(poseSub(g,poseScale(up,d)),forward))return false;
    if(!poseUnit(poseCross(forward,up),right))return false;
    ready=true;frameGood=true;pitch=atan2f(poseDot(g,forward),poseDot(g,up))*57.2957795131f;roll=0;yaw=0;return true;
  }
};
