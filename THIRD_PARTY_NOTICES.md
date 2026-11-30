# Third-Party Notices

MIDI Chord Detector's own source code is licensed under the [PolyForm Noncommercial License 1.0.0](LICENSE). It is built with, and distributed binaries include, the third-party components below. Each is governed by its own license, not by this project's license.

## JUCE

- **Website:** https://juce.com
- **Location in this repo:** `Resources/JUCE` (fetched, not vendored)
- **License used by this project:** the JUCE 8 End User Licence Agreement (**Starter** tier).

JUCE is dual-licensed under the [JUCE 8 EULA](https://juce.com/legal/juce-8-licence/) or AGPLv3 (see `Resources/JUCE/LICENSE.md`). This project uses JUCE under the JUCE 8 EULA (free Starter tier), **not** AGPLv3. That is what lets this project's own code be distributed under a non-commercial license. No registration is needed: per JUCE's license file, anyone who uses JUCE without choosing AGPLv3 agrees to the EULA. The Starter tier applies while the licensee's revenue stays under its limit.

**If you fork this project and distribute builds**, JUCE's terms apply to you directly. Use JUCE under the JUCE 8 EULA (Starter, if you qualify, or a paid tier). Using it under AGPLv3 instead won't work here, because AGPLv3 doesn't allow the non-commercial restriction of this project's license.

## VST3 SDK (Steinberg)

- **Website:** https://www.steinberg.net/developers/
- **Location:** bundled inside JUCE (`modules/juce_audio_processors_headless/format_types/VST3_SDK`)
- **License:** MIT License, Copyright (c) 2025 Steinberg Media Technologies GmbH. See `LICENSE.txt` in that directory.

VST is a registered trademark of Steinberg Media Technologies GmbH.

## Bravura music font

- **Website:** https://github.com/steinbergmedia/bravura
- **Location:** `fonts/Bravura.otf` (downloaded by `setup_fonts.ps1` / `build.sh`), embedded in the binary via JUCE BinaryData
- **License:** SIL Open Font License 1.1, https://openfontlicense.org

The font may be bundled and embedded in software, but it may not be sold on its own. The OFL copyright notice and license must accompany any distribution of the font.

## Space Grotesk (logo wordmark)

- **Website:** https://github.com/floriankarsten/space-grotesk
- **Location:** not shipped as a font. The "MIDI Chord Detector" wordmark in `branding/logo/` is set in Space Grotesk Medium and converted to outlines
- **License:** SIL Open Font License 1.1, https://openfontlicense.org

## Default SoundFonts (FreePats project)

- **Website:** https://freepats.zenvoid.org
- **Location:** `soundfonts/` (downloaded by `setup_soundfonts.ps1` / `build.sh`, not stored in git); copied into the VST3 bundle (`Contents/Resources/SoundFonts`) and next to the standalone executable

| File | Instrument | License |
|---|---|---|
| `GrandPiano-YDP.sf2` | YDP Grand Piano (2016-08-04) | [Creative Commons Attribution 3.0](https://creativecommons.org/licenses/by/3.0/) |
| `UprightPiano-KW.sf2` | Upright Piano KW (2022-02-21) | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) (public domain dedication) |
| `ElectricPiano-FM1.sf2` | FM Synthesized Piano #1 (2019-09-16) | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) (public domain dedication) |

**Attribution for YDP Grand Piano (CC BY 3.0):** samples from Zenph Studios via the OLPC sound sample library and Dr. Richard Boulanger @ cSounds.com; SoundFont and modifications produced by roberto@zenvoid.org for the FreePats project (https://freepats.zenvoid.org/Piano/acoustic-grand-piano.html). The SoundFont is redistributed unmodified.

FM Synthesized Piano #1 was recorded from the Hexter DX7 emulator (https://smbolton.com/hexter.html) by the FreePats project.

## Default SFZ libraries

- **Location:** `soundfonts/SalamanderGrandPiano/` and `soundfonts/GregSullivan-EPianos/` (downloaded by `setup_soundfonts.ps1` / `build.sh`, not stored in git); bundled like the SoundFonts above. Both are redistributed unmodified.

| Folder | Instrument | License |
|---|---|---|
| `SalamanderGrandPiano/` | Salamander Grand Piano V3 (2020-06-02), Yamaha C5, SFZ + FLAC — https://freepats.zenvoid.org/Piano/acoustic-grand-piano.html | [Creative Commons Attribution 3.0](https://creativecommons.org/licenses/by/3.0/) |
| `GregSullivan-EPianos/` | Greg Sullivan E-Pianos: Yamaha CP80, Wurlitzer EP200, Hohner Pianet T — https://github.com/sfzinstruments/GregSullivan.E-Pianos | [Creative Commons Attribution 3.0](https://creativecommons.org/licenses/by/3.0/) |

**Attribution:** Salamander Grand Piano by Alexander Holm. Greg Sullivan E-Pianos by Greg Sullivan (http://www.sullivang.net/), SFZ mapping by kinwie for the sfzinstruments project, used with the author's permission and request for attribution.

## sfizz (SFZ player library)

- **Website:** https://github.com/sfztools/sfizz (version 1.2.3)
- **Location:** `Resources/sfizz` (fetched by `build.ps1` / `build.sh`, not vendored); linked statically when present
- **License:** BSD 2-Clause, Copyright (c) 2021-2023 sfizz contributors

Libraries compiled in with sfizz (as listed in sfizz's README): Abseil (Apache 2.0), dr_libs (MIT No Attribution), atomic_queue (MIT), ghc::filesystem (BSD 3-Clause), hiir (WTFPL v2), KISS FFT (BSD 3-Clause), Surge tuning library (MIT), pugixml (MIT), cephes (BSD 3-Clause), cpuid (BSD 3-Clause), faust-libraries (STK-4.3 and a permissive LGPL variant with a linking exception), libaiff and WavPack (BSD-style). libsndfile (LGPL) is **not** used — the project builds sfizz with `SFIZZ_USE_SNDFILE=OFF`. Full license texts are in `Resources/sfizz` and its `external/` folders.
