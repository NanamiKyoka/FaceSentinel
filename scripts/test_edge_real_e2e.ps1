$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "common.ps1")
$null = Initialize-FaceSentinelToolchainEnv
if (-not $env:HUB_PG_DSN) {
    & "$PSScriptRoot\start_debian_infra.ps1"
}

$extractorExe = Join-Path $root "build\windows-msvc-release\facesentinel_extractor.exe"
$hubExe = Join-Path $root "build\facesentinel-hub-e2e.exe"
$appExe = Join-Path $root "build\windows-msvc-release\facesentinel_app.exe"

Push-Location (Join-Path $root "hub")
go build -o $hubExe ./cmd/hub
Pop-Location

$env:FACESENTINEL_MODELS_DIR = Join-Path $root "models"
$env:HUB_HTTP_ADDR = "127.0.0.1:28081"

$extProc = Start-Process -FilePath $extractorExe -WorkingDirectory $root -PassThru -WindowStyle Hidden
$hubProc = Start-Process -FilePath $hubExe -WorkingDirectory (Join-Path $root "hub") -PassThru -WindowStyle Hidden

$env:QT_QPA_PLATFORM = "offscreen"
$env:FACESENTINEL_HUB_URL = "http://127.0.0.1:28081"
$env:FACESENTINEL_MQTT_BROKER = "tcp://127.0.0.1:1883"
$env:FACESENTINEL_PORT = "28091"
$env:FACESENTINEL_WS_PORT = "28092"
$testDataDir = Join-Path $root "build\test_edge_data"
if (Test-Path $testDataDir) { Remove-Item -Recurse -Force $testDataDir }
$env:FACESENTINEL_DATA_DIR = $testDataDir

$appProc = Start-Process -FilePath $appExe -ArgumentList "--instance=e3_test" -WorkingDirectory $root -PassThru -WindowStyle Hidden

try {
    $hubBase = "http://127.0.0.1:28081/api/v1"
    $edgeHealthUrl = "http://127.0.0.1:28091/api/health"

    for ($i = 0; $i -lt 25; $i++) {
        try {
            $h = Invoke-RestMethod -Uri "$hubBase/health" -Method Get -TimeoutSec 2
            $eh = Invoke-RestMethod -Uri $edgeHealthUrl -Method Get -TimeoutSec 2
            if ($h.postgres_ok -and $h.mqtt_ok -and $eh.db_ready) { break }
        } catch {}
        Start-Sleep -Milliseconds 400
    }

    $login = Invoke-RestMethod -Uri "$hubBase/admin/login" -Method Post -ContentType "application/json" -Body '{"username":"admin","password":"facesentinel123"}'
    $adminHeaders = @{ Authorization = "Bearer $($login.access_token)" }
    $uniq = [guid]::NewGuid().ToString("N").Substring(0, 6)
    $zone = Invoke-RestMethod -Uri "$hubBase/admin/zones" -Method Post -Headers $adminHeaders -ContentType "application/json" -Body (@{ code = "Z-$uniq"; name = "东区-$uniq" } | ConvertTo-Json)
    $bldg = Invoke-RestMethod -Uri "$hubBase/admin/buildings" -Method Post -Headers $adminHeaders -ContentType "application/json" -Body (@{ zone_id = $zone.id; code = "B-$uniq"; name = "东3栋-$uniq"; gender_policy = "MIX" } | ConvertTo-Json)

    $pairingCode = $null
    for ($i = 0; $i -lt 15; $i++) {
        $pending = Invoke-RestMethod -Uri "$hubBase/admin/devices/pairing" -Method Get -Headers $adminHeaders
        if ($pending -and $pending.Count -gt 0) {
            $pairingCode = $pending[0].pairing_code
            break
        }
        Start-Sleep -Milliseconds 500
    }
    if (-not $pairingCode) { throw "Edge app did not register a pairing code" }
    Write-Host "EDGE REQUESTED PAIRING CODE: $pairingCode"

    $dev = Invoke-RestMethod -Uri "$hubBase/admin/devices/pair/approve" -Method Post -Headers $adminHeaders -ContentType "application/json" -Body (@{ pairing_code = $pairingCode; device_code = "DORM-E3-$uniq"; name = "实机模拟终端"; building_id = $bldg.id; direction = "IN" } | ConvertTo-Json)

    $pairedOk = $false
    for ($i = 0; $i -lt 20; $i++) {
        $eh = Invoke-RestMethod -Uri $edgeHealthUrl -Method Get -TimeoutSec 2
        if ($eh.paired -and $eh.mqtt_connected -and $eh.hub_online) {
            Write-Host "EDGE PAIRED & MQTT CONNECTED:" ($eh | ConvertTo-Json -Compress)
            $pairedOk = $true
            break
        }
        Start-Sleep -Milliseconds 500
    }
    if (-not $pairedOk) { throw "Edge app failed to complete pairing & MQTT connection" }

    $cmdRes = Invoke-RestMethod -Uri "$hubBase/admin/devices/$($dev.device_id)/command" -Method Post -Headers $adminHeaders -ContentType "application/json" -Body '{"action":"OPEN_DOOR","params":{"duration_ms":2000},"ttl_sec":30}'
    Write-Host "REMOTE OPEN_DOOR VIA MQTT:" ($cmdRes | ConvertTo-Json -Compress)

    $cfgRes = Invoke-RestMethod -Uri "$hubBase/admin/devices/$($dev.device_id)" -Method Patch -Headers $adminHeaders -ContentType "application/json" -Body '{"liveness_threshold":0.61,"match_threshold":0.41,"cooldown_sec":7}'
    $cfgApplied = $false
    for ($i = 0; $i -lt 15; $i++) {
        $st = Invoke-RestMethod -Uri "http://127.0.0.1:28091/api/stats" -Method Get -TimeoutSec 2
        if ([Math]::Abs($st.liveness_threshold - 0.61) -lt 0.01 -and $st.cooldown_sec -eq 7) {
            $cfgApplied = $true
            Write-Host "REMOTE UPDATE_CONFIG VIA MQTT OK:" ($st | ConvertTo-Json -Compress)
            break
        }
        Start-Sleep -Milliseconds 300
    }
    if (-not $cfgApplied) { throw "Edge app did not apply UPDATE_CONFIG from Hub" }
} finally {
    if ($appProc -and -not $appProc.HasExited) {
        Stop-Process -Id $appProc.Id -Force
        $appProc.WaitForExit(3000) | Out-Null
    }
    if ($hubProc -and -not $hubProc.HasExited) {
        Stop-Process -Id $hubProc.Id -Force
        $hubProc.WaitForExit(3000) | Out-Null
    }
    if ($extProc -and -not $extProc.HasExited) {
        Stop-Process -Id $extProc.Id -Force
        $extProc.WaitForExit(3000) | Out-Null
    }
    Start-Sleep -Milliseconds 200
    if (Test-Path $testDataDir) { Remove-Item -Recurse -Force $testDataDir -ErrorAction SilentlyContinue }
    Remove-Item Env:HUB_HTTP_ADDR, Env:QT_QPA_PLATFORM, Env:FACESENTINEL_HUB_URL, Env:FACESENTINEL_MQTT_BROKER, Env:FACESENTINEL_PORT, Env:FACESENTINEL_WS_PORT, Env:FACESENTINEL_DATA_DIR -ErrorAction SilentlyContinue
}
