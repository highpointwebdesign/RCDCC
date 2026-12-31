#ifndef RCDCC_PROTOTYPE_PROTOCOL_H
#define RCDCC_PROTOTYPE_PROTOCOL_H

#include <ArduinoJson.h>
#include <cstring>

namespace prototype {

enum class CommandType { Calibrate, Arm, Disarm, Invert, Drive, SaveDrive, Test };

struct Command {
  unsigned int id = 0xffffffffU;
  CommandType type = CommandType::Disarm;
  unsigned int corner = 0;
  unsigned int value = 0;
  bool flag = false;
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
  } else if (std::strcmp(name, "drive") == 0 || std::strcmp(name, "save_drive") == 0) {
    if (!doc["value"].is<unsigned int>() || doc["value"].as<unsigned int>() > 100) return "invalid_drive";
    command.type = std::strcmp(name, "drive") == 0 ? CommandType::Drive : CommandType::SaveDrive;
    command.value = doc["value"].as<unsigned int>();
  } else if (std::strcmp(name, "test") == 0) {
    if (!doc["corner"].is<unsigned int>() || doc["corner"].as<unsigned int>() >= 4) return "invalid_test";
    const char* direction = doc["direction"].as<const char*>();
    if (!direction || (std::strcmp(direction, "lower") != 0 && std::strcmp(direction, "raise") != 0)) {
      return "invalid_test";
    }
    command.type = CommandType::Test;
    command.corner = doc["corner"].as<unsigned int>();
    command.flag = std::strcmp(direction, "lower") == 0;
  } else return "unknown_command";
  return nullptr;
}

}

#endif
