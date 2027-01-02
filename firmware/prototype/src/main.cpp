#include <Arduino.h>
#include <ArduinoJson.h>
#include <BLE2902.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <Wire.h>
#include <driver/ledc.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <nvs.h>
#include <cstring>

#include "../BenchControl.h"
#include "../InversionSettings.h"
#include "../ModelSettings.h"
#include "../Protocol.h"
#include "../RideSettings.h"

namespace {

constexpr char serviceUuid[] = "4fafc202-1fb5-459e-8fcc-c5c9c331914b";
constexpr char commandUuid[] = "4fafc203-1fb5-459e-8fcc-c5c9c331914b";
constexpr char statusUuid[] = "4fafc204-1fb5-459e-8fcc-c5c9c331914b";
constexpr uint8_t imuAddress = 0x68;
constexpr uint8_t servoPins[] = {25, 26, 17, 18};
constexpr uint8_t statusLedPin = 2;
constexpr ledc_channel_t statusLedChannel = LEDC_CHANNEL_4;
constexpr ledc_timer_t statusLedTimer = LEDC_TIMER_2;
constexpr ledc_mode_t statusLedMode = LEDC_HIGH_SPEED_MODE;
constexpr uint8_t statusLedResolution = 18;
constexpr uint32_t sampleIntervalMs = 20;
constexpr uint32_t statusIntervalMs = 200;
constexpr size_t commandCapacity = 192;

struct QueuedCommand {
  char payload[commandCapacity];
};

class InversionStorage {
public:
  prototype::SettingsRead load(uint8_t& value) {
    esp_err_t error = nvs_open("bench_proto", NVS_READWRITE, &handle_);
    if (error != ESP_OK) {
      Serial.printf("Inversion storage open failed: %s\n", esp_err_to_name(error));
      return prototype::SettingsRead::Error;
    }
    return read("inversions", value);
  }

  bool save(uint8_t value) { return write("inversions", value); }

  prototype::SettingsRead loadModel(uint64_t& value) {
    if (!handle_) return prototype::SettingsRead::Error;
    const esp_err_t error = nvs_get_u64(handle_, "dials", &value);
    if (error == ESP_ERR_NVS_NOT_FOUND) return prototype::SettingsRead::Missing;
    if (error != ESP_OK) {
      Serial.printf("Settings storage read failed for model: %s\n", esp_err_to_name(error));
      return prototype::SettingsRead::Error;
    }
    return prototype::SettingsRead::Ok;
  }

  bool saveModel(uint64_t value) {
    if (!handle_) return false;
    esp_err_t error = nvs_set_u64(handle_, "dials", value);
    if (error == ESP_OK) error = nvs_commit(handle_);
    if (error != ESP_OK) {
      Serial.printf("Settings storage write failed for model: %s\n", esp_err_to_name(error));
      return false;
    }
    return true;
  }

  prototype::SettingsRead loadRide(uint32_t& value) {
    if (!handle_) return prototype::SettingsRead::Error;
    const esp_err_t error = nvs_get_u32(handle_, "ride", &value);
    if (error == ESP_ERR_NVS_NOT_FOUND) return prototype::SettingsRead::Missing;
    if (error != ESP_OK) {
      Serial.printf("Settings storage read failed for ride: %s\n", esp_err_to_name(error));
      return prototype::SettingsRead::Error;
    }
    return prototype::SettingsRead::Ok;
  }

  bool saveRide(uint32_t value) {
    if (!handle_) return false;
    esp_err_t error = nvs_set_u32(handle_, "ride", value);
    if (error == ESP_OK) error = nvs_commit(handle_);
    if (error != ESP_OK) {
      Serial.printf("Settings storage write failed for ride: %s\n", esp_err_to_name(error));
      return false;
    }
    return true;
  }

private:
  prototype::SettingsRead read(const char* key, uint8_t& value) {
    if (!handle_) return prototype::SettingsRead::Error;
    const esp_err_t error = nvs_get_u8(handle_, key, &value);
    if (error == ESP_ERR_NVS_NOT_FOUND) return prototype::SettingsRead::Missing;
    if (error != ESP_OK) {
      Serial.printf("Settings storage read failed for %s: %s\n", key, esp_err_to_name(error));
      return prototype::SettingsRead::Error;
    }
    return prototype::SettingsRead::Ok;
  }

  bool write(const char* key, uint8_t value) {
    if (!handle_) return false;
    esp_err_t error = nvs_set_u8(handle_, key, value);
    if (error == ESP_OK) error = nvs_commit(handle_);
    if (error != ESP_OK) {
      Serial.printf("Settings storage write failed for %s: %s\n", key, esp_err_to_name(error));
      return false;
    }
    return true;
  }

  nvs_handle_t handle_ = 0;
};

prototype::BenchControl control;
InversionStorage inversionStorage;
prototype::InversionSettings<InversionStorage> inversions(inversionStorage);
prototype::ModelSettings<InversionStorage> savedModel(inversionStorage);
prototype::RideSettings<InversionStorage> savedRide(inversionStorage);
QueueHandle_t commandQueue = nullptr;
BLECharacteristic* statusCharacteristic = nullptr;
portMUX_TYPE connectionMux = portMUX_INITIALIZER_UNLOCKED;
bool connected = false;
bool stopRequested = false;
bool queueFailed = false;
bool pwmEnabled = false;
bool statusLedAttached = false;
bool statusLedFailed = false;
prototype::StatusLed currentStatusLed = prototype::StatusLed::Slow;
uint32_t lastSampleMs = 0;
uint32_t lastStatusMs = 0;
long lastCommandId = -1;
const char* lastResult = "boot";

bool storageReady() {
  return inversions.ready() && savedModel.ready() && savedRide.ready();
}

prototype::Ride currentRide() {
  prototype::Ride ride;
  ride.height = control.rideHeight();
  for (unsigned int i = 0; i < 4; ++i) ride.trim[i] = control.trim(i);
  return ride;
}

void setStatusLed(prototype::StatusLed status) {
  if (statusLedFailed || (statusLedAttached && status == currentStatusLed)) return;
  const uint32_t frequency = status == prototype::StatusLed::Fast ? 4 : 1;
  const uint32_t duty = status == prototype::StatusLed::Steady
      ? (1UL << statusLedResolution)
      : (1UL << (statusLedResolution - 1));
  ledc_timer_config_t timer = {};
  timer.speed_mode = statusLedMode;
  timer.timer_num = statusLedTimer;
  timer.duty_resolution = LEDC_TIMER_18_BIT;
  timer.freq_hz = frequency;
  timer.clk_cfg = LEDC_USE_APB_CLK;
  esp_err_t error = ledc_timer_config(&timer);
  if (error == ESP_OK && !statusLedAttached) {
    ledc_channel_config_t channel = {};
    channel.gpio_num = statusLedPin;
    channel.speed_mode = statusLedMode;
    channel.channel = statusLedChannel;
    channel.intr_type = LEDC_INTR_DISABLE;
    channel.timer_sel = statusLedTimer;
    channel.duty = duty;
    error = ledc_channel_config(&channel);
    if (error == ESP_OK) statusLedAttached = true;
  } else if (error == ESP_OK) {
    error = ledc_set_duty(statusLedMode, statusLedChannel, duty);
    if (error == ESP_OK) error = ledc_update_duty(statusLedMode, statusLedChannel);
  }
  if (error != ESP_OK) {
    if (statusLedAttached) ledc_stop(statusLedMode, statusLedChannel, 0);
    pinMode(statusLedPin, OUTPUT);
    digitalWrite(statusLedPin, LOW);
    statusLedFailed = true;
    Serial.printf("Status LED PWM initialization failed: %s\n", esp_err_to_name(error));
    return;
  }
  currentStatusLed = status;
  const char* name = status == prototype::StatusLed::Fast ? "fast"
      : status == prototype::StatusLed::Steady ? "steady" : "slow";
  Serial.printf("Status LED: %s\n", name);
}

bool connectionActive() {
  portENTER_CRITICAL(&connectionMux);
  const bool active = connected;
  portEXIT_CRITICAL(&connectionMux);
  return active;
}

void disablePwm() {
  if (!pwmEnabled) return;
  for (uint8_t pin : servoPins) {
    ledcDetachPin(pin);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  pwmEnabled = false;
}

void disarm() {
  control.disarm();
  disablePwm();
}

uint32_t angleToDuty(float angle) {
  const float bounded = constrain(angle, 0.0f, 180.0f);
  const float microseconds = 1000.0f + bounded * (1000.0f / 180.0f);
  return static_cast<uint32_t>(lroundf(microseconds * 65535.0f / 20000.0f));
}

bool enablePwm() {
  for (unsigned int i = 0; i < 4; ++i) {
    if (ledcSetup(i, 50, 16) == 0.0) return false;
    ledcWrite(i, angleToDuty(90.0f));
  }
  for (unsigned int i = 0; i < 4; ++i) ledcAttachPin(servoPins[i], i);
  pwmEnabled = true;
  return true;
}

bool writeRegister(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(imuAddress);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool readRegisters(uint8_t reg, uint8_t* data, size_t count) {
  Wire.beginTransmission(imuAddress);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(imuAddress, count, true) != count) return false;
  for (size_t i = 0; i < count; ++i) {
    const int value = Wire.read();
    if (value < 0) return false;
    data[i] = static_cast<uint8_t>(value);
  }
  return true;
}

bool beginSensor() {
  uint8_t id = 0;
  if (!readRegisters(0x75, &id, 1) || (id & 0x7e) != 0x68) return false;
  if (!writeRegister(0x6b, 0x00)) return false;
  delay(50);
  return writeRegister(0x1a, 0x03) && writeRegister(0x1b, 0x00) &&
         writeRegister(0x1c, 0x00);
}

int16_t readInt16(const uint8_t* data) {
  return static_cast<int16_t>((static_cast<uint16_t>(data[0]) << 8) | data[1]);
}

bool readSensor(prototype::ImuSample& sample) {
  uint8_t data[14];
  if (!readRegisters(0x3b, data, sizeof(data))) return false;
  sample.ax = readInt16(data) / 16384.0f;
  sample.ay = readInt16(data + 2) / 16384.0f;
  sample.az = readInt16(data + 4) / 16384.0f;
  sample.gx = readInt16(data + 8) / 131.0f;
  sample.gy = readInt16(data + 10) / 131.0f;
  sample.gz = readInt16(data + 12) / 131.0f;
  return true;
}

const char* sensorState() {
  switch (control.imu().state()) {
    case prototype::ImuTracker::State::Calibrating: return "calibrating";
    case prototype::ImuTracker::State::Ready: return "ready";
    case prototype::ImuTracker::State::Fault: return "fault";
  }
  return "fault";
}

void sendStatus() {
  if (!statusCharacteristic) return;
  JsonDocument doc;
  doc["sensor"] = sensorState();
  if (!control.armed()) doc["progress"] = control.imu().progress();
  doc["armed"] = control.armed();
  doc["testing"] = control.testing();
  JsonArray model = doc["model"].to<JsonArray>();
  model.add(control.model().feel);
  model.add(control.model().speed);
  model.add(control.model().decay);
  model.add(control.model().amount);
  model.add(control.model().range);
  model.add(control.model().balance);
  doc["modelSaved"] = storageReady() && savedModel.matches(control.model());
  doc["storage"] = storageReady() ? "ready" : "fault";
  if (storageReady()) {
    JsonArray inverted = doc["inverted"].to<JsonArray>();
    for (unsigned int i = 0; i < 4; ++i) inverted.add(inversions.inverted(i));
  }
  doc["ride"] = control.rideHeight();
  JsonArray trim = doc["trim"].to<JsonArray>();
  for (unsigned int i = 0; i < 4; ++i) trim.add(control.trim(i));
  doc["rideSaved"] = storageReady() && savedRide.matches(currentRide());
  doc["front"] = roundf(control.imu().frontDown() * 10.0f) / 10.0f;
  doc["right"] = roundf(control.imu().rightDown() * 10.0f) / 10.0f;
  doc["id"] = lastCommandId;
  doc["result"] = lastResult;
  if (control.armed()) {
    JsonArray angles = doc["angles"].to<JsonArray>();
    for (unsigned int i = 0; i < 4; ++i) {
      float angle = 0.0f;
      if (!control.output(i, angle)) {
        disarm();
        lastCommandId = -1;
        lastResult = "output_error";
        Serial.println("Failed to read servo output");
        return;
      }
      angles.add(roundf(angle * 10.0f) / 10.0f);
    }
  }
  String status;
  serializeJson(doc, status);
  statusCharacteristic->setValue(status.c_str());
  if (connectionActive()) statusCharacteristic->notify();
}

class ConnectionCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer*) override {
    portENTER_CRITICAL(&connectionMux);
    connected = true;
    portEXIT_CRITICAL(&connectionMux);
  }

  void onDisconnect(BLEServer*) override {
    portENTER_CRITICAL(&connectionMux);
    connected = false;
    stopRequested = true;
    portEXIT_CRITICAL(&connectionMux);
  }
};

class CommandCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* characteristic) override {
    const std::string payload = characteristic->getValue();
    QueuedCommand command = {};
    if (payload.empty() || payload.size() >= sizeof(command.payload)) {
      portENTER_CRITICAL(&connectionMux);
      queueFailed = true;
      stopRequested = true;
      portEXIT_CRITICAL(&connectionMux);
      return;
    }
    memcpy(command.payload, payload.data(), payload.size());
    if (xQueueSend(commandQueue, &command, 0) != pdTRUE) {
      portENTER_CRITICAL(&connectionMux);
      queueFailed = true;
      stopRequested = true;
      portEXIT_CRITICAL(&connectionMux);
    }
  }
};

void startBluetooth() {
  const uint64_t mac = ESP.getEfuseMac();
  char name[24];
  snprintf(name, sizeof(name), "RCDCC-Bench-%06lX", static_cast<unsigned long>((mac >> 24) & 0xffffff));
  BLEDevice::init(name);
  BLEDevice::setMTU(517);
  BLEServer* server = BLEDevice::createServer();
  server->setCallbacks(new ConnectionCallbacks());
  BLEService* service = server->createService(BLEUUID(serviceUuid), 8);
  BLECharacteristic* command = service->createCharacteristic(commandUuid, BLECharacteristic::PROPERTY_WRITE);
  command->setCallbacks(new CommandCallbacks());
  statusCharacteristic = service->createCharacteristic(
      statusUuid, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  statusCharacteristic->addDescriptor(new BLE2902());
  sendStatus();
  service->start();
  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(serviceUuid);
  advertising->setScanResponse(true);
  BLEDevice::startAdvertising();
  Serial.printf("Prototype BLE: %s\n", name);
}

const char* execute(const prototype::Command& command) {
  using prototype::CommandType;
  switch (command.type) {
    case CommandType::Calibrate:
      disarm();
      if (!beginSensor()) {
        control.sensorFault();
        return "sensor_unavailable";
      }
      control.calibrate();
      lastSampleMs = millis();
      return "calibrating";
    case CommandType::Arm:
      if (!connectionActive()) return "disconnected";
      if (control.armed()) return "already_armed";
      if (!storageReady()) return "storage_error";
      if (!control.arm()) return "sensor_not_ready";
      if (!enablePwm()) {
        disarm();
        return "pwm_failed";
      }
      return "ok";
    case CommandType::Disarm:
      disarm();
      return "ok";
    case CommandType::Invert:
      if (control.armed()) return "disarm_first";
      if (!storageReady()) return "storage_error";
      if (!inversions.set(command.corner, command.flag)) return "storage_error";
      return control.invert(command.corner, command.flag) ? "ok" : "invalid_invert";
    case CommandType::Drive:
      return control.model(command.model) ? "ok" : "invalid_drive";
    case CommandType::SaveDrive:
      if (control.armed()) return "disarm_first";
      if (!storageReady()) return "storage_error";
      return savedModel.save(control.model()) ? "ok" : "storage_error";
    case CommandType::Height:
      return control.rideHeight(command.value) ? "ok" : "invalid_height";
    case CommandType::Trim:
      return control.trim(command.corner, command.trim) ? "ok" : "invalid_trim";
    case CommandType::SaveRide:
      if (control.armed()) return "disarm_first";
      if (!storageReady()) return "storage_error";
      return savedRide.save(currentRide()) ? "ok" : "storage_error";
    case CommandType::Test:
      return control.test(command.corner, command.flag, millis()) ? "ok" : "not_armed";
  }
  return "unknown_command";
}

void processConnectionEvents() {
  portENTER_CRITICAL(&connectionMux);
  const bool stop = stopRequested;
  const bool failed = queueFailed;
  const bool active = connected;
  stopRequested = false;
  queueFailed = false;
  portEXIT_CRITICAL(&connectionMux);
  if (!stop) return;
  disarm();
  xQueueReset(commandQueue);
  lastCommandId = -1;
  lastResult = failed ? "command_queue_error" : "disconnected";
  Serial.println(lastResult);
  if (!active) BLEDevice::startAdvertising();
  sendStatus();
}

void processCommands() {
  QueuedCommand queued;
  for (unsigned int count = 0; count < 4 && xQueueReceive(commandQueue, &queued, 0) == pdTRUE; ++count) {
    if (!connectionActive()) {
      disarm();
      return;
    }
    prototype::Command command;
    const char* error = prototype::parseCommand(queued.payload, command);
    lastCommandId = command.id == 0xffffffffU ? -1 : static_cast<long>(command.id);
    lastResult = error ? error : execute(command);
    Serial.printf("Command %ld: %s\n", lastCommandId, lastResult);
    sendStatus();
  }
}

void updateSensor(uint32_t now) {
  const uint32_t elapsed = now - lastSampleMs;
  if (elapsed < sampleIntervalMs || control.imu().state() == prototype::ImuTracker::State::Fault) return;
  if (elapsed > 100 && control.armed()) {
    control.sensorFault();
    disablePwm();
    lastCommandId = -1;
    lastResult = "sensor_timeout";
    Serial.println(lastResult);
    sendStatus();
    return;
  }
  if (elapsed > 100 && control.imu().state() == prototype::ImuTracker::State::Calibrating) {
    control.calibrate();
    Serial.println("Calibration restarted after delayed sensor sample");
  }
  lastSampleMs = now;
  prototype::ImuSample sample;
  if (!readSensor(sample) || !control.sample(sample, elapsed > 100 ? sampleIntervalMs / 1000.0f : elapsed / 1000.0f, now)) {
    control.sensorFault();
    disablePwm();
    lastCommandId = -1;
    lastResult = "sensor_or_calibration_fault";
    Serial.println(lastResult);
    sendStatus();
    return;
  }
  if (!control.armed()) return;
  for (unsigned int i = 0; i < 4; ++i) {
    float angle = 0.0f;
    if (!control.output(i, angle) || !std::isfinite(angle)) {
      disarm();
      lastCommandId = -1;
      lastResult = "output_error";
      Serial.println(lastResult);
      sendStatus();
      return;
    }
    ledcWrite(i, angleToDuty(angle));
  }
}

}

void setup() {
  Serial.begin(115200);
  setStatusLed(prototype::StatusLed::Slow);
  for (uint8_t pin : servoPins) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  if (inversions.load()) {
    for (unsigned int i = 0; i < 4; ++i) control.invert(i, inversions.inverted(i));
  } else {
    Serial.println("Inversion storage unavailable or invalid; arming disabled");
  }
  if (savedModel.load()) {
    control.model(savedModel.saved());
  } else {
    Serial.println("Drive Mode storage unavailable or invalid; arming disabled");
  }
  if (savedRide.load()) {
    control.rideHeight(savedRide.saved().height);
    for (unsigned int i = 0; i < 4; ++i) control.trim(i, savedRide.saved().trim[i]);
  } else {
    Serial.println("Ride height storage unavailable or invalid; arming disabled");
  }
  commandQueue = xQueueCreate(16, sizeof(QueuedCommand));
  if (!commandQueue) {
    Serial.println("Unable to create BLE command queue; prototype halted");
    setStatusLed(prototype::StatusLed::Fast);
    return;
  }
  Wire.begin(21, 22);
  Wire.setTimeOut(20);
  startBluetooth();
  if (beginSensor()) {
    control.calibrate();
    lastResult = "calibrating";
  } else {
    control.sensorFault();
    lastResult = "sensor_unavailable";
  }
  lastSampleMs = millis();
  Serial.println(lastResult);
  sendStatus();
}

void loop() {
  if (!commandQueue) {
    delay(1000);
    return;
  }
  processConnectionEvents();
  processCommands();
  const uint32_t now = millis();
  updateSensor(now);
  setStatusLed(control.statusLed());
  if (now - lastStatusMs >= statusIntervalMs) {
    lastStatusMs = now;
    sendStatus();
  }
  delay(1);
}
