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

ACTIVE_SERVICES=()
for svc in "${SERVICES[@]}"; do
    if [[ -f "/etc/systemd/system/${svc}" ]] || systemctl is-active --quiet "${svc}" 2>/dev/null; then
        ACTIVE_SERVICES+=("${svc}")
    fi
done

echo "[FaceSentinel] 正在停止服务..."
if (( ${#ACTIVE_SERVICES[@]} > 0 )); then
    systemctl stop "${ACTIVE_SERVICES[@]}" || true
fi

echo "=== FaceSentinel 服务状态 ==="
for svc in "${ACTIVE_SERVICES[@]}"; do
    printf "  %-30s %s\n" "${svc}" "$(systemctl is-active "${svc}" || true)"
done
