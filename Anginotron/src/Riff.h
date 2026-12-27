// Riff.h - the riff writer: turns a riff number, a meter and a quarter-tone scale into
// bass / guitar / drum patterns on a 1/16 grid. No audio here.
//
// The recipe (general habits of loop-based microtonal math rock, no transcriptions):
//   * the bar is cut into uneven groups of eighths (7/8 = 2+2+3) and every group start is accented
//   * a short motif over one static root repeats like a mantra; the last bar of the cycle turns it around
//   * group starts are approached by quarter-tone chromatic runs, twice as long as ordinary ones
//   * bass and guitar 1 share the riff; guitar 2 answers in thirds or in a 3-against-the-bar pattern
//   * the drums either follow the groups or play a square 4/4 across the riff (polymeter)
#pragma once
#include "dsp/noise.h"
#include <algorithm>
#include <cmath>

namespace qdt {

struct Meter { const char* name; int nGroups; int g[10]; };   // groups in eighth notes
static const Meter kMeters[] = {
    { "4/4 (3+3+2)", 3, { 3, 3, 2 } },
    { "5/8 (3+2)",   2, { 3, 2 } },
    { "5/4",         4, { 3, 3, 2, 2 } },
    { "7/8 (2+2+3)", 3, { 2, 2, 3 } },
    { "7/8 (3+2+2)", 3, { 3, 2, 2 } },
    { "7/4",         4, { 4, 4, 3, 3 } },
    { "9/8 (2223)",  4, { 2, 2, 2, 3 } },
    { "10/4",        6, { 3, 3, 4, 3, 3, 4 } },
    { "11/8 (3332)", 4, { 3, 3, 3, 2 } },
    { "12/8",        4, { 3, 3, 3, 3 } },
    { "13/8",        5, { 3, 3, 3, 2, 2 } },
    { "15/8 (4443)", 4, { 4, 4, 4, 3 } },
    { "17/4",        9, { 4, 4, 4, 4, 4, 4, 4, 3, 3 } },
};
constexpr int kNumMeters = 13;

struct Scale { const char* name; int n; int q[24]; };          // quarter tones above the root
static const Scale kScales[] = {
    { "All 24",      24, { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23 } },
    { "Neutral",      7, { 0, 3, 7, 10, 14, 17, 21 } },        // 3/4-tone steps: neutral 2nd, 3rd, 6th, 7th
    { "Rast",         7, { 0, 4, 7, 10, 14, 18, 21 } },
    { "Bayati",       7, { 0, 3, 6, 10, 14, 16, 20 } },
    { "Saba",         7, { 0, 3, 6, 8, 14, 16, 20 } },
    { "Bent Major",   8, { 0, 1, 4, 8, 11, 14, 18, 22 } },
    { "Bent Blues",   7, { 0, 6, 7, 10, 13, 14, 20 } },
    { "Major",        7, { 0, 4, 8, 10, 14, 18, 22 } },
    { "Minor",        7, { 0, 4, 6, 10, 14, 16, 20 } },
};
constexpr int kNumScales = 9;

inline int floorDiv(int a, int b) { int q = a / b; return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q; }
inline int degreeToQt(const Scale& s, int d) { const int o = floorDiv(d, s.n); return s.q[d - o * s.n] + 24 * o; }

// The nearest scale note (ties go down).
inline int snapQt(const Scale& s, int q)
{
    const int o = floorDiv(q, 24), r = q - 24 * o;
    int best = 0, bd = 99;
    for (int i = 0; i <= s.n; ++i)
    {
        const int v = i < s.n ? s.q[i] : 24;
        const int d = std::abs(v - r);
        if (d < bd) { bd = d; best = v; }
    }
    return best + 24 * o;
}

constexpr int kRest = -999;
constexpr int kMaxSteps = 160;
constexpr int kOwnSteps = 16;
constexpr int kOwnOff = -8;

enum DrumPad { dKick = 0, dSnare, dHat, dOpenHat, dGhost, dRim, dTamb, dCowbell, dLowTom, dMidTom, dHighTom, dRide,
               dCrash, dStack, dTriangle, dWail, kDrumPads };

struct NoteStep { int q = kRest; int len = 0; float vel = 0.0f; };  // quarter tones from the root, length in 1/16
struct Pattern
{
    int barSteps = 14, cycleSteps = 56;
    NoteStep bass[kMaxSteps], gtrA[kMaxSteps], gtrB[kMaxSteps];
    float drum[kDrumPads][kMaxSteps];
};

struct RiffSpec
{
    int riff = 1, meter = 3, scale = 1, feel = 1;
    int density = 50;                 // %
    int own[kOwnSteps] = {};
    bool operator==(const RiffSpec& o) const
    {
        if (riff != o.riff || meter != o.meter || scale != o.scale || feel != o.feel || density != o.density) return false;
        for (int i = 0; i < kOwnSteps; ++i) if (own[i] != o.own[i]) return false;
        return true;
    }
};

inline void setLengths(NoteStep* line, int n, int maxLen)
{
    for (int i = 0; i < n; ++i)
    {
        if (line[i].q == kRest) continue;
        int l = 1;
        while (l < maxLen && i + l < n && line[i + l].q == kRest) ++l;
        line[i].len = l;
    }
}

inline void buildPattern(const RiffSpec& sp, Pattern& p)
{
    const Meter& m = kMeters[std::min(std::max(sp.meter, 0), kNumMeters - 1)];
    const Scale& sc = kScales[std::min(std::max(sp.scale, 0), kNumScales - 1)];
    // The chromatic set would make every "degree" a quarter tone; riffs then walk the neutral scale
    // and use the full 24 only for approaches.
    const Scale& walk = sp.scale == 0 ? kScales[1] : sc;
    int eighths = 0; for (int i = 0; i < m.nGroups; ++i) eighths += m.g[i];
    const int bar = eighths * 2;
    const int bars = eighths <= 15 ? 4 : 2;
    p.barSteps = bar;
    p.cycleSteps = bar * bars;
    const int N = p.cycleSteps;
    for (int i = 0; i < kMaxSteps; ++i) { p.bass[i] = p.gtrA[i] = p.gtrB[i] = NoteStep(); }
    for (auto& d : p.drum) for (float& v : d) v = 0.0f;

    const float dens = (float)sp.density * 0.01f;
    mpc::dsp::Xorshift32 rng((uint32_t)(sp.riff + 1) * 2654435761u ^ 0x51ED270Bu);
    for (int i = 0; i < 8; ++i) rng.next();
    auto chance = [&](float c) { return rng.nextFloat() < c; };

    int start[11]; { int s = 0; for (int i = 0; i < m.nGroups; ++i) { start[i] = s; s += m.g[i] * 2; } start[m.nGroups] = s; }

    if (sp.riff == 0)
    {
        // Own riff: 16 knobs, one per eighth note; bars longer than 16 eighths go round again.
        for (int i = 0; i < N; i += 2)
        {
            const int d = sp.own[((i % bar) / 2) % kOwnSteps];
            if (d <= kOwnOff) continue;
            bool acc = false; for (int g = 0; g < m.nGroups; ++g) acc = acc || start[g] == i % bar;
            p.gtrA[i].q = degreeToQt(sc, d);
            p.gtrA[i].vel = acc ? 1.0f : 0.75f;
        }
    }
    else
    {
        NoteStep motif[2][80];                      // [0] the mantra bar, [1] the turnaround
        for (int v = 0; v < 2; ++v)
        {
            if (v == 1) for (int i = 0; i < bar; ++i) motif[1][i] = motif[0][i];
            const int firstGroup = v == 0 ? 0 : std::max(1, m.nGroups / 2);
            static const int kHome[] = { 0, 0, 2, 4, 1, -1, 3, 7 };
            int target[11];
            for (int g = 0; g < m.nGroups; ++g)
                target[g] = degreeToQt(walk, g == 0 ? 0 : kHome[(int)(rng.nextFloat() * 8.0f) & 7]);
            target[m.nGroups] = 0;
            for (int g = firstGroup; g < m.nGroups; ++g)
            {
                const int s = start[g], len = start[g + 1] - s;
                for (int k = 0; k < len; ++k) motif[v][s + k] = NoteStep();
                motif[v][s].q = target[g];
                motif[v][s].vel = 1.0f;
                int degree = 0;
                for (int k = 1; k < len; ++k)       // inner notes step around the walk scale
                {
                    const bool on8 = (k & 1) == 0;
                    if (!chance(on8 ? 0.35f + 0.6f * dens : 0.55f * dens * dens)) continue;
                    degree += chance(0.5f) ? 1 : -1;
                    motif[v][s + k].q = snapQt(walk, target[g]) + (degreeToQt(walk, degree));
                    motif[v][s + k].vel = on8 ? 0.78f : 0.62f;
                }
                if (chance(0.35f + 0.4f * dens))    // quarter-tone approach into the next group
                {
                    const int run = std::min(len / 2 - 0, chance(0.5f) ? 3 : 2);
                    const int dir = chance(0.6f) ? -1 : 1;
                    const int stride = len >= 6 && dens < 0.6f ? 2 : 1;
                    for (int r = 1; r <= run; ++r)
                    {
                        const int at = len - r * stride;
                        if (at < 1) break;
                        motif[v][s + at].q = target[g + 1] + dir * r;
                        motif[v][s + at].vel = 0.7f;
                    }
                }
            }
        }
        for (int b = 0; b < bars; ++b)
            for (int i = 0; i < bar; ++i) p.gtrA[b * bar + i] = motif[b == bars - 1 ? 1 : 0][i];
    }

    if (sp.riff != 0)
        for (int i = 0; i < N; ++i)                 // keep generated riffs inside about two octaves
        {
            if (p.gtrA[i].q == kRest) continue;
            while (p.gtrA[i].q > 32) p.gtrA[i].q -= 24;
            while (p.gtrA[i].q < -12) p.gtrA[i].q += 24;
        }

    // bass: the riff in unison, thinned to the eighths when the riff is busy
    for (int i = 0; i < N; ++i)
    {
        if (p.gtrA[i].q == kRest || ((i & 1) && dens < 0.75f)) continue;
        p.bass[i] = p.gtrA[i];
        while (p.bass[i].q > 16) p.bass[i].q -= 24;  // stay on the low strings
        while (p.bass[i].q < -8) p.bass[i].q += 24;
    }

    // guitar 2: thirds above the riff, or a chord-tone pattern every 3 sixteenths across the bar line
    const bool cross = (sp.riff % 2) == 1;
    static const int kArp[] = { 7, 9, 11, 9, 8, 11 };
    for (int i = 0, h = 0; i < N; ++i)
    {
        if (cross)
        {
            if (i % 3) continue;
            p.gtrB[i].q = degreeToQt(walk, kArp[(h + sp.riff / 2) % 6]);
            p.gtrB[i].vel = (h % 4) == 0 ? 0.9f : 0.65f;
            ++h;
        }
        else if (p.gtrA[i].q != kRest && !(i & 1))
        {
            p.gtrB[i].q = snapQt(walk, p.gtrA[i].q + 7) + 24;
            while (p.gtrB[i].q > 48) p.gtrB[i].q -= 24;
            p.gtrB[i].vel = p.gtrA[i].vel * 0.85f;
        }
    }
    setLengths(p.bass, N, 6);
    setLengths(p.gtrA, N, 6);
    setLengths(p.gtrB, N, 4);

    // ---- drums (a separate random stream, so Density or the scale never changes the groove's identity)
    mpc::dsp::Xorshift32 dr((uint32_t)(sp.riff + 7) * 40503u ^ 0x2545F491u);
    for (int i = 0; i < 8; ++i) dr.next();
    float kickR[16], ghostR[16];
    for (int i = 0; i < 16; ++i) { kickR[i] = dr.nextFloat(); ghostR[i] = dr.nextFloat(); }
    auto hit = [&](int d, int i, float v) { if (i >= 0 && i < N) p.drum[d][i] = std::max(p.drum[d][i], v); };
    for (int i = 0; i < N; ++i)
    {
        const int inBar = i % bar, beat = (i / 4) % 4, sub = i % 4;
        if (sp.feel == 0)                                        // Follow: the groups decide
        {
            int g = 0; while (g + 1 < m.nGroups && start[g + 1] <= inBar) ++g;
            const int k = inBar - start[g];
            const int len = start[g + 1] - start[g];
            if (k == 0) hit((g & 1) ? dSnare : dKick, i, (g & 1) ? 0.95f : 1.0f);
            if (k == 4 && len >= 6) hit((g & 1) ? dKick : dSnare, i, 0.8f);
        }
        else if (sp.feel == 1)                                   // Square: 4/4 against the riff
        {
            if (sub == 0) hit((beat & 1) ? dSnare : dKick, i, 1.0f);
        }
        else if (sp.feel == 2)                                   // Four: four on the floor
        {
            if (sub == 0) { hit(dKick, i, 1.0f); if (beat & 1) hit(dSnare, i, 0.85f); }
            if (sub == 2) hit(dOpenHat, i, 0.6f);
        }
        else if (sub == 0)                                       // Half time
        {
            if (beat == 0) hit(dKick, i, 1.0f);
            if (beat == 2) hit(dSnare, i, 1.0f);
        }
        const int c = (sp.feel == 0 ? inBar : i) % 16;
        if (p.drum[dKick][i] == 0.0f && p.drum[dSnare][i] == 0.0f)
        {
            if (kickR[c] < 0.10f + 0.22f * dens) hit(dKick, i, 0.75f);
            else if (ghostR[c] < 0.45f * dens) hit(dGhost, i, 0.5f + 0.3f * ghostR[c]);
        }
        if (!(sp.feel == 2 && sub == 2) && ((i & 1) == 0 || dens > 0.7f))
            hit(dHat, i, sub == 0 ? 0.8f : (sub == 2 ? 0.55f : 0.35f));
        if (inBar == 0 && (i / bar) % 2 == 1) hit(dTriangle, i, 0.6f);
    }
    hit(dCrash, 0, 0.8f);
    if (bars > 1) hit(dStack, (bars - 1) * bar, 0.85f);          // a dry cymbal stack announces the turnaround
    if (sp.feel == 0 || sp.feel == 2)
        for (int i = 4; i < N; i += 8) hit(dTamb, i, 0.55f);      // tambourine on the hi-hat
    static const int kFill[3][4] = { { dHighTom, dMidTom, dLowTom, dLowTom }, { dSnare, dSnare, dMidTom, dLowTom },
                                     { dLowTom, dHighTom, dLowTom, dSnare } };
    const int f = sp.riff % 3;
    for (int k = 0; k < 4; ++k) hit(kFill[f][k], N - 4 + k, 0.8f + 0.05f * (float)k);
}

} // namespace qdt
