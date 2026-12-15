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
HUB_URL=""
MQTT_BROKER=""
MQTT_USER=""
MQTT_PASS=""
CAMERA_BACKEND="auto"
VIDEO_DEV=""
GPIO_CHIP=""
GPIO_LINE=""
GPIO_PIN=""
VNC_PASS=""
VNC_ALLOW=""
KIOSK_USER=""
KIOSK_DISPLAY=":0"
FB_DEV="/dev/fb0"
KIOSK_MODE=0
SCREEN_OFF_SEC=""
CAMERA_WIDTH=""
CAMERA_HEIGHT=""
KEEP_ENV=0
ENABLE_AUTOSTART=1

usage() {
    cat <<EOF
FaceSentinel Linux Edge Installer
Usage: $0 [options]
  --prefix <dir>           Install base directory (default: /opt/facesentinel)
  --profile <name>         generic | rk3399-imx219 | headless | kiosk-x11 | kiosk-linuxfb | kiosk-eglfs (default: generic)
  --version <ver>          Initial release version label (default: 0.3.0)
  --hub-url <url>          Hub HTTP URL (optional; preserves device.json when omitted)
  --mqtt-broker <uri>      MQTT Broker URI (optional; preserves device.json when omitted)
  --mqtt-user <user>       MQTT username
  --mqtt-pass <pass>       MQTT password
  --camera-backend <name>  auto | libcamera | v4l2 | gstreamer | sim (default: auto)
  --camera-width <px>      Preferred camera capture width
  --camera-height <px>     Preferred camera capture height
  --video-dev <path>       Linux V4L2 device path (e.g. /dev/video0)
  --gpio-chip <path>       Linux GPIO character device (e.g. /dev/gpiochip0)
  --gpio-line <num>        Linux GPIO line offset
  --gpio-pin <num>         Legacy sysfs GPIO pin number
  --kiosk-user <user>      Desktop/kiosk user owning display session for kiosk-x11 / kiosk-linuxfb / kiosk-eglfs
  --display <disp>         X11 DISPLAY for kiosk-x11 (default: :0)
  --fb <dev>               Framebuffer device for kiosk-linuxfb (default: /dev/fb0)
  --kiosk                  Enable compact gate kiosk UI (FACESENTINEL_KIOSK=1)
  --screen-off-sec <sec>   Smart screen-off idle delay in seconds
  --keep-env               Preserve existing edge.env if present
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
        --camera-width) CAMERA_WIDTH="$2"; shift 2 ;;
        --camera-height) CAMERA_HEIGHT="$2"; shift 2 ;;
        --video-dev) VIDEO_DEV="$2"; shift 2 ;;
        --gpio-chip) GPIO_CHIP="$2"; shift 2 ;;
        --gpio-line) GPIO_LINE="$2"; shift 2 ;;
        --gpio-pin) GPIO_PIN="$2"; shift 2 ;;
        --kiosk-user) KIOSK_USER="$2"; shift 2 ;;
        --display) KIOSK_DISPLAY="$2"; shift 2 ;;
        --fb) FB_DEV="$2"; shift 2 ;;
        --kiosk) KIOSK_MODE=1; shift ;;
        --screen-off-sec) SCREEN_OFF_SEC="$2"; shift 2 ;;
        --keep-env) KEEP_ENV=1; shift ;;
        --vnc-pass) VNC_PASS="$2"; shift 2 ;;
        --vnc-allow) VNC_ALLOW="$2"; shift 2 ;;
        --no-enable) ENABLE_AUTOSTART=0; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Unknown option: $1" >&2; usage; exit 1 ;;
    esac
done

case "${PROFILE}" in
    generic|rk3399-imx219|headless|kiosk-x11|kiosk-linuxfb|kiosk-eglfs) ;;
    *) echo "[ERROR] Invalid --profile: ${PROFILE}" >&2; exit 1 ;;
esac

mkdir -p "${PREFIX}/bin" "${PREFIX}/data/snapshots" "${PREFIX}/deploy" "${PREFIX}/models"
if [[ "${SCRIPT_DIR}" != "${PREFIX}/deploy" ]]; then
    cp -f "${SCRIPT_DIR}"/*.service "${SCRIPT_DIR}"/*.sh "${PREFIX}/deploy/"
fi
chmod +x "${PREFIX}/deploy"/*.sh

if [[ "${PROJECT_ROOT}" != "${PREFIX}" ]]; then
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
fi

if [[ "${KEEP_ENV}" -eq 1 && "${PROJECT_ROOT}" == "${PREFIX}" && -L "${PREFIX}/current" && -x "${PREFIX}/current/bin/facesentinel_app" ]]; then
    :
else
    bash "${PREFIX}/deploy/setup_ota_layout.sh" "${PREFIX}" "${VERSION}"
fi

ENV_FILE="${PREFIX}/data/edge.env"
if [[ "${KEEP_ENV}" -eq 1 && -f "${ENV_FILE}" ]]; then
    if grep -q '^FACESENTINEL_PROFILE=' "${ENV_FILE}"; then
        sed -i "s|^FACESENTINEL_PROFILE=.*|FACESENTINEL_PROFILE=${PROFILE}|" "${ENV_FILE}"
    else
        echo "FACESENTINEL_PROFILE=${PROFILE}" >> "${ENV_FILE}"
    fi
else
    {
        echo "FACESENTINEL_PROFILE=${PROFILE}"
        if [[ -n "${HUB_URL}" ]]; then
            echo "FACESENTINEL_HUB_URL=${HUB_URL}"
        fi
        if [[ -n "${MQTT_BROKER}" ]]; then
            echo "FACESENTINEL_MQTT_BROKER=${MQTT_BROKER}"
        fi
        echo "FACESENTINEL_CAMERA_BACKEND=${CAMERA_BACKEND}"
        if [[ -n "${CAMERA_WIDTH}" ]]; then
            echo "FACESENTINEL_CAMERA_WIDTH=${CAMERA_WIDTH}"
        fi
        if [[ -n "${CAMERA_HEIGHT}" ]]; then
            echo "FACESENTINEL_CAMERA_HEIGHT=${CAMERA_HEIGHT}"
        fi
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
        if [[ "${KIOSK_MODE}" -eq 1 ]]; then
            echo "FACESENTINEL_KIOSK=1"
        fi
        if [[ -n "${SCREEN_OFF_SEC}" ]]; then
            echo "FACESENTINEL_SCREEN_OFF_SEC=${SCREEN_OFF_SEC}"
        fi
        if [[ "${PROFILE}" == "headless" ]]; then
            echo "QT_QPA_PLATFORM=offscreen"
            echo "DISPLAY="
        elif [[ "${PROFILE}" == "kiosk-linuxfb" ]]; then
            echo "QT_QPA_PLATFORM=linuxfb:fb=${FB_DEV}"
            echo "QT_QUICK_BACKEND=software"
            echo "QT_QPA_FB_HIDECURSOR=1"
            echo "QT_QPA_FB_FORCE_FULLSCREEN=1"
            echo "QT_ENABLE_HIGHDPI_SCALING=0"
            echo "QT_FONT_DPI=96"
            echo "FACESENTINEL_FB_DEV=${FB_DEV}"
            echo "FACESENTINEL_DETECT_WIDTH=320"
            echo "DISPLAY="
        elif [[ "${PROFILE}" == "kiosk-eglfs" ]]; then
            echo "QT_QPA_PLATFORM=eglfs"
            echo "QT_QPA_EGLFS_HIDECURSOR=1"
            echo "QT_QPA_EGLFS_ALWAYS_SET_MODE=1"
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
fi
chmod 600 "${ENV_FILE}"

if [[ -n "${VNC_ALLOW}" ]]; then
    echo "VNC_EXTRA_ARGS=-allow ${VNC_ALLOW}" > "${PREFIX}/data/vnc.env"
fi

if [[ "${PROFILE}" != "headless" && "${PROFILE}" != "kiosk-x11" && "${PROFILE}" != "kiosk-linuxfb" && "${PROFILE}" != "kiosk-eglfs" ]] && [[ -n "${VNC_PASS}" ]] && command -v x11vnc >/dev/null 2>&1; then
    x11vnc -storepasswd "${VNC_PASS}" /etc/facesentinel-vnc.pass >/dev/null
    chmod 600 /etc/facesentinel-vnc.pass
fi

SERVICES=()
[[ "${PROFILE}" == "rk3399-imx219" ]] && SERVICES+=(facesentinel-camera.service)
if [[ "${PROFILE}" != "headless" && "${PROFILE}" != "kiosk-x11" && "${PROFILE}" != "kiosk-linuxfb" && "${PROFILE}" != "kiosk-eglfs" ]] && command -v Xvfb >/dev/null 2>&1; then
    SERVICES+=(facesentinel-xvfb.service)
    command -v x11vnc >/dev/null 2>&1 && SERVICES+=(facesentinel-vnc.service)
fi
SERVICES+=(facesentinel-app.service facesentinel-updater.service)

for svc in "${SERVICES[@]}"; do
    sed "s|/opt/facesentinel|${PREFIX}|g" "${PREFIX}/deploy/${svc}" > "/etc/systemd/system/${svc}"
done

DROPIN_DIR="/etc/systemd/system/facesentinel-app.service.d"
rm -f "${DROPIN_DIR}/kiosk-x11.conf" "${DROPIN_DIR}/kiosk-linuxfb.conf" "${DROPIN_DIR}/kiosk-eglfs.conf"
if [[ "${PROFILE}" == "kiosk-x11" || "${PROFILE}" == "kiosk-linuxfb" || "${PROFILE}" == "kiosk-eglfs" ]]; then
    if [[ -z "${KIOSK_USER}" ]]; then
        KIOSK_USER="${SUDO_USER:-}"
    fi
    if [[ -z "${KIOSK_USER}" || "${KIOSK_USER}" == "root" ]]; then
        KIOSK_USER="$(logname 2>/dev/null || true)"
    fi
    if [[ -z "${KIOSK_USER}" || "${KIOSK_USER}" == "root" ]]; then
        KIOSK_USER="$(id -un 1000 2>/dev/null || echo root)"
    fi
    KIOSK_GROUP="$(id -gn "${KIOSK_USER}")"
    KIOSK_HOME="$(getent passwd "${KIOSK_USER}" | cut -d: -f6 || true)"
    [[ -n "${KIOSK_HOME}" ]] || KIOSK_HOME="/home/${KIOSK_USER}"

    SUPP_GROUPS=()
    for grp in video input render tty gpio; do
        if getent group "${grp}" >/dev/null 2>&1; then
            SUPP_GROUPS+=("${grp}")
        fi
    done
    SUPP_LINE=""
    if (( ${#SUPP_GROUPS[@]} > 0 )); then
        SUPP_LINE="SupplementaryGroups=${SUPP_GROUPS[*]}"
    fi

    mkdir -p "${DROPIN_DIR}"
    if [[ "${PROFILE}" == "kiosk-x11" ]]; then
        cat > "${DROPIN_DIR}/kiosk-x11.conf" <<EOF
[Unit]
After=network-online.target display-manager.service
Wants=display-manager.service

[Service]
User=${KIOSK_USER}
Group=${KIOSK_GROUP}
Environment=DISPLAY=${KIOSK_DISPLAY}
Environment=XAUTHORITY=${KIOSK_HOME}/.Xauthority
ExecStartPre=${PREFIX}/deploy/kiosk_x11_pre.sh
ExecStopPost=-${PREFIX}/deploy/kiosk_x11_post.sh
EOF
    elif [[ "${PROFILE}" == "kiosk-eglfs" ]]; then
        cat > "${DROPIN_DIR}/kiosk-eglfs.conf" <<EOF
[Unit]
After=network-online.target systemd-udev-settle.service
Wants=systemd-udev-settle.service

[Service]
User=${KIOSK_USER}
Group=${KIOSK_GROUP}
${SUPP_LINE}
Environment=DISPLAY=
Environment=QT_QPA_PLATFORM=eglfs
Environment=QT_QPA_EGLFS_HIDECURSOR=1
Environment=QT_QPA_EGLFS_ALWAYS_SET_MODE=1
ExecStartPre=+${PREFIX}/deploy/kiosk_eglfs_pre.sh
ExecStopPost=-+${PREFIX}/deploy/kiosk_eglfs_post.sh
EOF
    else
        cat > "${DROPIN_DIR}/kiosk-linuxfb.conf" <<EOF
[Unit]
After=network-online.target systemd-udev-settle.service
Wants=systemd-udev-settle.service

[Service]
User=${KIOSK_USER}
Group=${KIOSK_GROUP}
${SUPP_LINE}
Environment=DISPLAY=
Environment=QT_QPA_PLATFORM=linuxfb:fb=${FB_DEV}
Environment=QT_QPA_FB_HIDECURSOR=1
Environment=QT_QPA_FB_FORCE_FULLSCREEN=1
ExecStartPre=+${PREFIX}/deploy/kiosk_linuxfb_pre.sh
ExecStopPost=-+${PREFIX}/deploy/kiosk_linuxfb_post.sh
EOF
    fi
    chown -R "${KIOSK_USER}:${KIOSK_GROUP}" "${PREFIX}/data"
    chown "root:${KIOSK_GROUP}" "${ENV_FILE}"
    chmod 640 "${ENV_FILE}"
fi

systemctl daemon-reload
if [[ "${ENABLE_AUTOSTART}" -eq 1 ]]; then
    systemctl enable "${SERVICES[@]}" >/dev/null 2>&1 || true
fi

echo "[FaceSentinel] Installed into ${PREFIX} (profile=${PROFILE})"
echo "Config : ${ENV_FILE}"
echo "Start  : sudo bash ${PREFIX}/deploy/start_all.sh"
