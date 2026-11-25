#!/usr/bin/env bash
# Tinker Board 2S (RK3399) + Raspberry Pi Camera V2 (IMX219) + rkisp1 流水线初始化脚本
# 保证传感器、CSI、ISP 裁切与 Resizer 节点格式严格一致，消除 VIDIOC_STREAMON EPIPE (-32) 错误

set -euo pipefail

WIDTH="${1:-1920}"
HEIGHT="${2:-1080}"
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

echo "[FaceSentinel] 重置并配置 ${MEDIA_DEV} 拓扑 (${WIDTH}x${HEIGHT})..."

media-ctl -d "${MEDIA_DEV}" -r
media-ctl -d "${MEDIA_DEV}" -l '"imx219 1-0010":0 -> "rkisp1_csi":0 [1]'
media-ctl -d "${MEDIA_DEV}" -l '"rkisp1_csi":1 -> "rkisp1_isp":0 [1]'
media-ctl -d "${MEDIA_DEV}" -l '"rkisp1_isp":2 -> "rkisp1_resizer_mainpath":0 [1]'

media-ctl -d "${MEDIA_DEV}" -V "\"imx219 1-0010\":0 [fmt:SRGGB10_1X10/${WIDTH}x${HEIGHT}]"
media-ctl -d "${MEDIA_DEV}" -V "\"rkisp1_csi\":0 [fmt:SRGGB10_1X10/${WIDTH}x${HEIGHT}]"
media-ctl -d "${MEDIA_DEV}" -V "\"rkisp1_csi\":1 [fmt:SRGGB10_1X10/${WIDTH}x${HEIGHT}]"
media-ctl -d "${MEDIA_DEV}" -V "\"rkisp1_isp\":0 [fmt:SRGGB10_1X10/${WIDTH}x${HEIGHT} crop:(0,0)/${WIDTH}x${HEIGHT}]"
media-ctl -d "${MEDIA_DEV}" -V "\"rkisp1_isp\":2 [fmt:YUYV8_2X8/${WIDTH}x${HEIGHT} crop:(0,0)/${WIDTH}x${HEIGHT}]"
media-ctl -d "${MEDIA_DEV}" -V "\"rkisp1_resizer_mainpath\":0 [fmt:YUYV8_2X8/${WIDTH}x${HEIGHT} crop:(0,0)/${WIDTH}x${HEIGHT}]"
media-ctl -d "${MEDIA_DEV}" -V "\"rkisp1_resizer_mainpath\":1 [fmt:YUYV8_2X8/${WIDTH}x${HEIGHT}]"

v4l2-ctl -d "${VIDEO_DEV}" --set-fmt-video="width=${WIDTH},height=${HEIGHT},pixelformat=YUYV"

echo "[FaceSentinel] 相机流水线配置完成: ${VIDEO_DEV} -> ${WIDTH}x${HEIGHT} YUYV"
