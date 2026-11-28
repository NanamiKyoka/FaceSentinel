#!/usr/bin/env bash
set -euo pipefail

if [[ "${EUID}" -ne 0 ]]; then
    exec sudo -E bash "$0" "$@"
fi

SCRIPT_DIR="$(cd -- "$(dirname -- "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)"
APP_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
SERVICES=(
    facesentinel-camera.service
    facesentinel-xvfb.service
    facesentinel-vnc.service
    facesentinel-app.service
    facesentinel-updater.service
)

chmod +x "${SCRIPT_DIR}/init_camera.sh"

NEED_RELOAD=0
for svc in "${SERVICES[@]}"; do
    src="${SCRIPT_DIR}/${svc}"
    dst="/etc/systemd/system/${svc}"
    if [[ -f "${src}" ]] && { [[ ! -f "${dst}" ]] || ! cmp -s "${src}" "${dst}"; }; then
        cp "${src}" "${dst}"
        NEED_RELOAD=1
    fi
done

if [[ "${NEED_RELOAD}" -eq 1 ]]; then
    systemctl daemon-reload
    systemctl disable "${SERVICES[@]}" >/dev/null 2>&1 || true
fi

if [[ ! -f /etc/facesentinel-vnc.pass ]] && command -v x11vnc >/dev/null 2>&1; then
    x11vnc -storepasswd 1234 /etc/facesentinel-vnc.pass >/dev/null
    chmod 600 /etc/facesentinel-vnc.pass
fi

mkdir -p "${APP_ROOT}/data"

echo "[FaceSentinel] 正在启动摄像头管线、虚拟显示与 VNC 服务..."
systemctl start facesentinel-camera.service facesentinel-xvfb.service facesentinel-vnc.service

echo "[FaceSentinel] 正在启动核心识别、OTA 守护与 Web 服务..."
systemctl start facesentinel-app.service facesentinel-updater.service

if command -v curl >/dev/null 2>&1; then
    for _ in $(seq 1 30); do
        if curl -fsS http://127.0.0.1:8000/api/health >/dev/null 2>&1; then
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
echo "TigerVNC 预览 : ${HOST_IP}:5901 (密码: 1234)"
echo "Web 管理后台  : http://${HOST_IP}:8000"
echo "停止全部服务  : ${SCRIPT_DIR}/stop_all.sh"
