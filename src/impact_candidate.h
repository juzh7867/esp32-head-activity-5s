#pragma once
#include <math.h>
#include <stdint.h>

// Experimental warning in legacy nominal accelerometer units, not measured force.
constexpr float IMPACT_CLIP_G = 3.95f;
constexpr float IMPACT_MAG = 3.5f;
constexpr float IMPACT_GYRO_DPS = 180.0f;
constexpr float IMPACT_ONSET = 1.8f;
constexpr float IMPACT_PRIOR_CHANGE = 0.9f;
constexpr uint32_t IMPACT_HOLD_MS = 5000;
struct ImpactCandidate {
  uint32_t lastHitMs=0;
  bool seen=false, pulseHit=false;
  // Per-sample flags and last triggering path; diagnostics, not a probability.
  uint8_t triggerFlags=0, lastTriggerFlags=0;
  float gyroHistory[10]{};
  float accelHistory[20][3]{};
  uint8_t gyroPos=0,gyroCount=0,accelPos=0,accelCount=0,impactRun=0;
  bool pulseOnset=false;
  void reset() { *this=ImpactCandidate(); }
  // Dropped or invalid samples break the temporal relationship between the
  // acceleration and gyro histories. Preserve any already-active warning.
  void clearSampleHistory() {
    impactRun=0; pulseOnset=false;
    gyroCount=gyroPos=accelCount=accelPos=0;
  }
  static float distance(float x,float y,float z,const float *v) {
    x-=v[0]; y-=v[1]; z-=v[2]; return sqrtf(x*x+y*y+z*z);
  }
  void sample(float ax,float ay,float az,float gx,float gy,float gz,uint32_t now) {
    triggerFlags=0;
    if(!isfinite(ax)||!isfinite(ay)||!isfinite(az)||!isfinite(gx)||!isfinite(gy)||!isfinite(gz)) {
      clearSampleHistory(); return;
    }
    const bool clipped=fabsf(ax)>=IMPACT_CLIP_G||fabsf(ay)>=IMPACT_CLIP_G||fabsf(az)>=IMPACT_CLIP_G;
    const float gyro=sqrtf(gx*gx+gy*gy+gz*gz);
    gyroHistory[gyroPos]=gyro; gyroPos=(gyroPos+1)%10; if(gyroCount<10)++gyroCount;
    float recentGyro=gyro; for(uint8_t i=0;i<gyroCount;i++) recentGyro=fmaxf(recentGyro,gyroHistory[i]);
    const bool rotationImpulse=recentGyro>=IMPACT_GYRO_DPS;
    if(clipped && rotationImpulse) triggerFlags |= 1;
    const float mag=sqrtf(ax*ax+ay*ay+az*az);
    if(mag>=IMPACT_MAG) {
      if(impactRun==0) {
        pulseOnset=false;
        if(accelCount==20) {
          const float *older=accelHistory[accelPos];
          const float *prior=accelHistory[(accelPos+10)%20];
          pulseOnset=distance(ax,ay,az,prior)>=IMPACT_ONSET &&
              distance(prior[0],prior[1],prior[2],older)<IMPACT_PRIOR_CHANGE;
        }
      }
      if(impactRun<255)++impactRun;
    } else { impactRun=0; pulseOnset=false; }
    if(impactRun>=2 && pulseOnset && rotationImpulse) triggerFlags |= 2;
    if(triggerFlags) { seen=true; lastHitMs=now; pulseHit=true; lastTriggerFlags=triggerFlags; }
    accelHistory[accelPos][0]=ax; accelHistory[accelPos][1]=ay; accelHistory[accelPos][2]=az;
    accelPos=(accelPos+1)%20; if(accelCount<20)++accelCount;
  }
  bool active(uint32_t now) const { return seen && uint32_t(now-lastHitMs)<IMPACT_HOLD_MS; }
};
