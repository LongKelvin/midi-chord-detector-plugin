# MIDI Chord Detector

A real-time MIDI chord detection VST3 plugin with **pattern-based interval matching** for jazz, live performance, and composition.

![Version](https://img.shields.io/badge/version-3.2.0-blue)
![Platform](https://img.shields.io/badge/platform-Windows%20%7C%20macOS-lightgrey)
![VST3](https://img.shields.io/badge/VST3-Instrument-green)

## Overview

MIDI Chord Detector analyzes incoming MIDI notes and identifies chords in real-time using a pattern-based interval matching algorithm with 60+ chord patterns.

By **K-Instruments** - [k-instruments.cloud/midi-chord-detector](https://k-instruments.cloud/midi-chord-detector/)

![MIDI Chord Detector UI](Docs/images/midi-chord-main-window.png)

**Key Features:**
- 60+ chord patterns (triads, 7ths, 9ths, 11ths, 13ths, altered dominants)
- Real-time detection with confidence scoring
- Slash chord notation for inversions
- Sustain pedal support
- Zero latency MIDI pass-through
- Optional built-in instrument: SoundFont (.sf2) and SFZ (.sfz, via sfizz) player with bundled Grand, Upright and Electric Pianos (incl. Salamander Grand and CP80/Wurlitzer/Pianet SFZ), plus your own .sf2/.sfz files
- MIDI file player with track selection, loop and DAW-tempo sync
- Detect from DAW MIDI, a MIDI device, a MIDI file, or all of them
- Musician-first UI: lead-sheet chord symbol, notes coloured by chord function (root / 3rd / 5th / 7th / extension) on note chips, grand staff and keyboard, a strip of recently played chords, and a "Listening to" bar with a live activity light per MIDI source

**Note:** This is a **VST3 Instrument** (not MIDI FX) for compatibility with Cubase AI/Elements and other DAWs.

## Features

- **60+ Chord Patterns** - Triads, 7ths, 9ths, 11ths, 13ths, altered dominants, add chords
- **Accurate Detection** - Pattern-based interval matching with weighted scoring
- **Inversion Support** - Intelligent slash chord notation (Auto/Always/Never modes)
- **Voicing Classification** - Close, open, drop-2, drop-3, rootless
- **Real-Time Safe** - No allocations in audio thread, zero latency
- **Sustain Pedal** - Respects CC64 for natural playing
- **MIDI Pass-Through** - Forwards MIDI to downstream instruments
- **Built-in Instrument (SoundFont + SFZ)** - Plays MIDI through SoundFont 2 (`.sf2`) files and SFZ instruments (`.sfz` + WAV/FLAC, played by the sfizz library with disk streaming). Ships with free libraries: YDP Grand, Upright Piano KW and FM Electric Piano (SF2, FreePats) plus Salamander Grand Piano and Greg Sullivan's CP80 / Wurlitzer EP200 / Pianet T (SFZ). Load your own `.sf2`/`.sfz` (button or drag & drop) and pick presets / instruments. Eight synthesized piano/EP sounds are included and act as fallback. Off by default; host-automatable; sounds are exposed as host programs
- **MIDI File Monitoring** - Load (or drag & drop) a `.mid` file, pick a track, play/loop it or follow the DAW transport; its notes go through the same chord detection
- **MIDI Sources** - Choose what drives detection (DAW / MIDI file / MIDI device / all) and filter by MIDI channel; optionally open a MIDI input device directly from the plugin
- **Standalone App** - The plugin also builds as a standalone application with audio/MIDI device settings

### Supported Chord Types

**Basic:** Major, Minor, Diminished, Augmented, Sus2, Sus4, Power5  
**7th Chords:** maj7, 7, m7, m(maj7), dim7, m7♭5, aug7, +maj7, 7sus4  
**6th Chords:** 6, m6, 6/9, m6/9  
**Extended:** maj9, 9, m9, maj11, 11, m11, maj13, 13, m13  
**Altered Dominants:** 7♭5, 7♯5, 7♭9, 7♯9, 7♯11, 7alt, 9♯11, 13♭9, etc.  
**Add Chords:** add9, m(add9), add11, add♯11  
**Special:** Quartal voicings

## How It Works

1. **MIDI Input** → Convert to pitch classes (0-11)
2. **Voicing Analysis** → Classify chord voicing type
3. **Root Testing** → Test all 12 possible roots
4. **Pattern Matching** → Score against 60+ chord patterns
5. **Confidence Calculation** → Multi-factor confidence scoring
6. **Output** → Display chord name with optional slash notation

**Algorithm Details:** See [Docs/Algorithm-Explanation.md](Docs/Algorithm-Explanation.md)

## Quick Start

1. **Load Plugin** - Add "MIDI Chord Detector" as a VST3 Instrument
2. **Route MIDI** - Connect MIDI output to a sound-generating instrument
3. **Play** - Chord names display in real-time as you play

### Getting MIDI in (Cubase)

A plugin can only read the MIDI its host sends to it - it cannot look inside other tracks. The **Listening to** bar shows a light per source that flashes whenever MIDI arrives, and **How to connect** in the plugin repeats these steps.

- **Play live:** record-enable the track that feeds MIDI Chord Detector. To hear your piano and see chords at once, record-enable both tracks - Cubase sends the keyboard to every record-enabled track.
- **Follow another track (e.g. a recorded piano part):**
  - Cubase Pro / Artist: on the piano's MIDI track, add a **MIDI Send** to MIDI Chord Detector.
  - Any Cubase: set the piano MIDI track's output to MIDI Chord Detector, then add a MIDI track with input *MIDI Chord Detector* and output your piano instrument (monitor on). Chord Detector passes MIDI through unchanged.
  - Routing an *instrument's* MIDI output does not work: most instruments (pianos, samplers) produce no MIDI output.
- **Without the DAW:** choose **Keyboard** and pick your MIDI device in **Sources**, or choose **MIDI file**.

**Tested with:** Cubase Pro 14, Cubase AI 13, Reaper 7  
**Should work with:** FL Studio, Reaper, Studio One, Ableton Live, Logic Pro (via bridging)

## Installation

**Installer (Windows, recommended):** download from [Releases](../../releases) and run one of:
- `MIDI_Chord_Detector_v<version>_Setup_Lite.exe` - small; ticks "Download piano sounds" by default (untick it for synthesized sounds only)
- `MIDI_Chord_Detector_v<version>_Setup_Full.exe` - piano sounds included, no internet needed

Both install the VST3 plugin, the standalone app and (optionally) the piano sounds, shared by both, in `C:\ProgramData\MidiChordDetector\SoundFonts`. Restart your DAW and rescan plugins.

**Zip (manual):**
1. Download from [Releases](../../releases)
2. Extract `MIDI Chord Detector.vst3` to `C:\Program Files\Common Files\VST3\`
3. Restart DAW and rescan plugins

Installers are built from a Release build with `.\build_installer.ps1` (needs [Inno Setup 6](https://jrsoftware.org/isinfo.php)); it also writes the sounds zip that the Lite installer downloads, which has to be attached to the matching GitHub release.

**From Source (Windows):**
```powershell
.\build.ps1
# Plugin will be in: build\MidiChordDetector_artefacts\Release\VST3\
```
`build.ps1` also fetches sfizz (SFZ player, into `Resources/sfizz`) and runs `setup_soundfonts.ps1`, which downloads the default SoundFonts (~210 MB) and SFZ libraries (~730 MB; skip with `setup_soundfonts.ps1 -SkipSfz`) into `soundfonts/`; CMake copies them into the VST3 bundle (`Contents/Resources/SoundFonts`). Without them the plugin still works and plays its synthesized fallback sounds. Extra `.sf2`/`.sfz` files can be put in `%APPDATA%\MidiChordDetector\SoundFonts` or loaded from the plugin UI.

**From Source (macOS / Linux):**
```bash
./setup.sh        # fetches JUCE + Bravura font (one time)
./build.sh        # configure + build + install VST3
# Plugin will be in: build/MidiChordDetector_artefacts/Release/VST3/
# and installed to:  ~/Library/Audio/Plug-Ins/VST3/   (macOS)
```
For a universal binary: `./build.sh --universal`.
See [Docs/Build-macOS.md](Docs/Build-macOS.md) for full details and troubleshooting.

**Requirements (Windows):** Windows 10/11, Visual Studio 2022+, CMake 3.15+
**Requirements (macOS):** macOS 11+, Xcode Command Line Tools, CMake 3.15+ (`brew install cmake`)

## Known Limitations

- **Ambiguous chords** - C6/Am7 share identical notes; algorithm uses scoring heuristics
- **Sus chord ambiguity** - Csus2 vs Gsus4 without context
- **Sparse voicings** - May misidentify incomplete voicings without harmonic context
- **Platform** - Windows and macOS supported; primarily tested with Cubase (Windows) and Ableton Live (macOS)
- **Detection settings** - Slash-chord mode and minimum note count are not yet exposed in the UI
- **Built-in instrument** - SF2: modulators other than the velocity defaults are ignored and SF3 (compressed) SoundFonts are not supported; SFZ: whatever sfizz 1.2.3 supports (most of SFZ v2); no pitch bend or half-pedaling for the synthesized sounds
- **Direct MIDI device input** - Some Windows MIDI drivers are single-client, so a device already used by the DAW may not open from the plugin

## Troubleshooting

**No MIDI detected:** Use as VST Instrument, not audio insert. Watch the lights in the **Listening to** bar - if **DAW track** never flashes, the DAW is not sending MIDI to the plugin (see [Getting MIDI in](#getting-midi-in-cubase) and **How to connect** in the plugin)  
**No chord shown:** Play 2+ notes simultaneously  
**Plugin missing:** Check VST3 folder path, rescan plugins. The vendor is listed as **K-Instruments** (was MusicProgrammings before v3.2)  
**Piano sounds missing:** Rerun the Lite installer with "Download piano sounds", or use the Full installer

## Documentation

- [Algorithm Explanation](Docs/Algorithm-Explanation.md) - How the detection works
- [Algorithm Implementation](Docs/Algorithm-Implementation.md) - Technical details for developers
- [Technical Design](Docs/Technical-Design.md) - Architecture and contribution guide

## Contributing

Contributions welcome! Areas for improvement:
- Additional chord patterns and voicings
- Scoring weight tuning
- macOS support
- User-configurable settings in UI

See [CONTRIBUTING.md](CONTRIBUTING.md) and [Technical Design](Docs/Technical-Design.md) for contribution guidelines.

## License

**[PolyForm Noncommercial License 1.0.0](LICENSE)**: source-available and free for non-commercial use.

| ✅ Allowed (free) | ❌ Not allowed |
|---|---|
| Personal use, hobby projects, private music making | Selling the plugin or any modified version |
| Study, education, teaching, research | Including it in a paid product, bundle, or service |
| Forking, modifying, and sharing non-commercial versions | Any other commercial use |
| Use by schools, charities, and public research organizations | |

For a commercial license, [open an issue](https://github.com/LongKelvin/midi-chord-detector-plugin/issues) to get in touch.

> **Note:** Versions up to and including **v3.1.0** were released under the MIT License, and those releases keep that license. The PolyForm Noncommercial License applies from the commit that introduced it onward.

Third-party components (JUCE, VST3 SDK, Bravura font) have their own licenses. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Credits

Built with [JUCE Framework](https://juce.com/)  
Author: Long Kelvin - [GitHub](https://github.com/LongKelvin) - [K-Instruments](https://k-instruments.cloud/midi-chord-detector/)

---

**Version:** 3.2.0 | **Platform:** Windows | macOS | **Last Updated:** November 2026
