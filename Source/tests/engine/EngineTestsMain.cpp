// Entry point for the JUCE-free EngineTests executable (MIDI pipeline,
// MIDI file player, chord analyzer, sound engine). Test cases self-register
// via TEST_CASE in the other .cpp files of this directory.
//
// Usage: EngineTests [substring-filter]

#include "TestFramework.h"

int main (int argc, char* argv[])
{
    return TestFramework::runAll (argc > 1 ? argv[1] : nullptr, "ENGINE TEST SUITE (MIDI pipeline + sound)");
}
