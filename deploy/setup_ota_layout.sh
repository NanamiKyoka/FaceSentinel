#!/usr/bin/env bash
set -euo pipefail

BASE_DIR="${1:-/opt/facesentinel}"
INIT_VER="${2:-0.2.0}"
REL_DIR="${BASE_DIR}/releases/app-${INIT_VER}"

mkdir -p "${REL_DIR}/bin" "${BASE_DIR}/data/snapshots" "${BASE_DIR}/bin"
if [[ -x "${BASE_DIR}/bin/facesentinel_app" && ! -x "${REL_DIR}/bin/facesentinel_app" ]]; then
    cp "${BASE_DIR}/bin/facesentinel_app" "${REL_DIR}/bin/facesentinel_app"
fi

ln -sfn "${REL_DIR}" "${BASE_DIR}/current"
echo "Initialized ${BASE_DIR}/current -> ${REL_DIR}"
