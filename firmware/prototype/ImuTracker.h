#ifndef RCDCC_PROTOTYPE_IMU_TRACKER_H
#define RCDCC_PROTOTYPE_IMU_TRACKER_H

#include <cmath>
#include <cstdint>

namespace prototype {

struct ImuSample {
  float ax;
  float ay;
  float az;
  float gx;
  float gy;
  float gz;
};

class ImuTracker {
public:
  enum class State { Calibrating, Ready, Fault };
  static constexpr unsigned int calibrationSamples = 50;

  void calibrate() {
    state_ = State::Calibrating;
    count_ = 0;
    sumRoll_ = sumPitch_ = sumGyroForward_ = sumGyroRight_ = 0.0f;
    minRoll_ = minPitch_ = 1000.0f;
    maxRoll_ = maxPitch_ = -1000.0f;
  }

  void fault() { state_ = State::Fault; }
  State state() const { return state_; }
  unsigned int progress() const { return count_; }
  float frontDown() const { return -(pitch_ - pitchReference_); }
  float rightDown() const { return -(roll_ - rollReference_); }

  bool update(const ImuSample& s, float dt) {
    if (state_ == State::Fault || !valid(s, dt)) {
      fault();
      return false;
    }

    const float forward = -s.ay;
    const float right = s.ax;
    const float gyroForward = -s.gy;
    const float gyroRight = s.gx;
    const float roll = std::atan2(right, s.az) * 57.2957795f;
    const float pitch = std::atan2(forward, std::sqrt(right * right + s.az * s.az)) * 57.2957795f;

    if (state_ == State::Calibrating) {
      const float magnitude = std::sqrt(s.ax * s.ax + s.ay * s.ay + s.az * s.az);
      if (magnitude < 0.85f || magnitude > 1.15f || s.az < 0.5f ||
          std::fabs(s.gx) > 5.0f || std::fabs(s.gy) > 5.0f || std::fabs(s.gz) > 5.0f) {
        fault();
        return false;
      }
      minRoll_ = std::fmin(minRoll_, roll);
      maxRoll_ = std::fmax(maxRoll_, roll);
      minPitch_ = std::fmin(minPitch_, pitch);
      maxPitch_ = std::fmax(maxPitch_, pitch);
      if (maxRoll_ - minRoll_ > 2.0f || maxPitch_ - minPitch_ > 2.0f) {
        fault();
        return false;
      }
      sumRoll_ += roll;
      sumPitch_ += pitch;
      sumGyroForward_ += gyroForward;
      sumGyroRight_ += gyroRight;
      if (++count_ == calibrationSamples) {
        rollReference_ = roll_ = sumRoll_ / count_;
        pitchReference_ = pitch_ = sumPitch_ / count_;
        gyroForwardBias_ = sumGyroForward_ / count_;
        gyroRightBias_ = sumGyroRight_ / count_;
        state_ = State::Ready;
      }
      return true;
    }

    const float alpha = std::exp(-dt / 0.78f);
    roll_ = alpha * (roll_ + (gyroForward - gyroForwardBias_) * dt) + (1.0f - alpha) * roll;
    pitch_ = alpha * (pitch_ - (gyroRight - gyroRightBias_) * dt) + (1.0f - alpha) * pitch;
    if (!std::isfinite(roll_) || !std::isfinite(pitch_)) {
      fault();
      return false;
    }
    return true;
  }

private:
  State state_ = State::Fault;
  unsigned int count_ = 0;
  float sumRoll_ = 0.0f, sumPitch_ = 0.0f;
  float sumGyroForward_ = 0.0f, sumGyroRight_ = 0.0f;
  float minRoll_ = 0.0f, maxRoll_ = 0.0f, minPitch_ = 0.0f, maxPitch_ = 0.0f;
  float roll_ = 0.0f, pitch_ = 0.0f;
  float rollReference_ = 0.0f, pitchReference_ = 0.0f;
  float gyroForwardBias_ = 0.0f, gyroRightBias_ = 0.0f;

  static bool valid(const ImuSample& s, float dt) {
    if (!std::isfinite(s.ax) || !std::isfinite(s.ay) || !std::isfinite(s.az) ||
        !std::isfinite(s.gx) || !std::isfinite(s.gy) || !std::isfinite(s.gz) ||
        !std::isfinite(dt) || dt <= 0.0f || dt > 0.1f) return false;
    const float magnitude = std::sqrt(s.ax * s.ax + s.ay * s.ay + s.az * s.az);
    return magnitude >= 0.1f && magnitude <= 4.0f &&
           std::fabs(s.gx) <= 1000.0f && std::fabs(s.gy) <= 1000.0f && std::fabs(s.gz) <= 1000.0f;
  }
};

}

#endif
