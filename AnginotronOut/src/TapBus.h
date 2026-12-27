// TapBus.h - hands the parts of Anginotron to other MPC tracks.
//
// The MPC plays only the first stereo pair of a plugin (inmusic-software/mpc-plugin-builder-sdk issue 48), so a part
// gets a track of its own through a small effect, "Anginotron OUT", inserted there. Both plugins map one block of
// shared memory, named after the MPC's process. Anginotron writes each part into a ring; the effect plays what was
// written during the MPC's previous block, which is complete whichever of the two the MPC runs first. While a part is
// taken, Anginotron holds its own output back by the same block, so everything stays together.
//
// The two orders look alike from the ring alone. The song position tells them apart: if Anginotron's newest block
// carries the position of the block now playing, it ran first.
//
// The idea is that of Percolator's OUT 1-4 by saustin2010 (MIT License, see NOTICE.txt).
// This file is the same in both plugins; kVersion is part of the name, so two layouts never read each other.
#pragma once
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <new>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace qdt {

constexpr int kParts = 5;                                            // lead, guitars, bass, drums, triangle
constexpr uint32_t kRingFrames = 4096, kReaderAlive = 16 * 512;

struct TapBus
{
    static constexpr int kVersion = 1;
    std::atomic<uint32_t> ready;                                     // the file starts as zeros
    std::atomic<uint32_t> owner, gen, written;                       // who writes, a new number for each writer, frames so far
    std::atomic<uint32_t> stamp;                                     // song position of the newest block, 0 = stopped
    std::atomic<uint32_t> seen[kParts], seenGen[kParts], copy[kParts];   // each part's reader: when it last looked; 1 = leave the part in the mix too
    float ring[kParts][2][kRingFrames];

    static TapBus* open()
    {
        for (const char* dir : { "/dev/shm", "/tmp" })
        {
            char path[96];
            std::snprintf(path, sizeof path, "%s/anginotron-out-v%d-%d", dir, kVersion, (int)getpid());
            const int fd = ::open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
            if (fd < 0) continue;
            clean(dir);
            struct stat st;
            void* p = MAP_FAILED;
            if (fstat(fd, &st) == 0 && (st.st_size >= (off_t)sizeof(TapBus) || ftruncate(fd, sizeof(TapBus)) == 0))
                p = mmap(nullptr, sizeof(TapBus), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            ::close(fd);
            if (p != MAP_FAILED) return static_cast<TapBus*>(p);
        }
        return nullptr;
    }
    static uint32_t stampOf(bool playing, double ppq) { return playing ? (uint32_t)(int64_t)(ppq * 1.0e5) | 0x80000000u : 0u; }
    static void close(TapBus* b) { if (b) munmap(b, sizeof(TapBus)); }

private:
    static void clean(const char* dir)                               // files of an MPC program that is gone
    {
        DIR* d = opendir(dir);
        if (!d) return;
        const char* pre = "anginotron-out-v";
        while (dirent* e = readdir(d))
        {
            if (std::strncmp(e->d_name, pre, std::strlen(pre)) != 0) continue;
            const char* dash = std::strrchr(e->d_name, '-');
            const int pid = dash ? std::atoi(dash + 1) : 0;
            if (pid <= 0 || kill(pid, 0) == 0 || errno != ESRCH) continue;
            char path[320];
            std::snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
            unlink(path);
        }
        closedir(d);
    }
};

// Anginotron's side. One instance per project writes; the first one that plays.
class TapWriter
{
public:
    ~TapWriter() { release(); TapBus::close(bus_); }
    void open() { if (!bus_) bus_ = TapBus::open(); }
    void release()
    {
        uint32_t me = id();
        if (bus_) bus_->owner.compare_exchange_strong(me, 0);
    }
    // Start of a block: which parts leave the mix, and whether the mix must wait a block for them
    void begin()
    {
        hold = false;
        for (int p = 0; p < kParts; ++p) read[p] = moved[p] = false;
        if (!bus_) return;
        uint32_t none = 0;
        if (bus_->owner.load() != id())
        {
            if (!bus_->owner.compare_exchange_strong(none, id())) return;
            bus_->gen.fetch_add(1);
        }
        const uint32_t g = bus_->gen.load(), w = bus_->written.load();
        for (int p = 0; p < kParts; ++p)
        {
            read[p] = bus_->seenGen[p].load() == g && w - bus_->seen[p].load() < kReaderAlive;
            moved[p] = read[p] && bus_->copy[p].load() == 0;
            hold = hold || read[p];
        }
        at_ = w;
        mine_ = true;
    }
    void put(int part, int i, float l, float r)
    {
        if (!read[part]) return;
        bus_->ring[part][0][(at_ + (uint32_t)i) & (kRingFrames - 1)] = l;
        bus_->ring[part][1][(at_ + (uint32_t)i) & (kRingFrames - 1)] = r;
    }
    void end(int n, uint32_t stamp)
    {
        if (mine_) { bus_->stamp.store(stamp, std::memory_order_relaxed); bus_->written.store(at_ + (uint32_t)n, std::memory_order_release); }
        mine_ = false;
    }

    bool hold = false, read[kParts] = {}, moved[kParts] = {};

private:
    uint32_t id() const { return (uint32_t)((uintptr_t)this >> 4) | 1u; }
    TapBus* bus_ = nullptr;
    uint32_t at_ = 0;
    bool mine_ = false;
};

// The effect's side.
class TapReader
{
public:
    ~TapReader() { TapBus::close(bus_); }
    void open() { if (!bus_) bus_ = TapBus::open(); }
    bool connected() const { return bus_ && bus_->owner.load() != 0; }
    // One block of a part, a block late. False: nothing to play.
    bool pull(int part, bool copy, uint32_t stamp, float* l, float* r, int frames)
    {
        const uint32_t n = (uint32_t)frames;
        if (!bus_ || n == 0 || n > kRingFrames / 4 || bus_->owner.load() == 0) { sync_ = false; return false; }
        const uint32_t g = bus_->gen.load(), w = bus_->written.load(std::memory_order_acquire), theirs = bus_->stamp.load(std::memory_order_acquire);
        const bool steady = bus_->written.load(std::memory_order_relaxed) == w;   // no block was finished in between
        bus_->copy[part].store(copy ? 1u : 0u);
        bus_->seen[part].store(w);
        bus_->seenGen[part].store(g);
        if (!sync_ || part != part_ || g != gen_)
        {
            sync_ = true; part_ = part; gen_ = g;
            from_ = w;                                               // from here on the part is written for us
            start_ = w - 2 * n;                                      // most likely Anginotron ran first
        }
        if (stamp && steady) start_ = theirs == stamp ? w - 2 * n : w - n;
        else if (w - start_ > kRingFrames - 2 * n && (int32_t)(w - start_) > 0) start_ = w - 2 * n;   // far behind: catch up
        still_ = w == last_ ? still_ + 1 : 0;                        // once is normal when the order changes, twice is not
        last_ = w;
        if ((int32_t)(w - (start_ + n)) < 0 || still_ > 1) return false;   // Anginotron has stopped
        bool any = false;
        for (uint32_t i = 0; i < n; ++i)
        {
            const bool ok = (int32_t)(start_ + i - from_) >= 0;
            const uint32_t k = (start_ + i) & (kRingFrames - 1);
            l[i] = ok ? bus_->ring[part][0][k] : 0.0f;
            r[i] = ok ? bus_->ring[part][1][k] : 0.0f;
            any = any || ok;
        }
        start_ += n;
        return any;
    }

private:
    TapBus* bus_ = nullptr;
    int part_ = -1;
    bool sync_ = false;
    uint32_t gen_ = 0, start_ = 0, last_ = 0, from_ = 0, still_ = 0;
};

} // namespace qdt
