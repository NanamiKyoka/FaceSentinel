function Resolve-FirstExistingPath {
    param([string[]]$Candidates)
    foreach ($c in $Candidates) {
        if ($c -and (Test-Path $c)) {
            return $c
        }
    }
    return $null
}

function Resolve-QtPrefixDir {
    if ($env:QT_DIR -and (Test-Path (Join-Path $env:QT_DIR "bin\qmake.exe"))) { return $env:QT_DIR }
    if ($env:QTDIR -and (Test-Path (Join-Path $env:QTDIR "bin\qmake.exe"))) { return $env:QTDIR }
    $qmake = Get-Command qmake -ErrorAction SilentlyContinue
    if ($qmake) {
        return Split-Path -Parent (Split-Path -Parent $qmake.Source)
    }

    foreach ($r in @("C:\Qt", "D:\Qt")) {
        if (-not (Test-Path $r)) { continue }
        $found = Get-ChildItem -Path $r -Directory -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '^6\.' } |
            Sort-Object Name -Descending |
            ForEach-Object {
                Get-ChildItem -Path $_.FullName -Directory -Filter "msvc*_64" -ErrorAction SilentlyContinue
            } |
            Select-Object -First 1
        if ($found -and (Test-Path (Join-Path $found.FullName "bin"))) {
            return $found.FullName
        }
    }
    return $null
}

function Resolve-VcpkgInstalledDir {
    param([string]$Triplet = "x64-windows")
    if ($env:VCPKG_INSTALLED_DIR -and (Test-Path $env:VCPKG_INSTALLED_DIR)) { return $env:VCPKG_INSTALLED_DIR }
    $triplets = @($Triplet)
    if ($Triplet -eq "x64-windows") {
        $triplets = @("x64-windows-release", "x64-windows")
    }
    if ($env:VCPKG_ROOT) {
        foreach ($t in $triplets) {
            $p = Join-Path $env:VCPKG_ROOT "installed\$t"
            if (Test-Path $p) { return $p }
        }
    }
    $vcpkgCmd = Get-Command vcpkg -ErrorAction SilentlyContinue
    if ($vcpkgCmd) {
        foreach ($t in $triplets) {
            $p = Join-Path (Split-Path -Parent $vcpkgCmd.Source) "installed\$t"
            if (Test-Path $p) { return $p }
        }
    }
    $candidates = @()
    foreach ($t in $triplets) {
        $candidates += "C:\vcpkg\installed\$t"
        $candidates += "D:\vcpkg\installed\$t"
        $candidates += "$env:USERPROFILE\vcpkg\installed\$t"
    }
    return Resolve-FirstExistingPath $candidates
}

function Resolve-OpenCVDir {
    if ($env:OpenCV_DIR -and (Test-Path (Join-Path $env:OpenCV_DIR "OpenCVConfig.cmake"))) { return $env:OpenCV_DIR }
    if ($env:OPENCV_DIR -and (Test-Path (Join-Path $env:OPENCV_DIR "OpenCVConfig.cmake"))) { return $env:OPENCV_DIR }
    return Resolve-FirstExistingPath @(
        "C:\opencv\build\x64\vc16\lib",
        "C:\opencv\build",
        "D:\opencv\build\x64\vc16\lib",
        "D:\opencv\build"
    )
}

function Resolve-OpenCVBinDir {
    param([string]$OpenCVDir = "")
    if ($env:OPENCV_BIN_DIR -and (Test-Path $env:OPENCV_BIN_DIR)) { return $env:OPENCV_BIN_DIR }
    $candidates = @()
    if ($OpenCVDir) {
        $candidates += (Join-Path (Split-Path -Parent $OpenCVDir) "bin")
        $candidates += (Join-Path $OpenCVDir "x64\vc16\bin")
        $candidates += (Join-Path $OpenCVDir "bin")
    }
    $candidates += @(
        "C:\opencv\build\x64\vc16\bin",
        "D:\opencv\build\x64\vc16\bin"
    )
    return Resolve-FirstExistingPath $candidates
}

function Resolve-CMakeExe {
    if ($env:CMAKE_EXE -and (Test-Path $env:CMAKE_EXE)) { return $env:CMAKE_EXE }
    $cmd = Get-Command cmake -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    return Resolve-FirstExistingPath @(
        "C:\Program Files\CMake\bin\cmake.exe",
        "C:\Qt\Tools\CMake_64\bin\cmake.exe"
    )
}

function Resolve-NinjaDir {
    if ($env:NINJA_EXE -and (Test-Path $env:NINJA_EXE)) { return Split-Path -Parent $env:NINJA_EXE }
    $cmd = Get-Command ninja -ErrorAction SilentlyContinue
    if ($cmd) { return Split-Path -Parent $cmd.Source }
    $found = Resolve-FirstExistingPath @(
        "C:\Qt\Tools\Ninja\ninja.exe"
    )
    if ($found) { return Split-Path -Parent $found }
    return $null
}

function Resolve-VsVars64 {
    if ($env:VS_VCVARS -and (Test-Path $env:VS_VCVARS)) { return $env:VS_VCVARS }
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $inst = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
        if ($inst) {
            $bat = Join-Path $inst "VC\Auxiliary\Build\vcvars64.bat"
            if (Test-Path $bat) { return $bat }
        }
    }
    return Resolve-FirstExistingPath @(
        "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat",
        "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat",
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat",
        "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
    )
}

function Initialize-FaceSentinelToolchainEnv {
    $qtPrefix = Resolve-QtPrefixDir
    $vcpkgInstalled = Resolve-VcpkgInstalledDir
    $openCVDir = Resolve-OpenCVDir
    $openCVBinDir = Resolve-OpenCVBinDir -OpenCVDir $openCVDir
    $ninjaDir = Resolve-NinjaDir

    if ($qtPrefix -and -not $env:QT_DIR) {
        $env:QT_DIR = $qtPrefix
    }
    if ($openCVDir -and -not $env:OpenCV_DIR) {
        $env:OpenCV_DIR = $openCVDir
    }

    $prefixParts = @()
    if ($env:CMAKE_PREFIX_PATH) { $prefixParts += $env:CMAKE_PREFIX_PATH.Split(";", [System.StringSplitOptions]::RemoveEmptyEntries) }
    if ($qtPrefix -and ($prefixParts -notcontains $qtPrefix)) { $prefixParts += $qtPrefix }
    if ($vcpkgInstalled -and ($prefixParts -notcontains $vcpkgInstalled)) { $prefixParts += $vcpkgInstalled }
    if ($openCVDir -and ($prefixParts -notcontains $openCVDir)) { $prefixParts += $openCVDir }
    if ($prefixParts.Count -gt 0) {
        $env:CMAKE_PREFIX_PATH = ($prefixParts -join ";")
    }

    $pathAdditions = @()
    if ($ninjaDir) { $pathAdditions += $ninjaDir }
    if ($qtPrefix) { $pathAdditions += (Join-Path $qtPrefix "bin") }
    if ($vcpkgInstalled) { $pathAdditions += (Join-Path $vcpkgInstalled "bin") }
    if ($openCVBinDir) { $pathAdditions += $openCVBinDir }
    if ($pathAdditions.Count -gt 0) {
        $env:PATH = ($pathAdditions -join ";") + ";" + $env:PATH
    }

    return @{
        QtPrefix       = $qtPrefix
        VcpkgInstalled = $vcpkgInstalled
        OpenCVDir      = $openCVDir
        OpenCVBinDir   = $openCVBinDir
        NinjaDir       = $ninjaDir
        CMakeExe       = Resolve-CMakeExe
        VsVars64       = Resolve-VsVars64
    }
}
