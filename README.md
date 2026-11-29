# FaceSentinel

面向 **校园宿舍分布式门禁场景** 的软硬件一体化人脸活体识别与集中管控系统，支持 **ASUS Tinker Board 2S (RK3399 / Armbian Debian 13 ARM64)** 边缘门禁终端与 **Windows / Linux / Docker 云端中心** 协同工作。

## 系统架构

系统采用「云边协同、边缘自治、原子 OTA」的分布式架构：

1. **共享 C++20 视觉引擎与特征提取服务 (`engine/`)**
   - `facesentinel_engine` 静态库整合 **YuNet**（人脸检测与关键点对齐）、**MiniFASNet V1SE + V2**（静默活体防伪，拦截纸质照片与屏幕翻拍攻击）与 **SFace**（128 维 / 512B 特征提取与余弦相似度比对）。
   - `facesentinel_extractor`（默认端口 `9001`）为中心端提供 HTTP 人脸质检与 128 维特征提取接口（`/internal/extract_feature`），确保中心建档与边缘识别使用完全一致的算法与模型版本。
2. **Go 中心管控服务 (`hub/`)**
   - 基于 Gin + PostgreSQL 17 + Eclipse Mosquitto (MQTT) 构建（默认 HTTP `:8080`），内嵌编译后的 Vue 3 管理后台静态资源（`hub/webui/dist`）。
   - 提供园区/楼栋与性别隔离策略管理、6 位配对码审批、人员统一建档、ZIP 照片 + CSV 批量建档、基于权限组/有效期/每日时段的作用域投影与增量同步（`sync_seq`）、全校通行流水与抓拍审计、基于 `IN`/`OUT` 日志的宿舍晚归/连续未归统计预警、MQTT 远程开门/强制同步控制、Ed25519 签名 OTA 发布与状态追踪。
   - 支持 `HUB_MQTT_PROXY_LISTEN` / `HUB_MQTT_PROXY_TARGET` 内置 TCP 代理，在 Windows 开发联调时可将 Debian WSL 内的 Mosquitto 1883 端口稳定暴露给局域网开发板。
3. **Vue 3 + TypeScript 管理后台 (`web/`)**
   - 构建输出嵌入 Go 二进制文件（`hub/webui/dist`），包含总览与告警、晚归与未归预警、楼栋与设备配对、人员统一建档与 ZIP+CSV 批量导入、权限与时段组、OTA 升级中心等模块。
4. **Qt 6 QML 边缘门禁终端 (`app/`)**
   - 桌面端（Qt 6.11 MSVC）与 Tinker Board 2S（Qt 6.8 ARM64 + IMX219/RKISP1 + V4L2 自动曝光）双平台运行。
   - 本地 SQLite WAL 持久化存储同步底库与离线 Outbox（`outbox_access_logs` / `outbox_alerts`）：联网时实时上行、断网时本地照常识别开锁并缓存流水与抓拍，恢复联网后自动幂等补传。
   - 支持 `--instance=<name>` 多实例隔离运行以及 `--camera-source=<图片或视频>` / `FACESENTINEL_CAMERA_SOURCE` 模拟摄像头输入，便于单机多门禁（进/出门）演示。
   - 内置轻量级诊断 HTTP/WebSocket 服务（默认 `8000` / `8001`，多实例自动偏移端口，提供 `/api/health`、`/api/stats`、`/api/snapshot.jpg`、`/api/stream`）。
5. **独立 Go OTA 守护进程 (`updater/`)**
   - 常驻边缘端监听 `campus/edge/<device_id>/cmd` 的 `OTA_UPGRADE` 指令，下载发布包后校验 SHA-256 与 Ed25519 签名，解压至 `/opt/facesentinel/releases/<type>-<version>` 并原子切换 `/opt/facesentinel/current` 软链。
   - 重启 `facesentinel-app.service` 后轮询 `/api/health`（含引擎就绪校验），超时或异常时自动回滚软链至上一版本并向中心上报 `ROLLED_BACK` 与 `OTA_ROLLBACK` 严重告警。

## 目录结构

```text
FaceSentinel/
├── engine/                 # C++20 共享视觉引擎 (facesentinel_engine) 与特征提取服务 (facesentinel_extractor)
├── app/                    # Qt 6 QML + C++20 边缘门禁终端 (facesentinel_app)
├── hub/                    # Go 中心管控服务 (cmd/hub, internal/service, migrations, webui/dist)
├── web/                    # Vue 3 + Vite + TypeScript 管理后台源码
├── updater/                # Go 独立 OTA 守护与原子软链回滚程序 (facesentinel-updater)
├── models/                 # ONNX 模型目录（权重文件通过 scripts/sync_models.ps1 拉取，不入库）
├── deploy/                 # Docker Compose 云端编排、Tinker Board 2S systemd 服务与相机脚本
├── scripts/                # Windows / Debian WSL 启动、端口暴露、多实例演示与端到端测试脚本
├── CMakeLists.txt          # 根 CMake 构建配置（支持 -DBUILD_EDGE_APP=OFF 仅构建云端提取器）
└── CMakePresets.json       # Windows MSVC Release/Debug 与 Tinker Board ARM64 构建预设
```

## 快速开始

### 1. 准备 ONNX 模型

```powershell
.\scripts\sync_models.ps1
```

### 2. 本地 Windows + Debian WSL 开发联调

> 前置条件：Debian WSL 已安装 PostgreSQL 17（库 `facesentinel`，用户/密码 `facesentinel`）与 Mosquitto 1883。

1. 构建 C++ 引擎、特征提取服务与边缘端：
   ```powershell
   cmake --preset windows-msvc-release
   cmake --build --preset windows-msvc-release
   ```
2. （可选）修改前端源码后重新构建嵌入资源：
   ```powershell
   cd web && npm install && npm run build
   ```
3. 首次连接局域网开发板前，以管理员权限放行 Windows 防火墙 8080/1883 端口：
   ```powershell
   .\scripts\expose_lan_ports.ps1
   ```
4. 一键启动 Debian WSL 基础设施、`facesentinel_extractor` 与 `facesentinel-hub`：
   ```powershell
   .\scripts\start_hub_dev.ps1
   ```
   启动后浏览器访问 `http://127.0.0.1:8080`（默认账号 `admin` / `facesentinel123`）。

### 3. 单机多实例与模拟摄像头演示

无需实体摄像头即可在 Windows 本机同时模拟进/出门两台门禁设备：

```powershell
.\scripts\run_edge_instance.ps1 -Instance dorm_e3_in -CameraSource .\build\test_faces\student_test_1.jpg
.\scripts\run_edge_instance.ps1 -Instance dorm_e3_out -CameraSource .\demo\gate_out.mp4
```

也可以直接向程序传入 CLI 参数：`facesentinel_app.exe --instance=e3_in --camera-source=test.jpg`（支持常见图片循环推帧与视频文件自动循环播放）。

### 4. Tinker Board 2S (ARM64) 真机部署

1. 在板端初始化 OTA 释放目录布局：
   ```bash
   sudo bash /opt/facesentinel/deploy/setup_ota_layout.sh /opt/facesentinel 0.3.0
   ```
2. 编译 ARM64 边缘端并交叉编译 Go OTA 守护进程：
   ```bash
   cmake --preset tinkerboard-arm64-release
   cmake --build --preset tinkerboard-arm64-release -j4
   cp build/tinkerboard-arm64-release/app/facesentinel_app /opt/facesentinel/releases/app-0.3.0/bin/
   ln -sfn /opt/facesentinel/releases/app-0.3.0 /opt/facesentinel/current
   ```
   ```powershell
   cd updater
   $env:GOOS="linux"; $env:GOARCH="arm64"; go build -o ..\build\facesentinel-updater-arm64 .\cmd\updater
   ```
3. 在板端配置中心端地址 `/opt/facesentinel/data/edge.env`：
   ```ini
   FACESENTINEL_HUB_URL=http://<宿主机局域网IP>:8080
   FACESENTINEL_MQTT_BROKER=tcp://<宿主机局域网IP>:1883
   ```
4. 启动板端全部服务（包含相机初始化、Xvfb/VNC 预览、`facesentinel-app` 与 `facesentinel-updater`）：
   ```bash
   sudo bash /opt/facesentinel/deploy/start_all.sh
   ```
   - 终端诊断页：`http://<板端IP>:8000`
   - VNC 画面预览：`<板端IP>:5901`（默认密码 `1234`）

### 5. 云端 / Linux 一键 Docker Compose 部署

在已安装 Docker Compose 的 Linux 服务器或 WSL 环境执行：

```bash
cd deploy
docker compose up -d --build
```

默认暴露端口：
- Hub Web & API：`8080`
- Mosquitto MQTT：`1883`
- PostgreSQL 17：`5432`

可通过 [deploy/.env.example](deploy/.env.example) 复制为 `.env` 覆盖 `POSTGRES_PASSWORD`、`HUB_JWT_SECRET`、`HUB_ADMIN_USER`、`HUB_ADMIN_PASS`、`PG_PORT`/`MQTT_PORT`/`HUB_PORT` 等配置；若需关闭 MQTT 匿名访问，可使用 `deploy/setup_mqtt_auth.sh` 生成密码文件并设置 `MOSQUITTO_CONF=./mosquitto.auth.conf` 与 `HUB_MQTT_USER`/`HUB_MQTT_PASS`（边缘端与 `updater` 支持 `FACESENTINEL_MQTT_USER`/`FACESENTINEL_MQTT_PASS`）。

## 单元测试与端到端脚本

一键运行全量单元测试（Go `hub`/`updater` + Web Vitest + C++/Qt CTest + `qmllint`）与端到端回归：

```powershell
.\scripts\verify_all.ps1
```

也可按需单独执行各回归脚本：

```powershell
.\scripts\test_hub_e2e.ps1
.\scripts\test_phase3_e2e.ps1
.\scripts\test_edge_real_e2e.ps1
```
