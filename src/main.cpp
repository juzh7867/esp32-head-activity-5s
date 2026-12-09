#include <Arduino.h>
#include <I2Cdev.h>
#include <MPU6050.h>
#include <Wire.h>
#include "auritus_activity_cnn.h"
#include "stationary_detection.h"
#include "head_motion.h"
#include "impact_candidate.h"
#include "fifo_batch.h"
#include "output_validity.h"
#include "imu_config_check.h"
#include "fifo_reset.h"
#include "accel_transform.h"
#include "head_pose.h"

namespace {

#ifndef IMU_SDA_PIN
#define IMU_SDA_PIN 21
#endif
#ifndef IMU_SCL_PIN
#define IMU_SCL_PIN 22
#endif
constexpr uint8_t SDA_PIN = IMU_SDA_PIN;
constexpr uint8_t SCL_PIN = IMU_SCL_PIN;
constexpr uint8_t MPU_ADDRESS = 0x68;
constexpr uint32_t SERIAL_BAUD = 230400;
constexpr uint32_t FIFO_POLL_PERIOD_US = 50000;
constexpr uint32_t STATE_OUTPUT_PERIOD_MS = 200;
constexpr uint32_t SAMPLE_STALE_MS = 300;
constexpr uint16_t WINDOW_SAMPLES = 1000;  // Source-compatible 10 s at 100 Hz.
constexpr uint16_t MODEL_UPDATE_SAMPLES = 100;
constexpr uint16_t MIN_MODEL_SAMPLES = 200;  // Preliminary scores; validity still requires 1000 samples.
constexpr float LPF_ALPHA = 0.239057f;  // 5 Hz low-pass at 100 Hz.
constexpr char FIRMWARE_ID[] = "head-activity-cnn-impact-research-v5";

struct SensorReading {
  float ax, ay, az;
  float gx, gy, gz;
};

struct HeadFrame {
  float ax, ay, az;
  float gx, gy, gz;
};

MPU6050 imu(MPU_ADDRESS, &Wire);
float gyroBiasX = 0.0f;
float gyroBiasY = 0.0f;
float gyroBiasZ = 0.0f;
float filteredAx = 0.0f;
float filteredAy = 0.0f;
float filteredAz = 0.0f;
float filteredGx = 0.0f;
float filteredGy = 0.0f;
float filteredGz = 0.0f;
bool filterReady = false;

float accMagnitude[WINDOW_SAMPLES]{};
float gyroMagnitude[WINDOW_SAMPLES]{};
uint16_t historyIndex = 0;
uint16_t historyCount = 0;
uint16_t samplesSinceDecision = 0;
constexpr uint8_t HEAD_WINDOW = 20;
float headGyroWindow[HEAD_WINDOW][3]{};
float headGyroSum[3]{};
uint8_t headGyroIndex = 0, headGyroCount = 0;

int8_t userBias[4] = {0, 0, 0, 0};
uint8_t currentClass = 0;
uint8_t pendingClass = 0;
uint8_t pendingCount = 0;
uint8_t stationaryCount = 0;
float confidence = 0.0f;
float lastFeatures[6]{};
float classScores[4]{};
float normalizedFeatures[6]{};
float convolutionActivations[24]{};
bool captureEnabled = false;
uint32_t captureSequence = 0;
uint32_t captureSerialDrops = 0;
struct CaptureSample { SensorReading sensor; uint32_t seq, timeMs, fifoDrop; };
constexpr uint8_t CAPTURE_QUEUE_SIZE = 64;
CaptureSample captureQueue[CAPTURE_QUEUE_SIZE];
uint8_t captureHead = 0, captureTail = 0, captureCount = 0;
bool captureStopPending = false;
bool modelReady = false;
bool inferenceFailed = false;
ImpactCandidate impactCandidate;
float measuredAccel[3]{}, measuredMagnitude = 0, impactPeak = 0, previousMagnitude = 0;
bool impactPeakAvailable = false, impactPeakClipped = false, previousClipped = false, havePreviousMagnitude = false;
HeadPose headPose;

uint32_t lastPollUs = 0;
uint32_t lastOutputMs = 0;
uint32_t lastValidSampleMs = 0;
uint32_t imuReadyMs = 0;
uint32_t sequenceNumber = 0;
uint32_t i2cErrorCount = 0;
uint32_t recoveryCount = 0;
uint32_t fifoDropCount = 0;

int16_t signedValue(const uint8_t *raw, uint8_t index) {
  return static_cast<int16_t>((static_cast<uint16_t>(raw[index]) << 8) |
                              raw[index + 1]);
}

bool readRegisters(uint8_t reg, uint8_t *data, uint8_t length) {
  return I2Cdev::readBytes(MPU_ADDRESS, reg, length, data, 20, &Wire) == length;
}

struct FifoRegisterBus {
  bool readUser(uint8_t &value) { return readRegisters(MPU6050_RA_USER_CTRL, &value, 1); }
  bool writeUser(uint8_t value) { return I2Cdev::writeByte(MPU_ADDRESS, MPU6050_RA_USER_CTRL, value, &Wire); }
  bool readCount(uint16_t &value) {
    uint8_t bytes[2]{};
    if (!readRegisters(MPU6050_RA_FIFO_COUNTH, bytes, 2)) return false;
    value = (static_cast<uint16_t>(bytes[0]) << 8) | bytes[1];
    return true;
  }
};
bool resetFifoChecked() { FifoRegisterBus bus; return resetAndEnableFifo(bus); }

void clearHistory(bool preserveImpact = false) {
  historyIndex = 0;
  historyCount = 0;
  samplesSinceDecision = 0;
  headGyroIndex = headGyroCount = 0;
  for (int i = 0; i < 3; ++i) headGyroSum[i] = 0;
  for (int i = 0; i < HEAD_WINDOW; ++i)
    for (int j = 0; j < 3; ++j) headGyroWindow[i][j] = 0;
  filterReady = false;
  modelReady = false;
  inferenceFailed = false;
  pendingClass = currentClass;
  pendingCount = 0;
  stationaryCount = 0;
  if (preserveImpact) {
    impactCandidate.clearSampleHistory();
  } else {
    impactCandidate.reset();
    impactPeak = 0;
    impactPeakAvailable = impactPeakClipped = false;
  }
  measuredMagnitude = previousMagnitude = 0;
  previousClipped = havePreviousMagnitude = false;
  headPose.reset();
  lastValidSampleMs = 0;
}

bool configureImu() {
  uint8_t deviceId = 0;
  if (!readRegisters(MPU6050_RA_WHO_AM_I, &deviceId, 1) ||
      (deviceId != 0x68 && deviceId != 0x72)) {
    return false;
  }
  imu.reset();
  delay(100);
  imu.initialize(ACCEL_FS::A4G, GYRO_FS::G500DPS);
  imu.setDLPFMode(MPU6050_DLPF_BW_20);
  imu.setRate(9);  // 100 Hz.
  imu.setFIFOEnabled(false);
  imu.setTempFIFOEnabled(false);
  imu.setAccelFIFOEnabled(true);
  imu.setXGyroFIFOEnabled(true);
  imu.setYGyroFIFOEnabled(true);
  imu.setZGyroFIFOEnabled(true);
  // Read INT_STATUS explicitly; other reads must not clear the overflow flag.
  imu.setInterruptLatchClear(false);
  imu.setIntFIFOBufferOverflowEnabled(true);
  if (!resetFifoChecked()) return false;
  delay(30);

  uint8_t fifoEnable = 0, userControl = 0, power = 0, intEnable = 0, intPin = 0;
  uint8_t config[4]{}; // SMPLRT_DIV, CONFIG, GYRO_CONFIG, ACCEL_CONFIG.
  return readRegisters(MPU6050_RA_FIFO_EN, &fifoEnable, 1) &&
         readRegisters(MPU6050_RA_USER_CTRL, &userControl, 1) &&
         readRegisters(MPU6050_RA_SMPLRT_DIV, config, sizeof(config)) &&
         readRegisters(MPU6050_RA_PWR_MGMT_1, &power, 1) &&
         readRegisters(MPU6050_RA_INT_ENABLE, &intEnable, 1) &&
         readRegisters(MPU6050_RA_INT_PIN_CFG, &intPin, 1) &&
         imuConfigurationMatches(fifoEnable, userControl, config[0], config[1],
                                 config[2], config[3], power, intEnable, intPin);
}

bool recoverImu() {
  Wire.end();
  delay(3);
  pinMode(SDA_PIN, INPUT_PULLUP);
  pinMode(SCL_PIN, OUTPUT_OPEN_DRAIN);
  digitalWrite(SCL_PIN, HIGH);
  for (uint8_t i = 0; i < 9; ++i) {
    digitalWrite(SCL_PIN, LOW);
    delayMicroseconds(6);
    digitalWrite(SCL_PIN, HIGH);
    delayMicroseconds(6);
  }
  pinMode(SDA_PIN, OUTPUT_OPEN_DRAIN);
  digitalWrite(SDA_PIN, LOW);
  delayMicroseconds(6);
  digitalWrite(SCL_PIN, HIGH);
  delayMicroseconds(6);
  digitalWrite(SDA_PIN, HIGH);
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(100000);
  Wire.setTimeOut(20);
  I2Cdev::readTimeout = 20;
  clearHistory();
  const bool ready = configureImu();
  if (ready) imuReadyMs = millis();
  return ready;
}

bool calibrateGyroscope() {
  double sum[3]{}, squares[3]{}, accSum = 0, accSquares = 0;
  uint16_t valid = 0;
  uint8_t raw[14]{};
  for (uint16_t i = 0; i < 200; ++i) {
    if (readRegisters(MPU6050_RA_ACCEL_XOUT_H, raw, sizeof(raw))) {
      const float gx = signedValue(raw, 8) / 65.5f;
      const float gy = signedValue(raw, 10) / 65.5f;
      const float gz = signedValue(raw, 12) / 65.5f;
      const float ax = signedValue(raw, 0) / 8192.0f;
      const float ay = signedValue(raw, 2) / 8192.0f;
      const float az = signedValue(raw, 4) / 8192.0f;
      const float acc = sqrtf(ax * ax + ay * ay + az * az);
      const float g[3] = {gx, gy, gz};
      for (int j = 0; j < 3; ++j) { sum[j] += g[j]; squares[j] += g[j] * g[j]; }
      accSum += acc; accSquares += acc * acc;
      ++valid;
    }
    delay(10);
  }
  uint8_t ignored = 0;
  readRegisters(MPU6050_RA_INT_STATUS, &ignored, 1);
  if (!resetFifoChecked()) return false;
  if (valid < 180) return false;
  for (int j = 0; j < 3; ++j) {
    const double mean = sum[j] / valid;
    if (squares[j] / valid - mean * mean > 9.0) return false;
  }
  const double accMean = accSum / valid;
  if (accSquares / valid - accMean * accMean > 0.0025) return false;
  gyroBiasX = sum[0] / valid; gyroBiasY = sum[1] / valid; gyroBiasZ = sum[2] / valid;
  return true;
}

bool discardOverflowedFifo(uint16_t knownBytes) {
  // The number overwritten before detection is unknown. This is a lower
  // bound that always changes on overflow, so capture clients mark the gap.
  fifoDropCount += max<uint32_t>(1, knownBytes / FIFO_FRAME_BYTES);
  if (!resetFifoChecked()) return false;
  clearHistory(true);
  return true;
}

bool readFifo(SensorReading *frames, uint8_t &frameCount, bool &morePending) {
  frameCount = 0;
  morePending = false;
  uint8_t status = 0;
  uint8_t countBytes[2]{};
  if (!readRegisters(MPU6050_RA_INT_STATUS, &status, 1) ||
      !readRegisters(MPU6050_RA_FIFO_COUNTH, countBytes, 2)) {
    return false;
  }
  uint16_t fifoCount = (static_cast<uint16_t>(countBytes[0]) << 8) | countBytes[1];
  if ((status & (1U << MPU6050_INTERRUPT_FIFO_OFLOW_BIT)) || fifoCount >= 1024) {
    return discardOverflowedFifo(fifoCount);
  }
  const FifoBatch batch = planFifoBatch(fifoCount);
  if (!batch.frames) return true;
  // Always consume the oldest frames first. Drain a backlog over successive
  // loop iterations instead of discarding the samples that may contain impact.
  const uint8_t completeFrames = batch.frames;
  morePending = batch.morePending;
  uint8_t raw[MAX_FIFO_FRAMES * FIFO_FRAME_BYTES]{};
  const uint8_t byteCount = completeFrames * FIFO_FRAME_BYTES;
  if (!readRegisters(MPU6050_RA_FIFO_R_W, raw, byteCount)) return false;
  // Overflow may have happened after the first status/count read. Discard the
  // batch before parsing so overwritten FIFO bytes cannot form fake samples.
  uint8_t statusAfter = 0;
  if (!readRegisters(MPU6050_RA_INT_STATUS, &statusAfter, 1)) return false;
  if (statusAfter & (1U << MPU6050_INTERRUPT_FIFO_OFLOW_BIT)) {
    morePending = false;
    return discardOverflowedFifo(fifoCount);
  }

  frameCount = static_cast<uint8_t>(completeFrames);
  for (uint8_t i = 0; i < frameCount; ++i) {
    const uint8_t *p = raw + i * FIFO_FRAME_BYTES;
    frames[i] = {
        signedValue(p, 0) / 8192.0f,
        signedValue(p, 2) / 8192.0f,
        signedValue(p, 4) / 8192.0f,
        signedValue(p, 6) / 65.5f,
        signedValue(p, 8) / 65.5f,
        signedValue(p, 10) / 65.5f};
  }
  return true;
}

HeadFrame translateToModel(const SensorReading &sensor) {
  HeadFrame frame{
      constrain(calibratedAcceleration(sensor.ax, 0), -4.0f, 4.0f),
      constrain(calibratedAcceleration(sensor.ay, 1), -4.0f, 4.0f),
      constrain(calibratedAcceleration(sensor.az, 2), -4.0f, 4.0f),
      constrain(sensor.gx - gyroBiasX, -500.0f, 500.0f),
      constrain(sensor.gy - gyroBiasY, -500.0f, 500.0f),
      constrain(sensor.gz - gyroBiasZ, -500.0f, 500.0f)};
  if (!filterReady) {
    filteredAx = frame.ax; filteredAy = frame.ay; filteredAz = frame.az;
    filteredGx = frame.gx; filteredGy = frame.gy; filteredGz = frame.gz;
    filterReady = true;
  } else {
    filteredAx += LPF_ALPHA * (frame.ax - filteredAx);
    filteredAy += LPF_ALPHA * (frame.ay - filteredAy);
    filteredAz += LPF_ALPHA * (frame.az - filteredAz);
    filteredGx += LPF_ALPHA * (frame.gx - filteredGx);
    filteredGy += LPF_ALPHA * (frame.gy - filteredGy);
    filteredGz += LPF_ALPHA * (frame.gz - filteredGz);
  }
  return {filteredAx, filteredAy, filteredAz,
          filteredGx, filteredGy, filteredGz};
}

void magnitudeFeatures(const float *values, uint16_t count, float *features) {
  double sum = 0.0;
  double squares = 0.0;
  for (uint16_t i = 0; i < count; ++i) {
    sum += values[i];
    squares += static_cast<double>(values[i]) * values[i];
  }
  const float mean = static_cast<float>(sum / count);
  const float variance = count > 1
      ? max(0.0f, static_cast<float>((squares - sum * sum / count) / (count - 1)))
      : 0.0f;
  features[0] = mean;
  features[1] = sqrtf(variance);
  features[2] = variance;
}

void applyHysteresis(uint8_t candidate) {
  if (candidate == currentClass) {
    pendingClass = candidate;
    pendingCount = 0;
  } else if (candidate != pendingClass) {
    pendingClass = candidate;
    pendingCount = 1;
  } else if (++pendingCount >= 2) {
    currentClass = candidate;
    pendingCount = 0;
  }
}

void emitModelState();

void classify() {
  if (historyCount < MIN_MODEL_SAMPLES) return;
  static float orderedAcc[WINDOW_SAMPLES];
  static float orderedGyro[WINDOW_SAMPLES];
  const uint16_t first = (historyIndex + WINDOW_SAMPLES - historyCount) % WINDOW_SAMPLES;
  for (uint16_t i = 0; i < historyCount; ++i) {
    const uint16_t source = (first + i) % WINDOW_SAMPLES;
    orderedAcc[i] = accMagnitude[source];
    orderedGyro[i] = gyroMagnitude[source];
  }
  magnitudeFeatures(orderedAcc, historyCount, lastFeatures);
  magnitudeFeatures(orderedGyro, historyCount, lastFeatures + 3);

  if (!evaluateActivityCnn(lastFeatures, classScores, normalizedFeatures, convolutionActivations)) {
    modelReady = false;
    inferenceFailed = true;
    return;
  }
  inferenceFailed = false;
  uint8_t best = 0;
  float bestAdjusted = -100.0f;
  for (uint8_t candidate = 0; candidate < 4; ++candidate) {
    const float adjusted = classScores[candidate] + userBias[candidate] * 0.045f;
    if (adjusted > bestAdjusted) {
      bestAdjusted = adjusted;
      best = candidate;
    }
  }
  // Evaluate the most recent two seconds, independently of the CNN's
  // ten-second feature window, to recover from prolonged false activity.
  float recentAcc[3], recentGyro[3];
  magnitudeFeatures(orderedAcc + historyCount - MIN_MODEL_SAMPLES, MIN_MODEL_SAMPLES, recentAcc);
  magnitudeFeatures(orderedGyro + historyCount - MIN_MODEL_SAMPLES, MIN_MODEL_SAMPLES, recentGyro);
  const bool stationary = updateStationaryCount(
      isStationaryWindow(recentAcc[1], recentGyro[0], recentGyro[1]), stationaryCount);
  modelReady = true;
  if (stationary) {
    currentClass = pendingClass = 0;
    pendingCount = 0;
  } else {
    applyHysteresis(best);
  }
  confidence = classScores[currentClass];
  emitModelState();
}

void processSample(const SensorReading &sensor) {
  const uint32_t sampleTime = millis();
  const bool wasActive = impactCandidate.active(sampleTime);
  const float nominal[3] = {sensor.ax, sensor.ay, sensor.az};
  bool clipped = false;
  float magnitudeSquared = 0;
  for (int i = 0; i < 3; ++i) {
    measuredAccel[i] = calibratedAcceleration(nominal[i], i);
    magnitudeSquared += measuredAccel[i] * measuredAccel[i];
    clipped = clipped || fabsf(nominal[i]) >= 3.95f;
  }
  measuredMagnitude = sqrtf(magnitudeSquared);
  impactCandidate.sample(sensor.ax, sensor.ay, sensor.az,
                        sensor.gx - gyroBiasX, sensor.gy - gyroBiasY,
                        sensor.gz - gyroBiasZ, sampleTime);
  if (impactCandidate.active(sampleTime)) {
    if (!wasActive) {
      impactPeak = havePreviousMagnitude ? max(previousMagnitude, measuredMagnitude) : measuredMagnitude;
      impactPeakClipped = clipped || (havePreviousMagnitude && previousClipped);
      impactPeakAvailable = true;
    } else {
      impactPeak = max(impactPeak, measuredMagnitude);
      impactPeakClipped = impactPeakClipped || clipped;
    }
  }
  previousMagnitude = measuredMagnitude;
  previousClipped = clipped;
  havePreviousMagnitude = true;
  if (captureEnabled) {
    const uint32_t seq = ++captureSequence;
    if (captureCount < CAPTURE_QUEUE_SIZE) {
      captureQueue[captureTail] = {sensor, seq, millis(), fifoDropCount};
      captureTail = (captureTail + 1) % CAPTURE_QUEUE_SIZE;
      ++captureCount;
    } else {
      ++captureSerialDrops;
    }
  }
  const HeadFrame head = translateToModel(sensor);
  headPose.feed(head.ax,head.ay,head.az,head.gx,head.gy,head.gz);
  const float gyro[3] = {head.gx, head.gy, head.gz};
  for (int i = 0; i < 3; ++i) {
    headGyroSum[i] += gyro[i] - headGyroWindow[headGyroIndex][i];
    headGyroWindow[headGyroIndex][i] = gyro[i];
  }
  headGyroIndex = (headGyroIndex + 1) % HEAD_WINDOW;
  if (headGyroCount < HEAD_WINDOW) ++headGyroCount;
  accMagnitude[historyIndex] = sqrtf(
      head.ax * head.ax + head.ay * head.ay + head.az * head.az);
  gyroMagnitude[historyIndex] = sqrtf(
      head.gx * head.gx + head.gy * head.gy + head.gz * head.gz);
  historyIndex = (historyIndex + 1) % WINDOW_SAMPLES;
  historyCount = min<uint16_t>(historyCount + 1, WINDOW_SAMPLES);
  if (++samplesSinceDecision >= MODEL_UPDATE_SAMPLES) {
    samplesSinceDecision = 0;
    classify();
  }
}

const char *className(uint8_t classId) {
  static const char *const names[5] = {"still", "light", "moderate", "high", "impact"};
  return names[classId < 5 ? classId : 0];
}

void emitState(uint32_t now, bool force = false) {
  if (!force && now - lastOutputMs < STATE_OUTPUT_PERIOD_MS) return;
  lastOutputMs = now;
  const bool sensorReady = lastValidSampleMs && now - lastValidSampleMs < 500;
  const bool impactActive = sensorReady && impactCandidate.active(now);
  const bool valid = activityOutputValid(sensorReady, inferenceFailed, impactActive,
                                         modelReady && historyCount == WINDOW_SAMPLES);
  const uint8_t outputClass = impactActive ? 4 : currentClass;
  const bool headValid = sensorReady && headGyroCount == HEAD_WINDOW;
  float headScore = 0;
  const int headClass = headValid ? classifyHeadMotion(headGyroSum[0] / HEAD_WINDOW,
      headGyroSum[1] / HEAD_WINDOW, headGyroSum[2] / HEAD_WINDOW, headScore) : -2;
  static const char *const headNames[] = {"turn_left", "turn_right", "head_down", "head_up"};
  const char *headName = headClass >= 0 ? headNames[headClass] : headClass == -1 ? "no_motion" : "unknown";
  const bool poseValid = sensorReady && headPose.ready && headPose.frameGood;
  char pitchJson[24], rollJson[24], yawJson[24];
  if (poseValid) {
    snprintf(pitchJson,sizeof(pitchJson),"%.1f",headPose.pitch);
    snprintf(rollJson,sizeof(rollJson),"%.1f",headPose.roll);
    snprintf(yawJson,sizeof(yawJson),"%.1f",headPose.yaw);
  } else {
    snprintf(pitchJson,sizeof(pitchJson),"null");
    snprintf(rollJson,sizeof(rollJson),"null");
    snprintf(yawJson,sizeof(yawJson),"null");
  }
  char accelJson[100], magnitudeJson[24], peakJson[24];
  if (sensorReady) {
    snprintf(accelJson, sizeof(accelJson), "[%.4f,%.4f,%.4f]", measuredAccel[0], measuredAccel[1], measuredAccel[2]);
    snprintf(magnitudeJson, sizeof(magnitudeJson), "%.4f", measuredMagnitude);
  } else {
    snprintf(accelJson, sizeof(accelJson), "null");
    snprintf(magnitudeJson, sizeof(magnitudeJson), "null");
  }
  if (sensorReady && impactPeakAvailable) snprintf(peakJson, sizeof(peakJson), "%.4f", impactPeak);
  else snprintf(peakJson, sizeof(peakJson), "null");
  const char *impactReason = !impactActive ? "null" :
      impactCandidate.lastTriggerFlags == 1 ? "\"clip_rotation\"" :
      impactCandidate.lastTriggerFlags == 2 ? "\"pulse_rotation\"" : "\"both\"";
  char confidenceJson[24];
  if (impactActive) snprintf(confidenceJson, sizeof(confidenceJson), "null");
  else snprintf(confidenceJson, sizeof(confidenceJson), "%.3f", confidence);
  Serial.printf(
      "{\"type\":\"activity_state\",\"version\":1,\"firmware\":\"%s\","
      "\"seq\":%lu,\"t\":%lu,\"sensor\":%s,\"valid\":%s,"
      "\"activity\":\"%s\",\"activityLevel\":%u,\"confidence\":%s,"
      "\"headMotion\":\"%s\",\"headMotionValid\":%s,\"headMotionScore\":%.3f,\"impactCandidate\":%s,\"impactReason\":%s,"
      "\"accelCalG\":%s,\"accelMagnitudeG\":%s,\"impactPeakG\":%s,\"impactPeakMayBeClipped\":%s,"
      "\"poseValid\":%s,\"pitchDeg\":%s,\"rollDeg\":%s,\"yawDeg\":%s,\"ttlMs\":1200}\n",
      FIRMWARE_ID, ++sequenceNumber, now,
      sensorReady ? "true" : "false", valid ? "true" : "false",
      className(outputClass), outputClass, confidenceJson,
      headName, headValid ? "true" : "false", headScore, impactActive ? "true" : "false", impactReason,
      accelJson, magnitudeJson, peakJson, impactPeakAvailable && impactPeakClipped ? "true" : "false",
      poseValid ? "true" : "false", pitchJson, rollJson, yawJson);
}

void emitModelState() {
  Serial.printf("{\"type\":\"model_state\",\"ready\":%s,\"features\":[", modelReady ? "true" : "false");
  for (int i = 0; i < 6; ++i) Serial.printf("%s%.6f", i ? "," : "", lastFeatures[i]);
  Serial.print("],\"normalized\":[");
  for (int i = 0; i < 6; ++i) Serial.printf("%s%.6f", i ? "," : "", normalizedFeatures[i]);
  Serial.print("],\"activations\":[");
  for (int i = 0; i < 24; ++i) Serial.printf("%s%.5f", i ? "," : "", convolutionActivations[i]);
  Serial.print("],\"scores\":[");
  for (int i = 0; i < 4; ++i) Serial.printf("%s%.5f", i ? "," : "", classScores[i]);
  Serial.println("]}");
}

void drainCapture() {
  if (captureCount) {
    const CaptureSample &sample = captureQueue[captureHead];
    const SensorReading &sensor = sample.sensor;
    char message[180];
    const int len = snprintf(message, sizeof(message),
        "{\"type\":\"imu_sample\",\"seq\":%lu,\"t\":%lu,\"fifoDrop\":%lu,\"serialDrop\":%lu,\"v\":[%.4f,%.4f,%.4f,%.2f,%.2f,%.2f]}\n",
        static_cast<unsigned long>(sample.seq), static_cast<unsigned long>(sample.timeMs),
        static_cast<unsigned long>(sample.fifoDrop), static_cast<unsigned long>(captureSerialDrops),
        sensor.ax, sensor.ay, sensor.az, sensor.gx, sensor.gy, sensor.gz);
    if (len <= 0 || len >= static_cast<int>(sizeof(message))) {
      ++captureSerialDrops;
    } else if (Serial.availableForWrite() < len) {
      return;
    } else {
      Serial.write(reinterpret_cast<const uint8_t *>(message), len);
    }
    captureHead = (captureHead + 1) % CAPTURE_QUEUE_SIZE;
    --captureCount;
  }
  if (captureStopPending && captureCount == 0) {
    captureStopPending = false;
    Serial.printf("{\"type\":\"capture_ack\",\"enabled\":false,\"lastSeq\":%lu,\"serialDrop\":%lu,\"fifoDrop\":%lu}\n",
                  static_cast<unsigned long>(captureSequence), static_cast<unsigned long>(captureSerialDrops), static_cast<unsigned long>(fifoDropCount));
  }
}

void processCommand(String command) {
  command.trim();
  if (command.equalsIgnoreCase("API GET")) {
    Serial.printf(
        "{\"type\":\"config\",\"outputPeriodMs\":200,\"model\":\"auritus-feature-cnn\","
        "\"windowSamples\":%u,\"sampleRateHz\":100,\"bias\":[%d,%d,%d,%d]}\n",
        WINDOW_SAMPLES, userBias[0], userBias[1], userBias[2], userBias[3]);
    return;
  }
  if (command.equalsIgnoreCase("API STATUS")) {
    emitState(millis(), true);
    return;
  }
  if (command.equalsIgnoreCase("API MODEL")) { emitModelState(); return; }
  if (command.equalsIgnoreCase("API CAPTURE START")) {
    if (captureStopPending || captureEnabled) return;
    captureSequence = 0; captureSerialDrops = 0;
    captureHead = captureTail = captureCount = 0; captureEnabled = true;
    Serial.printf("{\"type\":\"capture_ack\",\"enabled\":true,\"rateHz\":100,\"gyroBiasDps\":[%.3f,%.3f,%.3f]}\n",
                  gyroBiasX, gyroBiasY, gyroBiasZ);
    return;
  }
  if (command.equalsIgnoreCase("API CAPTURE STOP")) {
    captureEnabled = false;
    captureStopPending = true;
    return;
  }
  if (command.equalsIgnoreCase("API POSE UPRIGHT")) {
    const bool available = lastValidSampleMs && millis() - lastValidSampleMs < 500 && !captureEnabled && !captureStopPending;
    const bool ok = available && headPose.setUpright();
    Serial.printf("{\"type\":\"pose_calibration\",\"step\":\"upright\",\"status\":\"%s\"}\n",ok ? "ok" : "unstable");
    return;
  }
  if (command.equalsIgnoreCase("API POSE DOWN")) {
    const bool available = lastValidSampleMs && millis() - lastValidSampleMs < 500 && !captureEnabled && !captureStopPending;
    const bool ok = available && headPose.setDown();
    Serial.printf("{\"type\":\"pose_calibration\",\"step\":\"down\",\"status\":\"%s\"}\n",ok ? "ok" : "invalid");
    return;
  }
  if (command.equalsIgnoreCase("API POSE ZERO")) {
    if (headPose.ready) headPose.yaw=0;
    Serial.printf("{\"type\":\"pose_calibration\",\"step\":\"zero\",\"status\":\"%s\"}\n",headPose.ready ? "ok" : "invalid");
    return;
  }
  if (command.equalsIgnoreCase("API CALIBRATE")) {
    if (captureEnabled || captureStopPending || !lastValidSampleMs || millis() - lastValidSampleMs >= 500) {
      Serial.println("{\"type\":\"calibration\",\"status\":\"unavailable\"}");
      return;
    }
    clearHistory();
    emitState(millis(), true);
    Serial.println("{\"type\":\"calibration\",\"status\":\"started\"}");
    const bool calibrated = calibrateGyroscope();
    imuReadyMs = millis(); lastPollUs = micros();
    Serial.printf("{\"type\":\"calibration\",\"status\":\"%s\"}\n", calibrated ? "ok" : "failed");
    return;
  }
  if (command.equalsIgnoreCase("API RESTART")) {
    const bool recovered = recoverImu();
    Serial.printf("{\"type\":\"ack\",\"api\":\"restart\",\"recovered\":%s}\n",
                  recovered ? "true" : "false");
    return;
  }
  int classId = -1;
  int bias = 0;
  if (sscanf(command.c_str(), "API BIAS %d %d", &classId, &bias) == 2 &&
      classId >= 0 && classId < 4) {
    userBias[classId] = constrain(bias, -3, 3);
    Serial.printf("{\"type\":\"ack\",\"api\":\"bias\",\"class\":%d,\"value\":%d}\n",
                  classId, userBias[classId]);
  }
}

void handleCommands() {
  static char buffer[64];
  static uint8_t length = 0;
  static bool overflow = false;
  for (uint8_t budget = 0; budget < 64 && Serial.available(); ++budget) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\n') {
      if (!overflow) {
        buffer[length] = '\0';
        processCommand(String(buffer));
      }
      length = 0;
      overflow = false;
    } else if (c != '\r') {
      if (length < sizeof(buffer) - 1) buffer[length++] = c;
      else overflow = true;
    }
  }
}

}  // namespace

void setup() {
  Serial.begin(SERIAL_BAUD);
  Serial.setTimeout(10);
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(100000);
  Wire.setTimeOut(20);
  I2Cdev::readTimeout = 20;

  while (!configureImu()) {
    emitState(millis());
    handleCommands();
    recoverImu();
    delay(100);
  }
  calibrateGyroscope();
  imuReadyMs = millis();
  lastPollUs = micros();
}

void loop() {
  handleCommands();
  drainCapture();
  const uint32_t nowMs = millis();
  emitState(nowMs);
  const bool sampleStale = lastValidSampleMs
      ? nowMs - lastValidSampleMs > SAMPLE_STALE_MS
      : nowMs - imuReadyMs > 1000;
  if (sampleStale) {
    recoverImu();
    ++recoveryCount;
    lastPollUs = micros();
    return;
  }

  const uint32_t nowUs = micros();
  if (static_cast<uint32_t>(nowUs - lastPollUs) < FIFO_POLL_PERIOD_US) return;
  lastPollUs = nowUs;

  SensorReading frames[MAX_FIFO_FRAMES]{};
  uint8_t frameCount = 0;
  bool morePending = false;
  if (!readFifo(frames, frameCount, morePending)) {
    ++i2cErrorCount;
    recoverImu();
    ++recoveryCount;
    lastPollUs = micros();
    return;
  }
  if (morePending) lastPollUs = micros() - FIFO_POLL_PERIOD_US;
  if (!frameCount) return;
  lastValidSampleMs = nowMs;
  for (uint8_t i = 0; i < frameCount; ++i) processSample(frames[i]);
}
