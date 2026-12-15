param(
    [switch]$SkipE2E
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "common.ps1")
$tc = Initialize-FaceSentinelToolchainEnv
if (-not $tc.CMakeExe) { throw "cmake.exe not found. Set CMAKE_EXE or add cmake to PATH." }
if (-not $tc.QtPrefix) { throw "Qt6 SDK not found. Set QT_DIR or QTDIR." }
if (-not $tc.VsVars64) { throw "vcvars64.bat not found. Set VS_VCVARS or install Visual Studio C++ Build Tools." }
$cmakeDir = Split-Path -Parent $tc.CMakeExe
$ctestExe = Join-Path $cmakeDir "ctest.exe"
$qmllintExe = Join-Path $tc.QtPrefix "bin\qmllint.exe"

Write-Host "[1/5] Running Go unit tests (hub & updater)..."
Push-Location (Join-Path $root "hub")
go test ./...
if ($LASTEXITCODE -ne 0) { Pop-Location; exit $LASTEXITCODE }
Pop-Location

Push-Location (Join-Path $root "updater")
go test ./...
if ($LASTEXITCODE -ne 0) { Pop-Location; exit $LASTEXITCODE }
Pop-Location

Write-Host "[2/5] Running Web tests & production build..."
npm --prefix (Join-Path $root "web") test
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
npm --prefix (Join-Path $root "web") run build
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "[3/5] Building Windows C++/Qt targets & running CTest..."
$buildDir = Join-Path $root "build\windows-msvc-release"
$configureStep = ""
if (-not (Test-Path $buildDir)) {
    $configureStep = """$($tc.CMakeExe)"" --preset windows-msvc-release && "
}

cmd /c "call ""$($tc.VsVars64)"" && $configureStep""$($tc.CMakeExe)"" --build ""$buildDir"" -j 8 && ""$ctestExe"" --test-dir ""$buildDir"" --output-on-failure"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "[4/5] Running qmllint..."
& $qmllintExe -I (Join-Path $buildDir "app") (Get-ChildItem -Path (Join-Path $root "app\qml") -Recurse -Filter "*.qml" | Select-Object -ExpandProperty FullName)
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (-not $SkipE2E) {
    Write-Host "[5/5] Running E2E integration suites..."
    & (Join-Path $PSScriptRoot "test_hub_e2e.ps1")
    & (Join-Path $PSScriptRoot "test_phase3_e2e.ps1")
    & (Join-Path $PSScriptRoot "test_edge_real_e2e.ps1")
} else {
    Write-Host "[5/5] Skipped E2E suites (-SkipE2E)."
}

Write-Host "ALL CHECKS PASSED."
