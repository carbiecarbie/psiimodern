// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/machine.h"
#include <condition_variable>
#include <thread>

namespace psii {
// One half master tick splits exactly into four presentation units.
// Keep fractions even when changing the divisor in the middle of a sample.
struct PlaybackClock {
    Time game{},heard{};
    unsigned fraction{},rate=1;
    Time map(Time t) const {
        if(t<game || t-game>2*steady_frame) throw std::logic_error("Invalid playback interval");
        return later(heard,((t-game)*(4/rate)+fraction)/4);
    }
    void latch(Time t,unsigned speed) {
        if(speed!=1 && speed!=2 && speed!=4) throw std::logic_error("Invalid playback speed");
        heard=map(t);
        fraction=((t-game)*(4/rate)+fraction)%4;
        game=t;
        rate=speed;
    }
};

// Main records events. One isolated producer renders them. The device
// sees ordinary PCM and never touches either machine.
class Playback final : private Output {
    friend struct PlaybackProof;
    // The game can swap text editions on resume. Keep an immutable ROM
    // view while the worker is reading instruments and track data.
    std::optional<Cartridge> rom;
    std::unique_ptr<Machine> copy;
    Working entry;
    PlaybackClock clock;
    Time next{},last{},phase{};
    std::vector<Stereo> pcm;
    unsigned reset_count{};
    std::uint8_t last_gate{}; // Last game-side read, owned by the main thread.
    struct Event {
        Time at;
        unsigned address;
        std::uint8_t value,priority;
        bool clear=false;
    };
    std::vector<Event> incoming,work;
    std::vector<Stereo> ready;
    std::mutex mutex;
    std::condition_variable changed;
    bool busy{},stop{};
    Time deadline{};
    std::exception_ptr failure;
    std::thread worker;
    void loop();
    void produce(Time);
    void sample(Stereo s) override;
    void start(Machine&);
    void run(Working,unsigned,const Event* command=nullptr);
    void call(unsigned,const Event* command=nullptr);
    void tick(const Event* command=nullptr);
    void advance(Time);
    void event(Machine&,unsigned);
public:
    ~Playback();
    unsigned requested=1;
    Time updates{},commands{},private_samples{},nonzero{},hardware{},software{};
    bool active() const { return bool(copy); }
    unsigned rate() const { return active()?clock.rate:1; }
    Time expected_samples() const {
        return clock.heard/Mixer::frequency*Mixer::rate+
               (clock.heard%Mixer::frequency)*Mixer::rate/Mixer::frequency;
    }
    // Called between instructions. Only driver entry can start playback.
    void before(Machine& game,std::vector<Stereo>& samples) {
        const auto pc=game.main().getPC();
        if(!copy) {
            if(requested!=1 && pc==0xb9886) start(game);
        } else if(pc==0xba3cc || pc==0xb98b4 || pc==0xb9892 || pc==0x89f8) event(game,pc);
        else if(pc==0x206 || pc==0x200) restart(game,samples);
    }
    // The caller already owns all main-path samples through the cut.
    void frame(Time,std::vector<Stereo>&);
    void drain(std::vector<Stereo>&);
    void restart(Machine&,std::vector<Stereo>&);
    void select(Time now,unsigned speed);
};
} // namespace psii
