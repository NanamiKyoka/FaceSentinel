#!/usr/bin/env bash
set -euo pipefail

WAIT_SEC="${FACESENTINEL_X11_WAIT_SEC:-30}"
DISP="${DISPLAY:-:0}"
DISP_NUM="${DISP#*:}"
DISP_NUM="${DISP_NUM%%.*}"
X_SOCK="/tmp/.X11-unix/X${DISP_NUM}"

ready=0
for _ in $(seq 1 $((WAIT_SEC * 2))); do
    if [[ -n "${XAUTHORITY:-}" && ! -r "${XAUTHORITY}" ]]; then
        sleep 0.5
        continue
    fi
    if command -v xset >/dev/null 2>&1; then
        if xset q >/dev/null 2>&1; then
            ready=1
            break
        fi
    elif [[ -S "${X_SOCK}" ]]; then
        ready=1
        break
    fi
    sleep 0.5
done

if [[ "${ready}" -ne 1 ]]; then
    echo "[FaceSentinel] X11 display ${DISP} not ready after ${WAIT_SEC}s" >&2
    exit 1
fi

xset s off >/dev/null 2>&1 || true
xset -dpms >/dev/null 2>&1 || true
xset s noblank >/dev/null 2>&1 || true

for bl in /sys/class/backlight/*/bl_power; do
    if [[ -w "${bl}" ]]; then
        echo 0 > "${bl}" 2>/dev/null || true
    fi
done
