#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PASSWD_FILE="${1:-${SCRIPT_DIR}/mosquitto.passwd}"
HUB_USER="${HUB_MQTT_USER:-facesentinel_hub}"
HUB_PASS="${HUB_MQTT_PASS:-change-hub-mqtt-password}"
EDGE_USER="${FACESENTINEL_MQTT_USER:-facesentinel_edge}"
EDGE_PASS="${FACESENTINEL_MQTT_PASS:-change-edge-mqtt-password}"

if ! command -v mosquitto_passwd >/dev/null 2>&1; then
    echo "mosquitto_passwd not found; install mosquitto or run inside eclipse-mosquitto container" >&2
    exit 1
fi

touch "${PASSWD_FILE}"
mosquitto_passwd -b "${PASSWD_FILE}" "${HUB_USER}" "${HUB_PASS}"
mosquitto_passwd -b "${PASSWD_FILE}" "${EDGE_USER}" "${EDGE_PASS}"
chmod 600 "${PASSWD_FILE}"
echo "Generated Mosquitto password file at ${PASSWD_FILE} (users: ${HUB_USER}, ${EDGE_USER})"
