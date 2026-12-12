#!/usr/bin/env bash
set -u

for bl in /sys/class/backlight/*/bl_power; do
    if [[ -w "${bl}" ]]; then
        echo 0 > "${bl}" 2>/dev/null || true
    fi
done
