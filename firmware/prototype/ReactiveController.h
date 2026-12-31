#ifndef RCDCC_PROTOTYPE_REACTIVE_CONTROLLER_H
#define RCDCC_PROTOTYPE_REACTIVE_CONTROLLER_H

#include <cmath>
#include <cstddef>

namespace prototype {

class ReactiveController {
public:
  static constexpr float centerDegrees = 90.0f;
  static constexpr float travelDegrees = 45.0f;

  void reset() {
    frontPosition = 0.0f;
    frontVelocity = 0.0f;
    rightPosition = 0.0f;
    rightVelocity = 0.0f;
  }

  void setDriveMode(unsigned int value) {
    driveMode = value > 100 ? 100 : value;
  }

  unsigned int getDriveMode() const { return driveMode; }

  bool setInverted(std::size_t corner, bool inverted) {
    if (corner >= 4) return false;
    reversed[corner] = inverted;
    return true;
  }

  bool update(float frontDown, float rightDown, float dt) {
    if (!std::isfinite(frontDown) || !std::isfinite(rightDown) ||
        !std::isfinite(dt) || dt <= 0.0f || dt > 0.1f) {
      return false;
    }

    const float t = static_cast<float>(driveMode) / 100.0f;
    const float omega = 2.0f + 7.5f * t;
    const float damping = 0.55f - 0.45f * t;
    const float gain = 0.8f + 2.6f * t;

    const float frontT = std::fmin(1.0f, t * (95.0f / 75.0f));
    const float frontOmega = 2.0f + 7.5f * frontT;
    const float frontDamping = 0.55f - 0.45f * frontT;
    const float frontGain = 0.8f + 2.6f * frontT;

    step(frontDown * frontGain, frontOmega, frontDamping, dt, frontPosition, frontVelocity);
    step(rightDown * gain, omega, damping, dt, rightPosition, rightVelocity);
    return true;
  }

  bool angle(std::size_t corner, float& output) const {
    if (corner >= 4) return false;
    const float movement[4] = {
      frontPosition - rightPosition,
      -(frontPosition + rightPosition),
      frontPosition + rightPosition,
      -frontPosition + rightPosition
    };
    const float direction = reversed[corner] ? -1.0f : 1.0f;
    output = centerDegrees + clamp(movement[corner] * direction, -travelDegrees, travelDegrees);
    return true;
  }

  bool testAngle(std::size_t corner, bool lower, float& output) const {
    if (corner >= 4) return false;
    const float lowerDirection[4] = {1.0f, -1.0f, -1.0f, 1.0f};
    const float direction = reversed[corner] ? -lowerDirection[corner] : lowerDirection[corner];
    output = centerDegrees + (lower ? direction : -direction) * 30.0f;
    return true;
  }

private:
  unsigned int driveMode = 50;
  bool reversed[4] = {false, false, false, false};
  float frontPosition = 0.0f;
  float frontVelocity = 0.0f;
  float rightPosition = 0.0f;
  float rightVelocity = 0.0f;

  static float clamp(float value, float low, float high) {
    return std::fmax(low, std::fmin(high, value));
  }

  static void step(float target, float omega, float damping, float dt,
                   float& position, float& velocity) {
    target = clamp(target, -travelDegrees, travelDegrees);
    const float acceleration = omega * omega * (target - position) - 2.0f * damping * omega * velocity;
    velocity += acceleration * dt;
    position += velocity * dt;
  }
};

}

#endif
