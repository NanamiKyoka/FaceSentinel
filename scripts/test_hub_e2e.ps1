$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "common.ps1")
$null = Initialize-FaceSentinelToolchainEnv
if (-not $env:HUB_PG_DSN) {
    & "$PSScriptRoot\start_debian_infra.ps1"
}

$extractorExe = Join-Path $root "build\windows-msvc-release\facesentinel_extractor.exe"
$hubExe = Join-Path $root "build\facesentinel-hub-e2e.exe"

Push-Location (Join-Path $root "hub")
go build -o $hubExe ./cmd/hub
Pop-Location

$env:FACESENTINEL_MODELS_DIR = Join-Path $root "models"
$env:HUB_HTTP_ADDR = "127.0.0.1:28080"

$extProc = Start-Process -FilePath $extractorExe -WorkingDirectory $root -PassThru -WindowStyle Hidden
$hubProc = Start-Process -FilePath $hubExe -WorkingDirectory (Join-Path $root "hub") -PassThru -WindowStyle Hidden

try {
    $base = "http://127.0.0.1:28080/api/v1"
    $ready = $false
    for ($i = 0; $i -lt 20; $i++) {
        try {
            $h = Invoke-RestMethod -Uri "$base/health" -Method Get -TimeoutSec 2
            if ($h.postgres_ok -and $h.mqtt_ok -and $h.extractor_ok) {
                $ready = $true
                Write-Host "HEALTH OK:" ($h | ConvertTo-Json -Compress)
                break
            }
        } catch {}
        Start-Sleep -Milliseconds 500
    }
    if (-not $ready) { throw "Hub health check failed" }

    $login = Invoke-RestMethod -Uri "$base/admin/login" -Method Post -ContentType "application/json" -Body '{"username":"admin","password":"facesentinel123"}'
    $adminHeaders = @{ Authorization = "Bearer $($login.access_token)" }

    $uniq = [guid]::NewGuid().ToString("N").Substring(0, 6)
    $zone = Invoke-RestMethod -Uri "$base/admin/zones" -Method Post -Headers $adminHeaders -ContentType "application/json" -Body (@{ code = "EAST-$uniq"; name = "东区-$uniq" } | ConvertTo-Json)
    $bldg = Invoke-RestMethod -Uri "$base/admin/buildings" -Method Post -Headers $adminHeaders -ContentType "application/json" -Body (@{ zone_id = $zone.id; code = "E3-$uniq"; name = "东3栋-$uniq"; gender_policy = "M" } | ConvertTo-Json)

    $hwUid = "sim-rk3399-$uniq"
    $pairReq = Invoke-RestMethod -Uri "$base/edge/pair/request" -Method Post -ContentType "application/json" -Body (@{ hw_uid = $hwUid; app_version = "0.2.0" } | ConvertTo-Json)
    $dev = Invoke-RestMethod -Uri "$base/admin/devices/pair/approve" -Method Post -Headers $adminHeaders -ContentType "application/json" -Body (@{ pairing_code = $pairReq.pairing_code; device_code = "DORM-E3-$uniq"; name = "东3栋大门"; building_id = $bldg.id; direction = "IN" } | ConvertTo-Json)
    $pairRes = Invoke-RestMethod -Uri "$base/edge/pair/status?hw_uid=$hwUid&poll_token=$($pairReq.poll_token)" -Method Get
    if ($pairRes.status -ne "APPROVED") { throw "Pairing not approved" }

    $edgeHeaders = @{
        Authorization = "Bearer $($pairRes.credentials.device_token)"
        "X-Device-Id" = $pairRes.credentials.device_id
    }

    $snap = Invoke-RestMethod -Uri "$base/edge/sync/snapshot" -Method Get -Headers $edgeHeaders
    Write-Host "SNAPSHOT OK: seq=$($snap.snapshot_seq) items=$($snap.items.Count)"

    $logUuid = [guid]::NewGuid().ToString()
    $logBody = @{
        logs = @(
            @{
                log_uuid = $logUuid
                person_name = "测试访客"
                event_type = "STRANGER"
                liveness_status = "REAL"
                liveness_score = 0.91
                similarity_score = 0.12
                occurred_at = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
                has_snapshot = $false
            }
        )
    } | ConvertTo-Json -Depth 5

    $r1 = Invoke-RestMethod -Uri "$base/edge/logs/batch" -Method Post -Headers $edgeHeaders -ContentType "application/json" -Body $logBody
    $r2 = Invoke-RestMethod -Uri "$base/edge/logs/batch" -Method Post -Headers $edgeHeaders -ContentType "application/json" -Body $logBody
    if ($r1.accepted_uuids[0] -ne $logUuid -or $r2.accepted_uuids[0] -ne $logUuid) {
        throw "Idempotent batch log check failed"
    }
    Write-Host "IDEMPOTENT LOG BATCH OK: $logUuid"

    $cmdRes = Invoke-RestMethod -Uri "$base/admin/devices/$($dev.device_id)/command" -Method Post -Headers $adminHeaders -ContentType "application/json" -Body '{"action":"OPEN_DOOR","params":{"duration_ms":3000},"ttl_sec":30}'
    Write-Host "MQTT COMMAND OK:" ($cmdRes | ConvertTo-Json -Compress)
} finally {
    if ($hubProc -and -not $hubProc.HasExited) { Stop-Process -Id $hubProc.Id -Force }
    if ($extProc -and -not $extProc.HasExited) { Stop-Process -Id $extProc.Id -Force }
    Remove-Item Env:HUB_HTTP_ADDR -ErrorAction SilentlyContinue
}
