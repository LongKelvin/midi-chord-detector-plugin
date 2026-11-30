#include "VoicePool.h"

namespace Sound {

void VoicePool::setVoices (std::vector<std::unique_ptr<Voice>> voices, int polyphony)
{
    voices_ = std::move (voices);
    polyphony_ = std::max (1, std::min (polyphony, static_cast<int> (voices_.size())));
    sustain_.fill (false);
}

void VoicePool::prepare (double sampleRate, int maxBlockSize)
{
    for (auto& v : voices_)
        v->prepare (sampleRate, maxBlockSize);
    sustain_.fill (false);
}

void VoicePool::noteOn (int slot, int note, float velocity, int presetIndex) noexcept
{
    if (! validSlot (slot) || voices_.empty())
        return;

    // Re-strike: fade any voice still sounding this key.
    for (auto& v : voices_)
        if (v->isActive() && ! v->isFading() && v->getSlot() == slot && v->getNote() == note)
            v->fadeOut (kRestrikeFadeSeconds);

    // Polyphony limit: make room with a short fade, the new note uses a reserve voice.
    if (countSoundingNonFading() >= polyphony_)
        if (Voice* victim = chooseVictim (false))
            victim->fadeOut (kStealFadeSeconds);

    Voice* voice = findFreeVoice();
    if (voice == nullptr)
    {
        voice = chooseVictim (true);   // last resort: hard cut
        if (voice == nullptr)
            return;
        voice->kill();
    }

    voice->start (slot, note, velocity, presetIndex, ++ageCounter_);
}

void VoicePool::noteOff (int slot, int note) noexcept
{
    if (! validSlot (slot))
        return;

    const bool pedal = sustain_[static_cast<size_t> (slot)];
    for (auto& v : voices_)
    {
        if (v->isHeld() && v->getSlot() == slot && v->getNote() == note)
        {
            if (pedal)
                v->setSustained();
            else
                v->release();
        }
    }
}

void VoicePool::setSustain (int slot, bool down) noexcept
{
    if (! validSlot (slot))
        return;

    auto& state = sustain_[static_cast<size_t> (slot)];
    if (state == down)
        return;
    state = down;

    if (! down)
        for (auto& v : voices_)
            if (v->isSustained() && v->getSlot() == slot)
                v->release();
}

bool VoicePool::isSustainDown (int slot) const noexcept
{
    return validSlot (slot) && sustain_[static_cast<size_t> (slot)];
}

void VoicePool::allNotesOff (int slot) noexcept
{
    if (! validSlot (slot))
        return;
    sustain_[static_cast<size_t> (slot)] = false;
    for (auto& v : voices_)
        if (v->isActive() && v->getSlot() == slot)
            v->release();
}

void VoicePool::releaseAll() noexcept
{
    sustain_.fill (false);
    for (auto& v : voices_)
        if (v->isActive())
            v->release();
}

void VoicePool::allSoundOff (int slot) noexcept
{
    if (! validSlot (slot))
        return;
    sustain_[static_cast<size_t> (slot)] = false;
    for (auto& v : voices_)
        if (v->isActive() && v->getSlot() == slot)
            v->fadeOut (kStealFadeSeconds);
}

void VoicePool::fadeAll() noexcept
{
    sustain_.fill (false);
    for (auto& v : voices_)
        if (v->isActive())
            v->fadeOut (kStealFadeSeconds);
}

void VoicePool::killVoices() noexcept
{
    for (auto& v : voices_)
        v->kill();
}

void VoicePool::killAll() noexcept
{
    sustain_.fill (false);
    for (auto& v : voices_)
        v->kill();
}

void VoicePool::render (float* left, float* right, int numSamples) noexcept
{
    for (auto& v : voices_)
        if (v->isActive())
            v->render (left, right, numSamples);
}

int VoicePool::getActiveVoiceCount() const noexcept
{
    int n = 0;
    for (const auto& v : voices_)
        if (v->isActive())
            ++n;
    return n;
}

Voice* VoicePool::findFreeVoice() noexcept
{
    for (auto& v : voices_)
        if (! v->isActive())
            return v.get();
    return nullptr;
}

int VoicePool::countSoundingNonFading() const noexcept
{
    int n = 0;
    for (const auto& v : voices_)
        if (v->isActive() && ! v->isFading())
            ++n;
    return n;
}

Voice* VoicePool::chooseVictim (bool includeFading) noexcept
{
    // Priority classes: 0 = fading (only if includeFading), 1 = released,
    // 2 = sustained, 3 = held. Within 0..2 pick the quietest, within 3 the oldest.
    Voice* best = nullptr;
    int bestClass = 4;
    float bestLevel = 0.0f;
    uint64_t bestAge = 0;

    for (auto& vp : voices_)
    {
        Voice* v = vp.get();
        if (! v->isActive())
            continue;

        int cls;
        if (v->isFading())
        {
            if (! includeFading)
                continue;
            cls = 0;
        }
        else if (v->isHeld())       cls = 3;
        else if (v->isSustained())  cls = 2;
        else                        cls = 1;

        const float level = v->getLevel();
        bool better = false;
        if (cls < bestClass)
            better = true;
        else if (cls == bestClass)
            better = (cls == 3) ? (v->getAge() < bestAge) : (level < bestLevel);

        if (better)
        {
            best = v;
            bestClass = cls;
            bestLevel = level;
            bestAge = v->getAge();
        }
    }
    return best;
}

} // namespace Sound
