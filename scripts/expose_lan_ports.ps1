param(
    [int]$HubPort = 8080,
    [int]$MqttPort = 1883
)

$ErrorActionPreference = "Stop"
$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) {
    throw "Please run this script as Administrator to configure Windows Firewall."
}

$rules = @(
    @{ Name = "FaceSentinel Hub TCP $HubPort"; Port = $HubPort },
    @{ Name = "FaceSentinel MQTT TCP $MqttPort"; Port = $MqttPort }
)

foreach ($r in $rules) {
    $existing = Get-NetFirewallRule -DisplayName $r.Name -ErrorAction SilentlyContinue
    if (-not $existing) {
        New-NetFirewallRule -DisplayName $r.Name -Direction Inbound -Action Allow -Protocol TCP -LocalPort $r.Port | Out-Null
    }
}

$debianIp = (wsl -d Debian -- hostname -I 2>$null).Trim().Split(" ")[0]
$iphlp = Get-Service -Name iphlpsvc -ErrorAction SilentlyContinue
if ($debianIp -and $iphlp -and $iphlp.StartType -ne "Disabled") {
    if ($iphlp.Status -ne "Running") {
        Start-Service -Name iphlpsvc
    }
    netsh interface portproxy delete v4tov4 listenaddress=0.0.0.0 listenport=$MqttPort 2>$null | Out-Null
    netsh interface portproxy add v4tov4 listenaddress=0.0.0.0 listenport=$MqttPort connectaddress=$debianIp connectport=$MqttPort | Out-Null
} else {
    Write-Host "iphlpsvc is disabled or unavailable; start_hub_dev.ps1 will relay LAN MQTT via HUB_MQTT_PROXY_LISTEN."
}

Write-Host "Firewall rules ready for TCP $HubPort and $MqttPort."
