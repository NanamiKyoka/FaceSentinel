param(
    [string]$BuildDir = "",
    [string]$OutputDir = "",
    [switch]$IncludeModels = $true,
    [switch]$IncludeExtractor = $false,
    [switch]$SkipArchive = $false
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "common.ps1")
$tc = Initialize-FaceSentinelToolchainEnv

if (-not $tc.QtPrefix) { throw "Qt6 SDK not found. Set QT_DIR or QTDIR." }
$windeployqt = Join-Path $tc.QtPrefix "bin\windeployqt.exe"
if (-not (Test-Path $windeployqt)) { throw "windeployqt.exe not found at $windeployqt" }

if (-not $BuildDir) { $BuildDir = Join-Path $root "build\windows-msvc-release" }
if (-not $OutputDir) { $OutputDir = Join-Path $root "build\dist" }

$appExe = Join-Path $BuildDir "facesentinel_app.exe"
if (-not (Test-Path $appExe)) {
    throw "facesentinel_app.exe not found at $appExe. Build the project first."
}

$stageName = "facesentinel-edge-windows-x64"
$stageDir = Join-Path $OutputDir $stageName
if (Test-Path $stageDir) { Remove-Item -Recurse -Force $stageDir }
New-Item -ItemType Directory -Path $stageDir | Out-Null

Copy-Item $appExe -Destination $stageDir -Force
if ($IncludeExtractor) {
    $extExe = Join-Path $BuildDir "facesentinel_extractor.exe"
    if (Test-Path $extExe) {
        Copy-Item $extExe -Destination $stageDir -Force
    }
}

& $windeployqt --release --no-translations --no-system-d3d-compiler --no-opengl-sw --qmldir (Join-Path $root "app\qml") (Join-Path $stageDir "facesentinel_app.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed with exit code $LASTEXITCODE" }

$qtPlatformsSrc = Join-Path $tc.QtPrefix "plugins\platforms"
$qtPlatformsDst = Join-Path $stageDir "platforms"
foreach ($extraPlat in @("qoffscreen.dll", "qminimal.dll")) {
    $p = Join-Path $qtPlatformsSrc $extraPlat
    if (Test-Path $p) {
        New-Item -ItemType Directory -Path $qtPlatformsDst -Force | Out-Null
        Copy-Item $p -Destination $qtPlatformsDst -Force
    }
}

if ($tc.VcpkgInstalled) {
    $vcpkgBin = Join-Path $tc.VcpkgInstalled "bin"
    if (Test-Path $vcpkgBin) {
        Get-ChildItem -Path $vcpkgBin -Filter "*.dll" | ForEach-Object {
            Copy-Item $_.FullName -Destination $stageDir -Force
        }
    }
}

if ($tc.OpenCVBinDir -and (Test-Path $tc.OpenCVBinDir)) {
    Get-ChildItem -Path $tc.OpenCVBinDir -Filter "*.dll" | Where-Object {
        $_.Name -notmatch 'd\.dll$' -and ($_.Name -like 'opencv_world*' -or $_.Name -like 'opencv_videoio_ffmpeg*')
    } | ForEach-Object {
        Copy-Item $_.FullName -Destination $stageDir -Force
    }
}

$modelsDst = Join-Path $stageDir "models"
New-Item -ItemType Directory -Path $modelsDst | Out-Null
Copy-Item (Join-Path $root "models\manifest.json") -Destination $modelsDst -Force
if ($IncludeModels) {
    $onnxFiles = Get-ChildItem -Path (Join-Path $root "models") -Filter "*.onnx" -ErrorAction SilentlyContinue
    foreach ($f in $onnxFiles) {
        Copy-Item $f.FullName -Destination $modelsDst -Force
    }
}

$scriptsDst = Join-Path $stageDir "scripts"
New-Item -ItemType Directory -Path $scriptsDst | Out-Null
Copy-Item (Join-Path $root "scripts\sync_models.ps1") -Destination $scriptsDst -Force

$launcher = @"
@echo off
setlocal
set ROOT_DIR=%~dp0
if "%FACESENTINEL_MODELS_DIR%"=="" set FACESENTINEL_MODELS_DIR=%ROOT_DIR%models
if "%FACESENTINEL_DATA_DIR%"=="" set FACESENTINEL_DATA_DIR=%ROOT_DIR%data
"%ROOT_DIR%facesentinel_app.exe" %*
"@
Set-Content -Path (Join-Path $stageDir "start_edge.bat") -Value $launcher -Encoding ASCII

if ($SkipArchive) {
    Write-Host "Staged Windows edge bundle (archive skipped): $stageDir"
    exit 0
}

$zipPath = Join-Path $OutputDir "$stageName.zip"
if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
$tarExe = Get-Command tar.exe -ErrorAction SilentlyContinue
if ($tarExe) {
    & $tarExe.Source -a -c -f $zipPath -C $OutputDir $stageName
    if ($LASTEXITCODE -ne 0) { throw "tar.exe archive failed with exit code $LASTEXITCODE" }
} else {
    Compress-Archive -Path $stageDir -DestinationPath $zipPath -CompressionLevel Optimal
}
Write-Host "Packaged Windows edge bundle: $zipPath"
