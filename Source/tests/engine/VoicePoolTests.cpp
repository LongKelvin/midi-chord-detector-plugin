// Tests for Sound::VoicePool (allocation, key tracking, sustain, stealing)
// using a trivial deterministic voice.

#include "TestFramework.h"
#include "sound_engine/VoicePool.h"

#include <memory>
#include <vector>

namespace {

/** Outputs a constant 1.0 while sounding; after release it rings for 100 samples. */
class DummyVoice final : public Sound::Voice
{
public:
    float getLevel() const noexcept override { return level; }

    float level = 1.0f;
    int releaseRemaining = -1;

protected:
    void onStart (int, float velocity, int) noexcept override { level = velocity; releaseRemaining = -1; }
    void onRelease() noexcept override { releaseRemaining = 100; }
    bool renderVoice (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            l[i] += 1.0f;
            r[i] += 1.0f;
            if (releaseRemaining > 0 && --releaseRemaining == 0)
                return false;
        }
        return true;
    }
};

std::unique_ptr<Sound::VoicePool> makePool (int polyphony, int reserve)
{
    auto pool = std::make_unique<Sound::VoicePool>();
    std::vector<std::unique_ptr<Sound::Voice>> voices;
    for (int i = 0; i < polyphony + reserve; ++i)
        voices.push_back (std::make_unique<DummyVoice>());
    pool->setVoices (std::move (voices), polyphony);
    pool->prepare (48000.0, 512);
    return pool;
}

/** The non-fading active voice for (slot, note), or nullptr. */
const Sound::Voice* findVoice (const Sound::VoicePool& pool, int slot, int note)
{
    for (int i = 0; i < pool.getNumVoices(); ++i)
    {
        const auto* v = pool.getVoice (i);
        if (v->isActive() && ! v->isFading() && v->getSlot() == slot && v->getNote() == note)
            return v;
    }
    return nullptr;
}

int countFading (const Sound::VoicePool& pool)
{
    int n = 0;
    for (int i = 0; i < pool.getNumVoices(); ++i)
        if (pool.getVoice (i)->isFading())
            ++n;
    return n;
}

void renderSamples (Sound::VoicePool& pool, int numSamples)
{
    std::vector<float> l (static_cast<size_t> (numSamples)), r (static_cast<size_t> (numSamples));
    pool.render (l.data(), r.data(), numSamples);
}

} // namespace

TEST_CASE ("VoicePool: note-off releases only the matching key")
{
    auto pool = makePool (8, 2);
    pool->noteOn (0, 60, 0.8f, 0);
    pool->noteOn (0, 64, 0.8f, 0);
    CHECK_EQ (pool->getActiveVoiceCount(), 2);

    pool->noteOff (0, 60);
    const auto* v60 = findVoice (*pool, 0, 60);
    const auto* v64 = findVoice (*pool, 0, 64);
    REQUIRE (v60 != nullptr);
    REQUIRE (v64 != nullptr);
    CHECK (v60->isReleased());
    CHECK (! v60->isHeld());
    CHECK (v64->isHeld());
    CHECK (! v64->isReleased());

    renderSamples (*pool, 200);   // released voice finishes its 100-sample tail
    CHECK (findVoice (*pool, 0, 60) == nullptr);
    CHECK (findVoice (*pool, 0, 64) != nullptr);
    CHECK_EQ (pool->getActiveVoiceCount(), 1);
}

TEST_CASE ("VoicePool: sustain pedal holds and releases")
{
    auto pool = makePool (8, 2);
    pool->setSustain (0, true);
    pool->noteOn (0, 60, 0.8f, 0);
    pool->noteOff (0, 60);

    const auto* v = findVoice (*pool, 0, 60);
    REQUIRE (v != nullptr);
    CHECK (v->isSustained());
    CHECK (! v->isReleased());

    renderSamples (*pool, 1000);
    CHECK (findVoice (*pool, 0, 60) != nullptr);

    pool->setSustain (0, false);
    CHECK (v->isReleased());
    renderSamples (*pool, 200);
    CHECK_EQ (pool->getActiveVoiceCount(), 0);
}

TEST_CASE ("VoicePool: re-strike under pedal fades old voice, keeps new one")
{
    auto pool = makePool (8, 2);
    pool->setSustain (0, true);
    pool->noteOn (0, 60, 0.8f, 0);
    pool->noteOff (0, 60);
    pool->noteOn (0, 60, 0.9f, 0);

    CHECK_EQ (countFading (*pool), 1);
    const auto* fresh = findVoice (*pool, 0, 60);
    REQUIRE (fresh != nullptr);
    CHECK (fresh->isHeld());

    pool->noteOff (0, 60);
    CHECK (fresh->isSustained());

    renderSamples (*pool, 48000 / 10);   // > 30 ms re-strike fade
    CHECK_EQ (countFading (*pool), 0);
    CHECK_EQ (pool->getActiveVoiceCount(), 1);

    pool->setSustain (0, false);
    CHECK (fresh->isReleased());
}

TEST_CASE ("VoicePool: slots are isolated (channel / source)")
{
    auto pool = makePool (8, 2);
    const int hostCh1 = 0, hostCh2 = 1, fileCh1 = 16;
    pool->noteOn (hostCh1, 60, 0.8f, 0);
    pool->noteOn (hostCh2, 60, 0.8f, 0);
    pool->noteOn (fileCh1, 60, 0.8f, 0);
    CHECK_EQ (pool->getActiveVoiceCount(), 3);
    CHECK_EQ (countFading (*pool), 0);   // same note on other slots is not a re-strike

    pool->noteOff (hostCh2, 60);
    CHECK (findVoice (*pool, hostCh1, 60)->isHeld());
    CHECK (findVoice (*pool, hostCh2, 60)->isReleased());
    CHECK (findVoice (*pool, fileCh1, 60)->isHeld());

    pool->setSustain (hostCh1, true);
    pool->noteOff (fileCh1, 60);
    CHECK (findVoice (*pool, fileCh1, 60)->isReleased());   // pedal on another slot does not hold it
    pool->noteOff (hostCh1, 60);
    CHECK (findVoice (*pool, hostCh1, 60)->isSustained());
}

TEST_CASE ("VoicePool: polyphony limit steals without exceeding the pool")
{
    const int poly = 4, reserve = 2;
    auto pool = makePool (poly, reserve);

    for (int i = 0; i < 20; ++i)
    {
        pool->noteOn (0, 40 + i, 0.5f + 0.02f * static_cast<float> (i), 0);
        CHECK (pool->getActiveVoiceCount() <= poly + reserve);

        int nonFading = 0;
        for (int v = 0; v < pool->getNumVoices(); ++v)
            if (pool->getVoice (v)->isActive() && ! pool->getVoice (v)->isFading())
                ++nonFading;
        CHECK (nonFading <= poly);
        CHECK (findVoice (*pool, 0, 40 + i) != nullptr);   // newest note always plays

        renderSamples (*pool, 16);
    }

    // The most recent `poly` notes survive once fades complete.
    renderSamples (*pool, 48000 / 10);
    CHECK_EQ (pool->getActiveVoiceCount(), poly);
    for (int i = 16; i < 20; ++i)
        CHECK (findVoice (*pool, 0, 40 + i) != nullptr);
}

TEST_CASE ("VoicePool: stealing prefers released voices over held ones")
{
    auto pool = makePool (3, 1);
    pool->noteOn (0, 60, 0.9f, 0);
    pool->noteOn (0, 62, 0.9f, 0);
    pool->noteOn (0, 64, 0.9f, 0);
    pool->noteOff (0, 62);           // released, still ringing
    pool->noteOn (0, 65, 0.9f, 0);   // over the limit

    CHECK (findVoice (*pool, 0, 60) != nullptr);
    CHECK (findVoice (*pool, 0, 64) != nullptr);
    CHECK (findVoice (*pool, 0, 65) != nullptr);
    CHECK (findVoice (*pool, 0, 62) == nullptr);   // victim is fading
}

TEST_CASE ("VoicePool: allNotesOff / allSoundOff / killAll")
{
    auto pool = makePool (8, 2);
    pool->setSustain (0, true);
    pool->noteOn (0, 60, 0.8f, 0);
    pool->noteOn (0, 62, 0.8f, 0);
    pool->noteOn (1, 64, 0.8f, 0);

    pool->allNotesOff (0);
    CHECK (! pool->isSustainDown (0));
    CHECK (findVoice (*pool, 0, 60)->isReleased());
    CHECK (findVoice (*pool, 0, 62)->isReleased());
    CHECK (findVoice (*pool, 1, 64)->isHeld());

    pool->allSoundOff (1);
    CHECK_EQ (countFading (*pool), 1);
    renderSamples (*pool, 48000 / 10);
    CHECK_EQ (pool->getActiveVoiceCount(), 0);

    pool->noteOn (2, 70, 0.8f, 0);
    pool->killAll();
    CHECK_EQ (pool->getActiveVoiceCount(), 0);
}

TEST_CASE ("VoicePool: invalid slots are ignored")
{
    auto pool = makePool (4, 1);
    pool->noteOn (-1, 60, 0.8f, 0);
    pool->noteOn (Sound::VoicePool::kMaxSlots, 60, 0.8f, 0);
    pool->setSustain (999, true);
    CHECK_EQ (pool->getActiveVoiceCount(), 0);
}
