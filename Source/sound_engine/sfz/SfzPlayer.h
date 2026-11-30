#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace sfz { class Sfizz; }

namespace Sound {

/**
 * SfzPlayer — one SFZ instrument (.sfz + WAV/FLAC samples) played by the
 * sfizz library (https://github.com/sfztools/sfizz, BSD-2-Clause).
 *
 * sfizz streams samples from disk (only the start of each sample is kept in
 * memory), so large libraries such as Salamander Grand Piano work.
 *
 * Built only when the project is configured with sfizz (MCD_HAS_SFIZZ=1);
 * otherwise isSupported() is false and load() fails with an explanatory error.
 *
 * Threading. sfizz's control calls (load, sample-rate change) must never run
 * concurrently with its real-time calls, and this version of sfizz does not
 * guard that itself. SfzPlayer therefore uses a tiny spin lock:
 *  - control side (loader / message thread): prepare(), load(), unload()
 *    take the lock and may block (load can take seconds);
 *  - audio thread: beginBlock() only *tries* the lock. While a load is in
 *    progress it returns false and the player is silent for that block (the
 *    engine routes new notes to a fallback sound) — the audio thread never waits.
 * Control-side calls must be serialized by the caller (one loader thread).
 */
class SfzPlayer
{
public:
    SfzPlayer();
    ~SfzPlayer();

    SfzPlayer (const SfzPlayer&) = delete;
    SfzPlayer& operator= (const SfzPlayer&) = delete;

    static bool isSupported() noexcept;

    // ------------------------------------------------------------- control side (blocking)
    void prepare (double sampleRate, int maxBlockSize);
    /** Loads an .sfz file (UTF-8 path). Returns false and sets `error` on failure. */
    bool load (const std::string& utf8Path, std::string& error);
    void unload();

    // ------------------------------------------------------------------------ any thread
    /** True when an instrument with at least one region is loaded and no load is running. */
    bool isLoaded() const noexcept { return loaded_.load (std::memory_order_acquire); }
    const std::string& getLoadedPath() const noexcept { return loadedPath_; }   ///< control side only
    int getNumRegions() const noexcept { return numRegions_.load (std::memory_order_acquire); }

    // ------------------------------------------------------------------------ audio thread
    /** Try to lock for this block. Every call returning true must be paired with endBlock(). */
    bool beginBlock() noexcept;
    void endBlock() noexcept;

    // The following are only valid between a successful beginBlock() and endBlock().
    void noteOn (int note, float velocity01) noexcept;
    void noteOff (int note) noexcept;
    void controller (int cc, int value) noexcept;
    void allSoundOff() noexcept;
    void setFreeWheeling (bool offline) noexcept;
    /** Adds the player's output to left/right. numSamples <= maxBlockSize. */
    void render (float* left, float* right, int numSamples) noexcept;
    int  getActiveVoiceCount() const noexcept;

    /** Output trim applied by sfizz (dB), calibrated so typical piano libraries sit near the other sounds. */
    static constexpr float kOutputTrimDb = -6.0f;
    static constexpr int   kNumVoices = 96;

private:
    void lock() noexcept;
    void unlock() noexcept { busy_.store (false, std::memory_order_release); }
    bool tryLock() noexcept { return ! busy_.exchange (true, std::memory_order_acquire); }

    std::unique_ptr<sfz::Sfizz> synth_;
    std::vector<float> scratchL_, scratchR_;
    int maxBlockSize_ = 0;
    bool freeWheeling_ = false;
    std::string loadedPath_;

    std::atomic<bool> busy_   { false };
    std::atomic<bool> loaded_ { false };
    std::atomic<int>  numRegions_ { 0 };
};

} // namespace Sound
