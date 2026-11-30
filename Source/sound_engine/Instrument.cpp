#include "Instrument.h"
#include <algorithm>

namespace Sound {

void Instrument::prepare (double sampleRate, int maxBlockSize)
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    const int blockSize = std::max (1, maxBlockSize);

    if (! voicesCreated_)
    {
        std::vector<std::unique_ptr<Voice>> voices;
        voices.reserve (static_cast<size_t> (polyphony_ + reserve_));
        for (int i = 0; i < polyphony_ + reserve_; ++i)
            voices.push_back (createVoice());
        pool_.setVoices (std::move (voices), polyphony_);
        voicesCreated_ = true;
    }

    busL_.assign (static_cast<size_t> (blockSize), 0.0f);
    busR_.assign (static_cast<size_t> (blockSize), 0.0f);

    pool_.prepare (sampleRate_, blockSize);
    onPrepare (sampleRate_, blockSize);
    onReset();
}

void Instrument::setPreset (int index) noexcept
{
    const int n = getNumPresets();
    preset_ = n > 0 ? std::clamp (index, 0, n - 1) : 0;
}

void Instrument::reset() noexcept
{
    pool_.killAll();
    onReset();
}

void Instrument::render (float* left, float* right, int numSamples) noexcept
{
    if (! pool_.hasActiveVoices() || busL_.empty())
        return;

    const int busSize = static_cast<int> (busL_.size());
    int done = 0;
    while (done < numSamples)
    {
        const int n = std::min (busSize, numSamples - done);
        std::fill (busL_.begin(), busL_.begin() + n, 0.0f);
        std::fill (busR_.begin(), busR_.begin() + n, 0.0f);

        pool_.render (busL_.data(), busR_.data(), n);
        postProcess (busL_.data(), busR_.data(), n);

        for (int i = 0; i < n; ++i)
        {
            left[done + i]  += busL_[static_cast<size_t> (i)];
            right[done + i] += busR_[static_cast<size_t> (i)];
        }
        done += n;
    }
}

} // namespace Sound
