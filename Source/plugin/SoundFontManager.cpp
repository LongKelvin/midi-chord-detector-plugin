#include "SoundFontManager.h"
#include <map>

namespace {

const char* const kBundledFiles[]      = { "GrandPiano-YDP.sf2", "UprightPiano-KW.sf2", "ElectricPiano-FM1.sf2" };
const char* const kBundledSfzFolders[] = { "SalamanderGrandPiano", "GregSullivan-EPianos" };
// Preferred first file per bundled SFZ library (rest sorted by name)
const char* const kBundledSfzPreferred[] = { "SalamanderGrandPiano-V3", "CP80" };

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

juce::Array<juce::File> sortedSfzFiles (const juce::File& dir, bool recursive, const juce::String& preferredPrefix)
{
    auto files = dir.findChildFiles (juce::File::findFiles, recursive, "*.sfz");
    std::sort (files.begin(), files.end(), [&preferredPrefix] (const juce::File& a, const juce::File& b) {
        const bool pa = preferredPrefix.isNotEmpty() && a.getFileName().startsWith (preferredPrefix);
        const bool pb = preferredPrefix.isNotEmpty() && b.getFileName().startsWith (preferredPrefix);
        if (pa != pb)
            return pa;
        return a.getFullPathName().compareNatural (b.getFullPathName()) < 0;
    });
    return files;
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

juce::String SoundFontManager::getBundledSfzFolder (int sfzSlot)
{
    return juce::isPositiveAndBelow (sfzSlot, kCustomSfzSlot) ? juce::String (kBundledSfzFolders[sfzSlot]) : juce::String();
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

    // 4. Shared, machine-wide folder (written once by the Windows installer for VST3 + standalone)
   #if JUCE_MAC
    dirs.add (juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory)
                  .getChildFile ("Application Support/MidiChordDetector/SoundFonts"));
   #else
    dirs.add (juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory)
                  .getChildFile ("MidiChordDetector").getChildFile ("SoundFonts"));
   #endif

   #ifdef MCD_DEV_SOUNDFONT_DIR
    // 5. Development/test builds: the repository's soundfonts/ folder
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

juce::Array<juce::File> SoundFontManager::findBundledSfzFiles (int sfzSlot)
{
    const auto folder = getBundledSfzFolder (sfzSlot);
    if (folder.isEmpty())
        return {};

    for (const auto& dir : getSearchDirectories())
    {
        const auto lib = dir.getChildFile (folder);
        if (lib.isDirectory())
        {
            auto files = sortedSfzFiles (lib, true, kBundledSfzPreferred[sfzSlot]);
            if (! files.isEmpty())
                return files;
        }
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
// SF2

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
        r.file = file;
        r.font = loadShared (file, r.error);

        std::lock_guard<std::mutex> lock (resultsMutex_);
        results_.push_back (std::move (r));
    });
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

//==============================================================================
// SFZ

void SoundFontManager::startSfzJob (int sfzSlot, const juce::File& fileOrNone)
{
    auto& s = sfzSlots_[static_cast<size_t> (sfzSlot)];
    const int generation = ++s.generation;
    s.busy = true;

    if (fileOrNone != juce::File())
    {
        s.info.state = SlotState::Loading;
        s.info.file = fileOrNone;
        s.info.error.clear();
    }

    loader_.addJob ([this, sfzSlot, generation, fileOrNone] {
        LoadResult r;
        r.isSfz = true;
        r.slot = sfzSlot;
        r.generation = generation;
        r.file = fileOrNone;

        if (fileOrNone == juce::File())
            engine_.unloadSfz (sfzSlot);
        else
        {
            std::string err;
            r.ok = engine_.loadSfz (sfzSlot, fileOrNone.getFullPathName().toStdString(), err);
            r.error = juce::String (err);
        }

        std::lock_guard<std::mutex> lock (resultsMutex_);
        results_.push_back (std::move (r));
    });
}

void SoundFontManager::refreshSfzFiles (int sfzSlot)
{
    auto& s = sfzSlots_[static_cast<size_t> (sfzSlot)];
    if (sfzSlot == kCustomSfzSlot)
        s.files = customSfzFile_.existsAsFile() ? sortedSfzFiles (customSfzFile_.getParentDirectory(), false, {})
                                                : juce::Array<juce::File>();
    else
        s.files = findBundledSfzFiles (sfzSlot);

    s.info.presetNames.clear();
    for (const auto& f : s.files)
        s.info.presetNames.add (f.getFileNameWithoutExtension());
}

void SoundFontManager::updateSfzSlot (int sfzSlot, int preset, double now)
{
    auto& s = sfzSlots_[static_cast<size_t> (sfzSlot)];
    s.lastSelectedMs = now;

    if (s.busy)
        return;

    if (! Sound::SoundEngine::isSfzSupported())
    {
        s.info.state = SlotState::Failed;
        s.info.error = "SFZ support is not available in this build";
        return;
    }

    if (s.files.isEmpty())
        refreshSfzFiles (sfzSlot);

    if (s.files.isEmpty())
    {
        if (sfzSlot != kCustomSfzSlot)
        {
            s.info.state = SlotState::Missing;
            s.info.error = getBundledSfzFolder (sfzSlot) + " not found - run setup_soundfonts.ps1 (or build.sh) and rebuild";
        }
        else if (customSfzFile_ != juce::File())
        {
            s.info.state = SlotState::Missing;
            s.info.error = "SFZ not found: " + customSfzFile_.getFullPathName();
        }
        return;
    }

    const auto wanted = s.files[juce::jlimit (0, s.files.size() - 1, preset)];
    const bool alreadyHandled = (s.info.state == SlotState::Ready && s.loadedFile == wanted)
                             || (s.info.state == SlotState::Failed && s.info.file == wanted);
    if (! alreadyHandled)
        startSfzJob (sfzSlot, wanted);
}

int SoundFontManager::setCustomSfzFile (const juce::File& file)
{
    customSfzFile_ = file;
    auto& s = sfzSlots_[kCustomSfzSlot];
    s.info.state = SlotState::Empty;
    s.info.error.clear();
    s.loadedFile = juce::File();
    refreshSfzFiles (kCustomSfzSlot);
    return juce::jmax (0, s.files.indexOf (file));
}

//==============================================================================
void SoundFontManager::applyResults()
{
    std::vector<LoadResult> done;
    {
        std::lock_guard<std::mutex> lock (resultsMutex_);
        done.swap (results_);
    }

    for (auto& r : done)
    {
        if (r.isSfz)
        {
            auto& s = sfzSlots_[static_cast<size_t> (r.slot)];
            if (r.generation != s.generation)
                continue;   // a newer job for this slot is queued
            s.busy = false;

            if (r.file == juce::File())
            {
                s.info.state = SlotState::Empty;
                s.loadedFile = juce::File();
            }
            else if (r.ok)
            {
                s.info.state = SlotState::Ready;
                s.info.fontName = r.file.getFileNameWithoutExtension();
                s.loadedFile = r.file;
            }
            else
            {
                s.info.state = SlotState::Failed;
                s.info.error = r.error;
                s.loadedFile = juce::File();
            }
            continue;
        }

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

void SoundFontManager::update (int selectedSlot, int selectedSfzSlot, int sfzPreset)
{
    applyResults();

    const double now = juce::Time::getMillisecondCounterHiRes();

    // ---- SF2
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

    for (int i = 0; i < kNumSlots; ++i)
    {
        auto& s = slots_[static_cast<size_t> (i)];
        if (i != selectedSlot && s.info.state == SlotState::Ready
            && now - s.lastSelectedMs > kIdleUnloadSeconds * 1000.0)
            unload (i);
    }

    // ---- SFZ
    if (juce::isPositiveAndBelow (selectedSfzSlot, kNumSfzSlots))
        updateSfzSlot (selectedSfzSlot, sfzPreset, now);

    for (int i = 0; i < kNumSfzSlots; ++i)
    {
        auto& s = sfzSlots_[static_cast<size_t> (i)];
        if (i != selectedSfzSlot && ! s.busy && s.info.state == SlotState::Ready
            && now - s.lastSelectedMs > kIdleUnloadSeconds * 1000.0)
            startSfzJob (i, juce::File());   // unload on the loader thread (serialized with loads)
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

SoundFontManager::SlotInfo SoundFontManager::getSfzSlotInfo (int sfzSlot) const
{
    return juce::isPositiveAndBelow (sfzSlot, kNumSfzSlots) ? sfzSlots_[static_cast<size_t> (sfzSlot)].info : SlotInfo {};
}
