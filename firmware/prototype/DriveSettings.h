#ifndef RCDCC_PROTOTYPE_DRIVE_SETTINGS_H
#define RCDCC_PROTOTYPE_DRIVE_SETTINGS_H

#include "InversionSettings.h"

namespace prototype {

template <typename Storage>
class DriveSettings {
public:
  explicit DriveSettings(Storage& storage) : storage_(storage) {}

  bool load() {
    uint8_t value = 0;
    const SettingsRead result = storage_.loadDrive(value);
    ready_ = result == SettingsRead::Missing ||
             (result == SettingsRead::Ok && value <= 100);
    if (ready_) {
      saved_ = result == SettingsRead::Ok ? value : -1;
    }
    return ready_;
  }

  bool save(unsigned int value) {
    if (!ready_ || value > 100) return false;
    if (saved_ == static_cast<int>(value)) return true;
    if (!storage_.saveDrive(static_cast<uint8_t>(value))) {
      ready_ = false;
      return false;
    }
    saved_ = static_cast<int>(value);
    return true;
  }

  bool ready() const { return ready_; }
  int saved() const { return saved_; }

private:
  Storage& storage_;
  int saved_ = -1;
  bool ready_ = false;
};

}

#endif
