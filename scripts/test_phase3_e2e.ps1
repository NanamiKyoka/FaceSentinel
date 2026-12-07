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
$env:HUB_HTTP_ADDR = "127.0.0.1:28082"

$extProc = Start-Process -FilePath $extractorExe -WorkingDirectory $root -PassThru -WindowStyle Hidden
$hubProc = Start-Process -FilePath $hubExe -WorkingDirectory (Join-Path $root "hub") -PassThru -WindowStyle Hidden

try {
    $webRoot = "http://127.0.0.1:28082"
    $base = "$webRoot/api/v1"
    for ($i = 0; $i -lt 20; $i++) {
        try {
            $h = Invoke-RestMethod -Uri "$base/health" -Method Get -TimeoutSec 2
            if ($h.postgres_ok -and $h.mqtt_ok -and $h.extractor_ok) { break }
        } catch {}
        Start-Sleep -Milliseconds 400
    }

    $html = Invoke-WebRequest -Uri "$webRoot/" -UseBasicParsing
    if ($html.StatusCode -ne 200 -or $html.Content -notmatch "FaceSentinel") {
        throw "Embedded Vue 3 index.html check failed"
    }
    if ($html.Content -match 'src="(/assets/[^"]+\.js)"') {
        $jsAsset = Invoke-WebRequest -Uri "$webRoot$($Matches[1])" -UseBasicParsing
        if ($jsAsset.StatusCode -ne 200 -or $jsAsset.Headers["Content-Type"] -notmatch "javascript") {
            throw "Embedded Vue 3 JS asset MIME check failed: $($jsAsset.Headers['Content-Type'])"
        }
    } else {
        throw "Embedded Vue 3 index.html missing JS bundle reference"
    }
    Write-Host "EMBEDDED VUE3 UI OK: bytes=$($html.Content.Length)"

    $login = Invoke-RestMethod -Uri "$base/admin/login" -Method Post -ContentType "application/json" -Body '{"username":"admin","password":"facesentinel123"}'
    $adminHeaders = @{ Authorization = "Bearer $($login.access_token)" }

    $ov = Invoke-RestMethod -Uri "$base/admin/overview" -Method Get -Headers $adminHeaders
    Write-Host "OVERVIEW OK:" ($ov | ConvertTo-Json -Compress)

    $uniq = [guid]::NewGuid().ToString("N").Substring(0, 6)
    $zone = Invoke-RestMethod -Uri "$base/admin/zones" -Method Post -Headers $adminHeaders -ContentType "application/json" -Body (@{ code = "Z-$uniq"; name = "东区-$uniq" } | ConvertTo-Json)
    $bldg = Invoke-RestMethod -Uri "$base/admin/buildings" -Method Post -Headers $adminHeaders -ContentType "application/json" -Body (@{ zone_id = $zone.id; code = "B-$uniq"; name = "东3栋-$uniq"; gender_policy = "MIX" } | ConvertTo-Json)
    $hwUid = "ota-sim-$uniq"
    $pairReq = Invoke-RestMethod -Uri "$base/edge/pair/request" -Method Post -ContentType "application/json" -Body (@{ hw_uid = $hwUid; app_version = "0.2.0" } | ConvertTo-Json)
    $dev = Invoke-RestMethod -Uri "$base/admin/devices/pair/approve" -Method Post -Headers $adminHeaders -ContentType "application/json" -Body (@{ pairing_code = $pairReq.pairing_code; device_code = "DORM-OTA-$uniq"; name = "OTA测试机"; building_id = $bldg.id; direction = "IN" } | ConvertTo-Json)
    $pairRes = Invoke-RestMethod -Uri "$base/edge/pair/status?hw_uid=$hwUid&poll_token=$($pairReq.poll_token)" -Method Get
    $edgeHeaders = @{
        Authorization = "Bearer $($pairRes.credentials.device_token)"
        "X-Device-Id" = $pairRes.credentials.device_id
    }

    $dummyPkg = Join-Path $root "build\dummy_ota_$uniq.tar.gz"
    [System.IO.File]::WriteAllBytes($dummyPkg, [byte[]](0x1f, 0x8b, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x03, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00))

    Add-Type -AssemblyName System.Net.Http
    $httpClient = [System.Net.Http.HttpClient]::new()
    $httpClient.DefaultRequestHeaders.Authorization = [System.Net.Http.Headers.AuthenticationHeaderValue]::new("Bearer", $login.access_token)
    $mp = [System.Net.Http.MultipartFormDataContent]::new()
    $mp.Add([System.Net.Http.StringContent]::new("APP"), "artifact_type")
    $mp.Add([System.Net.Http.StringContent]::new("0.3.0-$uniq"), "version")
    $mp.Add([System.Net.Http.StringContent]::new("linux-arm64"), "arch")
    $fileStream = [System.IO.File]::OpenRead($dummyPkg)
    $mp.Add([System.Net.Http.StreamContent]::new($fileStream), "file", "test.tar.gz")
    $relResp = $httpClient.PostAsync("$base/admin/ota/releases", $mp).Result
    $relJson = $relResp.Content.ReadAsStringAsync().Result | ConvertFrom-Json
    $fileStream.Dispose()
    $httpClient.Dispose()
    Remove-Item $dummyPkg -Force

    Write-Host "OTA RELEASE SIGNED OK: release_id=$($relJson.release_id) sha256=$($relJson.sha256.Substring(0,12))..."

    $tasks = Invoke-RestMethod -Uri "$base/admin/ota/releases/$($relJson.release_id)/rollout" -Method Post -Headers $adminHeaders -ContentType "application/json" -Body (@{ device_ids = @($dev.device_id) } | ConvertTo-Json)
    $taskUuid = $tasks[0].task_uuid

    $manifest = Invoke-RestMethod -Uri "$base/edge/ota/manifest/$($relJson.release_id)?task_uuid=$taskUuid" -Method Get -Headers $edgeHeaders
    if (-not $manifest.ed25519_sig -or -not $manifest.ed25519_pub) { throw "Manifest missing Ed25519 signature" }
    Write-Host "OTA MANIFEST OK: version=$($manifest.version)"

    $null = Invoke-RestMethod -Uri "$base/edge/ota/report" -Method Post -Headers $edgeHeaders -ContentType "application/json" -Body (@{ task_uuid = $taskUuid; release_id = $relJson.release_id; status = "ROLLED_BACK"; to_version = "0.3.0-$uniq"; error_msg = "simulated health failure" } | ConvertTo-Json)
    $alerts = Invoke-RestMethod -Uri "$base/admin/alerts" -Method Get -Headers $adminHeaders
    $rollbackAlert = $alerts | Where-Object { $_.alert_type -eq "OTA_ROLLBACK" } | Select-Object -First 1
    if (-not $rollbackAlert) { throw "Expected OTA_ROLLBACK alert to be created" }
    Write-Host "OTA ROLLBACK ALERT OK: alert_uuid=$($rollbackAlert.alert_uuid) severity=$($rollbackAlert.severity)"
} finally {
    if ($hubProc -and -not $hubProc.HasExited) { Stop-Process -Id $hubProc.Id -Force }
    if ($extProc -and -not $extProc.HasExited) { Stop-Process -Id $extProc.Id -Force }
    Remove-Item Env:HUB_HTTP_ADDR -ErrorAction SilentlyContinue
}
