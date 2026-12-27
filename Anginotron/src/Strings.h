// Strings.h - an electric string: a tuned feedback delay line (Karplus-Strong) with pick position,
// palm mute, slides and vibrato. Pitch accuracy matters here: a quarter tone is only 50 cents, so the
// delay is read with 4-point interpolation and the loop filter's own delay is compensated.
#pragma once
#include "dsp/math.h"
#include "dsp/noise.h"
#include <algorithm>
#include <cmath>

namespace qdt {

struct StringVoice
{
    static constexpr int kSize = 4096, kMask = kSize - 1;     // longest string: about 11 Hz
    float buf[kSize] = {};
    int   w = 0;
    bool  active = false, held = false;
    int   key = -1;                 // what started it (MIDI note, or -1 for the sequencer)
    int   left = 0;                 // samples until the sequencer lets go (0 = not counting)
    float q = 0.0f, qTarget = 0.0f; // pitch in semitones (may be fractional), slides towards the target
    float vel = 1.0f;
    float bendIn = 0.0f;            // semitones still to bend up at the start of a note
    float lp = 0.0f;
    float d = 100.0f, dStep = 0.0f, fb = 0.99f, s = 0.2f;
    int   exLen = 0, exPos = 0, exPick = 0, exPu = 0, exW = 6;
    float exLp = 0.0f, exC = 0.5f, exGain = 0.0f;
    float peak = 0.0f;
    int   age = 0, quiet = 0;
    bool  cut = false;              // stop at once when let go, whatever the release

    void reset() { *this = StringVoice(); }

    void pluck(float semis, float velocity, float pick, float sr, bool fresh, float pickup = 0.0f, int width = 6)
    {
        if (fresh) q = semis;
        qTarget = semis;
        vel = velocity;
        const float period = sr / mpc::noteToHz(q);
        exPu = pickup > 0.0f ? std::max(2, (int)(period * pickup)) : 0;   // the pickup hears a second reflection
        exW = width;
        exLen = std::max(8, (int)period);
        exPick = std::max(2, (int)(period * pick));
        exPos = 0;
        exLp = 0.0f;
        exC = 0.26f + 0.62f * velocity * velocity;              // a harder pick is brighter
        exGain = 0.35f + 0.65f * velocity;
        if (!active) { std::fill(buf, buf + kSize, 0.0f); lp = 0.0f; d = delayFor(q, sr); }
        active = held = true; cut = false;
        age = quiet = 0;
        peak = 1.0f;
    }
    static constexpr float kFingerOff = 0.07f;              // a finger that stops the string at once
    void release() { held = false; left = 0; }

    float delayFor(float semis, float sr) const
    {
        return std::min((float)(kSize - 8), std::max(4.0f, sr / mpc::noteToHz(semis) - s));
    }

    // Called once per chunk (at most 64 frames): tuning, decay and slide. The string rings for `sustain` seconds while it
    // is held and for at most `ring` seconds (to -60 dB) once it is let go.
    void control(int n, float sr, float bend, float slideCoef, float sustain, float ring, float mute, float bright)
    {
        if (left > 0) { left -= n; if (left <= 0) release(); }
        q += (qTarget - q) * slideCoef;
        bendIn *= std::exp(-(float)n / (0.022f * sr));          // a quick quarter-tone push of the finger
        bend += bendIn;
        const float f = mpc::noteToHz(q + bend);
        float t60 = sustain;
        t60 *= std::pow(std::min(1.0f, 220.0f / f), 0.35f);
        t60 = t60 * (1.0f - mute) + 0.16f * mute;
        if (cut) ring = kFingerOff;
        if (!held) t60 = std::min(t60, ring);
        fb = std::pow(10.0f, -3.0f / (std::max(0.02f, t60) * f));
        s = std::min(0.5f, 0.03f + 0.30f * (1.0f - bright) + 0.35f * mute + (held ? 0.0f : 0.15f * std::min(1.0f, kFingerOff / ring)));
        const float target = delayFor(q + bend, sr);
        dStep = (target - d) / (float)n;
        age += n;
        // silent only if a whole swing of the string was: a chunk is much shorter than one swing of a bass string
        quiet = peak < 1.0e-4f && exPos >= exLen ? quiet + n : 0;
        if ((float)quiet > 2.0f * d + 64.0f) active = false;
        peak = 0.0f;
    }

    void render(float* out, int n, mpc::dsp::WhiteNoise& noise)
    {
        for (int i = 0; i < n; ++i)
        {
            d += dStep;
            const int di = (int)d;
            const float t = d - (float)di;
            const float a = buf[(w - di + 1) & kMask], b = buf[(w - di) & kMask],
                        c = buf[(w - di - 1) & kMask], e = buf[(w - di - 2) & kMask];
            // third-order Lagrange between b (t = 0) and c (t = 1)
            const float y = b + t * ((c - b) + (1.0f - t) * (-(1.0f / 6.0f) * ((2.0f - t) * (a - 2.0f * b + c)
                                                       + (1.0f + t) * (b - 2.0f * c + e))));
            float x = 0.0f;
            if (exPos < exLen)
            {
                // the pick: a push at the picking point and its reflection, plus a little scrape
                float raw = noise.process() * 0.22f * (1.0f - (float)exPos / (float)exLen);
                auto pulse = [&](int at) { return exPos >= at && exPos < at + exW ? 9.6f / (float)exW : 0.0f; };
                raw += pulse(0) - pulse(exPick);
                if (exPu > 0) raw -= 0.35f * (pulse(exPu) - pulse(exPu + exPick));
                exLp += exC * (raw - exLp);
                x = exLp * exGain;
                ++exPos;
            }
            const float l = (1.0f - s) * y + s * lp;            // two-point average: brighter when s is small
            lp = y;
            const float v = l * fb + x;
            buf[w] = v;                                         // (no DC blocker in the loop: it would detune low notes)
            w = (w + 1) & kMask;
            out[i] += v;
            const float m = std::fabs(v); if (m > peak) peak = m;
        }
    }
};

} // namespace qdt
