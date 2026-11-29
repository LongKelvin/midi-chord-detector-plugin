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
