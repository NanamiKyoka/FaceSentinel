#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"

BUILD_DIR="${1:-${PROJECT_ROOT}/build/linux-release}"
OUT_DIR="${2:-${PROJECT_ROOT}/build/dist}"
ARCH_LABEL="${FACESENTINEL_ARCH:-$(uname -m)}"
case "${ARCH_LABEL}" in
    x86_64|amd64) ARCH_LABEL="amd64" ;;
    aarch64|arm64) ARCH_LABEL="arm64" ;;
esac

PKG_NAME="facesentinel-edge-linux-${ARCH_LABEL}"
STAGE_DIR="${OUT_DIR}/${PKG_NAME}"

APP_BIN="${BUILD_DIR}/app/facesentinel_app"
if [[ ! -x "${APP_BIN}" && -x "${BUILD_DIR}/facesentinel_app" ]]; then
    APP_BIN="${BUILD_DIR}/facesentinel_app"
fi
if [[ ! -x "${APP_BIN}" ]]; then
    echo "[ERROR] facesentinel_app not found under ${BUILD_DIR}" >&2
    exit 1
fi

rm -rf "${STAGE_DIR}"
mkdir -p "${STAGE_DIR}/bin" "${STAGE_DIR}/deploy" "${STAGE_DIR}/scripts" "${STAGE_DIR}/models"

cp -f "${APP_BIN}" "${STAGE_DIR}/bin/facesentinel_app"
chmod +x "${STAGE_DIR}/bin/facesentinel_app"

if command -v go >/dev/null 2>&1; then
    (cd "${PROJECT_ROOT}/updater" && CGO_ENABLED=0 go build -ldflags="-s -w" -o "${STAGE_DIR}/bin/facesentinel-updater" ./cmd/updater)
elif [[ -x "${PROJECT_ROOT}/build/facesentinel-updater-${ARCH_LABEL}" ]]; then
    cp -f "${PROJECT_ROOT}/build/facesentinel-updater-${ARCH_LABEL}" "${STAGE_DIR}/bin/facesentinel-updater"
fi

if [[ "${FACESENTINEL_BUNDLE_LIBS:-0}" == "1" ]] && command -v ldd >/dev/null 2>&1; then
    mkdir -p "${STAGE_DIR}/lib"
    ldd "${STAGE_DIR}/bin/facesentinel_app" | awk '/=> \// {print $3}' | while read -r lib; do
        case "$(basename "${lib}")" in
            libc.so*|libm.so*|libdl.so*|libpthread.so*|librt.so*|libstdc++.so*|libgcc_s.so*|ld-linux*.so*)
                continue ;;
        esac
        cp -nL "${lib}" "${STAGE_DIR}/lib/" || true
    done
    if command -v patchelf >/dev/null 2>&1; then
        patchelf --set-rpath '$ORIGIN/../lib' "${STAGE_DIR}/bin/facesentinel_app" || true
    fi
fi

cp -f "${PROJECT_ROOT}/deploy/"*.service "${PROJECT_ROOT}/deploy/"*.sh "${STAGE_DIR}/deploy/"
chmod +x "${STAGE_DIR}/deploy/"*.sh
cp -f "${PROJECT_ROOT}/scripts/sync_models.sh" "${STAGE_DIR}/scripts/"
chmod +x "${STAGE_DIR}/scripts/sync_models.sh"
cp -f "${PROJECT_ROOT}/models/manifest.json" "${STAGE_DIR}/models/"

if [[ "${FACESENTINEL_INCLUDE_MODELS:-0}" == "1" ]] && compgen -G "${PROJECT_ROOT}/models/*.onnx" >/dev/null; then
    cp -f "${PROJECT_ROOT}/models/"*.onnx "${STAGE_DIR}/models/"
fi

mkdir -p "${OUT_DIR}"
TAR_PATH="${OUT_DIR}/${PKG_NAME}.tar.gz"
tar -C "${OUT_DIR}" -czf "${TAR_PATH}" "${PKG_NAME}"
echo "Packaged Linux edge bundle: ${TAR_PATH}"
