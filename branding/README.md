# MIDI Chord Detector — Logo & Brand Kit

![MIDI Chord Detector](png/lockup-horizontal-color-light-bg.png)

## The mark: Triad Dial

The symbol is the 12-tone pitch circle (the ring) with a C major triad drawn on it. The triangle's corners sit
exactly on pitch classes C (0), E (4) and G (7). The nine notches mark the pitch classes *outside* the chord, so
the three chord tones land on unbroken segments. The shape **is** the chord; that's the whole idea.

Construction (256-unit grid, centre 128/128):

| Part | Geometry |
|---|---|
| Ring | outer radius 114, inner radius 92; 9 parallel-edged notches, 9 units wide |
| Triad | triangle through pitch classes 0/4/7 at radius 76, corner radius 7 |
| Small cut (≤ 32 px) | no notches, ring 114/88, triad at radius 80, corner radius 8 |

The wordmark is set in **Space Grotesk Medium** (SIL Open Font License), converted to outlines, with slightly tight
tracking. Cap height = 30 % of the symbol height in the horizontal lockup; the gap between symbol and name = 25 %.

## Colour

Taken from the plugin UI (`Source/ui/Theme.h`), so the logo and the product look like one thing.

| Name | HEX | RGB | Use |
|---|---|---|---|
| Graphite | `#17161B` | 23 22 27 | App-icon tile, ring and text on light backgrounds |
| Paper | `#ECE6DA` | 236 230 218 | Ring and text on dark backgrounds |
| Brass | `#E0A84A` | 224 168 74 | Triad on dark backgrounds |
| Deep Brass | `#A06C16` | 160 108 22 | Triad on light backgrounds (≥ 3:1 on white) |

One-colour black and white versions are always allowed. Don't recolour the ring brass or the triad paper.

## Files

| Folder | Contents |
|---|---|
| `logo/` | SVG masters: `symbol-*`, `symbol-small-*` (16–32 px cut), `lockup-horizontal-*`, `lockup-stacked-*`, `wordmark-black`, `app-icon*` tiles. `*-color-dark-bg` / `*-color-light-bg` / `*-black` / `*-white` variants |
| `png/` | Ready-to-use PNGs of the lockups and symbol (README, web, docs) |
| `icons/` | App-icon PNG ladders 16–1024 px (≤ 32 px uses the small cut). `MidiChordDetector.ico` / `.icns` (graphite tile, the plugin and its standalone app). `MidiChordDetectorDebug.ico` / `.icns` (paper tile, the MIDI-monitor debug app) |
| `web/` | favicon.ico/.svg, 16/32/48 PNGs, apple-touch-icon, 192/512 + maskable icons, `site.webmanifest`, `head-snippet.html` |
| `board/` | Presentation board (`presentation.html`, slide PNGs) with mockups |

### Where the build uses them

- `CMakeLists.txt`: `ICON_BIG`/`ICON_SMALL` on the plugin target and the light-tile pair on
  `MidiChordDetectorStandalone`. From these JUCE generates the standalone `.exe`/`.app` icons and, on Windows,
  the VST3 bundle's `Plugin.ico` + `desktop.ini` (Explorer folder icon).
- `BinaryData`: `logo/symbol-color-dark-bg.svg` is drawn in the editor header next to the title.
- `installer/MidiChordDetector.iss`: `SetupIconFile`. The installed `.vst3` folder also gets the *system*
  attribute, which Explorer needs to show the bundle icon.

## Usage rules

- **Clear space:** keep at least the ring thickness × 2 (≈ 17 % of the symbol height) free on every side.
- **Minimum size:** symbol 16 px (use the `symbol-small-*` / `app-icon-small` cut at 16–32 px); horizontal
  lockup 120 px wide; stacked lockup 64 px wide.
- **Backgrounds:** colour versions on Graphite/dark or Paper/white/light only; on photos or busy backgrounds use
  the one-colour white or black version, or the app-icon tile.
- **Don't:** rotate the dial (the triad's orientation is the C-major chord); redraw the triangle as equilateral;
  fill the notches; add gradients, shadows or outlines; set the name in another typeface; stretch or skew.
- **Chord variants** (optional, for UI/marketing only): other chords may be drawn on the same dial with the same
  rules (e.g. A minor = pitch classes 9/0/4), but the logo itself is always C major.

Trademark clearance has not been checked. Run a professional search before registering the mark.
