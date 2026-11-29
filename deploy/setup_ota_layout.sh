#!/usr/bin/env bash
set -euo pipefail

BASE_DIR="${1:-/opt/facesentinel}"
INIT_VER="${2:-0.3.0}"
REL_DIR="${BASE_DIR}/releases/app-${INIT_VER}"
MODEL_REL_DIR="${BASE_DIR}/releases/model-default"

mkdir -p "${REL_DIR}/bin" "${MODEL_REL_DIR}" "${BASE_DIR}/data/snapshots" "${BASE_DIR}/bin"
if [[ -x "${BASE_DIR}/bin/facesentinel_app" && ! -x "${REL_DIR}/bin/facesentinel_app" ]]; then
    cp "${BASE_DIR}/bin/facesentinel_app" "${REL_DIR}/bin/facesentinel_app"
fi

if [[ -d "${BASE_DIR}/models" && ! -L "${BASE_DIR}/models" ]]; then
    if compgen -G "${BASE_DIR}/models/*.onnx" >/dev/null; then
        cp -f "${BASE_DIR}"/models/*.onnx "${MODEL_REL_DIR}/"
    fi
    rm -rf "${BASE_DIR}/models"
fi

ln -sfn "${REL_DIR}" "${BASE_DIR}/current"
ln -sfn "${MODEL_REL_DIR}" "${BASE_DIR}/models"
echo "Initialized ${BASE_DIR}/current -> ${REL_DIR}, ${BASE_DIR}/models -> ${MODEL_REL_DIR}"
