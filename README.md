# FaceSentinel

面向 **ASUS Tinker Board 2S (RK3399)** 与桌面端的 **纯 C++ 一体化人脸活体识别与数据库比对系统**。

## 核心架构

单进程 C++20 架构整合本地视觉识别、Qt 6 QML 交互界面与内嵌 HTTP/WebSocket 管理后台：

1. **视觉推理管线 (`app/src/engine/`)**
   - **YuNet** (`cv::FaceDetectorYN`) 人脸检测与关键点对齐。
   - **MiniFASNet** (`cv::dnn`) 静默活体防伪，识别并拦截纸质照片与屏幕翻拍攻击。
   - **SFace** (`cv::FaceRecognizerSF`) 128 维特征向量提取与底库余弦相似度匹配。
   - 针对 RK3399 大小核采用 A53 绑核与限线程温控（默认 2 线程）。
2. **Qt 6 QML 本地交互界面 (`app/qml/`)**
   - 由 **Mali-T860 MP4 (Panfrost / OpenGL ES)** 硬件加速渲染，包含实时识别视窗、人员建档、底库与防伪日志查看。
3. **内嵌 C++ HTTP & WebSocket 服务 (`app/src/server/`)**
   - 基于单头文件 `cpp-httplib` 与 `Qt6::WebSockets` 实现，默认 HTTP `8000` 端口 + WebSocket `8001` 端口，直接复用内存中的 `FaceEngine` 与共享 SQLite WAL 数据库（`app/src/storage/`）。
4. **Web 管理展示前端 (`web/`)**
   - 托管于 C++ HTTP 服务，支持响应式数据表、自动深浅色切换及 WebSocket 实时刷新（后续可扩展为 TypeScript + Vue 3 工程构建输出至 `web/dist/`）。

## 目录结构

```text
FaceSentinel/
├── app/                # Qt 6 QML + C++20 一体化核心工程
│   ├── src/
│   │   ├── core/       # AppController 单例与板端温度监控
│   │   ├── engine/     # OpenCV YuNet / MiniFASNet / SFace 引擎
│   │   ├── server/     # 内嵌 HTTP (cpp-httplib) + WebSocket 服务
│   │   └── storage/    # SQLite WAL 持久化管理
│   ├── qml/            # FaceSentinel.UI QML 模块
│   └── third_party/    # 单头文件依赖 (httplib.h)
├── web/                # Web 管理后台前端静态资源
├── models/             # ONNX 模型目录（权重文件不入库）
├── deploy/             # Tinker Board 2S 相机配置与 systemd 服务模板
├── scripts/            # 模型同步脚本
└── CMakePresets.json   # Windows (Qt 6.11) 与 Tinker Board 2S (Qt 6.8) 预设
```

## 快速开始

### 1. 同步 ONNX 模型
```powershell
.\scripts\sync_models.ps1
```

### 2. 构建与运行（本机 Windows）
```powershell
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
```

### 3. 构建与运行（Tinker Board 2S ARM64）
```bash
sudo bash deploy/init_camera.sh 1920 1080
cmake --preset tinkerboard-arm64-release
cmake --build --preset tinkerboard-arm64-release -j4
```

启动应用后，浏览器访问 `http://<设备IP>:8000` 即可打开 Web 管理展示后台。
