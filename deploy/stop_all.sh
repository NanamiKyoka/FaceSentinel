#!/usr/bin/env bash
set -euo pipefail

if [[ "${EUID}" -ne 0 ]]; then
    exec sudo -E bash "$0" "$@"
fi

SERVICES=(
    facesentinel-updater.service
    facesentinel-app.service
    facesentinel-vnc.service
    facesentinel-xvfb.service
    facesentinel-camera.service
)

echo "[FaceSentinel] 正在停止全部服务..."
systemctl stop "${SERVICES[@]}" || true

echo "=== FaceSentinel 服务状态 ==="
for svc in "${SERVICES[@]}"; do
    printf "  %-30s %s\n" "${svc}" "$(systemctl is-active "${svc}" || true)"
done
