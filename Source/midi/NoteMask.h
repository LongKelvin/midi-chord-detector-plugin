#pragma once

#include <bitset>
#include <cstdint>

namespace Midi {

/** 128-bit set of MIDI note numbers. Trivially copyable, allocation-free. */
struct NoteMask
{
    uint64_t words[2] = { 0, 0 };

    static constexpr bool valid (int note) noexcept { return note >= 0 && note < 128; }

    bool test (int note) const noexcept
    {
        return valid (note) && ((words[note >> 6] >> (note & 63)) & 1u) != 0;
    }

    void set (int note) noexcept
    {
        if (valid (note)) words[note >> 6] |= (uint64_t (1) << (note & 63));
    }

    void reset (int note) noexcept
    {
        if (valid (note)) words[note >> 6] &= ~(uint64_t (1) << (note & 63));
    }

    void clear() noexcept { words[0] = words[1] = 0; }
    bool any()   const noexcept { return (words[0] | words[1]) != 0; }

    int count() const noexcept
    {
        int c = 0;
        for (auto w : words)
            for (; w != 0; w &= (w - 1))
                ++c;
        return c;
    }

    /** Calls fn(note) for each set note, ascending. */
    template <typename Fn>
    void forEach (Fn&& fn) const
    {
        for (int i = 0; i < 2; ++i)
            for (uint64_t w = words[i]; w != 0; w &= (w - 1))
            {
                int bit = 0;
                while (((w >> bit) & 1u) == 0) ++bit;
                fn (i * 64 + bit);
            }
    }

    std::bitset<128> toBitset() const
    {
        std::bitset<128> b;
        forEach ([&b] (int n) { b.set (static_cast<size_t> (n)); });
        return b;
    }

    friend bool operator== (const NoteMask& a, const NoteMask& b) noexcept
    {
        return a.words[0] == b.words[0] && a.words[1] == b.words[1];
    }
    friend bool operator!= (const NoteMask& a, const NoteMask& b) noexcept { return ! (a == b); }
};

} // namespace Midi
