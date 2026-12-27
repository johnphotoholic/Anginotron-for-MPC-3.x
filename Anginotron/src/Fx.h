// Fx.h - amp / pedal chain and the shared room.
#pragma once
#include "dsp/math.h"
#include "dsp/delay_line.h"
#include "dsp/onepole.h"
#include <cmath>

namespace qdt {

// One peaking / low-pass / high-pass section (standard audio-EQ formulas).
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0.0f; }
    void norm(float B0, float B1, float B2, float A0, float A1, float A2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
    void peak(float f, float db, float q, float sr)
    {
        const float A = std::pow(10.0f, db / 40.0f), w = mpc::dsp::kTwoPi * f / sr, c = std::cos(w), al = std::sin(w) / (2.0f * q);
        norm(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void low(float f, float q, float sr)
    {
        const float w = mpc::dsp::kTwoPi * f / sr, c = std::cos(w), al = std::sin(w) / (2.0f * q);
        norm(0.5f * (1 - c), 1 - c, 0.5f * (1 - c), 1 + al, -2 * c, 1 - al);
    }
    float process(float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y;
        return y;
    }
};

// The speaker end of the rig: three EQ bumps and a steep top.
struct CabVoice { float lowCut; float f1, g1, q1, f2, g2, q2; float top, topQ, top2, top2Q; float emph; float warm; };
// Roland JC-120 style: clean, solid state, a scooped middle and a glassy edge.
constexpr CabVoice kJazzCombo = { 170.0f, 260.0f, -4.0f, 0.8f, 2300.0f, 4.0f, 0.9f, 3700.0f, 0.75f, 6200.0f, 0.8f, 0.8f, 4.2f };
// Solid-state bass head into a 4x10: tight lows, scooped low mids, metallic attack.
constexpr CabVoice kBassStack = { 34.0f, 420.0f, -5.0f, 0.7f, 2300.0f, 5.0f, 0.9f, 4200.0f, 0.8f, 6500.0f, 0.7f, 0.5f, 1.5f };

// Pedals into an amp: sub octave, octave fuzz -> a RAT-style distortion (treble pushed into an op-amp that runs
// out of bandwidth as the gain rises, then hard diode clipping, 2x oversampled) -> tone -> cabinet.
class Amp
{
public:
    void prepare(float sr, const CabVoice& v)
    {
        sr_ = sr;
        emph_ = v.emph; warm_ = v.warm; cWarm_ = 1.0f - std::exp(-mpc::dsp::kTwoPi * 300.0f / sr);
        cHp_ = 1.0f - std::exp(-mpc::dsp::kTwoPi * v.lowCut / sr);
        cEm_ = 1.0f - std::exp(-mpc::dsp::kTwoPi * 1000.0f / sr);
        cSub_ = 1.0f - std::exp(-mpc::dsp::kTwoPi * 260.0f / sr);
        eq_[0].peak(v.f1, v.g1, v.q1, sr); eq_[1].peak(v.f2, v.g2, v.q2, sr); eq_[2].low(v.top, v.topQ, sr); eq_[3].low(v.top2, v.top2Q, sr);
        reset();
    }
    void reset()
    {
        hp_ = tone_ = dc_ = dcO_ = prev_ = ds_ = em_ = op_ = sa_ = sb_ = so_ = env_ = wa_ = 0.0f; flip_ = 1.0f; high_ = false;
        for (Biquad& q : eq_) q.reset();
    }
    void set(float drive, float tone, float octave, float sub = 0.0f)
    {
        gain_ = std::pow(220.0f, drive);
        level_ = 0.95f / std::pow(gain_, 0.42f);
        dirt_ = std::min(1.0f, drive * 5.0f);
        bias_ = 0.08f * dirt_; rest_ = clip(bias_);
        cOp_ = 1.0f - std::exp(-mpc::dsp::kTwoPi * std::min(16000.0f, 900000.0f / gain_) / sr_);
        cTone_ = 1.0f - std::exp(-mpc::dsp::kTwoPi * 500.0f * std::pow(28.0f, tone) / sr_);
        oct_ = octave; sub_ = sub;
    }
    void process(float* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            float v = x[i];
            hp_ += cHp_ * (v - hp_); v -= hp_;
            wa_ += cWarm_ * (v - wa_); v = 0.45f * (v + warm_ * wa_);     // the pickup's body: the fundamental leads the harmonics
            const float r = std::fabs(v);
            if (sub_ > 0.001f)
            {
                // an analogue octave divider: a flip-flop on the filtered note, shaped by its envelope
                sa_ += cSub_ * (v - sa_); sb_ += cSub_ * (sa_ - sb_);
                env_ += (std::fabs(sb_) > env_ ? 0.02f : 0.0006f) * (std::fabs(sb_) - env_);
                if (!high_ && sb_ > 0.25f * env_) { high_ = true; flip_ = -flip_; }
                else if (high_ && sb_ < -0.25f * env_) high_ = false;
                so_ += 0.5f * cSub_ * (flip_ * env_ - so_);
                v += sub_ * 3.0f * so_;
            }
            dcO_ += 0.004f * (r - dcO_);
            v += oct_ * (1.8f * (r - dcO_) - 0.6f * v);            // rectifier: an octave up
            em_ += cEm_ * (v - em_);
            v += emph_ * dirt_ * 1.4f * (v - em_);                 // the RAT's treble push, only when driven
            op_ += cOp_ * (v * gain_ - op_);
            const float in = op_;
            const float y0 = clip(0.5f * (prev_ + in) + bias_) - rest_, y1 = clip(in + bias_) - rest_;   // rest_: silence in, silence out
            prev_ = in;
            const float y = 0.25f * ds_ + 0.5f * y0 + 0.25f * y1;
            ds_ = y1;
            dc_ += 0.002f * (y - dc_);
            tone_ += cTone_ * ((y - dc_) * level_ - tone_);
            x[i] = eq_[3].process(eq_[2].process(eq_[1].process(eq_[0].process(tone_))));
        }
    }
private:
    static float clip(float x) { const float q = x * x; return x / std::sqrt(std::sqrt(1.0f + q * q)); }   // a hard-ish diode knee
    float sr_ = 44100, emph_ = 1, cHp_ = 0, cEm_ = 0, cSub_ = 0, cOp_ = 1, cTone_ = 0.5f;
    float hp_ = 0, tone_ = 0, dc_ = 0, dcO_ = 0, prev_ = 0, ds_ = 0, em_ = 0, op_ = 0, sa_ = 0, sb_ = 0, so_ = 0, env_ = 0, flip_ = 1;
    float bias_ = 0, rest_ = 0;
    float warm_ = 0, cWarm_ = 0, wa_ = 0;
    bool high_ = false;
    float gain_ = 1, level_ = 1, dirt_ = 0, oct_ = 0, sub_ = 0;
    Biquad eq_[4];
};

// The combo's two speakers: one dry, one through a slowly moving short delay, which makes a guitar wide.
class Spread
{
public:
    void prepare(float sr) { sr_ = sr; reset(); }
    void reset() { for (float& b : buf_) b = 0.0f; w_ = 0; ph_ = 0.0f; }
    void process(float x, float width, float& l, float& r)
    {
        ph_ += 0.6f / sr_; if (ph_ >= 1.0f) ph_ -= 1.0f;
        const float d = (0.0068f + 0.0011f * mpc::dsp::fastSin01(ph_)) * sr_;
        const int di = (int)d; const float t = d - (float)di;
        buf_[w_] = x;
        const float y = buf_[(w_ - di) & 1023] * (1.0f - t) + buf_[(w_ - di - 1) & 1023] * t;
        w_ = (w_ + 1) & 1023;
        l = x + 0.35f * width * (y - x);            // correlation about 0.4 at full width, as on a stereo-miked combo
        r = x + width * (y - x);
    }
private:
    float buf_[1024] = {}; int w_ = 0; float sr_ = 44100.0f, ph_ = 0.0f;
};

// A small, dark four-line room (feedback delay network with a Householder mix).
class Room
{
public:
    void prepare(double sr)
    {
        k_ = (float)sr / 44100.0f;
        for (int i = 0; i < 4; ++i)
        {
            line_[i].prepare((int)(kLen[i] * k_) + 16);
            damp_[i].setCutoff(4200.0f, sr);
            fb_[i] = std::pow(10.0f, -3.0f * kLen[i] / (0.9f * 44100.0f));      // about 0.9 s
        }
    }
    void reset() { for (auto& l : line_) l.reset(); for (auto& d : damp_) d.reset(); }
    void process(float in, float& L, float& R)
    {
        float v[4]; float sum = 0.0f;
        for (int i = 0; i < 4; ++i) { v[i] = line_[i].readInt((int)(kLen[i] * k_)); sum += v[i]; }
        sum *= 0.5f;
        for (int i = 0; i < 4; ++i) line_[i].write(((i & 1) ? -in : in) + damp_[i].process(v[i] - sum) * fb_[i]);
        L = v[0] + v[2]; R = v[1] + v[3];
    }
private:
    static constexpr float kLen[4] = { 887.0f, 1151.0f, 1493.0f, 1787.0f };
    mpc::dsp::DelayLine line_[4];
    mpc::dsp::OnePoleLP damp_[4];
    float fb_[4] = {}, k_ = 1.0f;
};
constexpr float Room::kLen[4];

} // namespace qdt
