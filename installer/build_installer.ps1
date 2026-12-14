<#
.SYNOPSIS
    Build the Prism for Windows installer (Setup.exe) with Inno Setup 6.

.DESCRIPTION
    Copies prism.exe, the DLLs, the assets folder and the icon from the CMake
    build folder into a staging folder, then compiles installer/Prism.iss with
    ISCC. The version comes from VERSION, so the installer never carries a
    version of its own.

    Everything is written to the output folder (F: or E: on this machine); the
    staging folder is removed afterwards.

.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File installer/build_installer.ps1

.EXAMPLE
    # Another build folder and output folder.
    powershell -NoProfile -ExecutionPolicy Bypass -File installer/build_installer.ps1 `
        -BuildDir F:\AI\prism\build-win -OutDir E:\prism-dist
#>
[CmdletBinding()]
param(
    # CMake build folder that holds prism.exe and the copied DLLs.
    [string]$BuildDir = "F:\AI\prism\build-clean",
    # Where Setup.exe is written. Must not be on C:.
    [string]$OutDir = "F:\AI\prism\dist",
    # ISCC.exe; found automatically when left empty.
    [string]$Iscc = "",
    # CI runs on a machine whose only writable disk is C:. Local builds keep
    # the system-drive rule below unless this switch is given.
    [switch]$AllowSystemDrive
)

$ErrorActionPreference = "Stop"

$repo = Split-Path -Parent $PSScriptRoot
$outDir = [System.IO.Path]::GetFullPath($OutDir)
$buildDir = [System.IO.Path]::GetFullPath($BuildDir)

# --- Version -----------------------------------------------------------------
$versionFile = Join-Path $repo "VERSION"
if (-not (Test-Path $versionFile)) { throw "VERSION is missing at $versionFile" }
$version = (Get-Content $versionFile -Raw).Trim()
if ($version -notmatch '^\d+\.\d+\.\d+$') {
    throw "VERSION is not MAJOR.MINOR.PATCH: '$version'"
}

# --- Inno Setup --------------------------------------------------------------
if (-not $Iscc) {
    $candidates = @(
        (Join-Path (Split-Path -Parent $repo) "innosetup\ISCC.exe"),
        "F:\AI\prism\innosetup\ISCC.exe",
        (Join-Path $env:ProgramFiles "Inno Setup 6\ISCC.exe"),
        (Join-Path ${env:ProgramFiles(x86)} "Inno Setup 6\ISCC.exe"),
        (Join-Path $env:LOCALAPPDATA "Programs\Inno Setup 6\ISCC.exe")
    )
    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path $candidate)) { $Iscc = $candidate; break }
    }
}
if (-not $Iscc -or -not (Test-Path $Iscc)) {
    throw @"
ISCC.exe (Inno Setup 6) was not found.
Install it free from https://jrsoftware.org/isdl.php, or put a portable copy
at F:\AI\prism\innosetup\ISCC.exe, or pass -Iscc <path>.
"@
}

# --- Checks ------------------------------------------------------------------
$exe = Join-Path $buildDir "prism.exe"
if (-not (Test-Path $exe)) { throw "prism.exe is missing in $buildDir; run the CMake build first" }
$assets = Join-Path $buildDir "assets"
if (-not (Test-Path $assets)) { throw "the assets folder is missing in $buildDir" }
$dlls = @(Get-ChildItem -Path $buildDir -Filter *.dll -File)
if ($dlls.Count -eq 0) { throw "no DLLs next to prism.exe in $buildDir; the build is incomplete" }

# --- Stage -------------------------------------------------------------------
if ($outDir -like "C:*" -and -not $AllowSystemDrive) {
    throw "the output folder must not be on C: ($outDir); pass -AllowSystemDrive to build there anyway"
}
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$stage = Join-Path $outDir "installer-stage"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force -Path $stage | Out-Null

try {
    Copy-Item $exe $stage
    foreach ($dll in $dlls) { Copy-Item $dll.FullName $stage }
    Copy-Item $assets (Join-Path $stage "assets") -Recurse
    $icon = Join-Path $repo "sce_sys\icon0.png"
    if (Test-Path $icon) { Copy-Item $icon $stage }
    # 2.0.1: the same mark as a Windows icon, used by Setup.exe and by both
    # shortcuts; prism.exe carries its own copy compiled in.
    $ico = Join-Path $repo "assets\prism.ico"
    if (-not (Test-Path $ico)) { throw "assets\prism.ico is missing; run tools/make_ico.py" }
    Copy-Item $ico $stage

    $fileCount = @(Get-ChildItem -Path $stage -Recurse -File).Count
    Write-Host "staged $fileCount files from $buildDir"

    # --- Compile -------------------------------------------------------------
    $iss = Join-Path $PSScriptRoot "Prism.iss"
    $log = Join-Path $outDir "installer-build.log"
    & $Iscc "/DAppVersion=$version" "/DStageDir=$stage" "/DOutDir=$outDir" "/O$outDir" "/DIconFile=$stage\prism.ico" "/Qp" $iss
    if ($LASTEXITCODE -ne 0) { throw "ISCC failed with exit code $LASTEXITCODE (see $log)" }
}
finally {
    if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
}

# --- Result ------------------------------------------------------------------
$setup = Join-Path $outDir "Prism-Setup-$version.exe"
if (-not (Test-Path $setup)) { throw "ISCC finished but $setup is missing" }
$sizeMb = [math]::Round((Get-Item $setup).Length / 1MB, 1)
$hash = (Get-FileHash $setup -Algorithm SHA256).Hash.ToLower()
Write-Host ""
Write-Host "installer : $setup"
Write-Host "version   : $version"
Write-Host "size      : $sizeMb MB"
Write-Host "sha256    : $hash"
