#!/bin/sh
# Publishes every "<topic> <payload>" line of the simulator to the broker.
set -eu
: "${MQTT_HOST:=mosquitto}"
: "${DEVICE_ID:=sim-fan}"
simulator stream --device "$DEVICE_ID" | while read -r topic payload; do
  retain=""
  case "$topic" in */status) retain="-r" ;; esac
  mosquitto_pub -h "$MQTT_HOST" -u "$MQTT_USER" -P "$MQTT_PASSWORD" -t "$topic" -m "$payload" $retain
done
