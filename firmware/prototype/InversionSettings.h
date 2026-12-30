#ifndef RCDCC_PROTOTYPE_INVERSION_SETTINGS_H
#define RCDCC_PROTOTYPE_INVERSION_SETTINGS_H

#include <cstdint>

namespace prototype {

enum class SettingsRead { Ok, Missing, Error };

template <typename Storage>
class InversionSettings {
public:
  explicit InversionSettings(Storage& storage) : storage_(storage) {}

  bool load() {
    uint8_t value = 0;
    const SettingsRead result = storage_.load(value);
    if (result == SettingsRead::Missing) value = 0;
    ready_ = result != SettingsRead::Error && value <= 0x0f;
    if (ready_) mask_ = value;
    return ready_;
  }

  bool set(unsigned int corner, bool inverted) {
    if (!ready_ || corner >= 4) return false;
    const uint8_t bit = static_cast<uint8_t>(1U << corner);
    const uint8_t value = inverted ? mask_ | bit : mask_ & ~bit;
    if (value == mask_) return true;
    if (!storage_.save(value)) {
      ready_ = false;
      return false;
    }
    mask_ = value;
    return true;
  }

  bool ready() const { return ready_; }
  bool inverted(unsigned int corner) const {
    return corner < 4 && (mask_ & (1U << corner)) != 0;
  }

private:
  Storage& storage_;
  uint8_t mask_ = 0;
  bool ready_ = false;
};

}

#endif
