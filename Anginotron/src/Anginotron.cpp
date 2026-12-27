// Anginotron - a quarter-tone band in one instrument, for the MPC.
//
//   pads / MIDI ──► Pads + Layout (24 notes per octave) ──► lead strings ─► ring mod ─► amp ─► tremolo ─┐
//                                                      ├──► bass strings ───────────────► amp ──────────┤
//   transport ──► step clock ──► riff + meter + layers ┼──► guitar 1, guitar 2 ─► ring mod ─► amps ─────┤
//                                                      └──► drum kit (16 sounds) ───────────────────────┤
//                                                               delay, room ◄──────── mix ◄─────────────┘
//                                                                    └────────► limiter, Volume ─► out L/R
//
// Riff.h writes the patterns, Strings.h is the string model, Drums.h the kit, Fx.h the amp and room,
// Show.h the three musicians on the screen (they run on a thread of their own), Steps.h the user's own drum and
// bass patterns, TapBus.h the way a part reaches another MPC track.
//
// Realtime notes: buffers are allocated in prepare(); a new riff is computed on the audio thread only when a
// sequencer setting changes (a few microseconds, no allocation); coefficients are updated every 64 samples.

#include "mpc_plugin.h"
#include "dsp/math.h"
#include "dsp/smoother.h"
#include "dsp/noise.h"
#include "dsp/onepole.h"
#include "dsp/delay_line.h"
#include "Riff.h"
#include "Strings.h"
#include "Drums.h"
#include "Fx.h"
#include "Show.h"
#include "CountIn.h"
#include "Steps.h"
#include "TapBus.h"

#include <cmath>
#include <string>
#include <vector>

using namespace mpc::dsp;
using namespace qdt;

namespace {

// Indices, ids and order are permanent once projects exist. Append new parameters at the end.
enum ParamIndex
{
    kVolume = 0,                                   // dB (parameter 0: harmless when the MPC nudges it)
    kPads, kLayout, kRoot, kScale,                 // what the pads play
    kLeadLevel, kGtrLevel, kBassLevel, kDrumLevel, // mix
    kRun, kMeter, kFeel, kBuild,                   // sequencer: groove
    kRiff, kDensity, kSwing, kMove,                // sequencer: riff
    kOnBass, kOnDrums, kOnGtrA, kOnGtrB,           // sequencer: loop layers
    kDrive, kTone, kPick, kOctave,                 // guitar tone
    kSustain, kMute, kGlide, kBend,                // guitar strings (kSustain, kBassSustain: only the riff's notes since 1.3.1, not on the screen)
    kRing, kRingFreq, kTrem, kDelay,               // guitar pedals
    kBassDrive, kBassTone, kBassSustain, kBassSub, // bass
    kKickTune, kTomTune, kSnap, kDamp,             // drums
    kCrunch, kRoom, kHuman, kDrumWidth,            // kit and room
    kStep0,                                        // own riff: 16 eighth notes
    kBends = kStep0 + kOwnSteps, kStaccato, kSubOct, kRingSweep,   // added in 1.1
    kAnim, kShowGtr, kShowTri, kShowDrm,           // added in 1.2: the musicians on the screen
    // added in 1.3
    kAttack,
    kTriLevel, kTriTune, kTriRing, kTriBright, kTriPan, kTriEcho, kTriPlay, kTriGag,
    kWailLevel, kWailTune, kWailLen, kWailVib,
    kDSeq, kDLen, kDRec, kDDraw, kDBank, kDPage, kDPages, kDPlay,
    kBSeq, kBLen, kBRec, kBDraw, kBNote, kBPage, kBPages, kBPlay, kBLow,
    kDCopy, kDRiff, kDClear, kDUndo, kBCopy, kBRiff, kBClear, kBUndo, kBUp, kBDown,    // buttons: on for a moment
    kDCol0,                                                          // the grids as the screen shows them
    kBCol0 = kDCol0 + kSeqCols,
    kBRow0 = kBCol0 + kSeqCols,
    kDCell0 = kBRow0 + kSeqRows,
    kBCell0 = kDCell0 + kSeqRows * kSeqCols,
    kRelease = kBCell0 + kSeqRows * kSeqCols,        // added in 1.3.1
    kGenerate, kStart,                             // added in 1.3.2: kRun as a lit button and a choice (see syncGrids)
    kDPaste, kBPaste, kDClip, kBClip,              // paste a bar; lit while a bar has been copied
    kBassRelease,
    kCountIn, kCountOn,                            // added in 1.3.3: the MPC's count-in; no preset touches these two
    kNumParams
};

const char* const kPadNames[]    = { "Split", "Lead", "Bass", "Drums" };
const char* const kLayoutNames[] = { "Quarter", "Scale", "Piano", "Snap" };
const char* const kRootNames[]   = { "C", "C+", "C#", "C#+", "D", "D+", "D#", "D#+", "E", "E+", "F", "F+",
                                     "F#", "F#+", "G", "G+", "G#", "G#+", "A", "A+", "A#", "A#+", "B", "B+" };   // + = a quarter tone up
const char* const kRunNames[]    = { "Off", "MPC Play", "Hold Pad", "Free" };
const char* const kFeelNames[]   = { "Follow", "Square 4/4", "Four Floor", "Half Time" };
const char* const kBuildNames[]  = { "Off", "1 Cycle", "2 Cycles", "4 Cycles" };
const char* const kMoveNames[]   = { "Static", "Quarter Up", "Sway", "Third Lift" };
const char* const kTriPlayNames[] = { "Off", "With Riff", "Every Bar", "Accents", "Off-Beats", "Eighths" };
const char* const kGagNames[]    = { "Off", "On Hits", "Now and Then", "Show-Off" };
const char* const kLenNames[]    = { "1 Bar", "2 Bars", "4 Bars", "8 Bars", "16 Steps", "32 Steps", "64 Steps" };
const char* const kDrawNames[]   = { "Soft", "Normal", "Accent" };
const char* const kCountNames[]  = { "Off", "1 Bar", "2 Bars" };
const char* const kCountOnNames[] = { "Record", "Record + Play" };
const char* const kBankNames[]   = { "Kit", "Toms + More" };
const int kNoteLens[]            = { 1, 2, 3, 4, 6, 8 };
const char* const kNoteNames[]   = { "1 Step", "2 Steps", "3 Steps", "4 Steps", "6 Steps", "8 Steps" };
const int kMoves[4][4]           = { { 0, 0, 0, 0 }, { 0, 1, 2, 1 }, { 0, 1, 0, -1 }, { 0, 0, 6, 10 } };   // quarter tones per cycle

// Build: which loops are running in each stage (bass 1, drums 2, guitar one 4, guitar two 8)
const int kStages[8] = { 1, 1 | 4, 1 | 2 | 4, 15, 15, 2 | 4, 1 | 2 | 8, 15 };

// What a cell of a grid shows. The host's button sees "on" from the middle of the range upwards.
enum CellFrame { cOff = 0, cTail, cUnused, cSoft, cNormal, cAccent, kCellFrames };

constexpr int kChunk = 64;
constexpr float kSubMix = 1.3f;
constexpr float kHeldRing = 10.0f;                   // seconds a played string rings while its key is down
constexpr int kLeadStrings = 6, kGtrStrings = 3, kBassStrings = 3;

std::vector<std::string> names(const char* const* n, int c) { return std::vector<std::string>(n, n + c); }

} // namespace

class Anginotron : public mpc::Plugin
{
public:
    Anginotron() : mpc::Plugin(makeInfo())
    {
        std::vector<std::string> scales, meters;
        for (const Scale& s : kScales) scales.push_back(s.name);
        for (const Meter& m : kMeters) meters.push_back(m.name);
        using namespace mpc;
        addParam(floatParam ("volume",    "Volume",    -48.0f, 6.0f, -4.0f, "dB", 1));
        addParam(choiceParam("pads",      "Pads",      names(kPadNames, 4), 0));
        addParam(choiceParam("layout",    "Layout",    names(kLayoutNames, 4), 0));
        addParam(choiceParam("root",      "Root",      names(kRootNames, 24), 8));
        addParam(choiceParam("scale",     "Scale",     scales, 1));
        addParam(floatParam ("lead_lvl",  "Lead",       0.0f, 100.0f, 80.0f, "%", 0));
        addParam(floatParam ("gtr_lvl",   "Guitars",    0.0f, 100.0f, 70.0f, "%", 0));
        addParam(floatParam ("bass_lvl",  "Bass",       0.0f, 100.0f, 80.0f, "%", 0));
        addParam(floatParam ("drum_lvl",  "Drums",      0.0f, 100.0f, 80.0f, "%", 0));
        addParam(choiceParam("run",       "Run",       names(kRunNames, 4), 0));
        addParam(choiceParam("meter",     "Meter",     meters, 3));
        addParam(choiceParam("feel",      "Drum Feel", names(kFeelNames, 4), 1));
        addParam(choiceParam("build",     "Loop Build", names(kBuildNames, 4), 0));
        addParam(intParam   ("riff",      "Riff",       0, 99, 1));
        addParam(floatParam ("density",   "Density",    0.0f, 100.0f, 50.0f, "%", 0));
        addParam(floatParam ("swing",     "Swing",      0.0f, 60.0f, 0.0f, "%", 0));
        addParam(choiceParam("move",      "Root Move", names(kMoveNames, 4), 0));
        addParam(boolParam  ("on_bass",   "Bass Loop",  true));
        addParam(boolParam  ("on_drums",  "Drum Loop",  true));
        addParam(boolParam  ("on_gtr1",   "Guitar 1",   true));
        addParam(boolParam  ("on_gtr2",   "Guitar 2",   true));
        addParam(floatParam ("drive",     "Drive",      0.0f, 100.0f, 55.0f, "%", 0));
        addParam(floatParam ("tone",      "Tone",       0.0f, 100.0f, 60.0f, "%", 0));
        addParam(floatParam ("pick",      "Pick Pos",   5.0f, 50.0f, 18.0f, "%", 0));
        addParam(floatParam ("octave",    "Octave Fuzz", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(floatParam ("sustain",   "Riff Sustain", 0.3f, 12.0f, 4.0f, "s", 1, 0.5f));
        addParam(floatParam ("mute",      "Palm Mute",  0.0f, 100.0f, 10.0f, "%", 0));
        addParam(floatParam ("glide",     "Slide",      0.0f, 400.0f, 0.0f, "ms", 0));
        addParam(intParam   ("bend",      "Bend Range", 1, 24, 4));
        addParam(floatParam ("ring",      "Ring Mod",   0.0f, 100.0f, 0.0f, "%", 0));
        addParam(logParam   ("ringfreq",  "Ring Freq",  20.0f, 3000.0f, 220.0f, "Hz", 0));
        addParam(floatParam ("trem",      "Tremolo",    0.0f, 100.0f, 0.0f, "%", 0));
        addParam(floatParam ("delay",     "Delay",      0.0f, 100.0f, 15.0f, "%", 0));
        addParam(floatParam ("b_drive",   "Bass Drive", 0.0f, 100.0f, 25.0f, "%", 0));
        addParam(floatParam ("b_tone",    "Bass Tone",  0.0f, 100.0f, 22.0f, "%", 0));
        addParam(floatParam ("b_sustain", "Riff Bass Sustain", 0.2f, 8.0f, 2.0f, "s", 1, 0.5f));
        addParam(floatParam ("b_sub",     "Bass Sub",   0.0f, 100.0f, 30.0f, "%", 0));
        addParam(intParam   ("kick_tune", "Kick Tune", -24, 24, 0));
        addParam(intParam   ("tom_tune",  "Kit Tune",  -24, 24, 0));
        addParam(floatParam ("snap",      "Snare Snap", 0.0f, 100.0f, 50.0f, "%", 0));
        addParam(floatParam ("damp",      "Damping",    0.0f, 100.0f, 65.0f, "%", 0));
        addParam(floatParam ("crunch",    "Kit Crunch", 0.0f, 100.0f, 35.0f, "%", 0));
        addParam(floatParam ("room",      "Room",       0.0f, 100.0f, 12.0f, "%", 0));
        addParam(floatParam ("human",     "Humanize",   0.0f, 100.0f, 20.0f, "%", 0));
        addParam(floatParam ("width",     "Kit Width",  0.0f, 100.0f, 70.0f, "%", 0));
        // An own riff to start from (Riff = Own): scale degrees, one per eighth note
        static const int kOwnDefault[kOwnSteps] = { 0, 1, 0, 2, 3, 2, 1, 0, 0, 4, 3, 2, 1, -1, 0, kOwnOff };
        for (int i = 0; i < kOwnSteps; ++i)
            addParam(intParam(("step" + std::to_string(i + 1)).c_str(), ("Step " + std::to_string(i + 1)).c_str(), kOwnOff, 16, kOwnDefault[i]));

        addParam(floatParam ("bends",     "Riff Bends", 0.0f, 100.0f, 30.0f, "%", 0));
        addParam(floatParam ("staccato",  "Staccato",   0.0f, 100.0f, 30.0f, "%", 0));
        addParam(floatParam ("sub_oct",   "Sub Octave", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(floatParam ("ring_sweep", "Ring Sweep", 0.0f, 100.0f, 0.0f, "%", 0));

        // The pictures of the three musicians. The plugin moves the last three itself; they are no automation targets.
        addParam(boolParam  ("anim",      "Animation",  true));
        const auto picture = [this](const char* id, const char* name, int frames)
        {
            Param p = intParam(id, name, 0, frames - 1, 0);
            p.automatable = false;
            addParam(p);
        };
        picture("show_gtr", "Show Guitar",   kGtrFrames);
        picture("show_tri", "Show Triangle", kTriFrames);
        picture("show_drm", "Show Drums",    kDrmFrames);

        addParam(floatParam ("attack",    "Attack",      0.0f, 100.0f, 60.0f, "%", 0));
        addParam(floatParam ("tri_lvl",   "Tri Level",   0.0f, 100.0f, 70.0f, "%", 0));
        addParam(intParam   ("tri_tune",  "Tri Tune",  -24, 24, 0));
        addParam(floatParam ("tri_ring",  "Tri Ring",    10.0f, 250.0f, 100.0f, "%", 0));
        addParam(floatParam ("tri_brt",   "Tri Bright",  0.0f, 100.0f, 50.0f, "%", 0));
        addParam(floatParam ("tri_pan",   "Tri Pan",   -50.0f, 50.0f, 25.0f, "", 0));
        addParam(floatParam ("tri_echo",  "Tri Echo",    0.0f, 100.0f, 0.0f, "%", 0));
        addParam(choiceParam("tri_play",  "Tri Plays",   names(kTriPlayNames, 6), 1));
        addParam(choiceParam("tri_gag",   "Gags",        names(kGagNames, 4), 2));
        addParam(floatParam ("wail_lvl",  "Wail Level",  0.0f, 100.0f, 70.0f, "%", 0));
        addParam(intParam   ("wail_tune", "Wail Tune", -24, 24, 0));
        addParam(floatParam ("wail_len",  "Wail Length", 30.0f, 300.0f, 100.0f, "%", 0));
        addParam(floatParam ("wail_vib",  "Wail Vibrato", 0.0f, 100.0f, 50.0f, "%", 0));

        // The two step sequencers. Only On and Length are automation targets: a tap on the grid must never be
        // recorded as automation and come back by itself.
        const auto quiet = [this](mpc::Param p) { p.automatable = false; addParam(p); };
        for (int part = 0; part < 2; ++part)
        {
            const std::string id = part ? "b" : "d", nm = part ? "Bass " : "Drum ";
            const auto i = [&](const char* k) { return id + k; };
            const auto t = [&](const char* k) { return nm + k; };
            addParam(boolParam(i("_seq").c_str(), t("Seq").c_str(), false));
            addParam(choiceParam(i("_len").c_str(), t("Length").c_str(), names(kLenNames, kNumLengths), 1));
            quiet(boolParam(i("_rec").c_str(), t("Rec").c_str(), false));
            if (part == 0)
            {
                quiet(choiceParam("d_draw", "Drum Draw", names(kDrawNames, 3), 1));
                quiet(choiceParam("d_bank", "Drum Rows", names(kBankNames, 2), 0));
            }
            else
            {
                quiet(choiceParam("b_draw", "Bass Draw", names(kDrawNames + 1, 2), 0));
                quiet(choiceParam("b_note", "Note Length", names(kNoteNames, 6), 1));
            }
            quiet(intParam(i("_page").c_str(), t("Page").c_str(), 0, kSeqPages - 1, 0));
            quiet(intParam(i("_pages").c_str(), t("Pages").c_str(), 0, kSeqPages - 1, 1));
            quiet(intParam(i("_play").c_str(), t("Playhead").c_str(), 0, kSeqCols, 0));
            if (part == 1) quiet(intParam("b_low", "Lowest Row", -24, 72, 0));
        }
        static const char* const kButtons[][2] = { { "d_copy", "Drum Copy" }, { "d_riff", "Drums From Riff" }, { "d_clear", "Drum Clear" }, { "d_undo", "Drum Undo" },
                                                   { "b_copy", "Bass Copy" }, { "b_riff", "Bass From Riff" }, { "b_clear", "Bass Clear" }, { "b_undo", "Bass Undo" },
                                                   { "b_up", "Rows Up" }, { "b_down", "Rows Down" } };
        for (const auto& b : kButtons) quiet(boolParam(b[0], b[1], false));

        // Programs: the defaults with a few values changed.
        // The first one is the blank page: no riff and no drum pattern, for recording your own playing on the MPC.
        program("Empty (Record)",   {});
        program("Three Triangles",  { {kRun, 1} });
        program("Seventeen Steps",  { {kRun, 1}, {kMeter, 12}, {kRiff, 12}, {kFeel, 0}, {kDensity, 40}, {kRoot, 4}, {kDrive, 62}, {kBuild, 1} });
        program("Dotted March",     { {kRun, 1}, {kMeter, 7}, {kRiff, 23}, {kScale, 5}, {kFeel, 2}, {kMove, 3}, {kDrive, 45}, {kTrem, 40}, {kDensity, 60} });
        program("Quarter Up",       { {kRun, 1}, {kMeter, 6}, {kRiff, 8}, {kScale, 3}, {kMove, 1}, {kFeel, 0}, {kMute, 35}, {kOctave, 35}, {kRoot, 9} });
        program("Mantra Motor",     { {kRun, 1}, {kMeter, 4}, {kRiff, 31}, {kScale, 6}, {kFeel, 2}, {kDensity, 75}, {kMute, 55}, {kSustain, 2}, {kBuild, 2}, {kBassDrive, 60} });
        program("Ring Ritual",      { {kRun, 1}, {kMeter, 9}, {kRiff, 44}, {kScale, 4}, {kFeel, 3}, {kRing, 45}, {kRingFreq, 330}, {kRingSweep, 35}, {kDelay, 40}, {kRoom, 40}, {kDensity, 35} });
        program("Fretless Solo",    { {kPads, 1}, {kLayout, 1}, {kRun, 0}, {kGlide, 70}, {kSustain, 9}, {kDrive, 70}, {kDelay, 30}, {kMute, 0}, {kRoom, 25} });
        program("Own Riff",         { {kRun, 1}, {kRiff, 0}, {kMeter, 3}, {kGtrLevel, 65} });

        // The visible part of the grids. Added after the programs: choosing one leaves the patterns alone.
        const auto row = [&](const char* id, const char* name, int count, int max, auto start)
        {
            for (int k = 1; k <= count; ++k) quiet(intParam((id + std::to_string(k)).c_str(), (name + std::to_string(k)).c_str(), 0, max, start(k - 1)));
        };
        const SeqShape shape(getInt(kMeter), getInt(kDLen));
        const auto column = [&](int c) { return c < shape.count(0) ? shape.kind(c) : 0; };
        const auto none = [](int) { return 0; };
        row("d_col", "D Col ", kSeqCols, 3, column);
        row("b_col", "B Col ", kSeqCols, 3, column);
        row("b_row", "B Row ", kSeqRows, 127, [&](int k) { return getInt(kRoot) + degreeToQt(kScales[getInt(kScale)], getInt(kBLow) + kSeqRows - 1 - k) + 24; });
        row("d_cell", "D Cell ", kSeqRows * kSeqCols, kCellFrames - 1, none);
        row("b_cell", "B Cell ", kSeqRows * kSeqCols, kCellFrames - 1, none);

        addParam(logParam("release", "Release", 0.04f, 5.0f, 0.5f, "s", 2));   // how long a lead note is heard after its key is let go

        // Run, taken apart for the screen. Run itself stays what counts: presets, projects and automation use it.
        addParam(boolParam  ("generate", "Generate", false));
        addParam(choiceParam("start",    "Start",    names(kRunNames + 1, 3), 0));
        quiet(boolParam("d_paste", "Drum Paste", false));
        quiet(boolParam("b_paste", "Bass Paste", false));
        quiet(boolParam("d_clip",  "Drum Bar Copied", false));
        quiet(boolParam("b_clip",  "Bass Bar Copied", false));
        addParam(logParam("b_release", "Bass Release", 0.04f, 5.0f, 0.5f, "s", 2));
        quiet(choiceParam("count_in", "Count-In", names(kCountNames, 3), 1));
        quiet(choiceParam("count_on", "Count-In At", names(kCountOnNames, 2), 0));
    }

    void prepare(double sampleRate, int maxBlockSize) override
    {
        (void)maxBlockSize;
        sr_ = (float)sampleRate;
        ampLead_.prepare(sr_, kJazzCombo);
        ampA_.prepare(sr_, kJazzCombo);
        ampB_.prepare(sr_, kJazzCombo);
        ampBass_.prepare(sr_, kBassStack);
        wideLead_.prepare(sr_); wideA_.prepare(sr_); wideB_.prepare(sr_);
        kit_.prepare(sr_);
        room_.prepare(sampleRate);
        delay_[0].prepare((int)(2.1f * sr_)); delay_[1].prepare((int)(2.1f * sr_));
        for (auto& f : delayLp_) f.setCutoff(2800.0f, sampleRate);
        vol_.setTime(20.0f, sampleRate);
        delayTime_.setTime(80.0f, sampleRate);
        envRel_ = std::exp(-1.0f / (0.012f * sr_)); slowUp_ = 1.0f - std::exp(-1.0f / (0.007f * sr_));
        ready_ = true;
        reset();
        taps_.open();
        showThread_.start(&Anginotron::showTick, this);
    }

    void reset() override
    {
        for (auto& v : lead_) v.reset();
        for (auto& v : gtrA_) v.reset();
        for (auto& v : gtrB_) v.reset();
        for (auto& v : bass_) v.reset();
        for (auto& b : bassLp_) b.reset();
        wideLead_.reset(); wideA_.reset(); wideB_.reset();
        ampLead_.reset(); ampA_.reset(); ampB_.reset(); ampBass_.reset();
        kit_.reset();
        if (ready_) { room_.reset(); delay_[0].reset(); delay_[1].reset(); }
        for (auto& f : delayLp_) f.reset();
        numPending_ = 0;
        skipBass_ = -1; recKey_ = -1;
        for (long long& s : skipDrum_) s = -1;
        for (auto& c : held2_) for (float& x : c) x = 0.0f;
        clock_ = 0; running_ = false; freePos_ = 0.0; nextStep_ = 0; lastPos_ = 0.0;
        held_ = 0; numKeys_ = 0; holdQ_ = 0; bendNorm_ = 0.0f; vibrato_ = 0.0f; subLp_ = subLp2_ = 0.0f; ringPhase_ = vibPhase_ = ringLfo_ = 0.0f;
        for (float& t : tremGain_) t = 1.0f;
        vol_.snap(dbToGain(get(kVolume)));
        delayTime_.snap(delaySamples(120.0f));
        stage_.held.store(0, std::memory_order_relaxed);
        stage_.refresh.store(true, std::memory_order_relaxed);       // a loaded project may hold an old picture
    }

    void process(mpc::ProcessContext& ctx) override
    {
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        const int n = ctx.numFrames;
        if (!ready_) return;
        readParams(ctx);
        if (const uint32_t c = commands_.exchange(0)) command(c);
        taps_.begin();
        tapAt_ = 0;

        // ---- where the band is ------------------------------------------------------------------
        const double stepsPerSample = (double)bpm_ / 60.0 * 4.0 / (double)sr_;
        int m = 0, at = 0;
        const mpc::Transport& tr = ctx.transport;
        CountIn::In ci;
        ci.playing = tr.playing && tr.ppqValid; ci.recording = tr.recording;
        ci.ppq = tr.ppqPos; ci.barStart = tr.barStartPpq;
        ci.bar = tr.timeSigNumerator > 0 && tr.timeSigDenominator > 0 ? 4.0 * tr.timeSigNumerator / tr.timeSigDenominator : 4.0;
        ci.beats = n * stepsPerSample / 4.0;
        ci.bars = getInt(kCountIn); ci.onPlay = getInt(kCountOn) == 1;
        const bool counted = countIn_.waiting();
        const bool hostRunning = !countIn_.waits(ci) && ci.playing;
        const bool afterCount = counted && hostRunning;               // this block is the first one after a count-in
        while (at < n)
        {
            while (m < ctx.numMidiEvents && ctx.midi[m].sampleOffset <= at) midi(ctx.midi[m++]);
            int end = std::min(n, at + kChunk);
            if (m < ctx.numMidiEvents) end = std::min(end, std::max(at + 1, ctx.midi[m].sampleOffset));

            const bool host = run_ == 1 || (run_ == 0 && ownSteps_);      // Run = Off: only the user's own steps follow Play
            const bool run = host ? hostRunning : (run_ == 3 || (run_ == 2 && held_ > 0));
            double pos = host ? ctx.transport.ppqPos * 4.0 + (double)at * stepsPerSample : freePos_;
            // The MPC loops its sequence: notes that ring over the loop point keep ringing, and a step that falls on
            // the loop's end is the step at its start.
            const double loopLen = (ctx.transport.cycleEndPpq - ctx.transport.cycleStartPpq) * 4.0;
            const bool looping = host && ctx.transport.cycling && loopLen >= 1.0;
            const double loopEnd = ctx.transport.cycleEndPpq * 4.0;
            if (run && running_ && looping && std::fabs(pos + loopLen - lastPos_) < 0.5)
            {
                nextStep_ -= (long long)std::llround(loopLen);
                lastPos_ -= loopLen;
            }
            if (run)
            {
                if (!running_ || std::fabs(pos - lastPos_) > 0.5)
                {
                    // the first block after a count-in may begin a little past the step that has to sound
                    const double late = afterCount && at == 0 && host ? 0.45 : 1.0e-4;
                    nextStep_ = (long long)std::ceil(pos - late);
                    releaseBand(); numPending_ = 0;
                    if (afterCount && at == 0 && host) keepEarly(nextStep_, 0.5 / stepsPerSample);
                }
                // steps that fall inside this chunk become pending hits with their own sample time
                const double endPos = pos + (double)(end - at) * stepsPerSample;
                while (stepTime(nextStep_) < endPos)
                {
                    const double when = std::max(0.0, (stepTime(nextStep_) - pos) / stepsPerSample);
                    long long s = nextStep_;
                    if (looping && (double)s >= loopEnd - 1.0e-3 && pos < loopEnd) s -= (long long)std::llround(loopLen);
                    step(s, clock_ + at + (long long)when);
                    ++nextStep_;
                }
                lastPos_ = endPos;
                if (!host) freePos_ = endPos;
            }
            else if (running_) { releaseBand(); numPending_ = 0; if (run_ == 2) freePos_ = 0.0; }
            running_ = run;

            firePending(clock_ + at);
            if (numPending_ > 0) end = (int)std::min<long long>(end, std::max<long long>(at + 1, pending_[0].time - clock_));
            // (a shortened chunk is fine: the next one starts where this one ends, and its steps are already queued)
            if (run) { lastPos_ = pos + (double)(end - at) * stepsPerSample; if (!host) freePos_ = lastPos_; }
            render(outL + at, outR ? outR + at : nullptr, end - at);
            at = end;
        }
        while (m < ctx.numMidiEvents) midi(ctx.midi[m++]);
        clock_ += n;
        taps_.end(n, TapBus::stampOf(ctx.transport.playing, ctx.transport.ppqPos));
        holdBack(outL, outR, n);
        seqStep_.store(running_ ? (int)(nextStep_ - 1) : -1, std::memory_order_relaxed);

        uint32_t held = numKeys_ > 0 ? Stage::kPadLead : 0;
        for (const auto& v : bass_) if (v.key >= 0 && v.held && v.active) held |= Stage::kPadBass;
        stage_.held.store(held, std::memory_order_relaxed);
    }

    // Own steps show the note they play, tunes show quarter tones, Riff 0 is the user's own.
    bool formatValue(int index, float plain, std::string& out) override
    {
        const int v = (int)std::lround(plain);
        if (index == kRiff) { out = v == 0 ? std::string("Own") : std::to_string(v); return true; }
        if (index == kBend) { out = std::to_string(v) + "/4 tone"; return true; }
        if (index == kKickTune || index == kTomTune) { out = (v > 0 ? "+" : "") + std::to_string(v) + "/4"; return true; }
        if (index == kTriTune || index == kWailTune) { out = (v > 0 ? "+" : "") + std::to_string(v) + "/4"; return true; }
        if (index == kTriPan) { out = v == 0 ? std::string("Centre") : std::to_string(std::abs(v)) + (v < 0 ? " L" : " R"); return true; }
        if (index == kDPage || index == kBPage) { out = std::to_string(v + 1); return true; }
        if (index >= kBRow0 && index < kBRow0 + kSeqRows)
        {
            const int q = v - 24, o = floorDiv(q, 24);
            out = std::string(kRootNames[q - 24 * o]) + std::to_string(o + 1);
            return true;
        }
        if (index >= kStep0 && index < kStep0 + kOwnSteps)
        {
            if (v <= kOwnOff) { out = "Rest"; return true; }
            const int q = getInt(kRoot) + degreeToQt(kScales[mpc::clamp(getInt(kScale), 0, kNumScales - 1)], v);
            const int o = floorDiv(q, 24);
            out = std::string(kRootNames[q - 24 * o]) + std::to_string(o + 1);
            return true;
        }
        return false;
    }

    // A tap on the screen. Steps go straight into the pattern; the show thread then brings the screen in line.
    void parameterChanged(int index, float value) override
    {
        if (showing_.load() && pthread_equal(pthread_self(), showId_)) return;
        for (int k = 0; k < 3; ++k) if (index == kAsked[k]) asked_[k].store(value);
        if (index < kDRec) return;
        const bool on = value >= 0.5f;
        if (index == kGenerate)
        {
            if (on == (getInt(kRun) != 0) || again(index, 150)) return;
            moveRun(on ? getInt(kStart) + 1 : 0);
            return;
        }
        if (index == kStart) { if (getInt(kRun) != 0) moveRun(getInt(kStart) + 1); return; }
        if (index == kDRec || index == kBRec) { if (on) { commands_.fetch_or(index == kDRec ? kKeepDrums : kKeepBass); turnOn(index == kDRec ? kDSeq : kBSeq); } return; }
        if (index >= kDCopy && index <= kBDown)
        {
            // one touch can arrive as two presses up to 150 ms apart
            if (on && !again(index, 250)) commands_.fetch_or(1u << (index - kDCopy));
            return;
        }
        if (index == kDPaste || index == kBPaste)
        {
            if (on && !again(index, 250)) commands_.fetch_or(index == kDPaste ? kCmdDrumPaste : kCmdBassPaste);
            return;
        }
        if (index < kDCell0 || index >= kBCell0 + kSeqRows * kSeqCols || again(index, 120)) return;   // the rest are cells
        const bool lit = value >= 0.5f * (kCellFrames - 1);
        const bool bass = index >= kBCell0;
        const int cell = index - (bass ? kBCell0 : kDCell0), row = cell / kSeqCols, col = cell % kSeqCols;
        const SeqShape shape(getInt(kMeter), getInt(bass ? kBLen : kDLen));
        const int page = std::min(getInt(bass ? kBPage : kDPage), shape.pages - 1);
        if (col >= shape.count(page)) return;
        const int step = shape.first(page) + col;
        if (!bass)
        {
            const int pad = getInt(kDBank) * kSeqRows + row;
            if (lit && drumSteps_.empty()) turnOn(kDSeq);
            drumSteps_.put(pad, step, lit ? getInt(kDDraw) + 1 : 0);
            return;
        }
        if (!lit) { if (rowOf(bassSteps_.at(step).q) == row) bassSteps_.put(step, BassNote()); return; }
        if (bassSteps_.empty()) turnOn(kBSeq);
        BassNote n;
        n.level = getInt(kBDraw) + sNormal; n.len = kNoteLens[getInt(kBNote)];
        n.q = degreeToQt(kScales[mpc::clamp(getInt(kScale), 0, kNumScales - 1)], getInt(kBLow) + kSeqRows - 1 - row);
        bassSteps_.put(step, n);
    }

    void saveExtraState(std::vector<uint8_t>& out) override { saveSteps(drumSteps_, bassSteps_, out); }
    void loadExtraState(const uint8_t* data, size_t size) override
    {
        // Every value of the project has just come through parameterChanged() as if it had been tapped. Put right what
        // that may have moved: the patterns, and the three switches that other controls move.
        wantDrums_.store(false); wantBass_.store(false);
        for (int k = 0; k < 3; ++k) if (asked_[k].load() >= 0.0f) set(kAsked[k], asked_[k].load());
        loadSteps(data, size, drumSteps_, bassSteps_);
        undoDrums_.copyFrom(drumSteps_); undoBass_.copyFrom(bassSteps_);   // Undo never brings back the old project
        set(kDRec, 0.0f); set(kBRec, 0.0f);                          // never start a project recording
        commands_.store(0); wantDrums_.store(false); wantBass_.store(false);   // a button pressed just before belongs to the old project
        cycleLen_[0].store(-1); cycleLen_[1].store(-1);
    }

private:
    struct Hit { long long time; int what; int q; int len; float vel; bool bent = false; };   // what: 0..15 drum, 16 bass, 17 gtr 1, 18 gtr 2

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name         = "Anginotron";
        info.vendor       = "yourmind music";
        info.uniqueId     = MPC_FOURCC('Y', 'm', 'A', 't');
        info.version      = 1303;
        info.isInstrument = true;
        info.numInputs    = 0;
        info.numOutputs   = 2;
        info.tailSamples  = 44100 * 4;
        return info;
    }

    void program(const char* name, std::initializer_list<std::pair<int, float>> changes)
    {
        std::vector<float> v;
        for (int i = 0; i < numParams() && i < kCountIn; ++i) v.push_back(param(i).def);
        for (const auto& c : changes) v[(size_t)c.first] = c.second;
        addProgram(name, v);
    }

    float pct(int p) const { return get(p) * 0.01f; }
    float delaySamples(float bpm) const { return std::min(2.0f * sr_, 0.75f * 60.0f / std::max(30.0f, bpm) * sr_); }   // 3/16

    void readParams(const mpc::ProcessContext& ctx)
    {
        bpm_ = (ctx.transport.tempoValid && ctx.transport.bpm > 1.0) ? (float)ctx.transport.bpm : 120.0f;
        run_ = getInt(kRun); pads_ = getInt(kPads); layout_ = getInt(kLayout);
        root_ = getInt(kRoot); scale_ = mpc::clamp(getInt(kScale), 0, kNumScales - 1);
        swing_ = pct(kSwing) * 0.5; human_ = pct(kHuman); build_ = getInt(kBuild); move_ = mpc::clamp(getInt(kMove), 0, 3);
        layers_ = (getBool(kOnBass) ? 1 : 0) | (getBool(kOnDrums) ? 2 : 0) | (getBool(kOnGtrA) ? 4 : 0) | (getBool(kOnGtrB) ? 8 : 0);

        RiffSpec sp;
        sp.riff = getInt(kRiff); sp.meter = getInt(kMeter); sp.scale = scale_; sp.feel = getInt(kFeel);
        sp.density = getInt(kDensity);
        for (int i = 0; i < kOwnSteps; ++i) sp.own[i] = getInt(kStep0 + i);
        if (!patternValid_ || !(sp == spec_)) { spec_ = sp; buildPattern(spec_, pat_); patternValid_ = true; }

        const float drive = pct(kDrive), tone = pct(kTone), oct = pct(kOctave);
        ampLead_.set(drive, tone, oct, pct(kSubOct));
        ampA_.set(drive * 0.92f, tone * 0.9f, oct * 0.6f);
        ampB_.set(drive * 0.6f, std::min(1.0f, tone * 1.1f), 0.0f);
        ampBass_.set(pct(kBassDrive) * 0.85f, 0.8f, 0.0f);
        const float bc = 110.0f * std::pow(2.0f, 5.0f * pct(kBassTone));      // Bass Tone: 110 Hz (all sub) to 3.5 kHz
        bassLp_[0].low(bc, 0.6f, sr_); bassLp_[1].low(bc * 1.1f, 0.9f, sr_);
        bends_ = pct(kBends); staccato_ = pct(kStaccato); ringSweep_ = pct(kRingSweep);
        pick_ = pct(kPick); sustain_ = get(kSustain); release_ = 2.0f * get(kRelease); bassRelease_ = 2.0f * get(kBassRelease);   // heard for about half the time to -60 dB
        mute_ = pct(kMute); glideMs_ = get(kGlide); bendRange_ = get(kBend);
        ring_ = pct(kRing); ringInc_ = get(kRingFreq) / sr_; trem_ = pct(kTrem); delaySend_ = pct(kDelay);
        bassSustain_ = get(kBassSustain); sub_ = pct(kBassSub);
        drums_.kickTune = get(kKickTune); drums_.tomTune = get(kTomTune); drums_.snap = pct(kSnap); drums_.damp = pct(kDamp);
        crunch_ = pct(kCrunch); roomSend_ = pct(kRoom); width_ = pct(kDrumWidth);
        lvLead_ = sq(pct(kLeadLevel)) * 2.3f; lvGtr_ = sq(pct(kGtrLevel)) * 1.4f; lvBass_ = sq(pct(kBassLevel)) * 3.2f; lvDrum_ = sq(pct(kDrumLevel)) * 1.25f; lvTri_ = 0.56f;
        drums_.attack = pct(kAttack);
        drums_.triLevel = sq(pct(kTriLevel)) * 2.0f; drums_.triTune = get(kTriTune); drums_.triRing = pct(kTriRing); drums_.triBright = pct(kTriBright);
        drums_.triPan = 0.5f + pct(kTriPan);
        drums_.wailLevel = sq(pct(kWailLevel)) * 2.0f; drums_.wailTune = get(kWailTune); drums_.wailLen = pct(kWailLen); drums_.wailVib = pct(kWailVib);
        triEcho_ = pct(kTriEcho); triPlay_ = getInt(kTriPlay);
        drumSeq_ = getBool(kDSeq); bassSeq_ = getBool(kBSeq);
        drumLen_ = SeqShape(sp.meter, getInt(kDLen)).steps; bassLen_ = SeqShape(sp.meter, getInt(kBLen)).steps;
        ownSteps_ = drumSeq_ || bassSeq_ || triPlay_ >= 2;
        vol_.setTarget(dbToGain(get(kVolume)));
        delayTime_.setTarget(delaySamples(bpm_));
    }

    // ---- pads and MIDI ------------------------------------------------------------------------------
    // The pitch of a key, in quarter tones from C-1 (MIDI note 0): two per semitone.
    int keyToQt(int note, int zoneStart, int zoneRootMidi) const
    {
        const int base = 2 * zoneRootMidi + root_;
        const Scale& sc = kScales[scale_];
        const int k = note - zoneStart;
        switch (layout_)
        {
            case 1:  return base + degreeToQt(sc, k);                          // Scale: every pad is a scale note
            case 2:  return 2 * (note + (zoneRootMidi - zoneStart));           // Piano: ordinary semitones
            case 3:  return root_ + snapQt(sc, 2 * (note + (zoneRootMidi - zoneStart)) - root_);   // Snap: piano keys pulled to the scale
            default: return base + k;                                          // Quarter: every pad is a quarter tone
        }
    }

    void midi(const mpc::MidiEvent& e)
    {
        if (e.isNoteOn())
        {
            const int note = e.note(); const float vel = (float)e.velocity() / 127.0f;
            int part = pads_, zone = 36;
            if (pads_ == 0) { part = note < 52 ? 3 : (note < 76 ? 2 : 1); zone = note < 76 ? 52 : 76; }
            if (part == 3) { const int pad = (note - 36) & 15; hitDrum(pad, vel); recordDrum(pad, vel); return; }
            // Piano layouts on a full keyboard play the written pitch; in Split the bass zone starts at E1 or C1
            const bool piano = layout_ >= 2;
            const int rootMidi = pads_ == 0 ? (part == 2 ? (piano ? 28 : 24) : (piano ? 52 : 48))
                                            : (part == 2 ? (piano ? 24 : 24) : 36);
            const int q = keyToQt(note, zone, rootMidi);
            if (run_ == 2)      // Hold Pad: the pad plays the whole band, its note is the new root
            {
                if (held_ == 0) freePos_ = 0.0;
                ++held_;
                holdQ_ = q - (2 * rootMidi + root_);
                holdQ_ -= 24 * floorDiv(holdQ_ + 8, 24);
                return;
            }
            stage_.note(part == 2 ? Stage::kPadBass : Stage::kPadLead);
            if (part == 2)
            {
                for (auto& v : bass_) if (v.active && !v.held) v.cut = true;     // the next bass note ends the one ringing on
                startString(bass_, kBassStrings, note, (float)q * 0.5f, vel, 0.2f, 0); recordBass(note, q - 48 - root_, vel);
            }
            else playLead(note, (float)q * 0.5f, vel);
        }
        else if (e.isNoteOff())
        {
            const int note = e.note();
            if (held_ > 0 && !(pads_ == 3 || (pads_ == 0 && note < 52))) --held_;
            for (auto& v : bass_) if (v.key == note && v.held) v.release();
            endBass(note);
            for (int i = 0; i < numKeys_; ++i)
                if (keys_[i].note == note) { for (int k = i + 1; k < numKeys_; ++k) keys_[k - 1] = keys_[k]; --numKeys_; break; }
            for (auto& v : lead_)
                if (v.key == note && v.held)
                {
                    if (glideMs_ > 0.5f && numKeys_ > 0) { v.key = keys_[numKeys_ - 1].note; v.qTarget = keys_[numKeys_ - 1].semis; }   // hammer-off
                    else v.release();
                }
        }
        else if (e.isPitchBend()) bendNorm_ = (float)e.pitchBend() / 8192.0f;
        else if (e.isAftertouch()) vibrato_ = (float)e.data[1] / 127.0f;
        else if (e.isController() && e.controller() == 1) vibrato_ = (float)e.controllerValue() / 127.0f;
        else if (e.isAllNotesOff())
        {
            held_ = 0; numKeys_ = 0;
            for (auto& v : lead_) v.release();
            for (auto& v : bass_) v.release();
        }
    }

    void hitDrum(int pad, float vel)
    {
        kit_.hit(pad, vel, drums_);
        stage_.drum(pad);
    }

    void playLead(int note, float semis, float vel)
    {
        const bool legato = glideMs_ > 0.5f && numKeys_ > 0;
        if (numKeys_ < 16) keys_[numKeys_++] = { note, semis };
        if (legato)
            for (auto& v : lead_)
                if (v.active && v.held) { v.key = note; v.pluck(semis, vel * 0.55f, pick_, sr_, false); return; }
        startString(lead_, kLeadStrings, note, semis, vel, pick_, 0);
    }

    StringVoice& startString(StringVoice* v, int count, int key, float semis, float vel, float pick, int len)
    {
        StringVoice* best = &v[0];
        float score = -1.0e9f;
        for (int i = 0; i < count; ++i)
        {
            float s = !v[i].active ? 1.0e8f : (float)v[i].age + (v[i].held ? 0.0f : 1.0e6f);
            if (v[i].active && v[i].key == key && key >= 0) s = 1.0e9f;            // the same note again: the same string
            if (s > score) { score = s; best = &v[i]; }
        }
        best->key = key;
        best->left = len;
        const bool bass = v == bass_;
        best->pluck(semis, vel, pick, sr_, true, bass ? 0.17f : 0.09f, bass ? 11 : 5);
        best->bendIn = 0.0f;
        return *best;
    }

    // ---- the band -----------------------------------------------------------------------------------
    double stepTime(long long s) const { return (double)s + ((s & 1) ? swing_ : 0.0); }

    void releaseBand()
    {
        for (auto& v : gtrA_) v.release();
        for (auto& v : gtrB_) v.release();
        for (auto& v : bass_) if (v.key < 0) v.release();
    }

    void queue(const Hit& h)
    {
        if (numPending_ >= kMaxPending) return;
        int k = numPending_++;
        while (k > 0 && pending_[k - 1].time > h.time) { pending_[k] = pending_[k - 1]; --k; }
        pending_[k] = h;
    }

    void step(long long s, long long time)
    {
        if (s < 0) return;
        const long long cycle = s / pat_.cycleSteps;
        const int i = (int)(s % pat_.cycleSteps);
        int on = run_ == 0 ? 0 : layers_;
        if (build_ > 0) on &= kStages[(cycle / (1 << (build_ - 1))) % 8];
        const int move = kMoves[move_][cycle % 4] + (run_ == 2 ? holdQ_ : 0);
        const float stepLen = 60.0f / bpm_ * sr_ * 0.25f;
        const float late = human_ * std::min(0.010f * sr_, 0.12f * stepLen);
        auto loose = [&](float v) { return v * (1.0f - 0.25f * human_ * rng_.nextFloat()); };
        auto when = [&] { return time + (long long)(late * rng_.nextFloat()); };
        // The user's own steps take the place of the generated part; each pattern has its own length.
        if (drumSeq_)
        {
            const int k = (int)(s % drumLen_);
            for (int d = 0; d < kDrumPads; ++d)
                if (const int level = drumSteps_.at(d, k))
                {
                    if (skipDrum_[d] == s) skipDrum_[d] = -1;         // just played by hand
                    else queue({ when(), d, 0, 0, loose(levelVel(level)), false });
                }
        }
        else if (on & 2)
            for (int d = 0; d < kDrumPads; ++d)
                if (pat_.drum[d][i] > 0.0f && (d != dTriangle || triPlay_ == 1)) queue({ when(), d, 0, 0, loose(pat_.drum[d][i]), false });
        if (triPlay_ >= 2 && triangleOn(i)) queue({ when(), dTriangle, 0, 0, loose(i % pat_.barSteps == 0 ? 0.9f : 0.65f), false });
        if (bassSeq_)
        {
            const int k = (int)(s % bassLen_);
            const BassNote n = bassSteps_.at(k);
            if (n.level && skipBass_ != s)
                queue({ when(), 16, n.q, std::max(64, (int)(((float)bassSteps_.lengthAt(k, bassLen_) - 0.12f) * stepLen)), loose(levelVel(n.level)), false });
            if (skipBass_ == s) skipBass_ = -1;
        }
        auto note = [&](const NoteStep& ns, int what)
        {
            if (ns.q == kRest) return;
            const float gate = (ns.len <= 1 ? 0.8f : 0.92f) * (1.0f - 0.65f * staccato_);
            // which notes bend is fixed by their place in the riff, so the loop repeats exactly
            const uint32_t h = (uint32_t)(i * 7919 + spec_.riff * 104729 + 13) * 2654435761u;
            const bool bent = what != 18 && ns.vel < 0.95f && (float)(h >> 24) < bends_ * 255.0f;
            queue({ when(), what, ns.q + move, (int)((float)ns.len * stepLen * gate), loose(ns.vel), bent });
        };
        if ((on & 1) && !bassSeq_) note(pat_.bass[i], 16);
        if (on & 4) note(pat_.gtrA[i], 17);
        if (on & 8) note(pat_.gtrB[i], 18);
    }

    // The triangle's own part, from the meter's groups
    bool triangleOn(int i) const
    {
        const int at = i % pat_.barSteps;
        if (triPlay_ == 2) return at == 0;
        if (triPlay_ == 4) return i % 4 == 2;
        if (triPlay_ == 5) return i % 2 == 0;
        const Meter& m = kMeters[mpc::clamp(spec_.meter, 0, kNumMeters - 1)];
        for (int g = 0, s = 0; g < m.nGroups; s += 2 * m.g[g++]) if (at == s) return true;
        return false;
    }

    // ---- the step sequencers ------------------------------------------------------------------------
    enum { kCmdDrumCopy = 1, kCmdDrumRiff = 2, kCmdDrumClear = 4, kCmdDrumUndo = 8, kCmdBassCopy = 16, kCmdBassRiff = 32,
           kCmdBassClear = 64, kCmdBassUndo = 128, kCmdUp = 256, kCmdDown = 512, kKeepDrums = 1 << 10, kKeepBass = 1 << 11,
           kCmdDrumPaste = 1 << 12, kCmdBassPaste = 1 << 13 };

    // Buttons, on the audio thread between two blocks. Undo swaps, so a second Undo brings the change back.
    void command(uint32_t c)
    {
        const SeqShape ds(getInt(kMeter), getInt(kDLen)), bs(getInt(kMeter), getInt(kBLen));
        if (c & kCmdDrumUndo) { scratchDrums_.copyFrom(drumSteps_); drumSteps_.copyFrom(undoDrums_); undoDrums_.copyFrom(scratchDrums_); }
        if (c & (kCmdDrumRiff | kCmdDrumClear | kKeepDrums) || (c & kCmdDrumPaste && clipLen_[0] > 0)) undoDrums_.copyFrom(drumSteps_);
        if (c & (kCmdDrumRiff | kCmdDrumClear)) drumSteps_.clear();
        if (c & kCmdDrumCopy)
        {
            const int from = ds.first(std::min(getInt(kDPage), ds.pages - 1)) / ds.bar * ds.bar;
            for (int p = 0; p < kDrumPads; ++p) for (int s = 0; s < ds.bar; ++s) clipDrums_.put(p, s, drumSteps_.at(p, from + s));
            clipLen_[0] = ds.bar;
        }
        if (c & kCmdDrumPaste && clipLen_[0] > 0)
        {
            // into the bar on the screen; a bar copied in a shorter meter leaves the rest of it empty
            const int to = ds.first(std::min(getInt(kDPage), ds.pages - 1)) / ds.bar * ds.bar;
            for (int p = 0; p < kDrumPads; ++p) for (int s = 0; s < ds.bar; ++s) drumSteps_.put(p, to + s, s < clipLen_[0] ? clipDrums_.at(p, s) : 0);
        }
        if (c & kCmdDrumRiff)
        {
            for (int p = 0; p < kDrumPads; ++p)
                for (int s = 0; s < std::min(kSeqSteps, pat_.cycleSteps); ++s) if (pat_.drum[p][s] > 0.0f) drumSteps_.put(p, s, velLevel(pat_.drum[p][s]));
            turnOn(kDSeq); cycleLen_[0].store(pat_.cycleSteps / pat_.barSteps == 4 ? 2 : 1);
        }
        if (c & kCmdBassUndo) { scratchBass_.copyFrom(bassSteps_); bassSteps_.copyFrom(undoBass_); undoBass_.copyFrom(scratchBass_); }
        if (c & (kCmdBassRiff | kCmdBassClear | kKeepBass) || (c & kCmdBassPaste && clipLen_[1] > 0)) undoBass_.copyFrom(bassSteps_);
        if (c & (kCmdBassRiff | kCmdBassClear)) bassSteps_.clear();
        if (c & kCmdBassCopy)
        {
            const int from = bs.first(std::min(getInt(kBPage), bs.pages - 1)) / bs.bar * bs.bar;
            for (int s = 0; s < bs.bar; ++s) clipBass_.put(s, bassSteps_.at(from + s));
            clipLen_[1] = bs.bar;
        }
        if (c & kCmdBassPaste && clipLen_[1] > 0)
        {
            const int to = bs.first(std::min(getInt(kBPage), bs.pages - 1)) / bs.bar * bs.bar;
            for (int s = 0; s < bs.bar; ++s) bassSteps_.put(to + s, s < clipLen_[1] ? clipBass_.at(s) : BassNote());
        }
        if (c & kCmdBassRiff)
        {
            for (int s = 0; s < std::min(kSeqSteps, pat_.cycleSteps); ++s)
                if (pat_.bass[s].q != kRest) { BassNote n; n.level = velLevel(pat_.bass[s].vel); n.len = pat_.bass[s].len; n.q = pat_.bass[s].q; bassSteps_.put(s, n); }
            turnOn(kBSeq); cycleLen_[1].store(pat_.cycleSteps / pat_.barSteps == 4 ? 2 : 1);
        }
        if (c & (kCmdUp | kCmdDown))
        {
            const int stride = kScales[scale_].n > 12 ? 6 : kScales[scale_].n;    // an octave; six quarter tones in "All 24"
            const int low = getInt(kBLow) + (c & kCmdUp ? stride : -stride);
            const int q = degreeToQt(kScales[scale_], low);
            if (q >= -24 && q <= 48) set(kBLow, (float)low);
        }
    }

    // Recording pads into the steps: the nearest step, which must not sound again right away if it is still to come
    long long nearestStep() const { return std::max(0ll, (long long)std::llround(lastPos_)); }
    void recordDrum(int pad, float vel)
    {
        if (countIn_.waiting()) { early_[pad] = { clock_, vel, 0, 0 }; return; }
        if (!running_ || !drumSeq_ || !getBool(kDRec)) return;
        const long long s = nearestStep();
        drumSteps_.put(pad, (int)(s % drumLen_), velLevel(vel));
        skipDrum_[pad] = s >= nextStep_ ? s : -1;
    }
    void recordBass(int key, int q, float vel)
    {
        if (countIn_.waiting()) { early_[kDrumPads] = { clock_, vel, key, q }; return; }
        if (!running_ || !bassSeq_ || !getBool(kBRec)) return;
        const long long s = nearestStep();
        BassNote n; n.level = std::max((int)sNormal, velLevel(vel)); n.q = q; n.len = 1;
        bassSteps_.put((int)(s % bassLen_), n);
        skipBass_ = s >= nextStep_ ? s : -1;
        recKey_ = key; recStep_ = (int)(s % bassLen_); recFrom_ = lastPos_;
    }
    // A pad played a hair before the end of the count-in was meant for the first step
    void keepEarly(long long first, double samples)
    {
        lastPos_ = (double)first;
        running_ = true;
        for (int k = 0; k <= kDrumPads; ++k)
        {
            const Early e = early_[k];
            early_[k] = Early();
            if (e.vel <= 0.0f || (double)(clock_ - e.at) > samples) continue;
            if (k < kDrumPads) recordDrum(k, e.vel); else recordBass(e.key, e.q, e.vel);
        }
    }
    void endBass(int key)
    {
        if (key != recKey_) return;
        recKey_ = -1;
        BassNote n = bassSteps_.at(recStep_);
        const double len = lastPos_ - recFrom_;                      // negative after a loop: leave it short
        if (n.level == 0 || !running_ || len < 0.0) return;
        n.len = mpc::clamp((int)std::lround(len), 1, bassLen_);
        bassSteps_.put(recStep_, n);
    }

    // Which row of the bass grid a note is on: the scale note at or just below it (-1: not on this page of rows)
    int rowOf(int q, bool* exact = nullptr) const
    {
        const Scale& sc = kScales[mpc::clamp(getInt(kScale), 0, kNumScales - 1)];
        const int low = getInt(kBLow);
        for (int k = 0; k < kSeqRows; ++k)
            if (q >= degreeToQt(sc, low + k) && q < degreeToQt(sc, low + k + 1))
            {
                if (exact) *exact = q == degreeToQt(sc, low + k);
                return kSeqRows - 1 - k;
            }
        return -1;
    }

    // Parameters that the plugin changes itself are set on the show thread, which may tell the host
    static constexpr int kAsked[3] = { kRun, kDSeq, kBSeq };
    void moveRun(int run) { const float a = asked_[0].load(); set(kRun, (float)run); asked_[0].store(a); }   // not the host's doing
    void turnOn(int index) { (index == kDSeq ? wantDrums_ : wantBass_).store(true); }
    bool again(int index, long ms)
    {
        timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        const long long now = (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
        const bool twice = index == lastTap_.exchange(index) && now - lastTapAt_.load() < ms;
        if (!twice) lastTapAt_.store(now);
        return twice;
    }

    void firePending(long long now)
    {
        while (numPending_ > 0 && pending_[0].time <= now)
        {
            const Hit h = pending_[0];
            for (int k = 1; k < numPending_; ++k) pending_[k - 1] = pending_[k];
            --numPending_;
            const float root = 0.5f * (float)(root_ + h.q);
            if (h.what < 16) { hitDrum(h.what, h.vel); continue; }
            stage_.note(h.what == 16 ? Stage::kRiffBass : Stage::kRiffGtr);
            if (h.what == 16) { auto& v = startString(bass_, kBassStrings, -1, 24.0f + root, h.vel, 0.2f, h.len); if (h.bent) v.bendIn = -0.5f; }
            else if (h.what == 17) { auto& v = startString(gtrA_, kGtrStrings, -1, 36.0f + root, h.vel, pick_, h.len); if (h.bent) v.bendIn = -0.5f; }
            else startString(gtrB_, kGtrStrings, -1, 36.0f + root, h.vel, std::min(0.5f, pick_ * 1.6f), h.len);
        }
    }

    // ---- audio --------------------------------------------------------------------------------------
    template <int N> bool strings(StringVoice (&v)[N], float* out, int n, float bend, float slide, float sus, float ring, float mute, float bright)
    {
        bool any = false;
        for (int i = 0; i < n; ++i) out[i] = 0.0f;
        for (auto& s : v)
            if (s.active) { s.control(n, sr_, bend, slide, sus, ring, mute, bright); s.render(out, n, noise_); any = true; }
        return any;
    }

    void render(float* outL, float* outR, int n)
    {
        float lead[kChunk], a[kChunk], b[kChunk], bs[kChunk], dl[kChunk], dr[kChunk], tl[kChunk], tr[kChunk];
        vibPhase_ += 5.6f * (float)n / sr_; if (vibPhase_ >= 1.0f) vibPhase_ -= 1.0f;
        const float vib = vibrato_ * 0.45f * fastSin01(vibPhase_);
        const float bend = bendNorm_ * bendRange_ * 0.5f;
        const float slide = glideMs_ > 0.5f ? 1.0f - std::exp(-(float)n / (glideMs_ * 0.001f * 0.35f * sr_)) : 1.0f;
        strings(lead_, lead, n, bend + vib, slide, kHeldRing, release_, mute_, 0.95f);
        strings(gtrA_, a, n, 0.0f, 1.0f, sustain_, StringVoice::kFingerOff, std::min(1.0f, mute_ + 0.10f), 0.85f);
        strings(gtrB_, b, n, 0.0f, 1.0f, sustain_, StringVoice::kFingerOff, mute_ * 0.5f, 0.95f);
        // the plugin's own bass notes (key -1) have their length from the riff or the steps, played ones from the player
        for (int i = 0; i < n; ++i) bs[i] = 0.0f;
        for (auto& s : bass_)
            if (s.active)
            {
                const bool pad = s.key >= 0;
                s.control(n, sr_, bendBass(), 1.0f, pad ? kHeldRing : bassSustain_, pad ? bassRelease_ : StringVoice::kFingerOff, 0.05f, 0.55f);
                s.render(bs, n, noise_);
            }

        // the ring modulator's own LFO sweeps its frequency by up to an octave each way
        ringLfo_ += 0.9f * (float)n / sr_; if (ringLfo_ >= 1.0f) ringLfo_ -= 1.0f;
        const float sweep = ringSweep_ > 0.001f ? std::pow(2.0f, ringSweep_ * fastSin01(ringLfo_)) : 1.0f;
        if (ring_ > 0.001f)
            for (int i = 0; i < n; ++i)
            {
                ringPhase_ += ringInc_ * sweep; if (ringPhase_ >= 1.0f) ringPhase_ -= 1.0f;
                const float g = 1.0f - ring_ + ring_ * 1.5f * fastSin01(ringPhase_);
                lead[i] *= g; a[i] *= g;
            }
        ampLead_.process(lead, n); ampA_.process(a, n); ampB_.process(b, n);

        // bass: the clean low end stays under the driven tone
        for (int i = 0; i < n; ++i)
        {
            subLp_ += 0.016f * (bs[i] - subLp_); subLp2_ += 0.016f * (subLp_ - subLp2_);
            dl[i] = subLp2_;
        }
        ampBass_.process(bs, n);
        for (int i = 0; i < n; ++i) bs[i] = bassLp_[1].process(bassLp_[0].process(bs[i])) + 0.018f * bs[i] + dl[i] * (0.4f + 3.0f * sub_) * kSubMix;

        for (int i = 0; i < n; ++i) dl[i] = dr[i] = tl[i] = tr[i] = 0.0f;
        kit_.render(dl, dr, tl, tr, n, drums_);

        // tremolo: a rounded chop in sixteenths, in step with the riff while it runs
        const double tp = running_ ? lastPos_ : tremFree_;
        tremFree_ += (double)n * (double)bpm_ * 4.0 / 60.0 / (double)sr_; if (tremFree_ > 1.0e6) tremFree_ = 0.0;
        const float ph = (float)(tp - std::floor(tp));
        const float chop = ph < 0.55f ? 1.0f : 0.0f;
        const float tremTarget = 1.0f - trem_ * (1.0f - chop);
        const float crG = 1.0f + 9.0f * crunch_, crL = 1.0f / (1.0f + 2.6f * crunch_);
        const float side = 0.2f + 0.8f * width_;

        for (int i = 0; i < n; ++i)
        {
            tremGain_[0] += 0.006f * (tremTarget - tremGain_[0]);
            const float t = tremGain_[0];
            const float ld = lead[i] * lvLead_ * t, ga = a[i] * lvGtr_ * t, gb = b[i] * lvGtr_ * 0.8f, bb = bs[i] * lvBass_;
            float kl = dl[i], kr = dr[i];
            const float mid = 0.5f * (kl + kr), sd = 0.5f * (kl - kr) * side;
            kl = mid + sd; kr = mid - sd;
            // Crunch flattens the body of the kit; the first milliseconds of every hit go round it and stand out
            const float peak = std::max(std::fabs(kl), std::fabs(kr));
            fastEnv_ = std::max(peak, fastEnv_ * envRel_);
            slowEnv_ += slowUp_ * (fastEnv_ - slowEnv_);
            const float front = fastEnv_ > 1.0e-5f ? std::max(0.0f, 1.0f - slowEnv_ / fastEnv_) * drums_.attack * 1.1f : 0.0f;
            const float dryL = kl * front, dryR = kr * front;
            if (crunch_ > 0.001f) { kl = fastTanh(kl * crG) * crL; kr = fastTanh(kr * crG) * crL; }
            kl = (kl + dryL) * lvDrum_; kr = (kr + dryR) * lvDrum_;
            const float sl = tl[i] * lvTri_, sr = tr[i] * lvTri_;

            // the parts on their own: what the rest of this loop mixes, and what other tracks may take
            float ll, lr, al, ar, bl, br;
            wideLead_.process(ld, 0.7f, ll, lr); wideA_.process(ga, 1.0f, al, ar); wideB_.process(gb, 1.0f, br, bl);
            const float g = vol_.process();
            const float part[kParts][2] = { { ll, lr }, { al * 1.1f + bl * 0.75f, ar * 0.75f + br * 1.1f }, { bb, bb }, { kl, kr }, { sl, sr } };
            float mixL = 0.0f, mixR = 0.0f;
            for (int p = 0; p < kParts; ++p)
            {
                if (taps_.read[p]) taps_.put(p, tapAt_ + i, limit(part[p][0] * g), limit(part[p][1] * g));
                if (!taps_.moved[p]) { mixL += part[p][0]; mixR += part[p][1]; }
            }

            const float dt = delayTime_.process();
            const float e0 = delay_[0].readLinear(dt), e1 = delay_[1].readLinear(dt);
            delay_[0].write((ld + 0.6f * gb) * delaySend_ + (sl + sr) * triEcho_ + delayLp_[0].process(e1) * 0.38f);
            delay_[1].write(delayLp_[1].process(e0) * 0.8f);
            float rl, rr;
            room_.process((ld + ga + gb + 0.8f * (kl + kr + sl + sr)) * 0.22f * roomSend_, rl, rr);

            const float L = (mixL + e0 * 0.9f + rl) * g;
            const float R = (mixR + e1 * 0.9f + rr) * g;
            const float yl = limit(L), yr = limit(R);
            if (outR) { outL[i] = yl; outR[i] = yr; } else outL[i] = 0.5f * (yl + yr);
        }
        tapAt_ += n;
    }

    // While another track plays a part, it does so one block late: the mix waits for it.
    void holdBack(float* L, float* R, int n)
    {
        for (int at = 0; at < n; at += kHold / 2)
        {
            const int m = std::min(n - at, kHold / 2);
            for (int i = 0; i < m; ++i)
            {
                float* ch[2] = { L, R };
                for (int c = 0; c < 2; ++c)
                {
                    if (!ch[c]) continue;
                    float& x = ch[c][at + i];
                    held2_[c][(holdPos_ + i) & (kHold - 1)] = x;
                    if (taps_.hold) x = held2_[c][(holdPos_ + i - n) & (kHold - 1)];
                }
            }
            holdPos_ = (holdPos_ + m) & (kHold - 1);
        }
    }

    // Pitch bend also reaches a bass played from the pads when no lead note is down.
    float bendBass() const { return pads_ == 2 ? bendNorm_ * bendRange_ * 0.5f : 0.0f; }

    static float limit(float x)
    {
        const float a = std::fabs(x);
        if (a <= 0.7f) return x;
        const float y = 0.7f + 0.25f * fastTanh((a - 0.7f) * 4.0f);          // ceiling 0.95
        return x < 0.0f ? -y : y;
    }

    // ---- the musicians on the screen (Show.h; runs on the show thread) ----------------------------------
    static void showTick(void* owner, Show& show, Stage& stage)
    {
        auto& self = *static_cast<Anginotron*>(owner);
        if (!self.showing_.load()) { self.showId_ = pthread_self(); self.showing_.store(true); }
        const uint32_t notes = stage.notes.exchange(0), drums = stage.drums.exchange(0);
        const bool refresh = stage.refresh.exchange(false);
        const int before[3] = { show.gtr, show.tri, show.drm };
        if (self.getBool(kAnim)) show.tick(notes, drums, stage.held.load(), self.getInt(kTriGag)); else show.rest();
        const int now[3] = { show.gtr, show.tri, show.drm };
        for (int k = 0; k < 3; ++k)
        {
            if (stage.stop.load()) return;                           // the plugin may be gone after a slow callback
            const int index = kShowGtr + k;
            if (now[k] == before[k] && !(refresh && self.getInt(index) != now[k])) continue;
            self.set(index, (float)now[k]);
            self.notifyHostParameterChanged(index);
        }
        if (!stage.stop.load()) self.syncGrids(stage, self.getBool(kAnim));
    }

    // The screen of the two sequencers, from the patterns. Only what changed is sent.
    void syncGrids(Stage& stage, bool heads)
    {
        const auto put = [&](int index, int value)
        {
            if (stage.stop.load() || getInt(index) == value) return;
            set(index, (float)value);
            notifyHostParameterChanged(index);
        };
        // the Generate button follows Run, which a preset, a project or automation may have moved
        const int run = getInt(kRun);
        put(kGenerate, run != 0);
        if (run != 0) put(kStart, run - 1);
        // buttons go back up, and whatever the plugin switched on itself
        for (int b = kDCopy; b <= kBDown; ++b) put(b, 0);
        put(kDPaste, 0); put(kBPaste, 0);
        put(kDClip, clipLen_[0] > 0); put(kBClip, clipLen_[1] > 0);
        if (stage.stop.load()) return;
        if (wantDrums_.exchange(false)) put(kDSeq, 1);
        if (stage.stop.load()) return;
        if (wantBass_.exchange(false)) put(kBSeq, 1);
        const int now = seqStep_.load(std::memory_order_relaxed);
        for (int part = 0; part < 2 && !stage.stop.load(); ++part)
        {
            const bool bass = part == 1;
            const int len = cycleLen_[part].exchange(-1);
            if (len >= 0) put(bass ? kBLen : kDLen, len);
            if (stage.stop.load()) return;
            const SeqShape shape(getInt(kMeter), getInt(bass ? kBLen : kDLen));
            const int page = std::min(getInt(bass ? kBPage : kDPage), shape.pages - 1), first = shape.first(page), count = shape.count(page);
            put(bass ? kBPage : kDPage, page);
            put(bass ? kBPages : kDPages, shape.pages - 1);
            if (stage.stop.load()) return;
            const int at = now >= 0 && heads && getBool(bass ? kBSeq : kDSeq) ? now % shape.steps - first : -1;
            put(bass ? kBPlay : kDPlay, at >= 0 && at < count ? at + 1 : 0);
            int cells[kSeqRows][kSeqCols] = {};
            if (stage.stop.load()) return;
            if (bass)
            {
                const Scale& sc = kScales[mpc::clamp(getInt(kScale), 0, kNumScales - 1)];
                for (int r = 0; r < kSeqRows && !stage.stop.load(); ++r)
                    put(kBRow0 + r, mpc::clamp(getInt(kRoot) + degreeToQt(sc, getInt(kBLow) + kSeqRows - 1 - r) + 24, 0, 127));
                if (stage.stop.load()) return;
                for (int s = 0; s < shape.steps; ++s)
                {
                    const BassNote n = bassSteps_.at(s);
                    if (!n.level) continue;
                    bool exact = true;
                    const int r = rowOf(n.q, &exact);
                    if (r < 0) continue;
                    for (int k = shape.steps > 0 ? bassSteps_.lengthAt(s, shape.steps) - 1 : 0; k >= 0; --k)
                    {
                        const int c = (s + k) % shape.steps - first;
                        if (c >= 0 && c < count) cells[r][c] = k > 0 ? cTail : !exact ? cSoft : n.level == sAccent ? cAccent : cNormal;
                    }
                }
            }
            else
            {
                const int bank = getInt(kDBank) * kSeqRows;
                for (int r = 0; r < kSeqRows; ++r)
                    for (int c = 0; c < count; ++c)
                        if (const int level = drumSteps_.at(bank + r, first + c)) cells[r][c] = cSoft + level - 1;
            }
            for (int c = 0; c < kSeqCols && !stage.stop.load(); ++c)
                put((bass ? kBCol0 : kDCol0) + c, c < count ? shape.kind(first + c) : 0);
            for (int k = 0; k < kSeqRows * kSeqCols && !stage.stop.load(); ++k)
                put((bass ? kBCell0 : kDCell0) + k, cells[k / kSeqCols][k % kSeqCols]);
        }
    }

    // ---- state ----------------------------------------------------------------------------------------
    static constexpr int kMaxPending = 64;
    float sr_ = 44100.0f, bpm_ = 120.0f;
    bool ready_ = false, patternValid_ = false, running_ = false;
    RiffSpec spec_; Pattern pat_;
    Hit pending_[kMaxPending]; int numPending_ = 0;
    long long clock_ = 0, nextStep_ = 0;
    double lastPos_ = 0.0, freePos_ = 0.0, tremFree_ = 0.0, swing_ = 0.0;
    int run_ = 1, pads_ = 0, layout_ = 0, root_ = 8, scale_ = 1, layers_ = 15, build_ = 0, move_ = 0, held_ = 0, holdQ_ = 0;
    struct Key { int note; float semis; }; Key keys_[16]; int numKeys_ = 0;

    StringVoice lead_[kLeadStrings], gtrA_[kGtrStrings], gtrB_[kGtrStrings], bass_[kBassStrings];
    Amp ampLead_, ampA_, ampB_, ampBass_;
    Biquad bassLp_[2]; Spread wideLead_, wideA_, wideB_;
    DrumKit kit_; DrumParams drums_;
    Room room_; DelayLine delay_[2]; OnePoleLP delayLp_[2];
    Smoother vol_, delayTime_;
    Xorshift32 rng_{ 0x7A11E5u }; WhiteNoise noise_{ 0xC0FFEEu };
    float human_ = 0, pick_ = 0.14f, sustain_ = 4, release_ = 1.0f, bassRelease_ = 1.0f, mute_ = 0, glideMs_ = 0, bendRange_ = 4, ring_ = 0, ringInc_ = 0, trem_ = 0, delaySend_ = 0;
    float bassSustain_ = 2, sub_ = 0, crunch_ = 0, roomSend_ = 0, width_ = 1, lvLead_ = 0, lvGtr_ = 0, lvBass_ = 0, lvDrum_ = 0;
    float bendNorm_ = 0, vibrato_ = 0, vibPhase_ = 0, ringPhase_ = 0, subLp_ = 0, subLp2_ = 0;
    float tremGain_[1] = { 1.0f };
    float fastEnv_ = 0, slowEnv_ = 0, envRel_ = 0.998f, slowUp_ = 0.003f, lvTri_ = 1;
    float bends_ = 0, staccato_ = 0, ringSweep_ = 0, ringLfo_ = 0;

    // the step sequencers
    DrumSteps drumSteps_, undoDrums_, scratchDrums_, clipDrums_;
    BassSteps bassSteps_, undoBass_, scratchBass_, clipBass_;
    std::atomic<int> clipLen_[2] = { { 0 }, { 0 } };                 // steps in the copied bar, 0 = nothing copied yet
    std::atomic<uint32_t> commands_{ 0 };
    std::atomic<float> asked_[3] = { { -1.0f }, { -1.0f }, { -1.0f } };   // what the host last set kAsked to
    std::atomic<bool> wantDrums_{ false }, wantBass_{ false }, showing_{ false };
    std::atomic<int> seqStep_{ -1 }, cycleLen_[2] = { { -1 }, { -1 } }, lastTap_{ -1 };
    std::atomic<long long> lastTapAt_{ 0 };
    pthread_t showId_{};
    bool drumSeq_ = false, bassSeq_ = false, ownSteps_ = false;
    int drumLen_ = 16, bassLen_ = 16, triPlay_ = 1, recKey_ = -1, recStep_ = 0;
    double recFrom_ = 0.0;
    struct Early { long long at = 0; float vel = 0.0f; int key = 0, q = 0; };
    Early early_[kDrumPads + 1];                                     // pads hit during a count-in; the last one is the bass
    CountIn countIn_;
    long long skipDrum_[kDrumPads] = {}, skipBass_ = -1;
    float triEcho_ = 0.0f;

    // parts for other tracks
    static constexpr int kHold = 8192;
    TapWriter taps_;
    float held2_[2][kHold] = {};
    int tapAt_ = 0, holdPos_ = 0;

    ShowThread showThread_;                                          // last member: stopped before the rest goes
    Stage& stage_ = *showThread_.stage;
};

MPC_PLUGIN_ENTRY(Anginotron)
