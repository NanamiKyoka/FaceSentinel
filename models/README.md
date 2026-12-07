# AI 模型目录

由于模型权重文件体积较大且属于二进制资产，本仓库通过 `.gitignore` 忽略 `*.onnx` 文件，并通过 [manifest.json](manifest.json) 锁定 SHA-256 校验值。

## 模型清单

| 模型文件 | 用途 | 推荐输入 | 上游来源 |
| :--- | :--- | :--- | :--- |
| `2.7_80x80_MiniFASNetV2.onnx` | 静默活体检测（防纸质照片/屏幕翻拍） | `80x80` BGR (scale 2.7) | Silent-Face-Anti-Spoofing-onnx |
| `4_0_0_80x80_MiniFASNetV1SE.onnx` | 静默活体检测融合分支 | `80x80` BGR (scale 4.0) | Silent-Face-Anti-Spoofing-onnx |
| `face_detection_yunet_2023mar.onnx` | 人脸检测与 5 点关键点定位 | 动态尺寸 (`cv::FaceDetectorYN`) | OpenCV Zoo |
| `face_recognition_sface_2021dec.onnx` | 128 维人脸特征向量提取与比对 | `112x112` 对齐人脸 (`cv::FaceRecognizerSF`) | OpenCV Zoo |

## 跨平台同步

Windows：

```powershell
.\scripts\sync_models.ps1
```

Linux / macOS：

```bash
bash ./scripts/sync_models.sh
```

若访问 GitHub 较慢，可设置镜像前缀：

```bash
FACESENTINEL_GITHUB_MIRROR=https://ghfast.top bash ./scripts/sync_models.sh
```
