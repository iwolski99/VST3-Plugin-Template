#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <vector>

namespace cw
{
    //==========================================================================
    /** An editable LFO curve: points joined by bendable segments. */
    struct LfoShape
    {
        struct Point { float x, y, curve; };   // curve bends the segment that ENDS at this point
        std::vector<Point> points;

        static LfoShape preset (int which);    // 0 sine, 1 triangle, 2 saw up, 3 saw down, 4 square, 5 hump
        static juce::StringArray presetNames();

        float evaluate (float phase) const noexcept;
        static float warp (float t, float curve) noexcept;

        juce::String toString() const;
        static LfoShape fromString (const juce::String&);
        void sanitise();
    };

    constexpr int kLfoTableSize = 1024;

    /** Double-buffered lookup table: the editor writes the idle copy, then flips. */
    struct LfoTable
    {
        std::array<std::array<float, kLfoTableSize>, 2> data {};
        std::atomic<int> active { 0 };

        void build (const LfoShape& s) noexcept
        {
            const int idle = 1 - active.load();
            auto& t = data[(size_t) idle];
            for (int i = 0; i < kLfoTableSize; ++i)
                t[(size_t) i] = s.evaluate ((float) i / (float) kLfoTableSize);
            active.store (idle);
        }

        float lookup (double phase) const noexcept
        {
            const auto& t = data[(size_t) active.load (std::memory_order_relaxed)];
            const double p = (phase - std::floor (phase)) * kLfoTableSize;
            const int i0 = (int) p;
            const float f = (float) (p - i0);
            const float a = t[(size_t) (i0 & (kLfoTableSize - 1))];
            const float b = t[(size_t) ((i0 + 1) & (kLfoTableSize - 1))];
            return a + (b - a) * f;
        }
    };

    //==========================================================================
    enum ModSource { srcLfo1, srcLfo2, srcLfo3, srcLfo4, srcMacro1, srcMacro2, srcMacro3, srcMacro4, numModSources };

    juce::String modSourceName (int src);

    /** Fixed-size, lock-free assignment list. Written by the message thread,
        read by the audio thread. */
    struct ModMatrix
    {
        static constexpr int kMaxSlots = 64;

        struct Slot
        {
            std::atomic<int> source { -1 };
            std::atomic<int> target { -1 };
            std::atomic<float> depth { 0.0f };
        };
        std::array<Slot, kMaxSlots> slots;
        std::atomic<int> version { 0 };   // bumped on every edit, for the editor

        int find (int source, int target) const noexcept
        {
            for (int i = 0; i < kMaxSlots; ++i)
                if (slots[(size_t) i].source.load() == source && slots[(size_t) i].target.load() == target)
                    return i;
            return -1;
        }

        /** Adds (or returns the existing) slot. -1 if full. */
        int add (int source, int target, float depth) noexcept
        {
            if (const int f = find (source, target); f >= 0)
                return f;
            for (int i = 0; i < kMaxSlots; ++i)
            {
                auto& s = slots[(size_t) i];
                if (s.source.load() < 0)
                {
                    s.depth.store (depth);
                    s.target.store (target);
                    s.source.store (source);
                    ++version;
                    return i;
                }
            }
            return -1;
        }

        void remove (int slot) noexcept
        {
            if (slot < 0 || slot >= kMaxSlots) return;
            slots[(size_t) slot].source.store (-1);
            slots[(size_t) slot].target.store (-1);
            ++version;
        }

        void clear() noexcept
        {
            for (int i = 0; i < kMaxSlots; ++i)
            {
                slots[(size_t) i].source.store (-1);
                slots[(size_t) i].target.store (-1);
            }
            ++version;
        }

        void setDepth (int slot, float d) noexcept
        {
            if (slot >= 0 && slot < kMaxSlots)
            {
                slots[(size_t) slot].depth.store (juce::jlimit (-1.0f, 1.0f, d));
                ++version;
            }
        }

        std::vector<int> slotsForTarget (int target) const
        {
            std::vector<int> r;
            for (int i = 0; i < kMaxSlots; ++i)
                if (slots[(size_t) i].source.load() >= 0 && slots[(size_t) i].target.load() == target)
                    r.push_back (i);
            return r;
        }

        std::vector<int> slotsForSource (int source) const
        {
            std::vector<int> r;
            for (int i = 0; i < kMaxSlots; ++i)
                if (slots[(size_t) i].source.load() == source)
                    r.push_back (i);
            return r;
        }
    };
}
