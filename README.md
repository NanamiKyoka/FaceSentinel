# FaceSentinel

[![CI](https://github.com/NanamiKyoka/FaceSentinel/actions/workflows/ci.yml/badge.svg)](https://github.com/NanamiKyoka/FaceSentinel/actions/workflows/ci.yml)
[![Release](https://github.com/NanamiKyoka/FaceSentinel/actions/workflows/release.yml/badge.svg)](https://github.com/NanamiKyoka/FaceSentinel/actions/workflows/release.yml)
[![License](https://img.shields.io/badge/License-Apache_2.0-blue.svg)](LICENSE)

面向分布式门禁场景的**云边协同人脸活体识别与集中管控系统**。支持 **Windows / 通用 Linux（x86_64、ARM64）/ Raspberry Pi 4B / ASUS Tinker Board 2S (RK3399)** 边缘终端与 **Docker 云端中心**协同运行，兼顾断网自治、原子 OTA 升级与嵌入式低功耗唤醒。

## 界面预览

| 中心 Web 管理后台 (`hub/webui`) | 边缘本地控制台 (`:8000`) |
| :---: | :---: |
| ![中心 Web 管理后台](docs/assets/web-admin-overview.png) | ![边缘本地控制台](docs/assets/edge-console-monitor.png) |

## 系统架构

```mermaid
flowchart LR
    subgraph Cloud["云端中心 (Docker Compose)"]
        Web["Vue 3 管理后台"] --> Hub["Go Hub (:8080)<br/>Gin + PostgreSQL 17"]
        Hub <-->|HTTP /internal/extract_feature| Extractor["facesentinel_extractor (:9001)<br/>C++20 共享视觉引擎"]
        Hub <-->|MQTT| Broker["Eclipse Mosquitto (:1883)"]
    end

    subgraph Edge["边缘门禁终端 (Linux / RPi 4B / RK3399 / Windows)"]
        App["Qt 6 QML 终端 (:8000 / :8001)<br/>facesentinel_engine + SQLite WAL"]
        App <-->|HTTP 增量同步 / 补传| Hub
        App <-->|MQTT 指令 / 心跳| Broker
        Updater["Go OTA Updater<br/>SHA-256 + Ed25519"] <-->|OTA_UPGRADE / 状态上报| Broker
        Updater -->|原子切换 current 软链 & 健康检查| App
    end
```

## 核心工程设计与技术选型

1. **云边同源视觉引擎 (`engine/`)**
   - 中心特征提取与边缘实时识别共用同一套 C++20 静态库 `facesentinel_engine`（**YuNet** 人脸检测与 5 点对齐 + **MiniFASNet V1SE/V2** 双分支静默活体防伪 + **SFace** 128 维 / 512B 特征提取），避免跨语言或跨版本推理带来的特征空间漂移。
   - 中心端通过独立的 `facesentinel_extractor` HTTP 服务完成照片质检与特征入库，边缘端仅同步特征向量与元数据。

2. **断网自治与增量幂等同步 (`hub/` + `app/`)**
   - 边缘端采用 **SQLite WAL** 持久化同步底库与离线 Outbox（`outbox_access_logs` / `outbox_alerts`）：联网时实时上行，断网时本地照常完成活体检测与门锁控制并落盘流水，恢复连接后按幂等序列自动补传。
   - 中心端基于园区/楼栋、性别隔离策略、权限组与每日生效时段做作用域投影，通过 `sync_seq` 增量下发至对应门禁设备；支持 6 位配对码审批、ZIP+CSV 批量建档以及基于 `IN`/`OUT` 流水的晚归与连续未归预警。

3. **独立进程原子 OTA 与自动回滚 (`updater/`)**
   - 独立 Go 守护进程监听 `campus/edge/<device_id>/cmd` 的 `OTA_UPGRADE` 指令，依次校验架构兼容性、SHA-256 与 **Ed25519** 签名，解压至 `<base>/releases/<type>-<version>` 并原子切换 `<base>/current` 软链。
   - 重启服务后轮询边缘端健康检查接口，超时或异常时自动切回上一版本软链，并向中心上报 `ROLLED_BACK` 状态与 `OTA_ROLLBACK` 严重告警。

4. **嵌入式低功耗与多平台硬件适配 (`app/` + `deploy/`)**
   - **多端显示与控制**：三端（Qt 6 QML 终端、Hub Vue 3 管理台、边缘内置 `:8000` 诊断控制台）采用统一的 **Warm Paper Swiss Utility** 界面规范，支持明暗主题与 `GUARD` / `ADMIN` 权限隔离。
   - **树莓派 4B 无桌面直出**：提供 `kiosk-linuxfb`（fbcon 解绑与背光守护）、`kiosk-eglfs`（DRM/KMS）与 `kiosk-x11` 模式，适配 **320×480 SPI 竖屏**高对比度 Kiosk 界面与 `gpiochip` / `sysfs` / 外部命令门锁控制；同时支持 RK3399 `libcamera` RKISP1 + IMX219。
   - **息屏两阶段唤醒 (`WakeVerify`)**：无人超时自动关闭背光并停止视觉推理；唤醒阶段先通过中心 ROI 与零均值亮度归一化帧差过滤光影晃动，进入静默校验确认存在合规人脸后再点亮屏幕，降低误触发与持续发热。

5. **安全加固与全链路 CI/Release (`.github/workflows/`)**
   - Hub 与边缘 Web 默认启用随机持久化密钥与安全响应头，支持通过 `HUB_STRICT_SECURITY` 与 `FACESENTINEL_WEB_STRICT` 开启生产严格校验。
   - GitHub Actions 覆盖 Go 单元测试、Vue 3 类型检查与 Vitest、Debian Trixie Qt 6 编译 + CTest + `qmllint`、Windows MSVC + vcpkg 构建，以及标签触发的多架构 Docker 镜像与带 `SHA256SUMS` 的边缘端压缩包发布。

## 目录结构

```text
FaceSentinel/
├── engine/                 # C++20 共享视觉引擎 (facesentinel_engine) 与特征提取服务 (facesentinel_extractor)
├── app/                    # Qt 6 QML + C++20 边缘门禁终端 (facesentinel_app)
├── hub/                    # Go 中心管控服务 (cmd/hub, internal/service, migrations, webui/dist)
├── web/                    # Vue 3 + Vite + TypeScript 管理后台源码
├── updater/                # Go 独立 OTA 守护与原子软链回滚程序 (facesentinel-updater)
├── models/                 # ONNX 模型目录与 SHA-256 清单 (manifest.json)
├── deploy/                 # Docker Compose 编排、边缘安装脚本 (install_edge.sh) 与 systemd 模板
├── scripts/                # 跨平台模型拉取、打包与端到端回归脚本
├── tests/                  # C++ / Qt 单元测试
├── docs/DEPLOYMENT.md      # 生产环境部署、TLS/MQTT 鉴权与树莓派 Kiosk 配置指南
├── CMakeLists.txt          # 根 CMake 配置（支持 -DBUILD_EDGE_APP=OFF 仅构建提取器）
└── CMakePresets.json       # Windows MSVC / Linux / ARM64 构建预设
```

## 快速开始

### 1. 云端中心一键部署（Docker Compose）

```bash
cd deploy
cp .env.example .env
docker compose up -d --build
```

`model-init` 容器会自动拉取并校验 4 个 ONNX 模型，完成后启动 PostgreSQL 17、Mosquitto、特征提取器与 Hub（默认访问 `http://<宿主机IP>:8080`，初始管理员 `admin` / `facesentinel123`，生产环境请及时修改密码并启用严格安全模式环境变量）。完整配置见 [docs/DEPLOYMENT.md](docs/DEPLOYMENT.md)。

### 2. 拉取与校验 ONNX 模型

Linux / macOS（若拉取 GitHub 较慢，可附加 `FACESENTINEL_GITHUB_MIRROR` 环境变量）：

```bash
bash ./scripts/sync_models.sh
```

Windows：

```powershell
.\scripts\sync_models.ps1
```

### 3. 源码构建与运行

Linux：

```bash
cmake --preset linux-release
cmake --build --preset linux-release -j"$(nproc)"
ctest --test-dir build/linux-release --output-on-failure
```

Windows（自动探测 `QT_DIR` / `VCPKG_ROOT` / Visual Studio）：

```powershell
.\scripts\verify_all.ps1 -SkipE2E
.\scripts\package_windows_edge.ps1
```

单机多实例与模拟摄像头 / Kiosk 调试：

```powershell
.\scripts\run_edge_instance.ps1 -Instance dorm_e3_in -CameraSource .\build\test_faces\student_test_1.jpg
```

或直接通过 CLI 参数启动：

```bash
facesentinel_app --instance=e3_in --hub-url=http://<HubIP>:8080 --mqtt-broker=tcp://<HubIP>:1883 --camera-source=test.jpg --auto-camera --kiosk
```

## 测试与回归验证

一键运行 Go (`hub` / `updater`)、Web (`vitest`)、C++/Qt (`ctest` + `qmllint`) 与端到端脚本：

```powershell
.\scripts\verify_all.ps1
```

## 模型清单与开源协议

本项目代码基于 [Apache License 2.0](LICENSE) 开源。ONNX 模型权重不直接随仓库分发，由同步脚本按 `models/manifest.json` 校验下载：

| 模型 | 用途 | 上游来源 | 上游协议 |
| :--- | :--- | :--- | :--- |
| `face_detection_yunet_2023mar.onnx` | 人脸检测与 5 点关键点定位 | OpenCV Zoo | MIT |
| `face_recognition_sface_2021dec.onnx` | 128 维特征提取与余弦比对 | OpenCV Zoo | Apache-2.0 |
| `2.7_80x80_MiniFASNetV2.onnx` | 静默活体检测主分支 | Silent-Face-Anti-Spoofing-onnx | Apache-2.0 |
| `4_0_0_80x80_MiniFASNetV1SE.onnx` | 静默活体检测融合分支 | Silent-Face-Anti-Spoofing-onnx | Apache-2.0 |
