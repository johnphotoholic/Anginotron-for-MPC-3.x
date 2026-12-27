// AnginotronOut.cpp - brings one instrument of Anginotron onto the track this effect sits on (see TapBus.h).
//
// SPDX-License-Identifier: MIT
#include "mpc_plugin.h"
#include "dsp/math.h"
#include "dsp/smoother.h"

#include <atomic>
#include <dlfcn.h>
#include <memory>
#include <pthread.h>
#include <time.h>

#include "TapBus.h"

namespace {

// Moves the lamp on the screen. The host's callback may wait for the screen, so it is never made from process().
class LampThread
{
public:
    ~LampThread() { stop(); }

    void start(void (*job)(void*, const std::atomic<bool>&), void* owner)
    {
        if (on_) return;
        auto* run = new Run{ stop_, job, owner };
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

    // As in Anginotron's Show.h: a thread held up in the host for more than a second is let go, and the library stays loaded.
    void stop()
    {
        if (!on_) return;
        on_ = false;
        stop_->store(true);
        timespec until;
        clock_gettime(CLOCK_REALTIME, &until);
        until.tv_sec += 1;
        if (pthread_timedjoin_np(thread_, nullptr, &until) == 0) return;
        Dl_info me;
        if (dladdr((void*)&main, &me) && me.dli_fname) dlopen(me.dli_fname, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE);
        pthread_detach(thread_);
    }

private:
    struct Run { std::shared_ptr<std::atomic<bool>> stop; void (*job)(void*, const std::atomic<bool>&); void* owner; };

    static void* main(void* p)
    {
        std::unique_ptr<Run> run((Run*)p);
        pthread_setname_np(pthread_self(), "anginotron-lamp");
        while (!run->stop->load())
        {
            const timespec t = { 0, 100 * 1000000L };
            nanosleep(&t, nullptr);
            if (!run->stop->load()) run->job(run->owner, *run->stop);
        }
        return nullptr;
    }

    std::shared_ptr<std::atomic<bool>> stop_ = std::make_shared<std::atomic<bool>>(false);
    pthread_t thread_{};
    bool on_ = false;
};

} // namespace

class AnginotronOut : public mpc::Plugin
{
public:
    enum Params { kInstrument, kMode, kLevel, kLamp, kNumParams };
    enum { kNotFound, kConnected, kPlaying };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Anginotron OUT";
        i.vendor = "yourmind music";
        i.uniqueId = MPC_FOURCC('Y', 'm', 'A', 'o');
        i.version = 1000;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.tailSamples = 0;
        return i;
    }

    AnginotronOut() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        addParam(choiceParam("part",  "Instrument", { "Lead", "Guitars", "Bass", "Drums", "Triangle" }, 3));
        addParam(choiceParam("mode",  "Mode", { "Move", "Copy" }, 0));
        addParam(floatParam ("level", "Level", -48.0f, 12.0f, 0.0f, "dB", 1));
        Param lamp = choiceParam("lamp", "Lamp", { "No Anginotron", "Connected", "Playing" }, kNotFound);
        lamp.automatable = false;                                    // the plugin moves it itself
        addParam(lamp);
        if (numParams() != kNumParams) mpc::log("AnginotronOut: parameter count mismatch");
    }

    ~AnginotronOut() override { lamp_.stop(); }

    void prepare(double sampleRate, int maxBlockSize) override
    {
        const size_t n = (size_t)std::max(maxBlockSize, 64);
        l_.assign(n, 0.0f); r_.assign(n, 0.0f);
        level_.setTime(20.0f, sampleRate);
        level_.snap(mpc::dsp::dbToGain(get(kLevel)));
        reader_.open();
        lamp_.start(&AnginotronOut::lampTick, this);
    }

    void reset() override { level_.snap(mpc::dsp::dbToGain(get(kLevel))); }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        float* out[2] = { ctx.outputs[0], ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr };
        const float* in[2] = { ctx.numInputs > 0 ? ctx.inputs[0] : nullptr, ctx.numInputs > 1 ? ctx.inputs[1] : ctx.numInputs > 0 ? ctx.inputs[0] : nullptr };
        level_.setTarget(mpc::dsp::dbToGain(get(kLevel)));
        const bool on = n <= (int)l_.size() && reader_.pull(getInt(kInstrument), getInt(kMode) == 1, qdt::TapBus::stampOf(ctx.transport.playing, ctx.transport.ppqPos), l_.data(), r_.data(), n);
        connected_.store(reader_.connected(), std::memory_order_relaxed);
        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float g = level_.process();
            const float part[2] = { on ? l_[(size_t)i] * g : 0.0f, on ? r_[(size_t)i] * g : 0.0f };
            peak = std::max(peak, std::max(std::fabs(part[0]), std::fabs(part[1])));
            const float dry[2] = { in[0] ? in[0][i] : 0.0f, in[1] ? in[1][i] : 0.0f };   // read both first: outputs may be the inputs
            if (out[1]) { out[0][i] = dry[0] + part[0]; out[1][i] = dry[1] + part[1]; }
            else out[0][i] = 0.5f * (dry[0] + dry[1] + part[0] + part[1]);
        }
        if (peak > 0.001f) heard_.store(true, std::memory_order_relaxed);
    }

private:
    static void lampTick(void* owner, const std::atomic<bool>& stop)
    {
        auto& self = *static_cast<AnginotronOut*>(owner);
        if (self.heard_.exchange(false)) self.glow_ = 5;             // half a second, so that single notes do not make it flicker
        else if (self.glow_ > 0) --self.glow_;
        const int now = !self.connected_.load() ? kNotFound : self.glow_ > 0 ? kPlaying : kConnected;
        if (now == self.getInt(kLamp) || stop.load()) return;
        self.set(kLamp, (float)now);
        self.notifyHostParameterChanged(kLamp);
    }

    qdt::TapReader reader_;
    std::vector<float> l_, r_;
    mpc::dsp::Smoother level_;
    std::atomic<bool> connected_{ false }, heard_{ false };
    int glow_ = 0;
    LampThread lamp_;                                                // last: it stops before anything it uses goes
};

MPC_PLUGIN_ENTRY(AnginotronOut)
