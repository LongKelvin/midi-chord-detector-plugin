#include "ChordAnalyzer.h"
#include <algorithm>

namespace ChordDetection {

ChordAnalyzer::ChordAnalyzer (SlashChordMode mode)
    : detector_ (false, mode)
{
    notes_.reserve (128);
}

bool ChordAnalyzer::update (const std::bitset<128>& notes)
{
    if (notes == mask_)
        return false;

    mask_ = notes;
    notes_.clear();
    for (int n = 0; n < 128; ++n)
        if (mask_.test (static_cast<size_t> (n)))
            notes_.push_back (n);

    detect();
    return true;
}

void ChordAnalyzer::setSlashChordMode (SlashChordMode mode)
{
    if (mode == detector_.getSlashChordMode())
        return;
    detector_.setSlashChordMode (mode);
    detect();
}

void ChordAnalyzer::setMinimumNotes (int minNotes)
{
    const int clamped = std::max (2, minNotes);
    if (clamped == minimumNotes_)
        return;
    minimumNotes_ = clamped;
    detect();
}

void ChordAnalyzer::clear()
{
    mask_.reset();
    notes_.clear();
    chord_ = nullptr;
}

void ChordAnalyzer::detect()
{
    if (static_cast<int> (notes_.size()) < minimumNotes_)
    {
        chord_ = nullptr;
        return;
    }
    chord_ = detector_.detectChord (notes_);
}

} // namespace ChordDetection
