#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Builds the Windows installers (Inno Setup 6) from an existing Release build (run .\build.ps1 first).

    Output in build\installer\:
      MIDI_Chord_Detector_v<ver>_Setup_Full.exe   piano sounds included (offline)
      MIDI_Chord_Detector_v<ver>_Setup_Lite.exe   small; downloads the sounds during setup if chosen
      MIDI_Chord_Detector_Sounds_v<ver>.zip       the download used by the Lite installer - upload it
                                                  to the GitHub release v<ver>-instrument
#>
param([switch]$LiteOnly)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot

$iscc = @(
    (Get-Command iscc.exe -ErrorAction SilentlyContinue).Source,
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
if (-not $iscc) { throw "Inno Setup 6 not found. Install it with: winget install JRSoftware.InnoSetup" }

$version = (Select-String -Path "$root\CMakeLists.txt" -Pattern 'set\(PROJECT_VERSION "([^"]+)"\)').Matches[0].Groups[1].Value
$artefacts = "$root\build\MidiChordDetector_artefacts\Release"
$sounds = "$artefacts\Standalone\SoundFonts"
foreach ($p in "$artefacts\VST3\MIDI Chord Detector.vst3", "$artefacts\Standalone\MIDI Chord Detector.exe", $sounds) {
    if (-not (Test-Path $p)) { throw "Missing $p - run .\build.ps1 first." }
}
$out = "$root\build\installer"
New-Item -ItemType Directory -Force $out | Out-Null

Write-Host "==> Lite installer"
& $iscc /Q "/DAppVersion=$version" "$root\installer\MidiChordDetector.iss"
if ($LASTEXITCODE -ne 0) { throw "ISCC (Lite) failed ($LASTEXITCODE)" }

if (-not $LiteOnly) {
    Write-Host "==> Full installer"
    & $iscc /Q "/DAppVersion=$version" /DFull "$root\installer\MidiChordDetector.iss"
    if ($LASTEXITCODE -ne 0) { throw "ISCC (Full) failed ($LASTEXITCODE)" }

    Write-Host "==> Sounds zip (download for the Lite installer)"
    $zip = "$out\MIDI_Chord_Detector_Sounds_v$version.zip"
    Remove-Item $zip -ErrorAction SilentlyContinue
    $items = Get-ChildItem $sounds | ForEach-Object { $_.Name }
    & tar.exe -a -c -f $zip -C $sounds @items
    if ($LASTEXITCODE -ne 0) { throw "tar failed ($LASTEXITCODE)" }
}

Get-ChildItem $out | Select-Object Name, @{ n = 'MB'; e = { [int]($_.Length / 1MB) } }
