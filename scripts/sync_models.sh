#!/usr/bin/env sh
set -eu

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
PROJECT_ROOT="${FACESENTINEL_PROJECT_ROOT:-$(CDPATH= cd -- "${SCRIPT_DIR}/.." && pwd)}"
MODELS_DIR="${1:-${FACESENTINEL_MODELS_DIR:-${PROJECT_ROOT}/models}}"
REF_ONNX_DIR="${PROJECT_ROOT}/../reference/Silent-Face-Anti-Spoofing-onnx/onnx"
MIRROR_PREFIX="${FACESENTINEL_GITHUB_MIRROR:-}"

mkdir -p "${MODELS_DIR}"

sha256_file() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum "$1" | awk '{print $1}'
    elif command -v shasum >/dev/null 2>&1; then
        shasum -a 256 "$1" | awk '{print $1}'
    else
        openssl dgst -sha256 "$1" | awk '{print $NF}'
    fi
}

download_file() {
    dl_url="$1"
    dl_dst="$2"
    if [ -n "${MIRROR_PREFIX}" ]; then
        dl_url="${MIRROR_PREFIX%/}/${dl_url}"
    fi
    if command -v curl >/dev/null 2>&1; then
        curl -fL --retry 3 --connect-timeout 15 --max-time 180 -o "${dl_dst}" "${dl_url}"
    elif command -v wget >/dev/null 2>&1; then
        wget -q -T 30 -O "${dl_dst}" "${dl_url}"
    else
        echo "[ERROR] curl or wget is required to download models" >&2
        return 1
    fi
}

sync_model() {
    filename="$1"
    expected_sha="$2"
    url="$3"
    dst="${MODELS_DIR}/${filename}"
    tmp="${dst}.tmp"

    if [ -f "${dst}" ]; then
        actual_sha="$(sha256_file "${dst}")"
        if [ "${actual_sha}" = "${expected_sha}" ]; then
            echo "[OK] ${filename} (sha256 verified)"
            return 0
        fi
        echo "[WARN] ${filename} checksum mismatch (${actual_sha}), re-fetching..."
    fi

    if [ -f "${REF_ONNX_DIR}/${filename}" ]; then
        ref_sha="$(sha256_file "${REF_ONNX_DIR}/${filename}")"
        if [ "${ref_sha}" = "${expected_sha}" ]; then
            cp -f "${REF_ONNX_DIR}/${filename}" "${dst}"
            echo "[OK] ${filename} (copied from local reference)"
            return 0
        fi
    fi

    echo "[DOWNLOAD] ${filename} <- ${url}"
    rm -f "${tmp}"
    download_file "${url}" "${tmp}"
    dl_sha="$(sha256_file "${tmp}")"
    if [ "${dl_sha}" != "${expected_sha}" ]; then
        rm -f "${tmp}"
        echo "[ERROR] ${filename} sha256 mismatch: expected ${expected_sha}, got ${dl_sha}" >&2
        return 1
    fi
    mv -f "${tmp}" "${dst}"
    echo "[OK] ${filename}"
}

sync_model "2.7_80x80_MiniFASNetV2.onnx" "0cbe5caec95c31de9d2ef845cb85407d76aecd1b6a2c0e343f7d35306bfbccb8" "https://github.com/QingHeYang/Silent-Face-Anti-Spoofing-onnx/raw/main/onnx/2.7_80x80_MiniFASNetV2.onnx"
sync_model "4_0_0_80x80_MiniFASNetV1SE.onnx" "a25886a85cdcfa2c4ea23edb71de35f250c17827b4cadd253a972b28c80fdf1e" "https://github.com/QingHeYang/Silent-Face-Anti-Spoofing-onnx/raw/main/onnx/4_0_0_80x80_MiniFASNetV1SE.onnx"
sync_model "face_detection_yunet_2023mar.onnx" "8f2383e4dd3cfbb4553ea8718107fc0423210dc964f9f4280604804ed2552fa4" "https://github.com/opencv/opencv_zoo/raw/main/models/face_detection_yunet/face_detection_yunet_2023mar.onnx"
sync_model "face_recognition_sface_2021dec.onnx" "0ba9fbfa01b5270c96627c4ef784da859931e02f04419c829e83484087c34e79" "https://github.com/opencv/opencv_zoo/raw/main/models/face_recognition_sface/face_recognition_sface_2021dec.onnx"
