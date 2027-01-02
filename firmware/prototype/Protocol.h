#ifndef RCDCC_PROTOTYPE_PROTOCOL_H
#define RCDCC_PROTOTYPE_PROTOCOL_H

#include <ArduinoJson.h>
#include <cstring>

#include "ModelSettings.h"

namespace prototype {

enum class CommandType { Calibrate, Arm, Disarm, Invert, Drive, SaveDrive, Test, Height, Trim, SaveRide };

struct Command {
  unsigned int id = 0xffffffffU;
  CommandType type = CommandType::Disarm;
  unsigned int corner = 0;
  unsigned int value = 0;
  bool flag = false;
  int trim = 0;
  Model model;
};

inline const char* parseCommand(const char* payload, Command& command) {
  JsonDocument doc;
  if (deserializeJson(doc, payload)) return "invalid_json";
  if (!doc["id"].is<unsigned int>() || doc["id"].as<unsigned int>() > 2147483647U) return "invalid_id";
  command.id = doc["id"].as<unsigned int>();
  const char* name = doc["command"].as<const char*>();
  if (!name) return "invalid_command";

  if (std::strcmp(name, "calibrate") == 0) command.type = CommandType::Calibrate;
  else if (std::strcmp(name, "arm") == 0) command.type = CommandType::Arm;
  else if (std::strcmp(name, "disarm") == 0) command.type = CommandType::Disarm;
  else if (std::strcmp(name, "invert") == 0) {
    if (!doc["corner"].is<unsigned int>() || doc["corner"].as<unsigned int>() >= 4 ||
        !doc["value"].is<bool>()) return "invalid_invert";
    command.type = CommandType::Invert;
    command.corner = doc["corner"].as<unsigned int>();
    command.flag = doc["value"].as<bool>();
  } else if (std::strcmp(name, "drive") == 0) {
    if (!doc["feel"].is<int>() || !doc["speed"].is<unsigned int>() || !doc["decay"].is<unsigned int>() ||
        !doc["amount"].is<unsigned int>() || !doc["range"].is<unsigned int>() ||
        !doc["balance"].is<unsigned int>()) return "invalid_drive";
    command.type = CommandType::Drive;
    command.model.feel = doc["feel"].as<int>();
    command.model.speed = doc["speed"].as<unsigned int>();
    command.model.decay = doc["decay"].as<unsigned int>();
    command.model.amount = doc["amount"].as<unsigned int>();
    command.model.range = doc["range"].as<unsigned int>();
    command.model.balance = doc["balance"].as<unsigned int>();
    if (!validModel(command.model)) return "invalid_drive";
  } else if (std::strcmp(name, "save_drive") == 0) {
    command.type = CommandType::SaveDrive;
  } else if (std::strcmp(name, "test") == 0) {
    if (!doc["corner"].is<unsigned int>() || doc["corner"].as<unsigned int>() >= 4) return "invalid_test";
    const char* direction = doc["direction"].as<const char*>();
    if (!direction || (std::strcmp(direction, "lower") != 0 && std::strcmp(direction, "raise") != 0)) {
      return "invalid_test";
    }
    command.type = CommandType::Test;
    command.corner = doc["corner"].as<unsigned int>();
    command.flag = std::strcmp(direction, "lower") == 0;
  } else if (std::strcmp(name, "height") == 0) {
    if (!doc["value"].is<unsigned int>() || doc["value"].as<unsigned int>() > 100) return "invalid_height";
    command.type = CommandType::Height;
    command.value = doc["value"].as<unsigned int>();
  } else if (std::strcmp(name, "trim") == 0) {
    if (!doc["corner"].is<unsigned int>() || doc["corner"].as<unsigned int>() >= 4 ||
        !doc["value"].is<int>() || doc["value"].as<int>() < -15 || doc["value"].as<int>() > 15) {
      return "invalid_trim";
    }
    command.type = CommandType::Trim;
    command.corner = doc["corner"].as<unsigned int>();
    command.trim = doc["value"].as<int>();
  } else if (std::strcmp(name, "save_ride") == 0) command.type = CommandType::SaveRide;
  else return "unknown_command";
  return nullptr;
}

}

#endif
