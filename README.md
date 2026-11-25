# FaceSentinel

面向 **ASUS Tinker Board 2S (RK3399)** 与桌面端的多端协同**人脸活体识别与数据库比对系统**。

## 核心架构

系统采用“本地端侧实时识别 + 中心化数据服务 + Web 管理后台”三层结构：

1. **Qt 6 QML 本地交互终端 (`app/`)**
   - 基于 **C++20 + Qt 6.8+ QML + OpenCV 4 + SQLite**。
   - 画面渲染交由 **Mali-T860 MP4 (Panfrost / OpenGL ES)** 硬件加速，推理线程限核降热（A53 小核 + 2 线程 + 帧率节流）。
   - 核心管线：**YuNet** 人脸检测与关键点对齐 → **MiniFASNet** 静默活体防伪（拦截照片/屏幕翻拍） → **SFace** 128 维特征向量提取与本地库检索。
2. **FastAPI 后台与 Web 展示管理端 (`server/`)**
   - 基于 **Python FastAPI + SQLModel + SQLite (WAL 模式)**，默认监听 `8000` 端口（避开板端现有 `8080` 服务）。
   - 提供人员入库、特征管理、实时识别流水（WebSocket 推送）、设备温度与状态监控面板。
3. **板端硬件部署脚本 (`deploy/`)**
   - **Raspberry Pi Camera V2 (IMX219)** + `rockchip-isp1` Media Controller 拓扑初始化脚本与 systemd 单元。

## 目录结构

```text
FaceSentinel/
├── app/                # Qt 6 QML 客户端（C++20 / CMake）
├── server/             # FastAPI 后端 API 与 Web 管理后台
├── models/             # ONNX 模型清单与存放目录（权重文件不入库）
├── deploy/             # Tinker Board 2S 相机配置与 systemd 服务模板
├── scripts/            # 模型同步、构建与部署辅助脚本
├── CMakePresets.json   # Windows (Qt 6.11) 与 Tinker Board 2S (Qt 6.8) 构建预设
└── README.md
```

## 环境要求

- **目标板 (Tinker Board 2S / Armbian Debian 13)**：
  - Qt 6.8.2 (`qt6-base-dev`, `qt6-declarative-dev`, `qt6-multimedia-dev`, `libqt6sql6-sqlite`)
  - OpenCV 4.10.0 (`libopencv-dev`)
  - Python 3.13 (`python3-fastapi`, `python3-uvicorn`, `python3-sqlmodel`)
  - 已加载 `rockchip_isp1` 与 `imx219` 驱动模块
- **本机开发环境 (Windows)**：
  - Qt 6.11.0 (`E:/ProgramFiles/Qt/6.11.0/msvc2022_64`)
  - Visual Studio 2022 BuildTools + CMake + Ninja
  - OpenCV 4 (`E:/ProgramFiles/vcpkg/installed/x64-windows`)

## 快速开始

### 1. 同步基础模型
```powershell
.\scripts\sync_models.ps1
```

### 2. 构建 Qt 6 QML 客户端
```powershell
# Windows (需要在 VS x64 命令行或加载 vcvars64 后执行)
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
```

### 3. 启动 Web 管理后台
```bash
cd server
uvicorn app.main:app --host 0.0.0.0 --port 8000
```

### 4. 板端初始化相机流水线
```bash
sudo bash deploy/init_camera.sh 1920 1080
```
