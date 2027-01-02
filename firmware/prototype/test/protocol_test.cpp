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
  assert(parseCommand("{\"id\":10,\"command\":\"drive\",\"feel\":-1,\"speed\":890,\"decay\":22,\"amount\":280,\"range\":30,\"balance\":60}", command) == nullptr);
  assert(command.type == CommandType::Drive && command.model.feel == -1 && command.model.speed == 890);
  assert(command.model.decay == 22 && command.model.amount == 280);
  assert(command.model.range == 30 && command.model.balance == 60);
  assert(std::strcmp(parseCommand("{\"id\":10,\"command\":\"drive\",\"feel\":101,\"speed\":890,\"decay\":22,\"amount\":280,\"range\":30,\"balance\":60}", command), "invalid_drive") == 0);
  assert(std::strcmp(parseCommand("{\"id\":10,\"command\":\"drive\",\"feel\":-1,\"speed\":890,\"decay\":4,\"amount\":280,\"range\":30,\"balance\":60}", command), "invalid_drive") == 0);
  assert(std::strcmp(parseCommand("{\"id\":10,\"command\":\"drive\",\"feel\":-1,\"speed\":890,\"decay\":22,\"amount\":280,\"range\":46,\"balance\":60}", command), "invalid_drive") == 0);
  assert(std::strcmp(parseCommand("{\"id\":10,\"command\":\"drive\",\"speed\":890}", command), "invalid_drive") == 0);
  assert(parseCommand("{\"id\":11,\"command\":\"save_drive\"}", command) == nullptr);
  assert(command.type == CommandType::SaveDrive);
  assert(parseCommand("{\"id\":12,\"command\":\"height\",\"value\":100}", command) == nullptr);
  assert(command.type == CommandType::Height && command.value == 100);
  assert(parseCommand("{\"id\":13,\"command\":\"trim\",\"corner\":1,\"value\":-15}", command) == nullptr);
  assert(command.type == CommandType::Trim && command.corner == 1 && command.trim == -15);
  assert(parseCommand("{\"id\":14,\"command\":\"save_ride\"}", command) == nullptr);
  assert(command.type == CommandType::SaveRide);
  assert(std::strcmp(parseCommand("{\"id\":1,\"command\":\"height\",\"value\":101}", command), "invalid_height") == 0);
  assert(std::strcmp(parseCommand("{\"id\":1,\"command\":\"trim\",\"corner\":0,\"value\":16}", command), "invalid_trim") == 0);
  assert(std::strcmp(parseCommand("{\"command\":\"arm\"}", command), "invalid_id") == 0);
  assert(std::strcmp(parseCommand("{\"id\":4294967295,\"command\":\"arm\"}", command), "invalid_id") == 0);
  assert(std::strcmp(parseCommand("{", command), "invalid_json") == 0);
  assert(std::strcmp(parseCommand("{\"id\":1,\"command\":\"invert\",\"corner\":4,\"value\":true}", command), "invalid_invert") == 0);
  assert(std::strcmp(parseCommand("{\"id\":1,\"command\":\"invert\",\"corner\":0,\"value\":1}", command), "invalid_invert") == 0);
  assert(std::strcmp(parseCommand("{\"id\":1,\"command\":\"test\",\"corner\":0,\"direction\":\"up\"}", command), "invalid_test") == 0);
  assert(std::strcmp(parseCommand("{\"id\":1,\"command\":\"unknown\"}", command), "unknown_command") == 0);

  JsonDocument status;
  status["sensor"] = "ready";
  status["armed"] = true;
  status["testing"] = false;
  status["storage"] = "ready";
  JsonArray model = status["model"].to<JsonArray>();
  for (int value : {100, 1500, 95, 400, 45, 100}) model.add(value);
  status["modelSaved"] = false;
  JsonArray inverted = status["inverted"].to<JsonArray>();
  for (int i = 0; i < 4; ++i) inverted.add(false);
  status["front"] = -1000.1f;
  status["right"] = -1000.1f;
  status["id"] = 2147483647;
  status["result"] = "invalid_command";
  JsonArray angles = status["angles"].to<JsonArray>();
  for (int i = 0; i < 4; ++i) angles.add(134.9f);
  status["ride"] = 100;
  JsonArray trim = status["trim"].to<JsonArray>();
  for (int i = 0; i < 4; ++i) trim.add(-15);
  status["rideSaved"] = false;
  assert(measureJson(status) <= 509);
}
