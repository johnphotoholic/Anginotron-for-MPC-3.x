// Steps.h - the user's own drum and bass patterns: up to 160 sixteenths, shown 16 at a time.
//
// The patterns are bytes in atomics: the touch screen may write a step on one thread while the audio thread plays it.
#pragma once
#include "Riff.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <vector>

namespace qdt {

constexpr int kSeqSteps = 160, kSeqCols = 16, kSeqRows = 8, kSeqPages = 10;
constexpr int kNumLengths = 7;                                       // 1, 2, 4, 8 bars; 16, 32, 64 steps

// How many steps a pattern has, and which of them a page of the grid shows.
struct SeqShape
{
    int steps = 16, bar = 16, pages = 1;
    bool bars = false;                                               // counted in bars of the meter, or in plain steps
    const Meter* meter = &kMeters[0];

    SeqShape(int meterIndex, int length)
    {
        meter = &kMeters[std::min(std::max(meterIndex, 0), kNumMeters - 1)];
        length = std::min(std::max(length, 0), kNumLengths - 1);
        bars = length < 4;
        if (!bars) { steps = 16 << (length - 4); pages = steps / 16; return; }
        bar = 0;
        for (int i = 0; i < meter->nGroups; ++i) bar += 2 * meter->g[i];
        int n = 1 << length;
        while (n > 1 && (n * bar > kSeqSteps || n * chunks() > kSeqPages)) n /= 2;
        steps = n * bar;
        pages = n * chunks();
    }
    int chunks() const { return (bar + 15) / 16; }                   // pages per bar: a page never crosses a bar line
    int first(int page) const { return bars ? (page / chunks()) * bar + 16 * (page % chunks()) : 16 * page; }
    int count(int page) const { return bars ? std::min(16, bar - 16 * (page % chunks())) : 16; }

    enum { kNone = 0, kPlain, kGroup, kBar };                        // what a column looks like
    int kind(int step) const
    {
        if (step >= steps) return kNone;
        int at = step % bar;
        if (at == 0) return kBar;
        if (!bars) return at % 4 == 0 ? kGroup : kPlain;
        for (int g = 0; g < meter->nGroups && at >= 0; ++g) { if (at == 0) return kGroup; at -= 2 * meter->g[g]; }
        return kPlain;
    }
};

enum StepLevel { sOff = 0, sSoft, sNormal, sAccent };
inline float levelVel(int level) { return level == sSoft ? 0.45f : level == sAccent ? 1.0f : 0.78f; }
inline int velLevel(float v) { return v < 0.52f ? sSoft : v > 0.9f ? sAccent : sNormal; }

struct DrumSteps
{
    std::atomic<uint8_t> level[kDrumPads][kSeqSteps];
    DrumSteps() { clear(); }
    void clear() { for (auto& p : level) for (auto& s : p) s.store(0, std::memory_order_relaxed); }
    bool empty() const { for (auto& p : level) for (auto& s : p) if (s.load(std::memory_order_relaxed)) return false; return true; }
    void copyFrom(const DrumSteps& o) { for (int p = 0; p < kDrumPads; ++p) for (int s = 0; s < kSeqSteps; ++s) level[p][s].store(o.level[p][s].load(std::memory_order_relaxed), std::memory_order_relaxed); }
    int at(int pad, int s) const { return level[pad][s].load(std::memory_order_relaxed); }
    void put(int pad, int s, int v) { level[pad][s].store((uint8_t)v, std::memory_order_relaxed); }
};

// One note per step: quarter tones above the root (-24..72), length in steps, level. Packed so a note is never half written.
struct BassNote { int level = 0, len = 1, q = 0; };
struct BassSteps
{
    std::atomic<uint32_t> note[kSeqSteps];
    BassSteps() { clear(); }
    void clear() { for (auto& n : note) n.store(0, std::memory_order_relaxed); }
    bool empty() const { for (auto& n : note) if (n.load(std::memory_order_relaxed)) return false; return true; }
    void copyFrom(const BassSteps& o) { for (int s = 0; s < kSeqSteps; ++s) note[s].store(o.note[s].load(std::memory_order_relaxed), std::memory_order_relaxed); }
    BassNote at(int s) const
    {
        const uint32_t v = note[s].load(std::memory_order_relaxed);
        BassNote n; n.level = (int)(v & 3u); n.len = std::max(1, (int)((v >> 8) & 255u)); n.q = (int)((v >> 16) & 255u) - 24;
        return n;
    }
    void put(int s, const BassNote& n)
    {
        note[s].store(n.level == 0 ? 0u : (uint32_t)n.level | (uint32_t)std::min(kSeqSteps, std::max(1, n.len)) << 8
                                          | (uint32_t)(std::min(72, std::max(-24, n.q)) + 24) << 16, std::memory_order_relaxed);
    }
    // a note stops where the next one starts
    int lengthAt(int s, int steps) const
    {
        const int len = at(s).len;
        for (int k = 1; k < len; ++k) if (at((s + k) % steps).level) return k;
        return len;
    }
};

// Both patterns as bytes in the project: only the steps that are set
inline void saveSteps(const DrumSteps& d, const BassSteps& b, std::vector<uint8_t>& out)
{
    out.push_back(1);                                                // layout of this block
    std::vector<uint8_t> hits, notes;
    for (int p = 0; p < kDrumPads; ++p)
        for (int s = 0; s < kSeqSteps; ++s)
            if (const int v = d.at(p, s)) { hits.push_back((uint8_t)(p | v << 4)); hits.push_back((uint8_t)s); }
    for (int s = 0; s < kSeqSteps; ++s)
    {
        const BassNote n = b.at(s);
        if (n.level) { notes.push_back((uint8_t)s); notes.push_back((uint8_t)n.level); notes.push_back((uint8_t)n.len); notes.push_back((uint8_t)(n.q + 24)); }
    }
    const size_t nh = hits.size() / 2, nn = notes.size() / 4;
    out.push_back((uint8_t)(nh & 255)); out.push_back((uint8_t)(nh >> 8)); out.push_back((uint8_t)nn);
    out.insert(out.end(), hits.begin(), hits.end());
    out.insert(out.end(), notes.begin(), notes.end());
}

inline void loadSteps(const uint8_t* in, size_t size, DrumSteps& d, BassSteps& b)
{
    if (size < 4 || in[0] != 1) return;
    const size_t nh = in[1] | (size_t)in[2] << 8, nn = in[3];
    if (size < 4 + nh * 2 + nn * 4) return;
    d.clear(); b.clear();
    in += 4;
    for (size_t i = 0; i < nh; ++i, in += 2) if (in[1] < kSeqSteps) d.put(in[0] & 15, in[1], (in[0] >> 4) & 3);
    for (size_t i = 0; i < nn; ++i, in += 4)
        if (in[0] < kSeqSteps) { BassNote n; n.level = in[1] & 3; n.len = in[2]; n.q = (int)in[3] - 24; b.put(in[0], n); }
}

} // namespace qdt
