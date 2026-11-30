#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Downloads the default SoundFonts (.sf2) bundled with the built-in instrument.

.DESCRIPTION
    The plugin ships three free SoundFonts from the FreePats project
    (https://freepats.zenvoid.org). They are NOT stored in git; this script
    fetches them into soundfonts/ and CMake copies them into the VST3 bundle
    (Contents/Resources/SoundFonts) and next to the standalone executable.

      GrandPiano-YDP.sf2      YDP Grand Piano          CC BY 3.0 (attribution in THIRD_PARTY_NOTICES.md)
      UprightPiano-KW.sf2     Upright Piano KW         CC0 1.0
      ElectricPiano-FM1.sf2   FM Synthesized Piano #1  CC0 1.0

    plus two SFZ libraries (played through sfizz), each in its own folder:

      SalamanderGrandPiano/   Salamander Grand Piano V3, SFZ+FLAC (~740 MB)  CC BY 3.0
      GregSullivan-EPianos/   Greg Sullivan E-Pianos: CP80, Wurlitzer EP200,
                              Pianet T, SFZ+FLAC (~22 MB)                    CC BY 3.0

    Use -SkipSfz to download only the SoundFonts.

    Archives (.7z / .tar.bz2) are extracted with the Windows built-in tar.exe
    (bsdtar/libarchive), falling back to 7-Zip if installed.
    Called automatically by build.ps1. Missing SoundFonts are not fatal: the
    plugin falls back to its synthesized instruments.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File setup_soundfonts.ps1
    powershell -ExecutionPolicy Bypass -File setup_soundfonts.ps1 -Force
#>

param(
    [switch]$Force,
    [switch]$SkipSfz
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"   # Invoke-WebRequest is much faster without the progress bar

$_scriptDir = if ($PSScriptRoot) {
    $PSScriptRoot
} elseif ($MyInvocation.MyCommand.Path) {
    Split-Path -Parent $MyInvocation.MyCommand.Path
} else {
    $PWD.Path
}

$PROJECT_DIR = $_scriptDir
$SF_DIR      = Join-Path $PROJECT_DIR "soundfonts"

function Write-Step { param([string]$m) Write-Host "`n==> $m" -ForegroundColor Cyan }
function Write-OK   { param([string]$m) Write-Host "[OK] $m"  -ForegroundColor Green }
function Write-Warn { param([string]$m) Write-Host "[WARN] $m" -ForegroundColor Yellow }
function Write-Fail { param([string]$m) Write-Host "[ERROR] $m" -ForegroundColor Red }

# Target file name, source archive, and a pattern to pick the .sf2 inside it
$SoundFonts = @(
    @{ Name = "GrandPiano-YDP.sf2";
       Url  = "https://freepats.zenvoid.org/Piano/YDP-GrandPiano/YDP-GrandPiano-SF2-20160804.tar.bz2";
       Pick = "*.sf2" },
    @{ Name = "UprightPiano-KW.sf2";
       Url  = "https://freepats.zenvoid.org/Piano/UprightPianoKW/UprightPianoKW-SF2-20220221.7z";
       Pick = "*.sf2" },
    @{ Name = "ElectricPiano-FM1.sf2";
       Url  = "https://github.com/freepats/fm-piano1/releases/download/2019-09-16/FM-Piano1-SF2-20190916.7z";
       Pick = "*.sf2" }
)

# SFZ libraries: the extracted folder (the one holding the .sfz files' root) becomes soundfonts/<Name>/
$SfzLibraries = @(
    @{ Name = "SalamanderGrandPiano";
       Url  = "https://freepats.zenvoid.org/Piano/SalamanderGrandPiano/SalamanderGrandPiano-SFZ+FLAC-V3+20200602.tar.gz" },
    @{ Name = "GregSullivan-EPianos";
       # pinned commit of https://github.com/sfzinstruments/GregSullivan.E-Pianos
       Url  = "https://github.com/sfzinstruments/GregSullivan.E-Pianos/archive/8c3e581acda3594b553948ff0222d4f84a698376.zip" }
)

function Expand-SoundFontArchive {
    param([string]$Archive, [string]$Destination)

    $bsdtar = Join-Path $env:SystemRoot "System32\tar.exe"
    if (Test-Path $bsdtar) {
        & $bsdtar -xf $Archive -C $Destination
        if ($LASTEXITCODE -eq 0) { return }
        Write-Warn "tar.exe could not extract $(Split-Path -Leaf $Archive); trying 7-Zip..."
    }

    $sevenZip = @("C:\Program Files\7-Zip\7z.exe", "C:\Program Files (x86)\7-Zip\7z.exe") |
                Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $sevenZip) {
        $cmd = Get-Command 7z -ErrorAction SilentlyContinue
        if ($cmd) { $sevenZip = $cmd.Source }
    }
    if (-not $sevenZip) {
        throw "No extractor available for $Archive (need Windows tar.exe or 7-Zip)."
    }

    if ($Archive -like "*.tar.*") {
        & $sevenZip x $Archive "-o$Destination" -y | Out-Null
        $inner = Get-ChildItem -Path $Destination -Filter "*.tar" | Select-Object -First 1
        if ($inner) { & $sevenZip x $inner.FullName "-o$Destination" -y | Out-Null }
    } else {
        & $sevenZip x $Archive "-o$Destination" -y | Out-Null
    }
    if ($LASTEXITCODE -ne 0) { throw "7-Zip failed to extract $Archive" }
}

Write-Host "=============================================================" -ForegroundColor Cyan
Write-Host "  Default SoundFont Setup (FreePats)                         " -ForegroundColor Cyan
Write-Host "=============================================================" -ForegroundColor Cyan

if (-not (Test-Path $SF_DIR)) {
    New-Item -ItemType Directory -Path $SF_DIR -Force | Out-Null
}

$failed = 0
foreach ($sf in $SoundFonts) {
    $target = Join-Path $SF_DIR $sf.Name

    if ((Test-Path $target) -and -not $Force) {
        Write-OK "$($sf.Name) already present"
        continue
    }

    Write-Step "Downloading $($sf.Name)"
    $archiveName = [System.IO.Path]::GetFileName(([Uri]$sf.Url).AbsolutePath)
    $tmpRoot     = Join-Path ([System.IO.Path]::GetTempPath()) ("mcd_sf_" + [Guid]::NewGuid().ToString("N"))
    $archivePath = Join-Path $tmpRoot $archiveName
    $extractDir  = Join-Path $tmpRoot "x"

    try {
        New-Item -ItemType Directory -Path $extractDir -Force | Out-Null
        Write-Host "  $($sf.Url)" -ForegroundColor DarkGray
        Invoke-WebRequest -Uri $sf.Url -OutFile $archivePath -UseBasicParsing

        Write-Host "  Extracting..." -ForegroundColor DarkGray
        Expand-SoundFontArchive -Archive $archivePath -Destination $extractDir

        $found = Get-ChildItem -Path $extractDir -Filter $sf.Pick -Recurse |
                 Sort-Object Length -Descending | Select-Object -First 1
        if (-not $found) { throw "No .sf2 file found inside $archiveName" }

        Copy-Item $found.FullName -Destination $target -Force
        Write-OK ("{0} ({1:N1} MB)" -f $sf.Name, ($found.Length / 1MB))
    } catch {
        Write-Fail "$($sf.Name): $_"
        $failed++
    } finally {
        Remove-Item $tmpRoot -Recurse -Force -ErrorAction SilentlyContinue
    }
}

if (-not $SkipSfz) {
    foreach ($lib in $SfzLibraries) {
        $target = Join-Path $SF_DIR $lib.Name

        if ((Test-Path $target) -and -not $Force -and
            (Get-ChildItem -Path $target -Filter "*.sfz" -Recurse | Select-Object -First 1)) {
            Write-OK "$($lib.Name) already present"
            continue
        }

        Write-Step "Downloading SFZ library $($lib.Name)"
        $archiveName = [System.IO.Path]::GetFileName(([Uri]$lib.Url).AbsolutePath)
        $tmpRoot     = Join-Path ([System.IO.Path]::GetTempPath()) ("mcd_sfz_" + [Guid]::NewGuid().ToString("N"))
        $archivePath = Join-Path $tmpRoot $archiveName
        $extractDir  = Join-Path $tmpRoot "x"

        try {
            New-Item -ItemType Directory -Path $extractDir -Force | Out-Null
            Write-Host "  $($lib.Url)" -ForegroundColor DarkGray
            Invoke-WebRequest -Uri $lib.Url -OutFile $archivePath -UseBasicParsing

            Write-Host "  Extracting..." -ForegroundColor DarkGray
            Expand-SoundFontArchive -Archive $archivePath -Destination $extractDir

            if (-not (Get-ChildItem -Path $extractDir -Filter "*.sfz" -Recurse | Select-Object -First 1)) {
                throw "No .sfz file found inside $archiveName"
            }

            # Use the single top-level folder of the archive as the library root (if there is one)
            $top = @(Get-ChildItem -Path $extractDir)
            $root = if ($top.Count -eq 1 -and $top[0].PSIsContainer) { $top[0].FullName } else { $extractDir }

            if (Test-Path $target) { Remove-Item $target -Recurse -Force }
            Move-Item -Path $root -Destination $target
            $size = (Get-ChildItem -Path $target -Recurse -File | Measure-Object Length -Sum).Sum
            Write-OK ("{0} ({1:N0} MB)" -f $lib.Name, ($size / 1MB))
        } catch {
            Write-Fail "$($lib.Name): $_"
            $failed++
        } finally {
            Remove-Item $tmpRoot -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
}

Write-Host ""
if ($failed -gt 0) {
    Write-Warn "$failed SoundFont(s) could not be downloaded. The plugin will use its synthesized fallback sounds for them."
    Write-Host "  Manual download: https://freepats.zenvoid.org/Piano/ and https://freepats.zenvoid.org/ElectricPiano/" -ForegroundColor Yellow
    Write-Host "  Place the files in: $SF_DIR (names: GrandPiano-YDP.sf2, UprightPiano-KW.sf2, ElectricPiano-FM1.sf2)" -ForegroundColor Yellow
    exit 1
}

Write-OK "All SoundFonts ready in: $SF_DIR"
exit 0
