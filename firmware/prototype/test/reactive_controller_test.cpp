#include "../ReactiveController.h"

#include <cassert>
#include <cmath>
#include <limits>

using prototype::ReactiveController;

static void advance(ReactiveController& controller, float front, float right, int count = 500) {
  for (int i = 0; i < count; ++i) {
    assert(controller.update(front, right, 0.01f));
    for (int corner = 0; corner < 4; ++corner) {
      float angle;
      assert(controller.angle(corner, angle));
      assert(angle >= 45.0f && angle <= 135.0f);
    }
  }
}

static float angle(const ReactiveController& controller, int corner) {
  float result;
  assert(controller.angle(corner, result));
  return result;
}

int main() {
  ReactiveController gentle, strong;
  gentle.setDriveMode(0);
  strong.setDriveMode(100);
  advance(gentle, 10.0f, 0.0f, 50);
  advance(strong, 10.0f, 0.0f, 50);
  assert(angle(gentle, 0) > 90.0f);
  assert(angle(strong, 0) > angle(gentle, 0));

  ReactiveController pitch, roll;
  pitch.setDriveMode(75);
  roll.setDriveMode(95);
  advance(pitch, 5.0f, 0.0f, 200);
  advance(roll, 0.0f, 5.0f, 200);
  assert(std::fabs((angle(pitch, 0) - 90.0f) -
                   (90.0f - angle(roll, 0))) < 0.001f);

  ReactiveController pitch79, pitch100, roll79, roll100;
  pitch79.setDriveMode(79);
  roll79.setDriveMode(79);
  pitch100.setDriveMode(100);
  roll100.setDriveMode(100);
  advance(pitch79, 5.0f, 0.0f, 50);
  advance(pitch100, 5.0f, 0.0f, 50);
  advance(roll79, 0.0f, 5.0f, 50);
  advance(roll100, 0.0f, 5.0f, 50);
  assert(std::fabs(angle(pitch79, 0) - angle(pitch100, 0)) < 0.001f);
  assert(std::fabs(angle(roll79, 0) - angle(roll100, 0)) > 0.1f);

  ReactiveController controller;
  for (int i = 0; i < 4; ++i) assert(angle(controller, i) == 90.0f);

  advance(controller, 10.0f, 0.0f);
  assert(angle(controller, 0) > 90.0f);
  assert(angle(controller, 1) < 90.0f);
  assert(angle(controller, 2) > 90.0f);
  assert(angle(controller, 3) < 90.0f);

  const float before = angle(controller, 0);
  assert(controller.setInverted(0, true));
  assert(std::fabs(angle(controller, 0) - (180.0f - before)) < 0.001f);
  assert(angle(controller, 1) < 90.0f);

  controller.reset();
  advance(controller, 0.0f, 10.0f);
  assert(angle(controller, 0) > 90.0f);
  assert(angle(controller, 1) < 90.0f);
  assert(angle(controller, 2) > 90.0f);
  assert(angle(controller, 3) > 90.0f);

  advance(controller, 1000.0f, 1000.0f);
  assert(angle(controller, 1) == 45.0f);
  assert(angle(controller, 2) == 135.0f);
  const float unchanged = angle(controller, 0);
  assert(!controller.update(std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.01f));
  assert(!controller.update(0.0f, 0.0f, 0.0f));
  assert(angle(controller, 0) == unchanged);
  float invalidAngle = 0.0f;
  assert(!controller.angle(4, invalidAngle));
  assert(!controller.setInverted(4, true));

  advance(controller, 0.0f, 0.0f, 1500);
  for (int i = 0; i < 4; ++i) assert(std::fabs(angle(controller, i) - 90.0f) < 0.01f);
}
