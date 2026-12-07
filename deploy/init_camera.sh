#!/usr/bin/env bash
set -euo pipefail

OUT_W="${1:-1280}"
OUT_H="${2:-720}"
USER_SENSOR_W="${SENSOR_W:-}"
USER_SENSOR_H="${SENSOR_H:-}"
SENSOR_W="${USER_SENSOR_W:-1920}"
SENSOR_H="${USER_SENSOR_H:-1080}"

if [[ -z "${USER_SENSOR_W}" && -z "${USER_SENSOR_H}" ]]; then
    if [[ "${OUT_W}" == "1920" && "${OUT_H}" == "1080" ]] || [[ "${OUT_W}" == "1280" && "${OUT_H}" == "720" ]]; then
        SENSOR_W="1920"
        SENSOR_H="1080"
    elif [[ "${OUT_W}" == "640" && "${OUT_H}" == "480" && -z "${FORCE_FULL_FOV:-}" ]]; then
        SENSOR_W="640"
        SENSOR_H="480"
    else
        SENSOR_W="1640"
        SENSOR_H="1232"
    fi
fi

CROP_X=0
CROP_Y=0
CROP_W="${SENSOR_W}"
CROP_H="${SENSOR_H}"
if (( OUT_W * SENSOR_H > OUT_H * SENSOR_W )); then
    CROP_H=$(( (SENSOR_W * OUT_H / OUT_W) & ~1 ))
    CROP_Y=$(( ((SENSOR_H - CROP_H) / 2) & ~1 ))
elif (( OUT_W * SENSOR_H < OUT_H * SENSOR_W )); then
    CROP_W=$(( (SENSOR_H * OUT_W / OUT_H) & ~1 ))
    CROP_X=$(( ((SENSOR_W - CROP_W) / 2) & ~1 ))
fi

MEDIA_DEV="${MEDIA_DEV:-/dev/media0}"
VIDEO_DEV="${VIDEO_DEV:-/dev/video0}"

if ! command -v media-ctl >/dev/null 2>&1 || ! command -v v4l2-ctl >/dev/null 2>&1; then
    echo "[ERROR] 需要安装 v4l-utils (media-ctl / v4l2-ctl)" >&2
    exit 1
fi

if [[ ! -e "${MEDIA_DEV}" ]]; then
    echo "[ERROR] 未找到媒体设备 ${MEDIA_DEV}，请确认 rockchip_isp1 与 imx219 模块已加载" >&2
    exit 1
fi

echo "[FaceSentinel] 重置并配置 ${MEDIA_DEV} (传感器 ${SENSOR_W}x${SENSOR_H} -> 硬件缩放 ${OUT_W}x${OUT_H})..."

media-ctl -d "${MEDIA_DEV}" -r
media-ctl -d "${MEDIA_DEV}" -l '"imx219 1-0010":0 -> "rkisp1_csi":0 [1]'
media-ctl -d "${MEDIA_DEV}" -l '"rkisp1_csi":1 -> "rkisp1_isp":0 [1]'
media-ctl -d "${MEDIA_DEV}" -l '"rkisp1_isp":2 -> "rkisp1_resizer_mainpath":0 [1]'

media-ctl -d "${MEDIA_DEV}" -V "\"imx219 1-0010\":0 [fmt:SRGGB10_1X10/${SENSOR_W}x${SENSOR_H}]"
media-ctl -d "${MEDIA_DEV}" -V "\"rkisp1_csi\":0 [fmt:SRGGB10_1X10/${SENSOR_W}x${SENSOR_H}]"
media-ctl -d "${MEDIA_DEV}" -V "\"rkisp1_csi\":1 [fmt:SRGGB10_1X10/${SENSOR_W}x${SENSOR_H}]"
media-ctl -d "${MEDIA_DEV}" -V "\"rkisp1_isp\":0 [fmt:SRGGB10_1X10/${SENSOR_W}x${SENSOR_H} crop:(0,0)/${SENSOR_W}x${SENSOR_H}]"
media-ctl -d "${MEDIA_DEV}" -V "\"rkisp1_isp\":2 [fmt:YUYV8_2X8/${SENSOR_W}x${SENSOR_H} crop:(0,0)/${SENSOR_W}x${SENSOR_H}]"
media-ctl -d "${MEDIA_DEV}" -V "\"rkisp1_resizer_mainpath\":0 [fmt:YUYV8_2X8/${SENSOR_W}x${SENSOR_H} crop:(${CROP_X},${CROP_Y})/${CROP_W}x${CROP_H}]"
media-ctl -d "${MEDIA_DEV}" -V "\"rkisp1_resizer_mainpath\":1 [fmt:YUYV8_2X8/${OUT_W}x${OUT_H}]"

v4l2-ctl -d "${VIDEO_DEV}" --set-fmt-video="width=${OUT_W},height=${OUT_H},pixelformat=YUYV"

IMX219_EXPOSURE="${IMX219_EXPOSURE:-1750}"
IMX219_ANALOGUE_GAIN="${IMX219_ANALOGUE_GAIN:-180}"
IMX219_DIGITAL_GAIN="${IMX219_DIGITAL_GAIN:-384}"

SENSOR_SUBDEV=$(media-ctl -d "${MEDIA_DEV}" -e "imx219 1-0010" 2>/dev/null || true)
if [[ -n "${SENSOR_SUBDEV}" && -e "${SENSOR_SUBDEV}" ]]; then
    v4l2-ctl -d "${SENSOR_SUBDEV}" -c "exposure=${IMX219_EXPOSURE},analogue_gain=${IMX219_ANALOGUE_GAIN},digital_gain=${IMX219_DIGITAL_GAIN}" || true
fi

echo "[FaceSentinel] 相机流水线配置完成: ${VIDEO_DEV} -> ${OUT_W}x${OUT_H} YUYV"
