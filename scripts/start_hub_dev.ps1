$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
& "$PSScriptRoot\start_debian_infra.ps1"

$extractorExe = Join-Path $root "build\windows-msvc-release\facesentinel_extractor.exe"
if (-not (Test-Path $extractorExe)) {
    throw "facesentinel_extractor.exe not found at $extractorExe"
}

$env:PATH = "E:\ProgramFiles\Qt\6.11.0\msvc2022_64\bin;E:\ProgramFiles\vcpkg\installed\x64-windows\bin;" + $env:PATH
$env:FACESENTINEL_MODELS_DIR = Join-Path $root "models"

$extractorProc = Start-Process -FilePath $extractorExe -WorkingDirectory $root -PassThru -NoNewWindow
try {
    Start-Sleep -Seconds 2
    Push-Location (Join-Path $root "hub")
    go run ./cmd/hub
} finally {
    Pop-Location -ErrorAction SilentlyContinue
    if ($extractorProc -and -not $extractorProc.HasExited) {
        Stop-Process -Id $extractorProc.Id -Force
    }
}
