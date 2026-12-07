#!/usr/bin/env bash
set -euo pipefail

if [[ "${EUID}" -ne 0 ]]; then
    exec sudo -E bash "$0" "$@"
fi

SCRIPT_DIR="$(cd -- "$(dirname -- "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)"
PROJECT_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"

PREFIX="/opt/facesentinel"
PROFILE="generic"
VERSION="0.3.0"
HUB_URL="http://127.0.0.1:8080"
MQTT_BROKER="tcp://127.0.0.1:1883"
MQTT_USER=""
MQTT_PASS=""
CAMERA_BACKEND="auto"
VIDEO_DEV=""
GPIO_CHIP=""
GPIO_LINE=""
GPIO_PIN=""
VNC_PASS=""
VNC_ALLOW=""
ENABLE_AUTOSTART=1

usage() {
    cat <<EOF
FaceSentinel Linux Edge Installer
Usage: $0 [options]
  --prefix <dir>           Install base directory (default: /opt/facesentinel)
  --profile <name>         generic | rk3399-imx219 | headless (default: generic)
  --version <ver>          Initial release version label (default: 0.3.0)
  --hub-url <url>          Hub HTTP URL (default: http://127.0.0.1:8080)
  --mqtt-broker <uri>      MQTT Broker URI (default: tcp://127.0.0.1:1883)
  --mqtt-user <user>       MQTT username
  --mqtt-pass <pass>       MQTT password
  --camera-backend <name>  auto | libcamera | v4l2 | gstreamer | sim (default: auto)
  --video-dev <path>       Linux V4L2 device path (e.g. /dev/video0)
  --gpio-chip <path>       Linux GPIO character device (e.g. /dev/gpiochip0)
  --gpio-line <num>        Linux GPIO line offset
  --gpio-pin <num>         Legacy sysfs GPIO pin number
  --vnc-pass <pass>        VNC password (default: 1234 if unset)
  --vnc-allow <prefix>     Optional x11vnc -allow subnet/IP prefix
  --no-enable              Do not enable systemd services on boot
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --prefix) PREFIX="$2"; shift 2 ;;
        --profile) PROFILE="$2"; shift 2 ;;
        --version) VERSION="$2"; shift 2 ;;
        --hub-url) HUB_URL="$2"; shift 2 ;;
        --mqtt-broker) MQTT_BROKER="$2"; shift 2 ;;
        --mqtt-user) MQTT_USER="$2"; shift 2 ;;
        --mqtt-pass) MQTT_PASS="$2"; shift 2 ;;
        --camera-backend) CAMERA_BACKEND="$2"; shift 2 ;;
        --video-dev) VIDEO_DEV="$2"; shift 2 ;;
        --gpio-chip) GPIO_CHIP="$2"; shift 2 ;;
        --gpio-line) GPIO_LINE="$2"; shift 2 ;;
        --gpio-pin) GPIO_PIN="$2"; shift 2 ;;
        --vnc-pass) VNC_PASS="$2"; shift 2 ;;
        --vnc-allow) VNC_ALLOW="$2"; shift 2 ;;
        --no-enable) ENABLE_AUTOSTART=0; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Unknown option: $1" >&2; usage; exit 1 ;;
    esac
done

case "${PROFILE}" in
    generic|rk3399-imx219|headless) ;;
    *) echo "[ERROR] Invalid --profile: ${PROFILE}" >&2; exit 1 ;;
esac

mkdir -p "${PREFIX}/bin" "${PREFIX}/data/snapshots" "${PREFIX}/deploy" "${PREFIX}/models"
cp -f "${SCRIPT_DIR}"/*.service "${SCRIPT_DIR}"/*.sh "${PREFIX}/deploy/"
chmod +x "${PREFIX}/deploy"/*.sh

if [[ -x "${PROJECT_ROOT}/bin/facesentinel_app" ]]; then
    cp -f "${PROJECT_ROOT}/bin/facesentinel_app" "${PREFIX}/bin/facesentinel_app"
fi
if [[ -x "${PROJECT_ROOT}/bin/facesentinel-updater" ]]; then
    cp -f "${PROJECT_ROOT}/bin/facesentinel-updater" "${PREFIX}/bin/facesentinel-updater"
fi
if [[ -d "${PROJECT_ROOT}/lib" ]]; then
    mkdir -p "${PREFIX}/lib"
    cp -af "${PROJECT_ROOT}/lib/." "${PREFIX}/lib/"
fi
if [[ -d "${PROJECT_ROOT}/qml" ]]; then
    mkdir -p "${PREFIX}/qml"
    cp -af "${PROJECT_ROOT}/qml/." "${PREFIX}/qml/"
fi
if [[ -d "${PROJECT_ROOT}/plugins" ]]; then
    mkdir -p "${PREFIX}/plugins"
    cp -af "${PROJECT_ROOT}/plugins/." "${PREFIX}/plugins/"
fi

if [[ -d "${PROJECT_ROOT}/models" ]] && compgen -G "${PROJECT_ROOT}/models/*.onnx" >/dev/null; then
    cp -f "${PROJECT_ROOT}/models/"*.onnx "${PREFIX}/models/"
elif [[ -f "${PROJECT_ROOT}/scripts/sync_models.sh" ]]; then
    sh "${PROJECT_ROOT}/scripts/sync_models.sh" "${PREFIX}/models"
fi

bash "${PREFIX}/deploy/setup_ota_layout.sh" "${PREFIX}" "${VERSION}"

ENV_FILE="${PREFIX}/data/edge.env"
{
    echo "FACESENTINEL_PROFILE=${PROFILE}"
    echo "FACESENTINEL_HUB_URL=${HUB_URL}"
    echo "FACESENTINEL_MQTT_BROKER=${MQTT_BROKER}"
    echo "FACESENTINEL_CAMERA_BACKEND=${CAMERA_BACKEND}"
    if [[ -n "${MQTT_USER}" ]]; then
        echo "FACESENTINEL_MQTT_USER=${MQTT_USER}"
        echo "FACESENTINEL_MQTT_PASS=${MQTT_PASS}"
    fi
    if [[ -n "${VIDEO_DEV}" ]]; then
        echo "FACESENTINEL_VIDEO_DEV=${VIDEO_DEV}"
    fi
    if [[ -n "${GPIO_CHIP}" ]]; then
        echo "FACESENTINEL_GPIO_CHIP=${GPIO_CHIP}"
    fi
    if [[ -n "${GPIO_LINE}" ]]; then
        echo "FACESENTINEL_GPIO_LINE=${GPIO_LINE}"
    fi
    if [[ -n "${GPIO_PIN}" ]]; then
        echo "FACESENTINEL_GPIO_PIN=${GPIO_PIN}"
    fi
    if [[ "${PROFILE}" == "headless" ]]; then
        echo "QT_QPA_PLATFORM=offscreen"
        echo "DISPLAY="
    fi
    if [[ -d "${PREFIX}/lib" ]]; then
        echo "LD_LIBRARY_PATH=${PREFIX}/lib"
    fi
    if [[ -d "${PREFIX}/plugins" ]]; then
        echo "QT_PLUGIN_PATH=${PREFIX}/plugins"
    fi
    if [[ -d "${PREFIX}/qml" ]]; then
        echo "QML2_IMPORT_PATH=${PREFIX}/qml"
    fi
} > "${ENV_FILE}"
chmod 600 "${ENV_FILE}"

if [[ -n "${VNC_ALLOW}" ]]; then
    echo "VNC_EXTRA_ARGS=-allow ${VNC_ALLOW}" > "${PREFIX}/data/vnc.env"
fi

if [[ "${PROFILE}" != "headless" ]] && [[ -n "${VNC_PASS}" ]] && command -v x11vnc >/dev/null 2>&1; then
    x11vnc -storepasswd "${VNC_PASS}" /etc/facesentinel-vnc.pass >/dev/null
    chmod 600 /etc/facesentinel-vnc.pass
fi

SERVICES=()
[[ "${PROFILE}" == "rk3399-imx219" ]] && SERVICES+=(facesentinel-camera.service)
if [[ "${PROFILE}" != "headless" ]] && command -v Xvfb >/dev/null 2>&1; then
    SERVICES+=(facesentinel-xvfb.service)
    command -v x11vnc >/dev/null 2>&1 && SERVICES+=(facesentinel-vnc.service)
fi
SERVICES+=(facesentinel-app.service facesentinel-updater.service)

for svc in "${SERVICES[@]}"; do
    sed "s|/opt/facesentinel|${PREFIX}|g" "${PREFIX}/deploy/${svc}" > "/etc/systemd/system/${svc}"
done
systemctl daemon-reload
if [[ "${ENABLE_AUTOSTART}" -eq 1 ]]; then
    systemctl enable "${SERVICES[@]}" >/dev/null 2>&1 || true
fi

echo "[FaceSentinel] Installed into ${PREFIX} (profile=${PROFILE})"
echo "Config : ${ENV_FILE}"
echo "Start  : sudo bash ${PREFIX}/deploy/start_all.sh"
