#ifndef RCDCC_PROTOTYPE_RIDE_SETTINGS_H
#define RCDCC_PROTOTYPE_RIDE_SETTINGS_H

#include "InversionSettings.h"

namespace prototype {

struct Ride {
  unsigned int height = 50;
  int trim[4] = {0, 0, 0, 0};
};

// Height and trims are stored as one value: 7 bits of height, then 5 bits per trim.
inline uint32_t packRide(const Ride& ride) {
  uint32_t value = ride.height;
  for (unsigned int i = 0; i < 4; ++i) {
    value |= static_cast<uint32_t>(ride.trim[i] + 15) << (7 + i * 5);
  }
  return value;
}

template <typename Storage>
class RideSettings {
public:
  explicit RideSettings(Storage& storage) : storage_(storage) {}

  bool load() {
    uint32_t value = 0;
    const SettingsRead result = storage_.loadRide(value);
    if (result == SettingsRead::Missing) value = packRide(Ride());
    Ride ride;
    ride.height = value & 0x7f;
    ready_ = result != SettingsRead::Error && ride.height <= 100 && (value >> 27) == 0;
    for (unsigned int i = 0; i < 4; ++i) {
      ride.trim[i] = static_cast<int>((value >> (7 + i * 5)) & 0x1f) - 15;
      if (ride.trim[i] > 15) ready_ = false;
    }
    if (ready_) {
      saved_ = ride;
    }
    return ready_;
  }

  bool save(const Ride& ride) {
    if (!ready_ || ride.height > 100) return false;
    for (int trim : ride.trim) {
      if (trim < -15 || trim > 15) return false;
    }
    if (matches(ride)) return true;
    if (!storage_.saveRide(packRide(ride))) {
      ready_ = false;
      return false;
    }
    saved_ = ride;
    return true;
  }

  bool matches(const Ride& ride) const { return packRide(ride) == packRide(saved_); }
  bool ready() const { return ready_; }
  const Ride& saved() const { return saved_; }

private:
  Storage& storage_;
  Ride saved_;
  bool ready_ = false;
};

}

#endif
