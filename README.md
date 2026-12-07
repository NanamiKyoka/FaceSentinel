# FaceSentinel

面向 **校园宿舍分布式门禁场景** 的软硬件一体化人脸活体识别与集中管控系统，支持 **通用 Linux（x86_64 / ARM64）/ ASUS Tinker Board 2S (RK3399) / Windows** 边缘门禁终端与 **Docker 云端中心** 协同工作。

## 系统架构

系统采用「云边协同、边缘自治、原子 OTA」的分布式架构：

1. **共享 C++20 视觉引擎与特征提取服务 (`engine/`)**
   - `facesentinel_engine` 静态库整合 **YuNet**（人脸检测与关键点对齐）、**MiniFASNet V1SE + V2**（静默活体防伪，拦截纸质照片与屏幕翻拍攻击）与 **SFace**（128 维 / 512B 特征提取与余弦相似度比对）。
   - `facesentinel_extractor`（默认端口 `9001`）为中心端提供 HTTP 人脸质检与 128 维特征提取接口（`/internal/extract_feature`），确保中心建档与边缘识别使用完全一致的算法与模型版本。
2. **Go 中心管控服务 (`hub/`)**
   - 基于 Gin + PostgreSQL 17 + Eclipse Mosquitto (MQTT) 构建（默认 HTTP `:8080`），内嵌编译后的 Vue 3 管理后台静态资源（`hub/webui/dist`）。
   - 提供园区/楼栋与性别隔离策略管理、6 位配对码审批、人员统一建档、ZIP 照片 + CSV 批量建档、基于权限组/有效期/每日时段的作用域投影与增量同步（`sync_seq`）、全校通行流水与抓拍审计、基于 `IN`/`OUT` 日志的宿舍晚归/连续未归统计预警、MQTT 远程开门/强制同步控制、Ed25519 签名 OTA 发布与状态追踪。
   - 支持 `HUB_MQTT_PROXY_LISTEN` / `HUB_MQTT_PROXY_TARGET` 内置 TCP 代理，便于本机 WSL 联调或端口中继。
3. **Vue 3 + TypeScript 管理后台 (`web/`)**
   - 构建输出嵌入 Go 二进制文件（`hub/webui/dist`），包含总览与告警、晚归与未归预警、楼栋与设备配对、人员统一建档与 ZIP+CSV 批量导入、权限与时段组、OTA 升级中心等模块。
4. **Qt 6 QML 边缘门禁终端 (`app/`)**
   - 支持 Windows、通用 Linux（UVC 摄像头、`gpiochip` 字符设备 / `sysfs` / 外部命令门锁）与 Tinker Board 2S（libcamera RKISP1 + IMX219）。
   - 本地 SQLite WAL 持久化存储同步底库与离线 Outbox（`outbox_access_logs` / `outbox_alerts`）：联网时实时上行、断网时本地照常识别开锁并缓存流水与抓拍，恢复联网后自动幂等补传。
   - 支持 `--hub-url`、`--mqtt-broker`、`--camera-backend`、`--instance`、`--camera-source` 等 CLI 参数及界面热更新中心地址。
   - 内置轻量级诊断 HTTP/WebSocket 服务（默认 `8000` / `8001`，多实例自动偏移端口，提供 `/api/health`、`/api/stats`、`/api/snapshot.jpg`、`/api/stream`）。
5. **独立 Go OTA 守护进程 (`updater/`)**
   - 常驻边缘端监听 `campus/edge/<device_id>/cmd` 的 `OTA_UPGRADE` 指令，校验架构兼容性、SHA-256 与 Ed25519 签名，解压至 `<base>/releases/<type>-<version>` 并原子切换 `<base>/current` 软链。
   - 重启服务后轮询健康检查接口，超时或异常时自动回滚软链至上一版本并向中心上报 `ROLLED_BACK` 与 `OTA_ROLLBACK` 严重告警。

## 目录结构

```text
FaceSentinel/
├── engine/                 # C++20 共享视觉引擎 (facesentinel_engine) 与特征提取服务 (facesentinel_extractor)
├── app/                    # Qt 6 QML + C++20 边缘门禁终端 (facesentinel_app)
├── hub/                    # Go 中心管控服务 (cmd/hub, internal/service, migrations, webui/dist)
├── web/                    # Vue 3 + Vite + TypeScript 管理后台源码
├── updater/                # Go 独立 OTA 守护与原子软链回滚程序 (facesentinel-updater)
├── models/                 # ONNX 模型目录与 SHA-256 清单 (manifest.json)
├── deploy/                 # Docker Compose 编排、通用 Linux 边缘安装器 (install_edge.sh) 与 systemd 模板
├── scripts/                # 跨平台模型拉取、打包与开发/端到端测试脚本
├── docs/DEPLOYMENT.md      # 通用生产环境与多平台部署指南
├── CMakeLists.txt          # 根 CMake 构建配置（支持 -DBUILD_EDGE_APP=OFF 仅构建云端提取器）
└── CMakePresets.json       # Windows MSVC / Linux / Tinker Board ARM64 构建预设
```

## 快速开始

### 1. 云端中心一键 Docker 部署（推荐）

```bash
cd deploy
cp .env.example .env
docker compose up -d --build
```

`model-init` 容器会自动校验并下载 4 个 ONNX 模型，完成后启动 PostgreSQL 17、Mosquitto、特征提取器与 Hub（访问 `http://<宿主机IP>:8080`，默认账号 `admin` / `facesentinel123`）。完整配置（TLS / MQTT 鉴权 / 多平台边缘安装）见 [docs/DEPLOYMENT.md](docs/DEPLOYMENT.md)。

### 2. 拉取与校验 ONNX 模型

Windows：

```powershell
.\scripts\sync_models.ps1
```

Linux / macOS：

```bash
bash ./scripts/sync_models.sh
```

### 3. 源码构建与打包

Windows（自动探测 `QT_DIR` / `VCPKG_ROOT` / Visual Studio）：

```powershell
.\scripts\verify_all.ps1 -SkipE2E
.\scripts\package_windows_edge.ps1
```

Linux：

```bash
cmake --preset linux-release
cmake --build --preset linux-release -j"$(nproc)"
bash ./scripts/package_linux_edge.sh build/linux-release build/dist
```

### 4. 单机多实例与模拟摄像头演示

```powershell
.\scripts\run_edge_instance.ps1 -Instance dorm_e3_in -CameraSource .\build\test_faces\student_test_1.jpg
.\scripts\run_edge_instance.ps1 -Instance dorm_e3_out -CameraSource .\demo\gate_out.mp4
```

也可以直接向程序传入 CLI 参数：`facesentinel_app --instance=e3_in --hub-url=http://<HubIP>:8080 --mqtt-broker=tcp://<HubIP>:1883 --camera-source=test.jpg --auto-camera`。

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
