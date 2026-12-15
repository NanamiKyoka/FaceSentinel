#!/usr/bin/env bash
set -euo pipefail

if [[ "${EUID}" -ne 0 ]]; then
    exec sudo -E bash "$0" "$@"
fi

SCRIPT_DIR="$(cd -- "$(dirname -- "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)"
APP_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"

if [[ -f "${APP_ROOT}/data/edge.env" ]]; then
    set -a
    # shellcheck disable=SC1091
    source "${APP_ROOT}/data/edge.env"
    set +a
fi

PROFILE="${FACESENTINEL_PROFILE:-}"
if [[ -z "${PROFILE}" ]]; then
    if [[ -e /dev/media0 ]] && grep -qi "imx219" /sys/class/video4linux/v4l-subdev*/name 2>/dev/null; then
        PROFILE="rk3399-imx219"
    elif command -v Xvfb >/dev/null 2>&1; then
        PROFILE="generic"
    else
        PROFILE="headless"
    fi
fi

SERVICES=()
if [[ "${PROFILE}" == "rk3399-imx219" ]]; then
    SERVICES+=(facesentinel-camera.service)
fi
if [[ "${PROFILE}" != "headless" && "${PROFILE}" != "kiosk-x11" && "${PROFILE}" != "kiosk-linuxfb" && "${PROFILE}" != "kiosk-eglfs" ]] && command -v Xvfb >/dev/null 2>&1; then
    SERVICES+=(facesentinel-xvfb.service)
    if command -v x11vnc >/dev/null 2>&1; then
        SERVICES+=(facesentinel-vnc.service)
    fi
fi
SERVICES+=(facesentinel-app.service facesentinel-updater.service)

chmod +x "${SCRIPT_DIR}/init_camera.sh" "${SCRIPT_DIR}/kiosk_x11_pre.sh" "${SCRIPT_DIR}/kiosk_x11_post.sh" "${SCRIPT_DIR}/kiosk_linuxfb_pre.sh" "${SCRIPT_DIR}/kiosk_linuxfb_post.sh" "${SCRIPT_DIR}/kiosk_eglfs_pre.sh" "${SCRIPT_DIR}/kiosk_eglfs_post.sh" 2>/dev/null || true

NEED_RELOAD=0
for svc in "${SERVICES[@]}"; do
    src="${SCRIPT_DIR}/${svc}"
    dst="/etc/systemd/system/${svc}"
    if [[ -f "${src}" ]]; then
        rendered="$(sed "s|/opt/facesentinel|${APP_ROOT}|g" "${src}")"
        if [[ ! -f "${dst}" ]] || [[ "$(cat "${dst}")" != "${rendered}" ]]; then
            printf '%s\n' "${rendered}" > "${dst}"
            NEED_RELOAD=1
        fi
    fi
done

if [[ "${NEED_RELOAD}" -eq 1 ]]; then
    systemctl daemon-reload
fi

if [[ "${PROFILE}" != "headless" && "${PROFILE}" != "kiosk-x11" && "${PROFILE}" != "kiosk-linuxfb" && "${PROFILE}" != "kiosk-eglfs" ]] && [[ ! -f /etc/facesentinel-vnc.pass ]] && command -v x11vnc >/dev/null 2>&1; then
    VNC_PASS="${FACESENTINEL_VNC_PASS:-1234}"
    x11vnc -storepasswd "${VNC_PASS}" /etc/facesentinel-vnc.pass >/dev/null
    chmod 600 /etc/facesentinel-vnc.pass
fi

mkdir -p "${APP_ROOT}/data"

echo "[FaceSentinel] 启动配置 Profile=${PROFILE}, APP_ROOT=${APP_ROOT}"
systemctl start "${SERVICES[@]}"

HTTP_PORT="${FACESENTINEL_PORT:-8000}"
if command -v curl >/dev/null 2>&1; then
    for _ in $(seq 1 30); do
        if curl -fsS "http://127.0.0.1:${HTTP_PORT}/api/health" >/dev/null 2>&1; then
            break
        fi
        sleep 0.5
    done
fi

HOST_IP="$(hostname -I 2>/dev/null | awk '{print $1}')"
HOST_IP="${HOST_IP:-127.0.0.1}"

echo
echo "=== FaceSentinel 服务状态 ==="
for svc in "${SERVICES[@]}"; do
    printf "  %-30s %s\n" "${svc}" "$(systemctl is-active "${svc}" || true)"
done
echo
if [[ "${PROFILE}" != "headless" && "${PROFILE}" != "kiosk-x11" && "${PROFILE}" != "kiosk-linuxfb" && "${PROFILE}" != "kiosk-eglfs" ]] && systemctl is-active --quiet facesentinel-vnc.service 2>/dev/null; then
    echo "VNC 预览      : ${HOST_IP}:5901"
fi
echo "Web 管理后台  : http://${HOST_IP}:${HTTP_PORT}"
echo "停止全部服务  : ${SCRIPT_DIR}/stop_all.sh"
