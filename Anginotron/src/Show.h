// Show.h - the three musicians on the PLAY page.
//
// The audio thread only leaves notes in a few atomics (Stage). A thread of its own, at normal priority, wakes 25 times
// a second, lets each musician pick a picture and, only when a picture changed, moves the parameter that the film strip
// on the screen follows. The host callback may wait for the MPC's screen, so it must never be made from process().
// While nobody plays, nothing is sent and nothing is redrawn.
#pragma once

#include <atomic>
#include <cstdint>
#include <dlfcn.h>
#include <memory>
#include <pthread.h>
#include <time.h>

#include "Riff.h"

namespace qdt {

// Strip lengths: the drawings are in art.py (gtr, tri_player, drm)
constexpr int kGtrFrames = 7, kTriFrames = 14, kDrmFrames = 8;

// Written by the audio thread, emptied by the show thread
struct Stage
{
    enum { kPadLead = 1, kPadBass = 2, kRiffGtr = 4, kRiffBass = 8 };
    std::atomic<uint32_t> notes{ 0 }, drums{ 0 }, held{ 0 };       // held: kPadLead, kPadBass while a key is down
    std::atomic<bool> stop{ false }, refresh{ false };

    void note(uint32_t who) { notes.fetch_or(who, std::memory_order_relaxed); }
    void drum(int pad) { drums.fetch_or(1u << pad, std::memory_order_relaxed); }
};

// Which picture each musician shows. One tick is 40 ms; a picture stays for at least two.
class Show
{
public:
    int gtr = 0, tri = 0, drm = 0;

    void tick(uint32_t notes, uint32_t drums, uint32_t held, int gags)
    {
        guitarist(notes, held);
        drummer(drums);
        triangle(notes, drums, gags);
    }
    void rest() { *this = Show(); }

private:
    static constexpr int kLongestShake = 200;                      // 8 s, in case a note-off never comes

    void guitarist(uint32_t notes, uint32_t held)
    {
        ++gAge_;
        const uint32_t pads = (notes | held) & (Stage::kPadLead | Stage::kPadBass);
        if (pads) notes &= (Stage::kPadLead | Stage::kPadBass);    // the player's own notes come first
        bool lead = notes & (Stage::kPadLead | Stage::kRiffGtr);
        const bool bass = notes & (Stage::kPadBass | Stage::kRiffBass);
        if (lead && bass) lead = !gLead_;                          // unison: both necks in turn
        if (lead || bass)
        {
            gHeld_ = 0;
            if (gtr != 0 && gAge_ < 2) return;
            gLead_ = lead; gSide_ = !gSide_; gAge_ = 0;
            gtr = (lead ? 1 : 4) + (gSide_ ? 1 : 0);
            return;
        }
        if (gtr == 0) return;
        const bool down = held & (gLead_ ? Stage::kPadLead : Stage::kPadBass);
        if (down && ++gHeld_ < kLongestShake)                      // a held note: shaking it
        {
            if (gAge_ >= 3) { const int shake = gLead_ ? 3 : 6; gtr = gtr == shake ? (gLead_ ? 1 : 4) + (gSide_ ? 1 : 0) : shake; gAge_ = 0; }
        }
        else if (gAge_ >= 5) gtr = 0;
    }

    void drummer(uint32_t hits)
    {
        ++dAge_;
        const auto any = [hits](std::initializer_list<int> pads) { for (int p : pads) if (hits & (1u << p)) return true; return false; };
        const bool kick = any({ dKick }), snare = any({ dSnare, dGhost, dRim });
        int want = 0, rank = 0;
        if (any({ dCrash, dStack }))                              { want = 5; rank = 4; }
        else if (kick && snare)                                   { want = 6; rank = 3; }
        else if (snare)                                           { want = 1; rank = 3; }
        else if (kick)                                            { want = 3; rank = 3; }
        else if (any({ dLowTom, dMidTom, dHighTom, dCowbell }))   { want = 2; rank = 2; }
        else if (any({ dHat, dOpenHat, dRide, dTamb }))           { want = 4; rank = 1; }
        if (want)
        {
            if (drm != 0 && dAge_ < 2 && rank <= dRank_) return;
            drm = drm == want ? 7 : want;                          // a roll: sticks up between two equal hits
            dRank_ = rank; dAge_ = 0;
        }
        else if (drm == 7 && dAge_ >= 2) drm = 0;
        else if (drm != 0 && dAge_ >= (drm == 5 ? 6 : 3)) { drm = 7; dRank_ = 0; dAge_ = 0; }
    }

    void triangle(uint32_t notes, uint32_t drums, int gags)          // gags: off, on hits, now and then, show-off
    {
        if (gags == 0) { tri = 0; bored_ = 0; return; }
        ++tAge_;
        if (notes || drums) ++bored_;
        if (drums & (1u << dWail)) { if (tri < 12) { tri = 12; tAge_ = 0; } scream_ = 9; bored_ = 0; return; }
        // The gag: on every triangle hit, and by himself when the others have played for a while
        if (((drums & (1u << dTriangle)) && (tri == 0 || tri >= 7)) || (gags >= 2 && bored_ > (gags == 3 ? 14 : 48) && tri == 0)) { tri = 1; tAge_ = 0; bored_ = 0; return; }
        if (tri == 0 || tAge_ < 2) return;
        tAge_ = 0;
        if (tri >= 12) tri = --scream_ > 0 ? 25 - tri : 0;         // 12 and 13 in turn
        else tri = tri == 11 ? 0 : tri + 1;
    }

    int gAge_ = 0, gHeld_ = 0, dAge_ = 0, dRank_ = 0, tAge_ = 0, scream_ = 0, bored_ = 0;
    bool gLead_ = false, gSide_ = false;
};

// Runs a job 25 times a second on an ordinary (not real-time) thread. The job returns nothing and must look at
// stage->stop before it touches the plugin again after a host callback.
class ShowThread
{
public:
    std::shared_ptr<Stage> stage = std::make_shared<Stage>();

    ~ShowThread() { stop(); }

    void start(void (*job)(void*, Show&, Stage&), void* owner)
    {
        if (on_) return;
        auto* run = new Run{ stage, job, owner };
        pthread_attr_t at;
        pthread_attr_init(&at);
        sched_param prio{};
        pthread_attr_setinheritsched(&at, PTHREAD_EXPLICIT_SCHED);   // never inherit the audio thread's priority
        pthread_attr_setschedpolicy(&at, SCHED_OTHER);
        pthread_attr_setschedparam(&at, &prio);
        on_ = pthread_create(&thread_, &at, &main, run) == 0;
        pthread_attr_destroy(&at);
        if (!on_) delete run;
    }

    // Waits for the thread. If the host closes the plugin on the very thread that the callback is waiting for, waiting
    // on would freeze the MPC: after a second the thread is let go, and the library stays loaded for it to finish in.
    void stop()
    {
        if (!on_) return;
        on_ = false;
        stage->stop.store(true);
        timespec until;
        clock_gettime(CLOCK_REALTIME, &until);
        until.tv_sec += 1;
        if (pthread_timedjoin_np(thread_, nullptr, &until) == 0) return;
        Dl_info me;
        if (dladdr((void*)&main, &me) && me.dli_fname) dlopen(me.dli_fname, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE);
        pthread_detach(thread_);
    }

private:
    struct Run { std::shared_ptr<Stage> stage; void (*job)(void*, Show&, Stage&); void* owner; };

    static void* main(void* p)
    {
        std::unique_ptr<Run> run((Run*)p);
        pthread_setname_np(pthread_self(), "anginotron-show");
        Show show;
        while (!run->stage->stop.load())
        {
            const timespec t = { 0, 40 * 1000000L };
            nanosleep(&t, nullptr);
            if (!run->stage->stop.load()) run->job(run->owner, show, *run->stage);
        }
        return nullptr;
    }

    pthread_t thread_{};
    bool on_ = false;
};

} // namespace qdt
