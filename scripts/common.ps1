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

    $roots = @("C:\Qt", "D:\Qt", "E:\ProgramFiles\Qt", "C:\Program Files\Qt")
    foreach ($r in $roots) {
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
    if ($env:VCPKG_ROOT) {
        $p = Join-Path $env:VCPKG_ROOT "installed\$Triplet"
        if (Test-Path $p) { return $p }
    }
    $candidates = @(
        "C:\vcpkg\installed\$Triplet",
        "D:\vcpkg\installed\$Triplet",
        "E:\ProgramFiles\vcpkg\installed\$Triplet",
        "$env:USERPROFILE\vcpkg\installed\$Triplet"
    )
    return Resolve-FirstExistingPath $candidates
}

function Resolve-CMakeExe {
    if ($env:CMAKE_EXE -and (Test-Path $env:CMAKE_EXE)) { return $env:CMAKE_EXE }
    $cmd = Get-Command cmake -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $candidates = @(
        "C:\Program Files\CMake\bin\cmake.exe",
        "E:\ProgramFiles\Qt\Tools\CMake_64\bin\cmake.exe",
        "C:\Qt\Tools\CMake_64\bin\cmake.exe"
    )
    return Resolve-FirstExistingPath $candidates
}

function Resolve-NinjaDir {
    $cmd = Get-Command ninja -ErrorAction SilentlyContinue
    if ($cmd) { return Split-Path -Parent $cmd.Source }
    $candidates = @(
        "E:\ProgramFiles\Qt\Tools\Ninja\ninja.exe",
        "C:\Qt\Tools\Ninja\ninja.exe"
    )
    $found = Resolve-FirstExistingPath $candidates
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
    $candidates = @(
        "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat",
        "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat",
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat",
        "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
    )
    return Resolve-FirstExistingPath $candidates
}

function Initialize-FaceSentinelToolchainEnv {
    $qtPrefix = Resolve-QtPrefixDir
    $vcpkgInstalled = Resolve-VcpkgInstalledDir
    $ninjaDir = Resolve-NinjaDir

    $prefixParts = @()
    if ($env:CMAKE_PREFIX_PATH) { $prefixParts += $env:CMAKE_PREFIX_PATH.Split(";", [System.StringSplitOptions]::RemoveEmptyEntries) }
    if ($qtPrefix -and ($prefixParts -notcontains $qtPrefix)) { $prefixParts += $qtPrefix }
    if ($vcpkgInstalled -and ($prefixParts -notcontains $vcpkgInstalled)) { $prefixParts += $vcpkgInstalled }
    if ($prefixParts.Count -gt 0) {
        $env:CMAKE_PREFIX_PATH = ($prefixParts -join ";")
    }

    $pathAdditions = @()
    if ($ninjaDir) { $pathAdditions += $ninjaDir }
    if ($qtPrefix) { $pathAdditions += (Join-Path $qtPrefix "bin") }
    if ($vcpkgInstalled) { $pathAdditions += (Join-Path $vcpkgInstalled "bin") }
    if ($pathAdditions.Count -gt 0) {
        $env:PATH = ($pathAdditions -join ";") + ";" + $env:PATH
    }

    return @{
        QtPrefix       = $qtPrefix
        VcpkgInstalled = $vcpkgInstalled
        NinjaDir       = $ninjaDir
        CMakeExe       = Resolve-CMakeExe
        VsVars64       = Resolve-VsVars64
    }
}
