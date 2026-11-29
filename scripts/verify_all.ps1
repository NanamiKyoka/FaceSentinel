param(
    [switch]$SkipE2E
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot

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
if (-not (Test-Path $buildDir)) {
    & "E:\ProgramFiles\Qt\Tools\CMake_64\bin\cmake.exe" --preset windows-msvc-release
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$vcvars = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cmd /c "call ""$vcvars"" && set PATH=E:\ProgramFiles\Qt\Tools\Ninja;E:\ProgramFiles\Qt\6.11.0\msvc2022_64\bin;E:\ProgramFiles\vcpkg\installed\x64-windows\bin;%PATH% && E:\ProgramFiles\Qt\Tools\CMake_64\bin\cmake.exe --build ""$buildDir"" -j 8 && E:\ProgramFiles\Qt\Tools\CMake_64\bin\ctest.exe --test-dir ""$buildDir"" --output-on-failure"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "[4/5] Running qmllint..."
& "E:\ProgramFiles\Qt\6.11.0\msvc2022_64\bin\qmllint.exe" -I (Join-Path $buildDir "app") (Get-ChildItem -Path (Join-Path $root "app\qml") -Recurse -Filter "*.qml" | Select-Object -ExpandProperty FullName)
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
