#pragma once
#include <math.h>
#include <stdint.h>
#include "impact_model.h"

// Experimental fusion gate fitted to the current labeled six-axis trials.
constexpr float IMPACT_CLIP_G = 3.95f;
constexpr uint32_t IMPACT_HOLD_MS = 5000;
struct ImpactCandidate {
  uint32_t lastHitMs=0;
  bool seen=false, pulseHit=false;
  float gyroHistory[10]{};
  uint8_t gyroPos=0,gyroCount=0,impactRun=0;
  void reset() { *this=ImpactCandidate(); }
  void sample(float ax,float ay,float az,float gx,float gy,float gz,uint32_t now) {
    if(!isfinite(ax)||!isfinite(ay)||!isfinite(az)||!isfinite(gx)||!isfinite(gy)||!isfinite(gz)) { impactRun=0;return; }
    const bool clipped=fabsf(ax)>=IMPACT_CLIP_G||fabsf(ay)>=IMPACT_CLIP_G||fabsf(az)>=IMPACT_CLIP_G;
    const float gyro=sqrtf(gx*gx+gy*gy+gz*gz);
    gyroHistory[gyroPos]=gyro;gyroPos=(gyroPos+1)%10;if(gyroCount<10)++gyroCount;
    float recentGyro=gyro;for(uint8_t i=0;i<gyroCount;i++)recentGyro=fmaxf(recentGyro,gyroHistory[i]);
    const bool rotationImpulse=recentGyro>=IMPACT_TRAINED_GYRO_GATE_DPS;
    if(clipped && rotationImpulse){seen=true;lastHitMs=now;pulseHit=true;}
    const float mag=sqrtf(ax*ax+ay*ay+az*az);
    if(mag>=IMPACT_TRAINED_MAG_THRESHOLD) { if(impactRun<255)++impactRun; }
    else impactRun=0;
    if(impactRun>=IMPACT_TRAINED_CONFIRM_SAMPLES && rotationImpulse){seen=true;lastHitMs=now;pulseHit=true;}
  }
  bool active(uint32_t now) const { return seen && uint32_t(now-lastHitMs)<IMPACT_HOLD_MS; }
};
