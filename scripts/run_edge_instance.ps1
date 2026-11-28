param(
    [string]$Instance = "e3_in",
    [string]$HubUrl = "http://127.0.0.1:8080",
    [string]$MqttBroker = "tcp://127.0.0.1:1883",
    [string]$CameraSource = "",
    [switch]$AutoCamera
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$appExe = Join-Path $root "build\windows-msvc-release\facesentinel_app.exe"
if (-not (Test-Path $appExe)) {
    throw "facesentinel_app.exe not found at $appExe"
}

$env:PATH = "E:\ProgramFiles\Qt\6.11.0\msvc2022_64\bin;E:\ProgramFiles\vcpkg\installed\x64-windows\bin;" + $env:PATH
$env:FACESENTINEL_MODELS_DIR = Join-Path $root "models"
$env:FACESENTINEL_HUB_URL = $HubUrl
$env:FACESENTINEL_MQTT_BROKER = $MqttBroker
if ($CameraSource) {
    $env:FACESENTINEL_CAMERA_SOURCE = $CameraSource
    $env:FACESENTINEL_AUTO_CAMERA = "1"
} elseif ($AutoCamera) {
    $env:FACESENTINEL_AUTO_CAMERA = "1"
}

& $appExe "--instance=$Instance"
