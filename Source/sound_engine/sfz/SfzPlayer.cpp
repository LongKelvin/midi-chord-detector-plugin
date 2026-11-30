#include "SfzPlayer.h"
#include <algorithm>
#include <thread>

#if MCD_HAS_SFIZZ
 #include <sfizz.hpp>
 #include <filesystem>
 #include <fstream>
#endif

namespace sfz {
#if ! MCD_HAS_SFIZZ
class Sfizz {};   // placeholder so unique_ptr<Sfizz> has a complete type
#endif
}

namespace Sound {

SfzPlayer::SfzPlayer()
{
#if MCD_HAS_SFIZZ
    synth_ = std::make_unique<sfz::Sfizz>();
    synth_->setNumVoices (kNumVoices);
#endif
}

SfzPlayer::~SfzPlayer() = default;

bool SfzPlayer::isSupported() noexcept
{
#if MCD_HAS_SFIZZ
    return true;
#else
    return false;
#endif
}

void SfzPlayer::lock() noexcept
{
    while (! tryLock())
        std::this_thread::yield();
}

void SfzPlayer::prepare (double sampleRate, int maxBlockSize)
{
    lock();
    maxBlockSize_ = std::max (1, maxBlockSize);
    scratchL_.assign (static_cast<size_t> (maxBlockSize_), 0.0f);
    scratchR_.assign (static_cast<size_t> (maxBlockSize_), 0.0f);
#if MCD_HAS_SFIZZ
    synth_->setSamplesPerBlock (maxBlockSize_);
    synth_->setSampleRate (static_cast<float> (sampleRate));
    synth_->setVolume (kOutputTrimDb);
#else
    (void) sampleRate;
#endif
    unlock();
}

bool SfzPlayer::load (const std::string& utf8Path, std::string& error)
{
#if MCD_HAS_SFIZZ
    {
        std::ifstream probe (std::filesystem::u8path (utf8Path));
        if (! probe.good())
        {
            error = "SFZ file not found: " + utf8Path;
            return false;
        }
    }

    loaded_.store (false, std::memory_order_release);
    lock();
    const bool ok = synth_->loadSfzFile (utf8Path) && synth_->getNumRegions() > 0;
    numRegions_.store (ok ? synth_->getNumRegions() : 0, std::memory_order_release);
    if (ok)
        loadedPath_ = utf8Path;
    else
    {
        synth_->loadSfzString ("", "");
        loadedPath_.clear();
    }
    unlock();

    if (! ok)
    {
        error = "Could not load SFZ (no playable regions or unreadable file): " + utf8Path;
        return false;
    }
    loaded_.store (true, std::memory_order_release);
    return true;
#else
    (void) utf8Path;
    error = "SFZ support is not available in this build (configured without sfizz).";
    return false;
#endif
}

void SfzPlayer::unload()
{
    loaded_.store (false, std::memory_order_release);
#if MCD_HAS_SFIZZ
    lock();
    synth_->loadSfzString ("", "");
    unlock();
#endif
    numRegions_.store (0, std::memory_order_release);
    loadedPath_.clear();
}

bool SfzPlayer::beginBlock() noexcept
{
#if MCD_HAS_SFIZZ
    return tryLock();
#else
    return false;
#endif
}

void SfzPlayer::endBlock() noexcept
{
    unlock();
}

void SfzPlayer::noteOn (int note, float velocity01) noexcept
{
#if MCD_HAS_SFIZZ
    synth_->hdNoteOn (0, note, std::clamp (velocity01, 0.0f, 1.0f));
#else
    (void) note; (void) velocity01;
#endif
}

void SfzPlayer::noteOff (int note) noexcept
{
#if MCD_HAS_SFIZZ
    synth_->noteOff (0, note, 0);
#else
    (void) note;
#endif
}

void SfzPlayer::controller (int cc, int value) noexcept
{
#if MCD_HAS_SFIZZ
    synth_->cc (0, cc, value);
#else
    (void) cc; (void) value;
#endif
}

void SfzPlayer::allSoundOff() noexcept
{
#if MCD_HAS_SFIZZ
    synth_->allSoundOff();
#endif
}

void SfzPlayer::setFreeWheeling (bool offline) noexcept
{
#if MCD_HAS_SFIZZ
    if (offline == freeWheeling_)
        return;
    freeWheeling_ = offline;
    if (offline)
        synth_->enableFreeWheeling();    // offline bounce: load streamed sample data synchronously
    else
        synth_->disableFreeWheeling();
#else
    (void) offline;
#endif
}

void SfzPlayer::render (float* left, float* right, int numSamples) noexcept
{
#if MCD_HAS_SFIZZ
    if (maxBlockSize_ <= 0)
        return;
    int done = 0;
    while (done < numSamples)
    {
        const int n = std::min (numSamples - done, maxBlockSize_);
        float* buffers[2] = { scratchL_.data(), scratchR_.data() };
        synth_->renderBlock (buffers, static_cast<size_t> (n), 1);
        for (int i = 0; i < n; ++i)
        {
            left[done + i]  += scratchL_[static_cast<size_t> (i)];
            right[done + i] += scratchR_[static_cast<size_t> (i)];
        }
        done += n;
    }
#else
    (void) left; (void) right; (void) numSamples;
#endif
}

int SfzPlayer::getActiveVoiceCount() const noexcept
{
#if MCD_HAS_SFIZZ
    return synth_->getNumActiveVoices();
#else
    return 0;
#endif
}

} // namespace Sound
