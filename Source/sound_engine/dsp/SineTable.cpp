#include "SineTable.h"
#include "DspUtils.h"

namespace Sound::dsp {

float gSineTable[kSineTableSize + 2] = {};

namespace {
struct SineTableInitialiser
{
    SineTableInitialiser() noexcept
    {
        for (int i = 0; i < kSineTableSize + 2; ++i)
            gSineTable[i] = static_cast<float> (std::sin (kTwoPi * i / kSineTableSize));
    }
};

const SineTableInitialiser initialiser;
} // namespace

} // namespace Sound::dsp
