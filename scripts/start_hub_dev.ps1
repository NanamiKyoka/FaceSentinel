$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
& "$PSScriptRoot\start_debian_infra.ps1"

$extractorExe = Join-Path $root "build\windows-msvc-release\facesentinel_extractor.exe"
if (-not (Test-Path $extractorExe)) {
    throw "facesentinel_extractor.exe not found at $extractorExe"
}

$debianIp = (wsl -d Debian -- hostname -I).Trim().Split(" ")[0]
$lanIp = (Get-NetIPAddress -AddressFamily IPv4 -ErrorAction SilentlyContinue |
    Where-Object { $_.IPAddress -notlike "127.*" -and $_.IPAddress -notlike "169.254.*" -and $_.InterfaceAlias -notlike "*WSL*" -and $_.InterfaceAlias -notlike "*vEthernet*" -and $_.InterfaceAlias -notlike "*VMware*" } |
    Select-Object -First 1 -ExpandProperty IPAddress)

if ($debianIp -and $lanIp -and -not $env:HUB_MQTT_PROXY_LISTEN) {
    $env:HUB_MQTT_PROXY_LISTEN = "${lanIp}:1883"
    $env:HUB_MQTT_PROXY_TARGET = "${debianIp}:1883"
    Write-Host "LAN Hub URL : http://${lanIp}:8080"
    Write-Host "LAN MQTT    : tcp://${lanIp}:1883 -> ${debianIp}:1883"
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
    Remove-Item Env:HUB_MQTT_PROXY_LISTEN, Env:HUB_MQTT_PROXY_TARGET -ErrorAction SilentlyContinue
}
