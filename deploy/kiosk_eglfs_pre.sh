#!/usr/bin/env bash
set -euo pipefail

DRI_DEV="${FACESENTINEL_DRI_DEV:-/dev/dri/card0}"
WAIT_SEC="${FACESENTINEL_DRI_WAIT_SEC:-10}"

ready=0
for _ in $(seq 1 $((WAIT_SEC * 2))); do
    if [[ -c "${DRI_DEV}" ]]; then
        ready=1
        break
    fi
    sleep 0.5
done

if [[ "${ready}" -ne 1 ]]; then
    echo "[FaceSentinel] DRM device ${DRI_DEV} not ready after ${WAIT_SEC}s" >&2
    exit 1
fi

for vt in /sys/class/vtconsole/vtcon*; do
    [[ -d "${vt}" ]] || continue
    if grep -qi "frame buffer device" "${vt}/name" 2>/dev/null && [[ -w "${vt}/bind" ]]; then
        echo 0 > "${vt}/bind" 2>/dev/null || true
    fi
done

if [[ -w /dev/tty1 ]]; then
    printf '\033[2J\033[H\033[?25l' > /dev/tty1 2>/dev/null || true
fi

for bl in /sys/class/backlight/*/bl_power; do
    if [[ -w "${bl}" ]]; then
        echo 0 > "${bl}" 2>/dev/null || true
    fi
done
