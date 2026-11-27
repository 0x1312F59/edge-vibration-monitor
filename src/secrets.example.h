// Copy to src/secrets.h (ignored by git) and fill in your network and broker.
#pragma once

#define EVM_WIFI_SSID "your-wifi"
#define EVM_WIFI_PASSWORD "your-password"

#define EVM_MQTT_HOST "192.168.1.10"
#define EVM_MQTT_PORT 1883
#define EVM_MQTT_USER "evm"
#define EVM_MQTT_PASSWORD "change-me"

// Identifies this sensor in topics and on the dashboard.
#define EVM_DEVICE_ID "fan-1"
