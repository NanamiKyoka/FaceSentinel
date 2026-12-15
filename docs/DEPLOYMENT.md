# FaceSentinel 部署指南

本文档说明 FaceSentinel 中心端与跨平台边缘终端的部署、安全配置、反向代理与原子 OTA 运维流程。

---

## 1. 云端中心 Docker 部署与 `.env` 安全配置

中心端由 [docker-compose.yml](../deploy/docker-compose.yml) 编排，包含 `postgres`（PostgreSQL 17）、`mosquitto`（Eclipse Mosquitto 2）、`model-init`（ONNX 模型拉取校验）、`extractor`（`facesentinel_extractor` :9001）、`hub`（Go 管控端 + 内嵌 WebUI :8080）及可选 `caddy`（TLS 反向代理）。

### 1.1 初始化 `.env`

```bash
cd deploy
cp .env.example .env
```

`.env.example` 与 `hub/internal/config/config.go` 中的核心环境变量如下：

| 变量 | 默认值 | 说明 |
| :--- | :--- | :--- |
| `POSTGRES_USER` / `POSTGRES_PASSWORD` / `POSTGRES_DB` | `facesentinel` | PostgreSQL 17 凭据与库名 |
| `PG_PORT` / `MQTT_PORT` / `HUB_PORT` | `5432` / `1883` / `8080` | 宿主机暴露端口 |
| `HUB_JWT_SECRET` | 空（自动生成） | JWT 签名密钥；未设置时非严格模式会生成 32 字节随机密钥持久化至 `HUB_STORAGE_DIR/.jwt_secret` |
| `HUB_STRICT_SECURITY` | `0` | 设为 `1` 开启生产严格校验（见 1.3） |
| `GIN_MODE` | `release` | 仅设为 `debug` 时输出 Gin 调试路由日志 |
| `HUB_ADMIN_USER` / `HUB_ADMIN_PASS` | `admin` / `facesentinel123` | 首次迁移初始化的管理员账号 |
| `HUB_GUARD_USER` / `HUB_GUARD_PASS` | `guard` / `guard123` | 首次迁移初始化的门卫账号 |
| `FACESENTINEL_EXTRACTOR_THREADS` | `4` | 中心端特征提取服务推理线程数 |
| `FACESENTINEL_GITHUB_MIRROR` | 空 | 下载 ONNX 模型加速镜像前缀（如 GitHub 代理地址） |
| `FACESENTINEL_HUB_IMAGE` / `FACESENTINEL_EXTRACTOR_IMAGE` | `facesentinel-hub:latest` / `facesentinel-extractor:latest` | 预构建镜像或本地 build 镜像名 |

### 1.2 启动服务

```bash
cd deploy
docker compose up -d --build
```

启动后访问 `http://<服务器IP>:8080`。`model-init` 会执行 `scripts/sync_models.sh` 校验 `models/*.onnx` 的 SHA-256，匹配后跳过下载。

### 1.3 生产环境安全硬化（`HUB_STRICT_SECURITY` / `FACESENTINEL_WEB_STRICT`）

- **中心端严格模式**：在 `deploy/.env` 中设置 `HUB_STRICT_SECURITY=1` 时，`hub/cmd/hub/main.go` 在启动阶段强制校验：
  - `HUB_JWT_SECRET` 必须显式提供、长度不少于 32 字符且不能为占位字符串；
  - `HUB_ADMIN_PASS` 与 `HUB_GUARD_PASS` 长度均不少于 8 字符且不能等于默认值 `facesentinel123` / `guard123`。
  - 未满足条件将直接中止启动；同时 `hub` 默认启用 `GIN_MODE=release` 并下发 `X-Content-Type-Options: nosniff`、`X-Frame-Options: SAMEORIGIN` 与 `Referrer-Policy` 响应头。
- **边缘端本地 Web 控制台严格模式**：在 `app/src/server/WebServer.cpp` 中，边缘端默认会生成 32 字节随机运行时签名密钥（可通过 `FACESENTINEL_WEB_SECRET` 固定）。在边缘端环境文件 `/opt/facesentinel/data/edge.env` 中追加：
  ```ini
  FACESENTINEL_WEB_STRICT=1
  FACESENTINEL_WEB_ADMIN_PASS=<强管理员密码>
  FACESENTINEL_WEB_GUARD_PASS=<强门卫密码>
  ```
  开启后若仍使用默认弱密码或少于 8 位，边缘端 `:8000` Web 服务将拒绝监听。

---

## 2. Caddy 反向代理与 MQTT 鉴权配置

### 2.1 开启 Mosquitto 账密鉴权

`deploy/mosquitto.conf` 默认 `allow_anonymous true` 以便联调；公网或跨网段部署应启用 `deploy/mosquitto.auth.conf`（`allow_anonymous false`）：

1. 生成密码文件（需宿主机安装 `mosquitto_passwd`，或在 `eclipse-mosquitto` 容器内执行）：
   ```bash
   cd deploy
   HUB_MQTT_USER=facesentinel_hub HUB_MQTT_PASS=<中心强密码> \
   FACESENTINEL_MQTT_USER=facesentinel_edge FACESENTINEL_MQTT_PASS=<边缘强密码> \
   bash ./setup_mqtt_auth.sh ./mosquitto.passwd
   ```
2. 修改 `deploy/.env` 并重建 `mosquitto` 与 `hub`：
   ```ini
   MOSQUITTO_CONF=./mosquitto.auth.conf
   MOSQUITTO_PASSWD_FILE=./mosquitto.passwd
   HUB_MQTT_USER=facesentinel_hub
   HUB_MQTT_PASS=<中心强密码>
   ```
   ```bash
   docker compose up -d mosquitto hub
   ```
3. 边缘端安装或运行时通过 `--mqtt-user` / `--mqtt-pass` 传入相同的 `FACESENTINEL_MQTT_USER` / `FACESENTINEL_MQTT_PASS`。

### 2.2 启用 Caddy 自动 HTTPS 反向代理

`deploy/Caddyfile.example` 将 `{$HUB_DOMAIN:localhost}` 代理至 `hub:8080`。确保域名已解析到服务器且 80/443 端口可达：

1. 在 `deploy/.env` 中设置：
   ```ini
   HUB_DOMAIN=gate.example.com
   HTTP_REDIRECT_PORT=80
   HTTPS_PORT=443
   ```
2. 启用 `tls` profile 启动 Caddy：
   ```bash
   docker compose --profile tls up -d
   ```

---

## 3. 通用 Linux / 树莓派 4B / RK3399 边缘端部署

### 3.1 构建或下载边缘安装包

- **方式 A：使用 Release 预编译包**
  从 GitHub Releases 下载对应架构包 `facesentinel-edge-linux-amd64.tar.gz` 或 `facesentinel-edge-linux-arm64.tar.gz`（已包含 `facesentinel_app`、`facesentinel-updater`、Qt 插件/QML 运行库、`qt.conf` 及 `deploy/` 脚本），解压后直接进入目录执行 `install_edge.sh`。
- **方式 B：在目标机源码构建**（需 `Qt6 >= 6.5`、OpenCV 4、Paho MQTT C、CMake >= 3.21）：
  ```bash
  cmake --preset linux-release
  cmake --build --preset linux-release -j"$(nproc)"
  FACESENTINEL_BUNDLE_LIBS=1 bash ./scripts/package_linux_edge.sh build/linux-release build/dist
  ```
  如需把 ONNX 模型一并打进压缩包，可追加 `FACESENTINEL_INCLUDE_MODELS=1`。

### 3.2 `install_edge.sh` 安装模式说明

| `--profile` | 适用场景 | 行为与 systemd Drop-in |
| :--- | :--- | :--- |
| `generic` | 通用 x86_64/ARM64 工控机 + USB 摄像头 | 探测 `Xvfb` / `x11vnc` 按需启动虚拟桌面（:98 / 5901） |
| `rk3399-imx219` | ASUS Tinker Board 2S (RK3399 + IMX219) | 额外启用 `facesentinel-camera.service` 执行 `init_camera.sh` |
| `headless` | 无屏幕门禁盒 | 写入 `QT_QPA_PLATFORM=offscreen`，仅提供 `:8000` 本地 Web 管理 |
| `kiosk-x11` | 保留桌面环境的 X11 屏幕终端 | 生成 `kiosk-x11.conf`，等待 `display-manager.service`，挂载物理 `DISPLAY` 与 `~/.Xauthority`，通过 `kiosk_x11_pre.sh` / `kiosk_x11_post.sh` 关闭屏保并管理背光 |
| `kiosk-linuxfb` | 树莓派 4B + SPI 触控屏（无桌面直出 `/dev/fb0`） | 生成 `kiosk-linuxfb.conf`，通过 `kiosk_linuxfb_pre.sh` 解绑 `vtcon` 控制台并清空 `tty1`，以 `QT_QPA_PLATFORM=linuxfb:fb=/dev/fb0` 全屏直绘，退出时通过 `kiosk_linuxfb_post.sh` 恢复背光 |
| `kiosk-eglfs` | 无 `/dev/fb0` 的 DRM/KMS 屏幕直出 | 生成 `kiosk-eglfs.conf`，通过 `kiosk_eglfs_pre.sh` 等待 `/dev/dri/card0` 并解绑 `vtcon`，以 `QT_QPA_PLATFORM=eglfs` 全屏直绘 |

> `kiosk-linuxfb` 与 `kiosk-eglfs` 的 systemd Drop-in 会自动将存在的 `video`、`input`、`render`、`tty`、`gpio` 加入 `SupplementaryGroups`，保证非 root Kiosk 用户访问帧缓冲、输入设备与 tty。

### 3.3 部署示例（树莓派 4B `kiosk-linuxfb`）

```bash
sudo bash ./deploy/install_edge.sh \
  --profile kiosk-linuxfb \
  --kiosk-user <your-user> \
  --fb /dev/fb0 \
  --camera-backend libcamera \
  --camera-width 640 \
  --camera-height 480 \
  --hub-url http://<Hub_IP>:8080 \
  --mqtt-broker tcp://<Hub_IP>:1883 \
  --kiosk \
  --screen-off-sec 20

# 无桌面模式建议停用图形登录管理器与 tty1 占用
sudo systemctl set-default multi-user.target
sudo systemctl disable --now lightdm.service getty@tty1.service

sudo bash /opt/facesentinel/deploy/start_all.sh
```

若使用硬件继电器控制门锁，可传 `--gpio-chip /dev/gpiochip0 --gpio-line 17`，或在 `/opt/facesentinel/data/edge.env` 配置外部控制命令 `FACESENTINEL_DOOR_UNLOCK_CMD` / `FACESENTINEL_DOOR_LOCK_CMD`。

### 3.4 日常运维命令

```bash
# 启动 / 停止全部服务（由 start_all.sh / stop_all.sh 统一编排）
sudo bash /opt/facesentinel/deploy/start_all.sh
sudo bash /opt/facesentinel/deploy/stop_all.sh

# 查看状态与实时日志
sudo systemctl status facesentinel-app facesentinel-updater --no-pager
sudo journalctl -u facesentinel-app -u facesentinel-updater -f

# 本地健康检查
curl -fsS http://127.0.0.1:8000/api/health
```

---

## 4. OTA 目录布局与升级验证

### 4.1 原子目录结构

`install_edge.sh` 在首次安装时调用 `deploy/setup_ota_layout.sh` 初始化以下目录（默认基目录 `/opt/facesentinel`）：

```text
/opt/facesentinel/
├── current -> /opt/facesentinel/releases/app-0.3.0   # facesentinel-app.service 实际执行 current/bin/facesentinel_app
├── models  -> /opt/facesentinel/releases/model-default
├── bin/
│   └── facesentinel-updater                          # 常驻 OTA 守护进程
├── data/
│   ├── edge.env                                      # 环境配置与硬件参数
│   ├── device.json                                   # 配对凭据与 Hub/MQTT 地址
│   └── facesentinel.db                               # SQLite WAL 底库与 Outbox
├── deploy/                                           # systemd 单元模板与启停脚本
└── releases/
    ├── app-0.3.0/bin/facesentinel_app
    └── model-default/*.onnx
```

### 4.2 升级与回滚工作流

1. **监听与热重载**：`facesentinel-updater.service` 读取 `data/device.json` 连接 MQTT，订阅 `campus/edge/<device_id>/cmd`。当设备配对信息或 MQTT 地址变更时，守护进程自动检测 `device.json` 变化并热重建 MQTT 会话。
2. **验签与原子切换**：收到中心的 `OTA_UPGRADE` 指令后，依次校验目标架构、下载工件 SHA-256 以及 Hub 下发的 **Ed25519** 签名；校验通过后解压到 `releases/<type>-<version>`，原子更新 `current`（或 `models`）软链接。
3. **健康检查与自动回滚**：触发 `systemctl restart facesentinel-app` 后轮询 `http://127.0.0.1:8000/api/health`。若在超时窗口内未返回 `status: ok`，自动将软链接恢复指向上一稳定版本目录并重启服务，同时向中心端上报 `ROLLED_BACK` 任务状态与 `OTA_ROLLBACK` 告警。
4. **发布端验证**：在中心 Web 管理端「OTA 升级中心」上传制品（或使用 CI 自动发布的压缩包）并触发灰度下发后，可通过 `sudo journalctl -u facesentinel-updater -f` 与 `ls -l /opt/facesentinel/current` 确认软链版本切换。
