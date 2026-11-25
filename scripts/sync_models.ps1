$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$ProjectRoot = Split-Path -Parent $PSScriptRoot
$ModelsDir = Join-Path $ProjectRoot "models"
$RefOnnxDir = Join-Path (Split-Path -Parent $ProjectRoot) "reference\Silent-Face-Anti-Spoofing-onnx\onnx"

if (-not (Test-Path $ModelsDir)) {
    New-Item -ItemType Directory -Path $ModelsDir | Out-Null
}

# 1. 从本地参考项目拷贝静默活体检测 ONNX 模型
$MiniFasModels = @(
    "2.7_80x80_MiniFASNetV2.onnx",
    "4_0_0_80x80_MiniFASNetV1SE.onnx"
)

foreach ($model in $MiniFasModels) {
    $src = Join-Path $RefOnnxDir $model
    $dst = Join-Path $ModelsDir $model
    if (Test-Path $src) {
        Copy-Item -Path $src -Destination $dst -Force
        Write-Host "[OK] 已同步活体检测模型: $model"
    } else {
        Write-Warning "[MISS] 未在参考仓库找到: $src"
    }
}

# 2. 检查/下载 OpenCV Zoo YuNet 与 SFace 模型
$ZooModels = @{
    "face_detection_yunet_2023mar.onnx" = "https://github.com/opencv/opencv_zoo/raw/main/models/face_detection_yunet/face_detection_yunet_2023mar.onnx"
    "face_recognition_sface_2021dec.onnx" = "https://github.com/opencv/opencv_zoo/raw/main/models/face_recognition_sface/face_recognition_sface_2021dec.onnx"
}

foreach ($entry in $ZooModels.GetEnumerator()) {
    $dst = Join-Path $ModelsDir $entry.Key
    if (Test-Path $dst) {
        Write-Host "[OK] 已存在模型: $($entry.Key)"
    } else {
        Write-Host "[DOWNLOAD] 正在下载 $($entry.Key)..."
        try {
            Invoke-WebRequest -Uri $entry.Value -OutFile $dst -TimeoutSec 60
            Write-Host "[OK] 下载完成: $($entry.Key)"
        } catch {
            if (Test-Path $dst) {
                Remove-Item $dst -Force -ErrorAction SilentlyContinue
            }
            Write-Warning "[WARN] 自动下载 $($entry.Key) 失败，可稍后手动下载放入 models/ 目录: $_"
        }
    }
}
