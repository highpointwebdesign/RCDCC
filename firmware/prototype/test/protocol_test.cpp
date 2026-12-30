#include "../Protocol.h"

#include <cassert>
#include <cstring>

using prototype::Command;
using prototype::CommandType;
using prototype::parseCommand;

int main() {
  Command command;
  assert(command.id == 0xffffffffU);
  assert(parseCommand("{\"id\":7,\"command\":\"arm\"}", command) == nullptr);
  assert(command.id == 7 && command.type == CommandType::Arm);
  assert(parseCommand("{\"id\":7,\"command\":\"disarm\"}", command) == nullptr);
  assert(command.type == CommandType::Disarm);
  assert(parseCommand("{\"id\":7,\"command\":\"calibrate\"}", command) == nullptr);
  assert(command.type == CommandType::Calibrate);
  assert(parseCommand("{\"id\":8,\"command\":\"invert\",\"corner\":2,\"value\":true}", command) == nullptr);
  assert(command.type == CommandType::Invert && command.corner == 2 && command.flag);
  assert(parseCommand("{\"id\":9,\"command\":\"test\",\"corner\":3,\"direction\":\"lower\"}", command) == nullptr);
  assert(command.type == CommandType::Test && command.corner == 3 && command.flag);
  assert(parseCommand("{\"id\":10,\"command\":\"drive\",\"value\":100}", command) == nullptr);
  assert(command.type == CommandType::Drive && command.value == 100);
  assert(std::strcmp(parseCommand("{\"command\":\"arm\"}", command), "invalid_id") == 0);
  assert(std::strcmp(parseCommand("{\"id\":4294967295,\"command\":\"arm\"}", command), "invalid_id") == 0);
  assert(std::strcmp(parseCommand("{", command), "invalid_json") == 0);
  assert(std::strcmp(parseCommand("{\"id\":1,\"command\":\"invert\",\"corner\":4,\"value\":true}", command), "invalid_invert") == 0);
  assert(std::strcmp(parseCommand("{\"id\":1,\"command\":\"invert\",\"corner\":0,\"value\":1}", command), "invalid_invert") == 0);
  assert(std::strcmp(parseCommand("{\"id\":1,\"command\":\"drive\",\"value\":101}", command), "invalid_drive") == 0);
  assert(std::strcmp(parseCommand("{\"id\":1,\"command\":\"test\",\"corner\":0,\"direction\":\"up\"}", command), "invalid_test") == 0);
  assert(std::strcmp(parseCommand("{\"id\":1,\"command\":\"unknown\"}", command), "unknown_command") == 0);
}
