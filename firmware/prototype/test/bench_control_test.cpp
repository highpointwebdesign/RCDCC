#include "../BenchControl.h"
#include "../InversionSettings.h"
#include "../ModelSettings.h"
#include "../RideSettings.h"

#include <cassert>
#include <cmath>
#include <limits>

using prototype::BenchControl;
using prototype::ImuSample;
using prototype::ImuTracker;
using prototype::StatusLed;

struct FakeStorage {
  prototype::SettingsRead result = prototype::SettingsRead::Missing;
  uint8_t value = 0;
  bool failWrite = false;
  int writes = 0;

  prototype::SettingsRead load(uint8_t& output) {
    output = value;
    return result;
  }
  bool save(uint8_t input) {
    ++writes;
    if (failWrite) return false;
    value = input;
    result = prototype::SettingsRead::Ok;
    return true;
  }
};

struct FakeModelStorage {
  prototype::SettingsRead result = prototype::SettingsRead::Missing;
  uint64_t value = 0;
  bool failWrite = false;
  int writes = 0;

  prototype::SettingsRead loadModel(uint64_t& output) {
    output = value;
    return result;
  }
  bool saveModel(uint64_t input) {
    ++writes;
    if (failWrite) return false;
    value = input;
    result = prototype::SettingsRead::Ok;
    return true;
  }
};

static void testModelStorage() {
  FakeModelStorage storage;
  prototype::ModelSettings<FakeModelStorage> settings(storage);
  assert(settings.load() && settings.saved().feel == 75);
  prototype::Model model;
  model.feel = -1;
  model.speed = 1500;
  model.decay = 95;
  model.amount = 400;
  model.range = 45;
  model.balance = 100;
  assert(settings.save(model) && settings.matches(model));
  assert(settings.save(model) && storage.writes == 1);

  prototype::ModelSettings<FakeModelStorage> restarted(storage);
  assert(restarted.load() && restarted.matches(model));

  model.speed = 1501;
  assert(!restarted.save(model) && restarted.ready());
  model.speed = 900;
  storage.failWrite = true;
  assert(!restarted.save(model) && !restarted.ready());

  storage.value = 0;
  prototype::ModelSettings<FakeModelStorage> corrupt(storage);
  assert(!corrupt.load());
}

static void testInversionStorage() {
  FakeStorage storage;
  prototype::InversionSettings<FakeStorage> settings(storage);
  assert(settings.load());
  for (unsigned int i = 0; i < 4; ++i) {
    assert(!settings.inverted(i));
    assert(settings.set(i, true));
  }
  assert(storage.value == 15);
  assert(settings.set(0, true));
  assert(storage.writes == 4);
  assert(!settings.set(4, true));

  prototype::InversionSettings<FakeStorage> restarted(storage);
  assert(restarted.load());
  for (unsigned int i = 0; i < 4; ++i) assert(restarted.inverted(i));
  assert(restarted.set(2, false));
  prototype::InversionSettings<FakeStorage> changed(storage);
  assert(changed.load());
  assert(changed.inverted(0) && changed.inverted(1) && !changed.inverted(2) && changed.inverted(3));

  storage.failWrite = true;
  assert(!changed.set(0, false));
  assert(!changed.ready());
  assert(!changed.set(1, false));
  storage.result = prototype::SettingsRead::Error;
  prototype::InversionSettings<FakeStorage> failedRead(storage);
  assert(!failedRead.load());
  storage.result = prototype::SettingsRead::Ok;
  storage.value = 16;
  prototype::InversionSettings<FakeStorage> corrupt(storage);
  assert(!corrupt.load());
}

struct FakeRideStorage {
  prototype::SettingsRead result = prototype::SettingsRead::Missing;
  uint32_t value = 0;
  bool failWrite = false;
  int writes = 0;

  prototype::SettingsRead loadRide(uint32_t& output) {
    output = value;
    return result;
  }
  bool saveRide(uint32_t input) {
    ++writes;
    if (failWrite) return false;
    value = input;
    result = prototype::SettingsRead::Ok;
    return true;
  }
};

static void testRideStorage() {
  FakeRideStorage storage;
  prototype::RideSettings<FakeRideStorage> settings(storage);
  assert(settings.load() && settings.saved().height == 50);
  prototype::Ride ride;
  assert(settings.matches(ride));
  ride.height = 100;
  ride.trim[0] = -15;
  ride.trim[3] = 15;
  assert(settings.save(ride) && settings.save(ride) && storage.writes == 1);

  prototype::RideSettings<FakeRideStorage> restarted(storage);
  assert(restarted.load() && restarted.matches(ride));
  assert(restarted.saved().trim[0] == -15 && restarted.saved().trim[3] == 15);

  storage.failWrite = true;
  ride.height = 0;
  assert(!restarted.save(ride) && !restarted.ready());
  storage.value = 101;
  assert(!restarted.load());
  storage.result = prototype::SettingsRead::Error;
  assert(!restarted.load());
}

static void calibrate(BenchControl& control) {
  control.calibrate();
  assert(control.statusLed() == StatusLed::Slow);
  const ImuSample level = {0, 0, 1, 0, 0, 0};
  for (unsigned int i = 0; i < ImuTracker::calibrationSamples; ++i) {
    assert(control.sample(level, 0.04f, i * 40));
  }
  assert(control.imu().state() == ImuTracker::State::Ready);
  assert(control.statusLed() == StatusLed::Slow);
}

static float output(const BenchControl& control, unsigned int corner) {
  float angle;
  assert(control.output(corner, angle));
  return angle;
}

int main() {
  testInversionStorage();
  testModelStorage();
  testRideStorage();
  BenchControl control;
  float angle = 0;
  assert(!control.arm());
  assert(!control.output(0, angle));
  assert(!control.test(0, true, 0));
  calibrate(control);
  assert(control.arm());
  assert(control.statusLed() == StatusLed::Steady);
  assert(!control.invert(0, true));

  const ImuSample frontDown = {0, 0.173648f, 0.984808f, 0, 0, 0};
  for (unsigned int i = 0; i < 250; ++i) assert(control.sample(frontDown, 0.04f, 2000 + i * 40));
  assert(control.imu().frontDown() > 9.0f);
  assert(output(control, 0) > 90.0f);
  assert(output(control, 1) < 90.0f);
  assert(output(control, 2) > 90.0f);
  assert(output(control, 3) < 90.0f);

  assert(control.test(0, true, 12000));
  assert(control.statusLed() == StatusLed::Slow);
  assert(output(control, 0) == 120.0f);
  for (unsigned int i = 1; i < 4; ++i) assert(output(control, i) == 90.0f);
  assert(control.test(1, true, 12000));
  assert(output(control, 1) == 60.0f);
  assert(control.test(2, true, 12000));
  assert(output(control, 2) == 60.0f);
  assert(control.test(3, true, 12000));
  assert(output(control, 3) == 120.0f);
  assert(control.test(0, false, 12000));
  assert(output(control, 0) == 60.0f);
  assert(control.test(1, false, 12000));
  assert(output(control, 1) == 120.0f);
  assert(control.test(2, false, 12000));
  assert(output(control, 2) == 120.0f);
  assert(control.test(3, false, 12000));
  assert(output(control, 3) == 60.0f);
  assert(control.sample(frontDown, 0.04f, 13499));
  assert(control.testing());
  assert(control.sample(frontDown, 0.04f, 13500));
  assert(!control.testing());
  assert(control.statusLed() == StatusLed::Steady);

  control.disarm();
  assert(control.statusLed() == StatusLed::Slow);
  assert(control.invert(0, true));
  assert(!control.invert(4, true));
  prototype::Model custom;
  custom.feel = -1;
  custom.speed = 900;
  assert(control.model(custom) && control.model().speed == 900);
  custom.amount = 401;
  assert(!control.model(custom) && control.model().amount == 280);
  assert(control.arm());
  assert(control.test(0, true, 0xfffffff0U));
  assert(output(control, 0) == 60.0f);
  assert(control.test(0, false, 0xfffffff0U));
  assert(output(control, 0) == 120.0f);
  assert(control.sample(frontDown, 0.04f, 20));
  assert(control.testing());
  assert(control.sample(frontDown, 0.04f, 1500));
  assert(!control.testing());

  const ImuSample missing = {0, 0, 0, 0, 0, 0};
  assert(!control.sample(missing, 0.04f, 1540));
  assert(!control.armed());
  assert(control.imu().state() == ImuTracker::State::Fault);
  assert(control.statusLed() == StatusLed::Fast);
  assert(!control.arm());
  assert(!control.output(0, angle));

  control.calibrate();
  const ImuSample moving = {0, 0, 1, 6, 0, 0};
  assert(!control.sample(moving, 0.04f, 0));
  assert(control.imu().state() == ImuTracker::State::Fault);

  calibrate(control);
  assert(control.arm());
  const ImuSample rightDown = {-0.173648f, 0, 0.984808f, 0, 0, 0};
  for (unsigned int i = 0; i < 250; ++i) assert(control.sample(rightDown, 0.04f, i * 40));
  assert(control.imu().rightDown() > 9.0f);
  assert(output(control, 0) > 90.0f);
  assert(output(control, 1) < 90.0f);
  assert(output(control, 2) > 90.0f);
  assert(output(control, 3) > 90.0f);
  control.disarm();
  assert(!control.output(0, angle));

  calibrate(control);
  assert(control.arm());
  const ImuSample invalid = {0, 0, 1, std::numeric_limits<float>::quiet_NaN(), 0, 0};
  assert(!control.sample(invalid, 0.04f, 0));
  assert(!control.armed());

  calibrate(control);
  assert(control.arm());
  // A forward push while level reads the same way as braking: front down.
  const ImuSample braking = {0, 0.2f, 1, 0, 0, 0};
  assert(control.sample(braking, 0.02f, 0));
  assert(control.imu().frontDown() > 11.0f);
  assert(!control.sample(braking, 0.101f, 101));
  assert(!control.armed());

  calibrate(control);
  assert(control.arm());
  const ImuSample cornering = {-0.2f, 0, 1, 0, 0, 0};
  assert(control.sample(cornering, 0.02f, 0));
  assert(control.imu().rightDown() > 11.0f);
}
