#ifndef RCDCC_PROTOTYPE_BENCH_CONTROL_H
#define RCDCC_PROTOTYPE_BENCH_CONTROL_H

#include "ImuTracker.h"
#include "ReactiveController.h"

namespace prototype {

enum class StatusLed { Slow, Fast, Steady };

class BenchControl {
public:
  void calibrate() {
    disarm();
    imu_.calibrate();
  }

  void sensorFault() {
    disarm();
    imu_.fault();
  }

  bool sample(const ImuSample& sample, float dt, uint32_t now) {
    if (!imu_.update(sample, dt)) {
      sensorFault();
      return false;
    }
    if (armed_ && !controller_.update(imu_.frontDown(), imu_.rightDown(), dt)) {
      sensorFault();
      return false;
    }
    if (testing_ && now - testStarted_ >= 1500) testing_ = false;
    return true;
  }

  bool arm() {
    if (imu_.state() != ImuTracker::State::Ready) return false;
    controller_.reset();
    testing_ = false;
    armed_ = true;
    return true;
  }

  void disarm() {
    armed_ = false;
    testing_ = false;
    controller_.reset();
  }

  bool invert(unsigned int corner, bool value) {
    if (armed_) return false;
    return controller_.setInverted(corner, value);
  }

  bool drive(unsigned int value) {
    if (value > 100) return false;
    controller_.setDriveMode(value);
    return true;
  }

  bool test(unsigned int corner, bool lower, uint32_t now) {
    if (!armed_ || !controller_.testAngle(corner, lower, testAngle_)) return false;
    testCorner_ = corner;
    testStarted_ = now;
    testing_ = true;
    return true;
  }

  bool output(unsigned int corner, float& angle) const {
    if (!armed_ || corner >= 4) return false;
    if (testing_) {
      angle = corner == testCorner_ ? testAngle_ : ReactiveController::centerDegrees;
      return true;
    }
    return controller_.angle(corner, angle);
  }

  bool armed() const { return armed_; }
  bool testing() const { return testing_; }
  unsigned int driveMode() const { return controller_.getDriveMode(); }
  const ImuTracker& imu() const { return imu_; }
  StatusLed statusLed() const {
    if (imu_.state() == ImuTracker::State::Fault) return StatusLed::Fast;
    if (imu_.state() != ImuTracker::State::Ready || !armed_ || testing_) return StatusLed::Slow;
    return StatusLed::Steady;
  }

private:
  ImuTracker imu_;
  ReactiveController controller_;
  bool armed_ = false, testing_ = false;
  unsigned int testCorner_ = 0;
  uint32_t testStarted_ = 0;
  float testAngle_ = 90.0f;
};

}

#endif
