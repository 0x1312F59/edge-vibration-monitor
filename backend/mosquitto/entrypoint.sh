#!/bin/sh
# Creates the broker's password file from the environment, then starts the broker.
set -eu
: "${MQTT_USER:?MQTT_USER is not set}"
: "${MQTT_PASSWORD:?MQTT_PASSWORD is not set}"
mkdir -p /mosquitto/data
mosquitto_passwd -b -c /mosquitto/data/passwd "$MQTT_USER" "$MQTT_PASSWORD"
chown mosquitto:mosquitto /mosquitto/data/passwd
chmod 0600 /mosquitto/data/passwd
exec mosquitto -c /mosquitto/config/mosquitto.conf
