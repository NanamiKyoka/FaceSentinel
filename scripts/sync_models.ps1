param(
    [string]$ModelsDir = ""
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$ProjectRoot = Split-Path -Parent $PSScriptRoot
if (-not $ModelsDir) {
    $ModelsDir = if ($env:FACESENTINEL_MODELS_DIR) { $env:FACESENTINEL_MODELS_DIR } else { Join-Path $ProjectRoot "models" }
}
$ManifestPath = Join-Path $ProjectRoot "models\manifest.json"
$RefOnnxDir = Join-Path (Split-Path -Parent $ProjectRoot) "reference\Silent-Face-Anti-Spoofing-onnx\onnx"
$MirrorPrefix = if ($env:FACESENTINEL_GITHUB_MIRROR) { $env:FACESENTINEL_GITHUB_MIRROR.TrimEnd("/") + "/" } else { "" }

if (-not (Test-Path $ModelsDir)) {
    New-Item -ItemType Directory -Path $ModelsDir | Out-Null
}

$manifest = Get-Content -Raw -Path $ManifestPath | ConvertFrom-Json

foreach ($entry in $manifest.models) {
    $dst = Join-Path $ModelsDir $entry.filename
    $expected = $entry.sha256.ToLowerInvariant()

    if (Test-Path $dst) {
        $actual = (Get-FileHash -Algorithm SHA256 -Path $dst).Hash.ToLowerInvariant()
        if ($actual -eq $expected) {
            Write-Host "[OK] $($entry.filename) (sha256 verified)"
            continue
        }
        Write-Warning "[WARN] $($entry.filename) checksum mismatch, re-fetching..."
    }

    $refSrc = Join-Path $RefOnnxDir $entry.filename
    if (Test-Path $refSrc) {
        $refHash = (Get-FileHash -Algorithm SHA256 -Path $refSrc).Hash.ToLowerInvariant()
        if ($refHash -eq $expected) {
            Copy-Item -Path $refSrc -Destination $dst -Force
            Write-Host "[OK] $($entry.filename) (copied from local reference)"
            continue
        }
    }

    $url = if ($MirrorPrefix) { "$MirrorPrefix$($entry.url)" } else { $entry.url }
    $tmp = "$dst.tmp"
    Write-Host "[DOWNLOAD] $($entry.filename) <- $url"
    try {
        Invoke-WebRequest -Uri $url -OutFile $tmp -TimeoutSec 120
        $dlHash = (Get-FileHash -Algorithm SHA256 -Path $tmp).Hash.ToLowerInvariant()
        if ($dlHash -ne $expected) {
            Remove-Item $tmp -Force -ErrorAction SilentlyContinue
            throw "sha256 mismatch: expected $expected, got $dlHash"
        }
        Move-Item -Path $tmp -Destination $dst -Force
        Write-Host "[OK] $($entry.filename)"
    } catch {
        if (Test-Path $tmp) { Remove-Item $tmp -Force -ErrorAction SilentlyContinue }
        throw "Failed to sync $($entry.filename): $_"
    }
}
