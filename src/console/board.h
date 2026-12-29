// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/machine.h"
#include "console/speaker.h"
#include <atomic>
#include <exception>
#include <thread>

namespace psii {

// One producer and one consumer. The worker owns only the sound board and
// its three deadlines between submit and wait. No callback runs there.
class SoundWorker {
    struct alignas(64) Signal {
        std::atomic<Time> value{0};
        std::atomic<bool> waiting{false};
    };
    Signal goal, done;
    SoundBus& sound;
    Timeline& clock;
    const bool tracing;
    const bool sync_mode;
    const unsigned spins;
    std::uint64_t* const wait_ns;
    std::unique_ptr<Speaker> speaker;
    std::exception_ptr failure;
    Time sent{};
    Time worker_sent{};
    struct Record {
        enum Kind { Sample, Access, Grant } kind;
        Time at;
        Stereo sample;
        SoundAccess op;
        std::uint16_t pc{};
        bool fm_busy{};
        Stereo heard{};
    };
    struct SampleRecord {
        Time at;
        Stereo sample;
        Stereo heard{};
    };
    static constexpr Time offer_chunk=262144;
    std::vector<Record> records;
    std::vector<SampleRecord> samples;
    std::exception_ptr bus_error;
#ifdef PSII_REFERENCE_BOARD
    DrumAudit* audit{};
#endif
    std::thread thread;

    void run(WorkerConfig);
    void advance(Time end);
    template<bool HasSpeaker>
    void synth_impl(Time end);
    void synth(Time end);
    int transfer(Time at, unsigned type, std::uint16_t addr, std::uint8_t data);
    static int callback(void*, Time, unsigned, std::uint16_t, std::uint8_t);
    void push(Record);
    void submit(Time);
public:
    SoundWorker(SoundBus&, Timeline&, bool trace, WorkerConfig);
    ~SoundWorker();
    void offer(Time t) {
        // Posting at each 68000 access costs more than the work itself.
        if(!sync_mode && t-sent>=offer_chunk) submit(t);
    }
    Time next_offer() const {
        return sync_mode ? never : (sent < never - offer_chunk ? sent + offer_chunk : never);
    }
    void flush(Time t, Output&, BoardObserver*);
    // Only after flush, with no more work posted.
    void finish_mix(Time,Output&);
    void copy_speaker(const SoundWorker& source) {
        if(!speaker || !source.speaker) throw std::logic_error("Missing speaker at playback cut");
        *speaker=*source.speaker;
    }
};

} // namespace psii
