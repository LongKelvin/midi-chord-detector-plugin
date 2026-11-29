# Contributing

Thanks for your interest in improving MIDI Chord Detector! Bug reports, chord patterns, scoring improvements, docs, and platform fixes are all welcome.

## License of contributions

This project is licensed under the [PolyForm Noncommercial License 1.0.0](LICENSE).

By submitting a contribution (pull request, patch, or any other code or documentation), you agree that:

1. Your contribution is your own original work, or you have the right to submit it.
2. Your contribution is licensed under the same terms as the project (PolyForm Noncommercial 1.0.0).
3. You grant the project maintainer (Long Kelvin) a perpetual, worldwide, royalty-free, irrevocable license to use, modify, sublicense, and distribute your contribution as part of this project, **including under separate commercial license terms**. This keeps the project able to offer commercial licenses without having to track down every contributor.

If you don't agree with point 3, say so in your pull request before it's merged.

## How to contribute

1. Fork the repository and create a feature branch (see [Docs/Git-Workflow.md](Docs/Git-Workflow.md)).
2. For chord-detection changes, work in `Source/chord_detection/detector/` and add test cases to `Source/tests/chord_tests.json` (bulk cases) or `Source/tests/ChordDetectionTests.cpp` (edge cases).
3. Run the test suite: `.\run_tests.ps1` on Windows.
4. Make sure the plugin still builds: `.\build.ps1` on Windows, `./build.sh` on macOS/Linux.
5. Open a pull request describing what changed and why.

See [Docs/Technical-Design.md](Docs/Technical-Design.md) for architecture details and coding conventions, including the real-time safety rules for audio-thread code.
