// A small built-in piano: modal (additive) synthesis of two slightly detuned
// strings per key with stretched, inharmonic partials, velocity-dependent
// brightness, frequency-dependent decay, a hammer thump and dampers.
// No samples, so it is tiny and loads instantly. Plain C++17, no JUCE.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace rnm
{
class PianoSynth
{
public:
    static constexpr int maxVoices = 40;
    static constexpr int maxPartials = 18;

    void prepare (double sampleRate);
    void noteOn (int pitch, int velocity);
    void noteOff (int pitch);
    void setSustain (bool down);
    void allNotesOff (bool immediately);

    // Adds into the buffers.
    void render (float* left, float* right, int numSamples);

    int activeVoices() const noexcept;

private:
    struct Partial
    {
        double re, im;   // oscillator state (amplitude folded in)
        double cr, ci;   // per-sample rotation * decay
    };
    struct Voice
    {
        bool active = false;
        int pitch = -1;
        bool keyDown = false;
        bool released = false; // damper down
        uint64_t age = 0;
        int numPartials = 0;
        std::array<Partial, maxPartials * 2> partials {};
        double gainL = 0.5, gainR = 0.5;
        double releaseMul = 1.0, releaseCoef = 1.0;
        double attack = 0.0, attackInc = 0.0;
        double thump = 0.0, thumpDecay = 0.0, thumpLp = 0.0, thumpLpCoef = 0.0;
        uint32_t noise = 1;
        double level = 0.0;
    };

    void startVoice (Voice& v, int pitch, int velocity);

    double sr = 44100.0;
    std::array<Voice, maxVoices> voices {};
    uint64_t counter = 0;
    bool sustain = false;
};
} // namespace rnm
