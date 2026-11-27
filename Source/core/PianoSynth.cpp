#include "PianoSynth.h"

#include <algorithm>
#include <cmath>

namespace rnm
{
namespace
{
constexpr double twoPi = 6.283185307179586;
}

void PianoSynth::prepare (double sampleRate)
{
    sr = sampleRate > 0.0 ? sampleRate : 44100.0;
    for (auto& v : voices)
        v.active = false;
}

int PianoSynth::activeVoices() const noexcept
{
    int n = 0;
    for (const auto& v : voices)
        n += v.active ? 1 : 0;
    return n;
}

void PianoSynth::startVoice (Voice& v, int pitch, int velocity)
{
    const double vel = std::clamp (velocity, 1, 127) / 127.0;
    const double f0 = 440.0 * std::pow (2.0, (pitch - 69) / 12.0);
    const double key = std::clamp ((pitch - 21) / 87.0, 0.0, 1.0); // 0 = A0, 1 = C8

    // Inharmonicity grows towards the treble.
    const double B = 0.00008 * std::exp (4.2 * key);
    // Base decay time (to 1/e), long in the bass, short in the treble.
    const double tau0 = std::clamp (7.0 * std::pow (2.0, -(pitch - 40) / 15.0), 0.35, 9.0);
    // Brightness: harder hits excite more high partials.
    const double cutoff = 900.0 + 5200.0 * vel * vel + 1500.0 * key;
    const double hammerPos = 1.0 / 7.6;

    const int limit = std::max (1, std::min (maxPartials, (int) (0.45 * sr / (f0 * 1.05))));
    v.numPartials = limit;

    // Detune between the two strings (cents), a little more in the middle.
    const double detuneCents = 0.35 + 0.5 * std::sin (key * 3.14159);
    const double strings[2] { std::pow (2.0, detuneCents / 2400.0), std::pow (2.0, -detuneCents / 2400.0) };

    double norm = 0.0;
    std::array<double, maxPartials> amps {};
    for (int k = 1; k <= limit; ++k)
    {
        const double fk = k * f0 * std::sqrt (1.0 + B * k * k);
        double a = std::abs (std::sin (3.14159265 * k * hammerPos)) + 0.08;
        a /= std::pow ((double) k, 1.15 - 0.35 * vel);
        a /= 1.0 + std::pow (fk / cutoff, 2.0);
        if (k == 1 && pitch < 40)
            a *= 0.6; // weak fundamental in the low bass
        amps[(size_t) k - 1] = a;
        norm += a;
    }
    const double loud = 0.16 * std::pow (vel, 1.6) * (1.0 - 0.35 * key) / std::max (0.3, norm);

    for (int s = 0; s < 2; ++s)
        for (int k = 1; k <= limit; ++k)
        {
            const double fk = k * f0 * std::sqrt (1.0 + B * k * k) * strings[s];
            const double tau = tau0 / (1.0 + std::pow (fk / 1800.0, 1.4) + 0.06 * (k - 1));
            // String 2 decays faster: the classic two-stage piano decay.
            const double tauS = s == 0 ? tau : tau * 0.55;
            const double decay = std::exp (-1.0 / (tauS * sr));
            const double w = twoPi * fk / sr;
            auto& p = v.partials[(size_t) (s * maxPartials + k - 1)];
            const double phase = 0.37 * k * (s + 1);
            const double amp = amps[(size_t) k - 1] * loud * (s == 0 ? 0.55 : 0.45);
            p.re = amp * std::cos (phase);
            p.im = amp * std::sin (phase);
            p.cr = decay * std::cos (w);
            p.ci = decay * std::sin (w);
        }

    const double pan = std::clamp ((pitch - 64) / 48.0, -0.6, 0.6);
    v.gainL = std::sqrt (0.5 * (1.0 - pan));
    v.gainR = std::sqrt (0.5 * (1.0 + pan));
    v.attack = 0.0;
    v.attackInc = 1.0 / (0.0015 * sr);
    v.thump = 0.025 * vel * (1.2 - key);
    v.thumpDecay = std::exp (-1.0 / (0.012 * sr));
    v.thumpLp = 0.0;
    v.thumpLpCoef = std::exp (-twoPi * (300.0 + 1500.0 * vel) / sr);
    v.releaseMul = 1.0;
    // Dampers: fast in the bass/mid, the top octave and a half has none.
    const double releaseTime = pitch >= 89 ? 2.5 : 0.08 + 0.12 * key;
    v.releaseCoef = std::exp (-1.0 / (releaseTime * sr));
    v.pitch = pitch;
    v.keyDown = true;
    v.released = false;
    v.active = true;
    v.age = ++counter;
    v.level = 1.0;
}

void PianoSynth::noteOn (int pitch, int velocity)
{
    if (pitch < 0 || pitch > 127)
        return;
    if (velocity <= 0)
    {
        noteOff (pitch);
        return;
    }
    Voice* target = nullptr;
    for (auto& v : voices)
        if (! v.active)
        {
            target = &v;
            break;
        }
    if (target == nullptr)
    {
        // Steal the oldest released voice, else the oldest.
        for (auto& v : voices)
            if (v.released && (target == nullptr || v.age < target->age))
                target = &v;
        if (target == nullptr)
            for (auto& v : voices)
                if (target == nullptr || v.age < target->age)
                    target = &v;
    }
    // A repeated key re-strikes the same strings: damp the old voice quickly.
    for (auto& v : voices)
        if (v.active && v.pitch == pitch && &v != target)
        {
            v.released = true;
            v.keyDown = false;
            v.releaseCoef = std::exp (-1.0 / (0.03 * sr));
        }
    startVoice (*target, pitch, velocity);
}

void PianoSynth::noteOff (int pitch)
{
    for (auto& v : voices)
        if (v.active && v.pitch == pitch && v.keyDown)
        {
            v.keyDown = false;
            if (! sustain)
                v.released = true;
        }
}

void PianoSynth::setSustain (bool down)
{
    sustain = down;
    if (! down)
        for (auto& v : voices)
            if (v.active && ! v.keyDown)
                v.released = true;
}

void PianoSynth::allNotesOff (bool immediately)
{
    sustain = false;
    for (auto& v : voices)
    {
        if (immediately)
            v.active = false;
        v.keyDown = false;
        v.released = true;
    }
}

void PianoSynth::render (float* left, float* right, int numSamples)
{
    for (auto& v : voices)
    {
        if (! v.active)
            continue;
        const int np = v.numPartials;
        double peak = 0.0;
        for (int i = 0; i < numSamples; ++i)
        {
            double s = 0.0;
            for (int st = 0; st < 2; ++st)
            {
                auto* p = &v.partials[(size_t) (st * maxPartials)];
                for (int k = 0; k < np; ++k)
                {
                    const double re = p[k].re * p[k].cr - p[k].im * p[k].ci;
                    const double im = p[k].re * p[k].ci + p[k].im * p[k].cr;
                    p[k].re = re;
                    p[k].im = im;
                    s += im;
                }
            }
            // Hammer thump: low-passed noise burst.
            if (v.thump > 1e-6)
            {
                v.noise = v.noise * 1664525u + 1013904223u;
                const double n = ((double) (v.noise >> 8) / 8388608.0 - 1.0) * v.thump;
                v.thumpLp = n + (v.thumpLp - n) * v.thumpLpCoef;
                s += v.thumpLp;
                v.thump *= v.thumpDecay;
            }
            if (v.attack < 1.0)
            {
                v.attack = std::min (1.0, v.attack + v.attackInc);
                s *= v.attack;
            }
            if (v.released)
                v.releaseMul *= v.releaseCoef;
            s *= v.releaseMul;
            left[i] += (float) (s * v.gainL);
            right[i] += (float) (s * v.gainR);
            peak = std::max (peak, std::abs (s));
        }
        // Retire voices that have decayed away.
        double energy = 0.0;
        for (int st = 0; st < 2; ++st)
            for (int k = 0; k < np; ++k)
            {
                const auto& p = v.partials[(size_t) (st * maxPartials + k)];
                energy += std::abs (p.re) + std::abs (p.im);
            }
        v.level = energy * v.releaseMul;
        if (v.level < 2e-5 && v.attack >= 1.0 && v.thump < 1e-5)
            v.active = false;
    }
}
} // namespace rnm
