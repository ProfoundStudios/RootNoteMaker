// Shared helpers for the host and workflow tests.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdio>

namespace
{
constexpr double sr = 44100.0;
constexpr int block = 512;
int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::printf ("  [%s] %s\n", ok ? " OK " : "FAIL", what.toRawUTF8());
    if (! ok)
        ++failures;
}

struct FakePlayHead : juce::AudioPlayHead
{
    int64_t pos = 0;
    bool playing = true;
    double bpm = 120.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (playing);
        info.setTimeInSamples (pos);
        info.setTimeInSeconds ((double) pos / sr);
        info.setBpm (bpm);
        info.setPpqPosition ((double) pos / sr * bpm / 60.0);
        info.setTimeSignature (TimeSignature { 4, 4 });
        return info;
    }
};

struct Render
{
    std::vector<float> left;
    std::vector<std::pair<int64_t, juce::MidiMessage>> midiOut; // sample position, message
};

// Plays `seconds` through the processor from the playhead's current position.
// `midiIn` events are (sample, message) pairs relative to the start.
Render run (juce::AudioProcessor& p, FakePlayHead& ph, double seconds,
            const std::vector<std::pair<int64_t, juce::MidiMessage>>& midiIn = {})
{
    Render out;
    juce::AudioBuffer<float> buf (juce::jmax (2, p.getTotalNumOutputChannels()), block);
    const int64_t start = ph.pos;
    for (int64_t s = 0; s < (int64_t) (seconds * sr); s += block)
    {
        juce::MidiBuffer midi;
        for (const auto& [t, m] : midiIn)
            if (t >= s && t < s + block)
                midi.addEvent (m, (int) (t - s));
        buf.clear();
        p.processBlock (buf, midi);
        for (int i = 0; i < block; ++i)
            out.left.push_back (buf.getSample (0, i));
        for (const auto meta : midi)
            out.midiOut.push_back ({ s + meta.samplePosition, meta.getMessage() });
        if (ph.playing)
            ph.pos += block;
    }
    juce::ignoreUnused (start);
    return out;
}

double rms (const std::vector<float>& y, double t0, double t1)
{
    double e = 0.0;
    size_t n = 0;
    for (auto i = (size_t) (t0 * sr); i < (size_t) (t1 * sr) && i < y.size(); ++i, ++n)
        e += (double) y[i] * y[i];
    return n ? std::sqrt (e / (double) n) : 0.0;
}
} // namespace
