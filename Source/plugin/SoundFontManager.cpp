#include "SoundFontManager.h"
#include <map>

namespace {

const char* const kBundledFiles[] = { "GrandPiano-YDP.sf2", "UprightPiano-KW.sf2", "ElectricPiano-FM1.sf2" };

std::mutex& cacheMutex()
{
    static std::mutex m;
    return m;
}

std::map<juce::String, std::weak_ptr<const Sound::SoundFont>>& cache()
{
    static std::map<juce::String, std::weak_ptr<const Sound::SoundFont>> c;
    return c;
}

} // namespace

//==============================================================================
SoundFontManager::SoundFontManager (Sound::SoundEngine& engine)
    : engine_ (engine)
{
}

SoundFontManager::~SoundFontManager()
{
    // Wait for an in-flight load (parsing cannot be interrupted); its result is discarded.
    loader_.removeAllJobs (true, -1);
}

//==============================================================================
juce::String SoundFontManager::getBundledFileName (int slot)
{
    return juce::isPositiveAndBelow (slot, kCustomSlot) ? juce::String (kBundledFiles[slot]) : juce::String();
}

juce::Array<juce::File> SoundFontManager::getSearchDirectories()
{
    juce::Array<juce::File> dirs;

    // 1. Inside the bundle that contains this binary: <bundle>/Contents/Resources/SoundFonts
    //    (VST3 on all platforms, macOS .app). currentExecutableFile is the plug-in module when hosted.
    const auto module = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    for (auto dir = module.getParentDirectory(); dir.exists() && ! dir.isRoot(); dir = dir.getParentDirectory())
    {
        if (dir.getFileName() == "Contents")
        {
            dirs.add (dir.getChildFile ("Resources").getChildFile ("SoundFonts"));
            break;
        }
    }

    // 2. Next to the binary (Windows/Linux standalone)
    dirs.add (module.getParentDirectory().getChildFile ("SoundFonts"));

    // 3. Per-user data folder
   #if JUCE_MAC
    dirs.add (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                  .getChildFile ("Application Support/MidiChordDetector/SoundFonts"));
   #else
    dirs.add (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                  .getChildFile ("MidiChordDetector").getChildFile ("SoundFonts"));
   #endif

   #ifdef MCD_DEV_SOUNDFONT_DIR
    // 4. Development/test builds: the repository's soundfonts/ folder
    dirs.add (juce::File (MCD_DEV_SOUNDFONT_DIR));
   #endif

    return dirs;
}

juce::File SoundFontManager::findBundledSoundFont (int slot)
{
    const auto name = getBundledFileName (slot);
    if (name.isEmpty())
        return {};

    for (const auto& dir : getSearchDirectories())
    {
        const auto f = dir.getChildFile (name);
        if (f.existsAsFile())
            return f;
    }
    return {};
}

std::shared_ptr<const Sound::SoundFont> SoundFontManager::loadShared (const juce::File& file, juce::String& error)
{
    const auto key = file.getFullPathName();
    std::lock_guard<std::mutex> lock (cacheMutex());

    if (auto existing = cache()[key].lock())
        return existing;

    std::string err;
    std::shared_ptr<const Sound::SoundFont> font (Sound::SoundFont::loadFromFile (key.toStdString(), err).release());
    if (font == nullptr)
    {
        error = err.empty() ? juce::String ("Could not load ") + file.getFileName() : juce::String (err);
        return nullptr;
    }

    cache()[key] = font;
    return font;
}

//==============================================================================
void SoundFontManager::startLoad (int slot, const juce::File& file)
{
    auto& s = slots_[static_cast<size_t> (slot)];
    const int generation = ++s.generation;
    s.info.state = SlotState::Loading;
    s.info.file = file;
    s.info.error.clear();

    loader_.addJob ([this, slot, generation, file] {
        LoadResult r;
        r.slot = slot;
        r.generation = generation;
        r.font = loadShared (file, r.error);

        std::lock_guard<std::mutex> lock (resultsMutex_);
        results_.push_back (std::move (r));
    });
}

void SoundFontManager::applyResults()
{
    std::vector<LoadResult> done;
    {
        std::lock_guard<std::mutex> lock (resultsMutex_);
        done.swap (results_);
    }

    for (auto& r : done)
    {
        auto& s = slots_[static_cast<size_t> (r.slot)];
        if (r.generation != s.generation)
            continue;   // superseded (e.g. a different custom file was chosen meanwhile)

        if (r.font == nullptr)
        {
            s.info.state = SlotState::Failed;
            s.info.error = r.error;
            continue;
        }

        s.font = r.font;
        s.info.state = SlotState::Ready;
        s.info.fontName = r.font->getName().empty() ? s.info.file.getFileNameWithoutExtension()
                                                    : juce::String (r.font->getName());
        s.info.memoryBytes = r.font->getMemoryBytes();
        s.info.presetNames.clear();
        for (int p = 0; p < r.font->getNumPresets(); ++p)
            s.info.presetNames.add (juce::String (r.font->getPresetName (p)));

        engine_.setSoundFont (r.slot, s.font);
    }
}

void SoundFontManager::unload (int slot)
{
    auto& s = slots_[static_cast<size_t> (slot)];
    ++s.generation;
    if (s.font != nullptr)
        engine_.setSoundFont (slot, nullptr);
    s.font.reset();
    s.info.state = SlotState::Empty;
    s.info.presetNames.clear();
    s.info.memoryBytes = 0;
}

void SoundFontManager::update (int selectedSlot)
{
    applyResults();

    const double now = juce::Time::getMillisecondCounterHiRes();

    if (juce::isPositiveAndBelow (selectedSlot, kNumSlots))
    {
        auto& s = slots_[static_cast<size_t> (selectedSlot)];
        s.lastSelectedMs = now;

        if (s.info.state == SlotState::Empty)
        {
            const auto file = selectedSlot == kCustomSlot ? customFile_ : findBundledSoundFont (selectedSlot);

            if (file.existsAsFile())
                startLoad (selectedSlot, file);
            else if (selectedSlot != kCustomSlot || customFile_ != juce::File())
            {
                s.info.state = SlotState::Missing;
                s.info.file = file;
                s.info.error = selectedSlot == kCustomSlot
                    ? "SoundFont not found: " + customFile_.getFullPathName()
                    : getBundledFileName (selectedSlot) + " not found - run setup_soundfonts.ps1 (or build.sh) and rebuild";
            }
        }
    }

    // Free memory held by slots nobody has used for a while.
    for (int i = 0; i < kNumSlots; ++i)
    {
        auto& s = slots_[static_cast<size_t> (i)];
        if (i != selectedSlot && s.info.state == SlotState::Ready
            && now - s.lastSelectedMs > kIdleUnloadSeconds * 1000.0)
            unload (i);
    }

    engine_.collectGarbage();
}

void SoundFontManager::setCustomFile (const juce::File& file)
{
    if (file == customFile_ && slots_[kCustomSlot].info.state != SlotState::Failed
        && slots_[kCustomSlot].info.state != SlotState::Missing)
        return;

    customFile_ = file;
    unload (kCustomSlot);
    slots_[kCustomSlot].info.file = file;
    slots_[kCustomSlot].info.error.clear();
}

SoundFontManager::SlotInfo SoundFontManager::getSlotInfo (int slot) const
{
    return juce::isPositiveAndBelow (slot, kNumSlots) ? slots_[static_cast<size_t> (slot)].info : SlotInfo {};
}
