#ifndef RCDCC_PROTOTYPE_MODEL_SETTINGS_H
#define RCDCC_PROTOTYPE_MODEL_SETTINGS_H

#include "InversionSettings.h"

namespace prototype {

// Speed, decay and amount are stored as hundredths.
struct Model {
  int feel = 75;  // Auto slider position, or -1 for Custom.
  unsigned int speed = 760;
  unsigned int decay = 21;
  unsigned int amount = 280;
  unsigned int range = 45;    // Most a servo moves from ride height, in degrees.
  unsigned int balance = 50;  // Above 50 gives the rear more range, below 50 the front.
};

inline bool validModel(const Model& model) {
  return model.feel >= -1 && model.feel <= 100 &&
         model.speed >= 50 && model.speed <= 1500 &&
         model.decay >= 5 && model.decay <= 95 &&
         model.amount >= 10 && model.amount <= 400 &&
         model.range <= 45 && model.balance <= 100;
}

inline uint64_t packModel(const Model& model) {
  return static_cast<uint64_t>(model.feel + 1) |
         static_cast<uint64_t>(model.speed) << 7 |
         static_cast<uint64_t>(model.decay) << 18 |
         static_cast<uint64_t>(model.amount) << 25 |
         static_cast<uint64_t>(model.range) << 34 |
         static_cast<uint64_t>(model.balance) << 40;
}

template <typename Storage>
class ModelSettings {
public:
  explicit ModelSettings(Storage& storage) : storage_(storage) {}

  bool load() {
    uint64_t value = 0;
    const SettingsRead result = storage_.loadModel(value);
    if (result == SettingsRead::Missing) value = packModel(Model());
    Model model;
    model.feel = static_cast<int>(value & 0x7f) - 1;
    model.speed = (value >> 7) & 0x7ff;
    model.decay = (value >> 18) & 0x7f;
    model.amount = (value >> 25) & 0x1ff;
    model.range = (value >> 34) & 0x3f;
    model.balance = (value >> 40) & 0x7f;
    ready_ = result != SettingsRead::Error && (value >> 47) == 0 && validModel(model);
    if (ready_) saved_ = model;
    return ready_;
  }

  bool save(const Model& model) {
    if (!ready_ || !validModel(model)) return false;
    if (matches(model)) return true;
    if (!storage_.saveModel(packModel(model))) {
      ready_ = false;
      return false;
    }
    saved_ = model;
    return true;
  }

  bool matches(const Model& model) const { return packModel(model) == packModel(saved_); }
  bool ready() const { return ready_; }
  const Model& saved() const { return saved_; }

private:
  Storage& storage_;
  Model saved_;
  bool ready_ = false;
};

}

#endif
