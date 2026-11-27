// Edge vibration monitor: ESP32 + ADXL345.
//
// A high-priority task streams accelerometer samples into windows; the main loop
// analyses each window, scores it against the learned baseline and publishes the
// result over MQTT. Raw samples never leave the device.

#include <Arduino.h>
#include <Preferences.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <Wire.h>

#include <cstring>
#include <memory>
#include <string>

#include "adxl345.h"
#include "config.h"
#include "evm/monitor.hpp"
#include "evm/payload.hpp"
#include "sampler.h"

namespace {

Adxl345 sensor(Wire);
Sampler sampler(sensor);
std::unique_ptr<evm::Monitor> monitor;
Preferences storage;
WiFiClient network;
PubSubClient mqtt(network);

std::string topicFeatures, topicSpectrum, topicStatus, topicCommand;
std::uint32_t sequence = 0;
std::uint32_t lastConnectAttemptMs = 0;
bool baselineSaved = false;

constexpr const char* kStorageNamespace = "evm";
constexpr const char* kBaselineKey = "baseline";

std::string topic(const char* leaf) {
  return std::string(config::kTopicPrefix) + "/" + EVM_DEVICE_ID + "/" + leaf;
}

void saveBaseline() {
  const auto& state = monitor->baseline().state();
  storage.putBytes(kBaselineKey, &state, sizeof state);
  Serial.printf("baseline saved (%u windows)\n", static_cast<unsigned>(state.count));
}

void loadBaseline() {
  evm::Monitor::FeatureBaseline::State state;
  if (storage.getBytes(kBaselineKey, &state, sizeof state) == sizeof state && monitor->restoreBaseline(state)) {
    baselineSaved = monitor->baselineReady();
    Serial.printf("baseline restored (%u windows)\n", static_cast<unsigned>(state.count));
  } else {
    Serial.println("no baseline stored; learning");
  }
}

void onMessage(char* topicName, byte* payload, unsigned int length) {
  if (topicCommand != topicName) return;
  const std::string command(reinterpret_cast<const char*>(payload), length);
  if (command == "relearn") {
    monitor->relearn();
    storage.remove(kBaselineKey);
    baselineSaved = false;
    Serial.println("relearning baseline");
  }
}

/// Keeps Wi-Fi and MQTT connected without ever blocking the analysis for long.
void maintainConnection() {
  if (mqtt.connected()) {
    mqtt.loop();
    return;
  }
  const std::uint32_t now = millis();
  if (now - lastConnectAttemptMs < config::kReconnectIntervalMs && lastConnectAttemptMs != 0) return;
  lastConnectAttemptMs = now;
  if (WiFi.status() != WL_CONNECTED) return;  // the Wi-Fi driver reconnects on its own

  // The broker publishes "offline" on our behalf if the connection drops.
  if (mqtt.connect(EVM_DEVICE_ID, EVM_MQTT_USER, EVM_MQTT_PASSWORD, topicStatus.c_str(), 1, true, "offline")) {
    mqtt.publish(topicStatus.c_str(), "online", true);
    mqtt.subscribe(topicCommand.c_str());
    Serial.println("mqtt connected");
  } else {
    Serial.printf("mqtt connect failed (state %d)\n", mqtt.state());
  }
}

void showHealth(evm::Health health) {
  // Solid for alarm, blinking for warning, off otherwise.
  const bool blink = (millis() / 250) % 2;
  digitalWrite(config::kLedPin,
               health == evm::Health::Alarm || (health == evm::Health::Warning && blink) ? HIGH : LOW);
}

void analyse(SampleWindow& window) {
  const std::uint32_t started = micros();
  const evm::Report& report = monitor->process(window.x.data(), window.y.data(), window.z.data(), window.sampleRateHz);
  const float processingMs = (micros() - started) / 1000.0f;
  ++sequence;

  if (monitor->baselineReady() && !baselineSaved) {
    saveBaseline();
    baselineSaved = true;
  }

  const evm::Telemetry telemetry{sequence, millis() / 1000, processingMs, sampler.fifoOverruns(),
                                 sampler.droppedWindows()};
  if (mqtt.connected()) {
    mqtt.publish(topicFeatures.c_str(), evm::featuresJson(report, telemetry).c_str());
    if (sequence % config::kSpectrumEveryWindows == 0) {
      mqtt.publish(topicSpectrum.c_str(), evm::spectrumJson(monitor->extractor().resultant(), sequence).c_str());
    }
  }

  Serial.printf("#%u %-8s score %5.2f  %6.1f RPM  %5.2f mm/s  top %s  (%.1f ms, %.1f Hz)\n",
                static_cast<unsigned>(sequence), evm::toString(report.health), report.score,
                report.features.speedHz * 60.0f, report.features.velocityMmS,
                evm::kScoredFeatureNames[report.topFeature], processingMs, window.sampleRateHz);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(config::kLedPin, OUTPUT);

  Wire.begin(config::kSdaPin, config::kSclPin, config::kI2cHz);
  if (!sensor.begin(config::kSampleRate, config::kRange)) {
    Serial.println("ADXL345 not found: check wiring (SDA 21, SCL 22, CS to 3V3, SDO to GND)");
    for (;;) {
      digitalWrite(config::kLedPin, !digitalRead(config::kLedPin));
      delay(100);
    }
  }

  monitor = std::make_unique<evm::Monitor>(config::kWindowSize);
  storage.begin(kStorageNamespace, false);
  loadBaseline();

  topicFeatures = topic("features");
  topicSpectrum = topic("spectrum");
  topicStatus = topic("status");
  topicCommand = topic("cmd");
  mqtt.setServer(EVM_MQTT_HOST, EVM_MQTT_PORT);
  mqtt.setBufferSize(config::kMqttBufferBytes);
  mqtt.setCallback(onMessage);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(EVM_WIFI_SSID, EVM_WIFI_PASSWORD);

  // Sampling runs on the application core above the loop task, so analysis can
  // be preempted by it; Wi-Fi and the TCP/IP stack run on the other core.
  if (!sampler.start(ARDUINO_RUNNING_CORE, configMAX_PRIORITIES - 2)) {
    Serial.println("failed to start sampler");
  }
}

void loop() {
  maintainConnection();
  if (SampleWindow* window = sampler.acquire()) {
    analyse(*window);
    sampler.release(window);
  }
  showHealth(monitor->report().health);
  delay(1);
}
