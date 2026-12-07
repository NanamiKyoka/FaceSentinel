param(
    [switch]$SkipWslInfra
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "common.ps1")
$null = Initialize-FaceSentinelToolchainEnv

if (-not $SkipWslInfra -and -not $env:HUB_PG_DSN) {
    & "$PSScriptRoot\start_debian_infra.ps1"
}

$extractorExe = Join-Path $root "build\windows-msvc-release\facesentinel_extractor.exe"
if (-not (Test-Path $extractorExe)) {
    throw "facesentinel_extractor.exe not found at $extractorExe"
}

$debianIp = $null
if (-not $SkipWslInfra -and -not $env:HUB_PG_DSN) {
    $debianIp = ((wsl -d Debian -- hostname -I 2>$null) -join " ").Trim().Split(" ")[0]
}
$lanIp = (Get-NetIPAddress -AddressFamily IPv4 -ErrorAction SilentlyContinue |
    Where-Object {
        $_.IPAddress -notlike "127.*" -and
        $_.IPAddress -notlike "169.254.*" -and
        $_.IPAddress -notlike "198.18.*" -and
        $_.IPAddress -notlike "198.19.*" -and
        $_.InterfaceAlias -notmatch "WSL|vEthernet|VMware|VirtualBox|Clash|TUN|TAP|VPN|Radmin|ZeroTier|Tailscale|Loopback"
    } |
    Sort-Object @{ Expression = { if ($_.PrefixOrigin -eq "Dhcp") { 0 } else { 1 } } }, InterfaceMetric |
    Select-Object -First 1 -ExpandProperty IPAddress)

if ($debianIp -and $lanIp -and -not $env:HUB_MQTT_PROXY_LISTEN) {
    $env:HUB_MQTT_PROXY_LISTEN = "${lanIp}:1883"
    $env:HUB_MQTT_PROXY_TARGET = "${debianIp}:1883"
    Write-Host "LAN Hub URL : http://${lanIp}:8080"
    Write-Host "LAN MQTT    : tcp://${lanIp}:1883 -> ${debianIp}:1883"
}

if (-not $env:FACESENTINEL_MODELS_DIR) {
    $env:FACESENTINEL_MODELS_DIR = Join-Path $root "models"
}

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
