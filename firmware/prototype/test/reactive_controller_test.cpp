#include "../ReactiveController.h"

#include <cassert>
#include <cmath>
#include <initializer_list>
#include <limits>

using prototype::Model;
using prototype::ReactiveController;

static float angle(const ReactiveController& controller, int corner) {
  float result;
  assert(controller.angle(corner, result));
  return result;
}

static void advance(ReactiveController& controller, float front, float right, int count = 500) {
  for (int i = 0; i < count; ++i) {
    assert(controller.update(front, right, 0.01f));
    for (int corner = 0; corner < 4; ++corner) {
      assert(angle(controller, corner) >= 45.0f && angle(controller, corner) <= 135.0f);
    }
  }
}

// Largest front-left movement while tilted nose down.
static float peak(const Model& model, int count) {
  ReactiveController controller;
  assert(controller.setModel(model));
  float largest = 0.0f;
  for (int i = 0; i < count; ++i) {
    assert(controller.update(5.0f, 0.0f, 0.02f));
    largest = std::fmax(largest, angle(controller, 0) - 90.0f);
  }
  return largest;
}

static void testRideHeight() {
  const float lower[4] = {1.0f, -1.0f, -1.0f, 1.0f};
  ReactiveController level, raised, high, top;
  assert(raised.setRideHeight(75));
  assert(high.setRideHeight(75) && high.setTrim(0, 15));
  assert(top.setRideHeight(100));
  assert(!top.setRideHeight(101) && !top.setTrim(0, 16) && !top.setTrim(4, 0));

  assert(top.update(0.0f, 0.0f, 0.04f));
  assert(std::fabs(angle(top, 0) - (90.0f - 2.4f)) < 0.001f);

  for (ReactiveController* controller : {&level, &raised, &high, &top}) {
    for (int i = 0; i < 1500; ++i) assert(controller->update(8.0f, 3.0f, 0.01f));
  }
  for (int corner = 0; corner < 4; ++corner) {
    const float wave = angle(level, corner) - 90.0f;
    // Full motion up to 45 degrees of lift.
    assert(std::fabs(angle(raised, corner) - (90.0f - lower[corner] * 45.0f + wave)) < 0.01f);
    // One trimmed corner at 60 degrees shrinks all four by the same amount.
    const float lift = corner == 0 ? 60.0f : 45.0f;
    assert(std::fabs(angle(high, corner) - (90.0f - lower[corner] * lift + wave * 30.0f / 45.0f)) < 0.01f);
    // No motion at the limit.
    assert(std::fabs(angle(top, corner) - (90.0f - lower[corner] * 90.0f)) < 0.01f);
  }

  float output = 0.0f;
  assert(top.testAngle(0, false, output) && output == 0.0f);
  assert(top.testAngle(0, true, output) && output == 30.0f);
  assert(top.setInverted(0, true));
  assert(std::fabs(angle(top, 0) - 180.0f) < 0.01f);
}

static void testModel() {
  // A held tilt settles at (tilt - noise guard) x motion amount, the same both ways.
  ReactiveController front, side;
  advance(front, 5.0f, 0.0f, 1500);
  advance(side, 0.0f, 5.0f, 1500);
  assert(std::fabs(angle(front, 0) - (90.0f + 4.7f * 2.8f)) < 0.01f);
  assert(std::fabs((angle(front, 0) - 90.0f) - (90.0f - angle(side, 0))) < 0.001f);

  // Tilts below the noise guard are ignored.
  ReactiveController quiet;
  advance(quiet, 0.4f, -0.4f);
  for (int i = 0; i < 4; ++i) assert(angle(quiet, i) == 90.0f);

  // Range cuts motion off; balance gives one end more of it. No scaling below the cap.
  ReactiveController capped;
  Model limits;
  limits.range = 10;
  limits.balance = 75;
  assert(capped.setModel(limits));
  advance(capped, 2.0f, 0.0f, 1500);
  assert(std::fabs(angle(capped, 2) - (90.0f + 1.7f * 2.8f)) < 0.01f);
  advance(capped, 20.0f, 0.0f, 1500);
  assert(angle(capped, 0) == 95.0f);
  assert(angle(capped, 2) == 105.0f);

  Model slow, quick;
  slow.speed = 200;
  quick.speed = 950;
  assert(peak(quick, 10) > peak(slow, 10));

  Model bouncy, firm;
  bouncy.decay = 10;
  firm.decay = 55;
  assert(peak(bouncy, 200) > peak(firm, 200));

  ReactiveController controller;
  Model invalid;
  invalid.speed = 1501;
  assert(!controller.setModel(invalid));
  assert(controller.getModel().speed == Model().speed);
}

int main() {
  testRideHeight();
  testModel();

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

  advance(controller, 0.0f, 0.0f, 3000);
  // The noise guard leaves up to 0.3 degrees of tilt ignored around level.
  for (int i = 0; i < 4; ++i) assert(std::fabs(angle(controller, i) - 90.0f) < 2.0f);
}
