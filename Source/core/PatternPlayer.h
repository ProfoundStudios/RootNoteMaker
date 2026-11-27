// Plays a looping note pattern against a host timeline given in beats (PPQ).
// Produces note-on/off events with their position inside the block. Handles
// loop wrap-around, transport jumps and stops (chasing notes that are already
// sounding at the new position). Plain C++17, no JUCE.
#pragma once

#include "Theory.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace rnm
{
struct PlayEvent
{
    double beatOffset; // from the start of the block, in beats
    int pitch;
    int velocity; // 0 = note off
};

class PatternPlayer
{
public:
    // Call from the audio thread for each block. `from`/`to` are host PPQ.
    // `loopBeats` is the pattern length. Events are appended in time order.
    void process (const std::vector<Note>& notes, double loopBeats, bool playing, double from, double to,
                  std::vector<PlayEvent>& out)
    {
        if (! playing || loopBeats <= 0.0 || to <= from)
        {
            if (wasPlaying)
                allOff (out, 0.0);
            wasPlaying = false;
            return;
        }

        // A jump (or the first block after starting): restart from here, chasing held notes.
        if (! wasPlaying || std::abs (from - expectedNext) > 1e-3)
        {
            allOff (out, 0.0);
            const double pos = wrap (from, loopBeats);
            for (const auto& n : notes)
                if (n.start < pos - 1e-9 && n.end() > pos + 1e-6 && n.start < loopBeats)
                    on (out, 0.0, n);
        }
        wasPlaying = true;
        expectedNext = to;

        // Walk the block in segments that do not cross the loop point.
        double a = from;
        while (a < to - 1e-12)
        {
            const double loopStart = std::floor (a / loopBeats) * loopBeats;
            const double segEnd = std::min (to, loopStart + loopBeats);
            const double pa = a - loopStart, pb = segEnd - loopStart;

            std::vector<PlayEvent> seg;
            for (size_t i = 0; i < active.size();)
            {
                const double end = std::min (active[i].end, loopBeats);
                if (end >= pa - 1e-9 && end < pb - 1e-9)
                {
                    seg.push_back ({ (end - pa) + (a - from), active[i].pitch, 0 });
                    active.erase (active.begin() + (long) i);
                }
                else
                    ++i;
            }
            for (const auto& n : notes)
                if (n.start >= pa - 1e-9 && n.start < pb - 1e-9 && n.start < loopBeats)
                    seg.push_back ({ (n.start - pa) + (a - from), n.pitch, std::max (1, n.velocity) });
            std::stable_sort (seg.begin(), seg.end(), [] (const PlayEvent& x, const PlayEvent& y) {
                if (std::abs (x.beatOffset - y.beatOffset) > 1e-12)
                    return x.beatOffset < y.beatOffset;
                return x.velocity < y.velocity; // offs first
            });
            for (const auto& e : seg)
            {
                if (e.velocity > 0)
                {
                    const Note* src = nullptr;
                    for (const auto& n : notes)
                        if (n.pitch == e.pitch && std::abs ((n.start - pa) + (a - from) - e.beatOffset) < 1e-9)
                        {
                            src = &n;
                            break;
                        }
                    if (src != nullptr)
                        on (out, e.beatOffset, *src);
                }
                else
                    out.push_back (e);
            }

            if (segEnd < to - 1e-12 || std::abs (segEnd - (loopStart + loopBeats)) < 1e-12)
            {
                // Reached the loop point: everything still held stops here.
                if (segEnd >= loopStart + loopBeats - 1e-12)
                {
                    for (const auto& h : active)
                        out.push_back ({ segEnd - from, h.pitch, 0 });
                    active.clear();
                }
            }
            a = segEnd;
        }
    }

    void reset() { active.clear(); wasPlaying = false; }
    bool isPlaying() const noexcept { return wasPlaying; }

    // Stops everything (e.g. when the pattern is edited while playing).
    void allOff (std::vector<PlayEvent>& out, double offset)
    {
        for (const auto& h : active)
            out.push_back ({ offset, h.pitch, 0 });
        active.clear();
    }

    // Forces a re-chase on the next block (pattern changed under the playhead).
    void invalidate() { expectedNext = -1e9; }

    static double wrap (double x, double len) { return x - std::floor (x / len) * len; }

private:
    struct Held
    {
        int pitch;
        double end; // in pattern beats
    };

    void on (std::vector<PlayEvent>& out, double offset, const Note& n)
    {
        out.push_back ({ offset, n.pitch, std::max (1, n.velocity) });
        active.push_back ({ n.pitch, n.end() });
    }

    std::vector<Held> active;
    bool wasPlaying = false;
    double expectedNext = -1e9;
};
} // namespace rnm
