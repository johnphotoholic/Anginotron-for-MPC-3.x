// Drums.h - sixteen synthesised, dry and tightly damped drum sounds, one voice per pad.
#pragma once
#include "Riff.h"
#include "dsp/math.h"
#include "dsp/noise.h"

namespace qdt {

struct DrumParams
{
    float kickTune = 0, tomTune = 0, snap = 0.5f, damp = 0.5f;               // tunes in quarter tones
    float attack = 0.6f;                                                      // stick and beater against body
    float triTune = 0, triRing = 1, triBright = 0.5f, triPan = 0.5f, triLevel = 1;
    float wailTune = 0, wailLen = 1, wailVib = 0.5f, wailLevel = 1;
};

class DrumKit
{
public:
    void prepare(float sr) { sr_ = sr; reset(); }
    void reset() { for (Voice& v : v_) v = Voice(); }

    void hit(int pad, float vel, const DrumParams& p)
    {
        if (pad < 0 || pad >= kDrumPads || vel <= 0.0f) return;
        if (pad == dHat || pad == dOpenHat) v_[dOpenHat].e2Mul = v_[dOpenHat].eMul = coef(0.03f);   // hats choke
        if (pad == dStack || pad == dCrash) v_[dCrash].eMul = coef(0.03f);
        Voice& v = v_[pad];
        v.on = true; v.n = 0; v.vel = 0.25f * vel + 0.75f * vel * vel;
        v.env = 1.0f; v.env2 = 1.0f; v.penv = 1.0f;
        for (float& z : v.z) z = 0.0f;
        for (float& ph : v.ph) ph = 0.0f;
        const float len = 1.6f - 1.2f * p.damp;                 // Damp shortens everything
        const float kt = std::pow(2.0f, p.kickTune / 24.0f), tt = std::pow(2.0f, p.tomTune / 24.0f);
        auto set = [&](float f, float drop, float dropT, float t, float t2)
        { v.f = f / sr_; v.drop = drop; v.pMul = coef(dropT); v.eMul = coef(t); v.e2Mul = coef(t2); };
        switch (pad)
        {
            case dKick:    set(58 * kt, 1.9f, 0.080f, 0.30f * len, 0.0085f); break;
            case dSnare:   set(188 * tt, 0.45f, 0.012f, 0.066f * len, 0.0060f); break;
            case dGhost:   set(192 * tt, 0.3f, 0.012f, 0.035f * len, 0.0045f); break;
            case dRim:     set(480, 0.2f, 0.004f, 0.030f, 0.012f); break;
            case dTamb:    set(1, 0, 0.01f, 0.10f * len, 0.014f); break;
            case dCowbell: set(562 * tt, 0, 0.01f, 0.22f * len, 0.03f); break;
            case dLowTom:  set(88 * tt, 0.45f, 0.03f, 0.20f * len, 0.012f); break;
            case dMidTom:  set(124 * tt, 0.45f, 0.028f, 0.17f * len, 0.012f); break;
            case dHighTom: set(170 * tt, 0.45f, 0.025f, 0.145f * len, 0.012f); break;
            case dHat:     set(1, 0, 0.01f, 0.065f * len, 0.02f); break;
            case dOpenHat: set(1, 0, 0.01f, 0.30f * len, 0.15f); break;
            case dRide:    set(1, 0, 0.01f, 0.75f * len, 0.03f); break;
            case dCrash:   set(1, 0, 0.01f, 1.30f * len, 0.25f); break;
            case dStack:   set(1, 0, 0.01f, 0.11f * len, 0.025f); break;
            case dTriangle:set(2380 * tt * std::pow(2.0f, p.triTune / 24.0f), 0, 0.01f, 1.5f * len * p.triRing, 0.35f * p.triRing); break;
            case dWail:    set(330 * std::pow(2.0f, p.wailTune / 24.0f), 0, 0.12f, 0.75f * p.wailLen, 0.12f); break;
            default: break;
        }
    }

    // The triangle player's two sounds go to a pair of their own (T), the kit to K.
    void render(float* KL, float* KR, float* TL, float* TR, int n, const DrumParams& p)
    {
        for (int k = 0; k < kDrumPads; ++k)
        {
            Voice& v = v_[k];
            if (!v.on) continue;
            float buf[64];
            const bool own = k == dTriangle || k == dWail;
            const float level = v.vel * (k == dTriangle ? p.triLevel : k == dWail ? p.wailLevel : 1.0f);
            for (int i = 0; i < n; ++i) buf[i] = tick(k, v, p) * level;
            float *L = own ? TL : KL, *R = own ? TR : KR;
            static const float pan[kDrumPads] = { 0, 0, 0.3f, 0.3f, 0, -0.2f, 0.1f, -0.35f, 0.4f, 0.05f, -0.3f, 0.45f, -0.4f, -0.4f, 0, 0 };
            const float r = k == dTriangle ? p.triPan : 0.5f + 0.5f * pan[k], l = 1.0f - r;
            for (int i = 0; i < n; ++i) { L[i] += buf[i] * l * 1.4f; R[i] += buf[i] * r * 1.4f; }
            if (v.env < 1.0e-4f && v.env2 < 1.0e-4f) v.on = false;
        }
    }

private:
    struct Voice
    {
        bool on = false; int n = 0; float vel = 0, env = 0, env2 = 0, penv = 0, eMul = 0, e2Mul = 0, pMul = 0, f = 0, drop = 0;
        float ph[6] = {}; float z[6] = {};
    };
    Voice v_[kDrumPads];
    float sr_ = 44100.0f;
    mpc::dsp::WhiteNoise noise_{ 0xBEEF77u };

    float coef(float t) const { return std::exp(-1.0f / (std::max(0.001f, t) * 0.36f * sr_)); }   // t: to about -24 dB
    // full level until `hold` ms, then a fall; t as in coef()
    static float plateau(float ms, float hold, float t) { return ms < hold ? 1.0f : std::exp(-(ms - hold) * 0.001f / (t * 0.36f)); }
    static float sine(float& ph, float inc) { ph += inc; if (ph >= 1.0f) ph -= 1.0f; return mpc::dsp::fastSin01(ph); }
    float hp(float x, float& z, float c) { z += c * (x - z); return x - z; }
    float metal(Voice& v, float mul)
    {
        static const float r[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f };
        float s = 0.0f;
        for (int i = 0; i < 6; ++i) { v.ph[i] += r[i] * mul / sr_; if (v.ph[i] >= 1.0f) v.ph[i] -= 1.0f; s += v.ph[i] < 0.5f ? 1.0f : -1.0f; }
        return s * (1.0f / 6.0f);
    }

    float tick(int k, Voice& v, const DrumParams& p)
    {
        v.env *= v.eMul; v.env2 *= v.e2Mul; v.penv *= v.pMul;
        const float nz = noise_.process();
        const float pitch = v.f * (1.0f + v.drop * v.penv);
        ++v.n;
        const float fade = v.n < 12 ? (float)v.n * (1.0f / 12.0f) : 1.0f;      // a quarter of a millisecond: no click, no softening
        const float ms = (float)v.n * 1000.0f / sr_;
        const float len = 1.6f - 1.2f * p.damp;
        const float hit = 0.35f + 1.1f * p.attack;                             // how hard stick and beater stand out
        switch (k)
        {
            case dKick:
            {
                // a stuffed bass drum: the head snaps down from above 300 Hz, then a short full thud that stops at once;
                // on top the beater, a click around 3 kHz with a little air
                const float snap = std::exp(-ms * 0.16f);
                const float hold = plateau(ms, 95.0f * len, 0.055f);
                const float body = sine(v.ph[0], pitch * (1.0f + 3.2f * snap)) * (0.62f + 0.38f * std::min(1.0f, ms * 0.04f))
                                 + 0.22f * sine(v.ph[1], pitch * 2.3f) * v.env;
                v.z[0] += 0.55f * (nz - v.z[0]);
                const float click = hp(v.z[0], v.z[1], 0.12f) + 0.55f * sine(v.ph[2], 3150.0f / sr_);
                v.z[2] += 0.75f * (nz - v.z[2]);
                const float air = (nz - v.z[2]) * plateau(ms, 60.0f * len, 0.05f) * 0.09f;
                return mpc::dsp::softClip(1.55f * body * v.env * hold * fade) * 0.86f + (click * v.env2 * 1.25f + air) * hit;
            }
            case dSnare: case dGhost:
            {
                // a dry snare: the stick for a few milliseconds, two close head modes that drop into tune, and wires
                // that hold their level for a moment before they stop, as in a tight room
                const float body = sine(v.ph[0], pitch) + 0.8f * sine(v.ph[1], pitch * 1.19f);   // 188 and 224 Hz
                v.z[1] += 0.80f * (nz - v.z[1]);
                const float bright = hp(v.z[1], v.z[0], 0.09f);
                const float wires = bright * plateau(ms, (40.0f + 60.0f * p.snap) * len, 0.075f) * (0.62f + 0.38f * std::exp(-ms * 0.05f));
                const float stick = (bright * 1.5f + 0.5f * sine(v.ph[2], 1180.0f / sr_)) * v.env2;
                const float g = k == dSnare ? 1.0f : 0.55f;
                return g * fade * (body * 0.54f * v.env + wires * (0.12f + 0.40f * p.snap) + stick * 0.80f * hit);
            }
            case dRim:
                return fade * (0.6f * sine(v.ph[0], pitch) + 0.5f * sine(v.ph[1], pitch * 3.53f)) * v.env + hp(nz, v.z[0], 0.3f) * v.env2 * 0.4f;
            case dTamb:
            {
                // jingles: bright noise in quick grains
                const float t = (float)v.n / sr_;
                const float grain = t < 0.045f ? 0.55f + 0.45f * mpc::dsp::fastSin01(t * 88.0f) : 1.0f;
                const float x = metal(v, 4.7f) * 0.5f + nz * 0.6f;
                return hp(hp(x, v.z[0], 0.7f), v.z[1], 0.7f) * grain * (v.env + 0.5f * v.env2) * 0.9f;
            }
            case dCowbell:
            {
                v.ph[0] += v.f; if (v.ph[0] >= 1) v.ph[0] -= 1;
                v.ph[1] += v.f * 1.504f; if (v.ph[1] >= 1) v.ph[1] -= 1;
                const float sq = (v.ph[0] < 0.5f ? 1.0f : -1.0f) + (v.ph[1] < 0.5f ? 1.0f : -1.0f);
                v.z[1] += 0.35f * (sq - v.z[1]);
                return hp(v.z[1], v.z[0], 0.08f) * (0.7f * v.env + 0.5f * v.env2) * 0.35f;
            }
            case dLowTom: case dMidTom: case dHighTom:
            {
                const float stick = hp(nz, v.z[0], 0.25f) * std::exp(-ms * 0.45f);
                return fade * (sine(v.ph[0], pitch) * 0.95f + 0.25f * sine(v.ph[1], pitch * 1.59f)) * v.env + stick * 0.55f * hit;
            }
            case dHat: case dOpenHat:
            {
                const float x = metal(v, 1.6f) * 0.8f + nz * 0.5f;
                return hp(hp(x, v.z[0], 0.32f), v.z[1], 0.32f) * v.env * (0.62f + 0.75f * hit * std::exp(-ms * 0.35f));
            }
            case dRide:
            {
                const float x = metal(v, 1.25f) + nz * 0.15f;
                const float ping = sine(v.ph[5], 3100.0f / sr_);
                return hp(x, v.z[0], 0.5f) * v.env * (0.30f + 0.5f * hit * std::exp(-ms * 0.4f)) + ping * v.env2 * 0.25f;
            }
            case dStack:
            {
                // two trashy cymbals pressed together: ring-modulated metal and noise, gone at once
                const float x = metal(v, 1.9f) * (0.6f + nz) + nz * 0.35f;
                return hp(x, v.z[0], 0.14f) * (0.55f * v.env + 0.6f * v.env2 + 0.6f * hit * std::exp(-ms * 0.35f));
            }
            case dCrash:
            {
                const float x = metal(v, 1.37f) * 0.45f + nz * 0.75f;
                return hp(x, v.z[0], 0.42f) * (0.6f * v.env + 0.4f * v.env2 + 0.7f * hit * std::exp(-ms * 0.30f)) * 0.75f;
            }
            case dTriangle:
            {
                const float hi = 2.0f * p.triBright;
                return fade * (0.42f * sine(v.ph[0], v.f) * v.env + 0.28f * sine(v.ph[1], v.f * 1.873f) * v.env
                               + hi * (0.22f * sine(v.ph[2], std::min(0.45f, v.f * 2.757f)) + 0.15f * sine(v.ph[3], std::min(0.45f, v.f * 3.914f))) * v.env2
                               + hi * 0.35f * hp(nz, v.z[0], 0.5f) * std::exp(-ms * 0.8f)) * 0.8f;
            }
            case dWail:
            {
                // a fuzzy "wah-ooh": a buzzing source that scoops up a quarter tone and through two vowels
                const float t = std::min(1.0f, (float)v.n / (0.45f * p.wailLen * sr_));
                const float vib = 0.04f * p.wailVib * mpc::dsp::fastSin01((float)v.n * 5.5f / sr_);
                v.ph[0] += v.f * (0.80f + 0.2293f * std::min(1.0f, t * 3.0f) + vib); if (v.ph[0] >= 1) v.ph[0] -= 1;
                const float src = (2.0f * v.ph[0] - 1.0f) + 0.15f * nz;
                const float c1 = mpc::dsp::kTwoPi * (820.0f - 460.0f * t) / sr_, c2 = mpc::dsp::kTwoPi * (1350.0f - 550.0f * t) / sr_;
                v.z[0] += c1 * v.z[1]; v.z[1] += c1 * (src - v.z[0] - 0.18f * v.z[1]);
                v.z[2] += c2 * v.z[3]; v.z[3] += c2 * (src - v.z[2] - 0.14f * v.z[3]);
                const float a = std::min(1.0f, (float)v.n / (0.03f * sr_));
                return mpc::dsp::fastTanh((v.z[1] + 0.7f * v.z[3]) * 2.2f * a * v.env) * 0.6f;
            }
            default: return 0.0f;
        }
    }
};

} // namespace qdt
