#ifndef RCDCC_PROTOTYPE_REACTIVE_CONTROLLER_H
#define RCDCC_PROTOTYPE_REACTIVE_CONTROLLER_H

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "ModelSettings.h"

namespace prototype {

class ReactiveController {
public:
  static constexpr float centerDegrees = 90.0f;
  static constexpr float travelDegrees = 45.0f;
  static constexpr float limitDegrees = 90.0f;
  static constexpr float rideDegreesPerStep = 1.8f;
  static constexpr float glideDegreesPerSecond = 60.0f;
  static constexpr int trimLimit = 15;
  // Noise Guard and Noise Latch defaults from the original model, in degrees.
  static constexpr float deadband = 0.3f;
  static constexpr float hysteresis = 0.15f;

  void reset() {
    for (float& value : lift) value = 0.0f;
    front = Axis();
    right = Axis();
  }

  bool setModel(const Model& value) {
    if (!validModel(value)) return false;
    model = value;
    return true;
  }

  const Model& getModel() const { return model; }

  bool setRideHeight(unsigned int value) {
    if (value > 100) return false;
    rideHeight = value;
    return true;
  }

  unsigned int getRideHeight() const { return rideHeight; }

  bool setTrim(std::size_t corner, int degrees) {
    if (corner >= 4 || degrees < -trimLimit || degrees > trimLimit) return false;
    trims[corner] = degrees;
    return true;
  }

  int getTrim(std::size_t corner) const { return corner < 4 ? trims[corner] : 0; }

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

    step(frontDown, dt, front);
    step(rightDown, dt, right);

    const float glide = glideDegreesPerSecond * dt;
    for (std::size_t corner = 0; corner < 4; ++corner) {
      const float target = clamp(
          (static_cast<int>(rideHeight) - 50) * rideDegreesPerStep + trims[corner],
          -limitDegrees, limitDegrees);
      lift[corner] += clamp(target - lift[corner], -glide, glide);
    }
    return true;
  }

  bool angle(std::size_t corner, float& output) const {
    if (corner >= 4) return false;
    const float pitch = outputOf(front);
    const float roll = outputOf(right);
    const float movement[4] = {pitch - roll, -(pitch + roll), pitch + roll, -pitch + roll};
    const float direction = reversed[corner] ? -1.0f : 1.0f;
    const float limit = rangeLimit(corner);
    const float wave = clamp(movement[corner] * direction, -limit, limit);
    output = restAngle(corner) + wave * waveScale();
    return true;
  }

  // Servo position for this corner's ride height, without any motion.
  float restAngle(std::size_t corner) const {
    if (corner >= 4) return centerDegrees;
    return centerDegrees - lowerDirection(corner) * lift[corner];
  }

  bool testAngle(std::size_t corner, bool lower, float& output) const {
    if (corner >= 4) return false;
    const float move = (lower ? 30.0f : -30.0f) * lowerDirection(corner);
    output = clamp(restAngle(corner) + move, centerDegrees - limitDegrees, centerDegrees + limitDegrees);
    return true;
  }

private:
  struct Axis {
    bool engaged = false;
    float input = 0.0f;
    float setpoint = 0.0f;
    float position = 0.0f;
    float velocity = 0.0f;
  };

  Model model;
  Axis front;
  Axis right;
  bool reversed[4] = {false, false, false, false};
  unsigned int rideHeight = 50;
  int trims[4] = {0, 0, 0, 0};
  float lift[4] = {0.0f, 0.0f, 0.0f, 0.0f};

  float lowerDirection(std::size_t corner) const {
    const float directions[4] = {1.0f, -1.0f, -1.0f, 1.0f};
    return reversed[corner] ? -directions[corner] : directions[corner];
  }

  // Range and balance cut off motion at the ends; they do not scale it.
  float rangeLimit(std::size_t corner) const {
    const unsigned int share = corner < 2 ? 100 - model.balance : model.balance;
    return std::fmin(travelDegrees, model.range * share / 50.0f);
  }

  // All corners shrink together, based on the one closest to the limit.
  float waveScale() const {
    float farthest = 0.0f;
    for (float value : lift) farthest = std::fmax(farthest, std::fabs(value));
    return clamp(limitDegrees - farthest, 0.0f, travelDegrees) / travelDegrees;
  }

  static float clamp(float value, float low, float high) {
    return std::fmax(low, std::fmin(high, value));
  }

  // The original spring-damper, including its noise filter and reaction speed limit.
  void step(float angle, float dt, Axis& axis) const {
    const float size = std::fabs(angle);
    float gated = 0.0f;
    if (axis.engaged ? size > deadband : size >= deadband + hysteresis) {
      gated = std::copysign(std::fmax(0.0f, size - deadband), angle);
      axis.engaged = true;
    } else {
      axis.engaged = false;
    }

    // The original smoothed by 0.28 each 40 ms sample.
    axis.input += (1.0f - std::pow(0.72f, dt / 0.04f)) * (gated - axis.input);
    const float omega = model.speed / 100.0f;
    // Speed also sets how fast the input may change, as Auto did: 0.25 at 2.0 to 0.95 at 9.5.
    const float reaction = clamp(0.25f + (omega - 2.0f) * 0.7f / 7.5f, 0.1f, 1.0f);
    const float slew = reaction * 50.0f * dt;
    axis.setpoint += clamp(axis.input - axis.setpoint, -slew, slew);

    const float acceleration = omega * omega * (axis.setpoint - axis.position) -
        2.0f * (model.decay / 100.0f) * omega * axis.velocity;
    axis.velocity += acceleration * dt;
    axis.position += axis.velocity * dt;
  }

  float outputOf(const Axis& axis) const {
    return clamp(axis.position * (model.amount / 100.0f), -travelDegrees, travelDegrees);
  }
};

}

#endif
