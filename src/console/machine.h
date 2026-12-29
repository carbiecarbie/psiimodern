// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/cartridge.h"
#include "game/options.h"
#include "game/walking.h"
#include "game/battle_pace.h"
#include "game/town_paths.h"
#include "console/bus.h"
#ifdef PSII_REFERENCE_BOARD
#include "console/processors.h"
#else
#include "console/native_main.h"
#endif
#include "console/sound_bus.h"
#include "console/video.h"
#include <string_view>
#include <optional>
#include <map>
#include <memory>
#include <vector>

namespace psii {
#ifdef PSII_REFERENCE_BOARD
using MainImage=std::vector<std::uint8_t>;
#else
using MainImage=NativeBoundary;
#endif

struct Ports {
    std::array<std::uint8_t,3> direction{},data{};
    std::uint8_t buttons{};
    std::uint8_t read(unsigned offset) const;
    void write(unsigned offset,std::uint8_t value);
    bool operator==(const Ports&) const = default;
};

struct ConsoleState {
    Timeline clock;
    Refresh refresh;
    VerticalRequest vertical;
    Ports ports;
    SoundBus sound;
    Video video;
    std::array<std::uint8_t,65536> ram{};
    Image image{};
    bool dirty{},saving{};
    std::uint16_t open{};
    unsigned control{};
    bool high{};
    Time reset_at{never};
    unsigned resets{};
    bool operator==(const ConsoleState&) const = default;
    std::uint8_t byte(unsigned a) const {return ram[a&65535];}
    std::uint16_t word(unsigned a) const {return byte(a)*256+byte(a+1);}
    std::uint32_t longword(unsigned a) const {return (std::uint32_t(word(a))<<16)|word(a+2);}
    void check_save_at_exit() const {
        if(dirty || saving)
            throw std::runtime_error("Incomplete cartridge write at exit. The last complete save was kept.");
    }
};

enum class FrameKind { Converted, Helper, Interrupt, Root };
struct Continuation {
    FrameKind kind{};
    Routine owner=Routine::None;
    Options rules{};
    unsigned caller{},entry{},pc{},depth{};
    // A root has no return word. Otherwise sp addresses the actual
    // stacked PC, with an interrupt status two bytes below it. Local
    // pushes can lower next_sp.
    unsigned sp{},target{},next_sp{},tail{};
    std::uint16_t status{};
    bool allows_helper_tail(unsigned source,const Site& link) const {
        return link.flow==Flow::Tail || field_exit.matches(source,link,caller,entry,target) ||
               party_exit(source,link,caller,entry,target);
    }
    bool at_desk(unsigned before) const {
        return owner==Routine::Town && can_tail(before,before) && next_sp==sp &&
               service_call(caller,entry,target);
    }
    unsigned helper() const {
        if(!tail) return entry;
        const auto link=region(tail);
        if(!link || !allows_helper_tail(tail,*link)) throw std::logic_error("Invalid helper tail");
        return link->target;
    }
    bool can_tail(unsigned before,unsigned after) const {
        return kind==FrameKind::Converted && before==sp && after==before && !tail;
    }
    void transfer(unsigned source,unsigned dest,Routine to) {
        if(to==owner || kind!=FrameKind::Converted || tail || pc!=source)
            throw std::logic_error("Invalid owner change");
        kind=to==Routine::None ? FrameKind::Helper : FrameKind::Converted;
        owner=to;
        tail=source;
        pc=dest;
    }
    bool operator==(const Continuation&) const = default;
};
struct Progress {
    Options selected{};
    std::optional<Options> victory;
    Walking walking{};
    BattlePace pace{};
    // The call graph bounds the foreground (including its root) by
    // ten, and level six including the sound driver by twelve. No
    // status write in the interrupt can enable a nested level six.
    static constexpr unsigned capacity=10+12;
    std::array<Continuation,capacity> stack{};
    unsigned depth{};
    Continuation& top() {
        if(!depth || depth>capacity) throw std::logic_error("Missing continuation");
        return stack[depth-1];
    }
    void push(Continuation frame) {
        if(depth>=capacity) throw std::logic_error("Continuation capacity exceeded");
        frame.depth=depth+1;
        stack[depth++]=frame;
    }
    void pop() {top()={};--depth;}
    // An original routine may have made other original calls which
    // are visible only on the physical stack. A join consumes the
    // helper itself. A nested call leaves it suspended at the return.
    void original_transfer(const Entry& gate,unsigned dest,unsigned before,unsigned after,unsigned resume) {
        if(!gate.allows(dest,before,after,resume))
            throw std::logic_error("Unexpected original transfer");
        if(!depth) return;
        auto& parent=top();
        if(parent.kind!=FrameKind::Helper) throw std::logic_error("Original call outside a helper");
        if(parent.pc!=gate.source) throw std::logic_error("Unexpected helper caller");
        if(parent.next_sp!=before || after>parent.sp)
            throw std::logic_error("Lost helper stack");
        if(gate.falls(dest)) {
            parent.pc=dest;
            parent.next_sp=after;
        } else if(after==parent.sp) {
            if(!gate.tail() || parent.target!=resume || !helper_join(gate.source,parent.helper(),resume))
                throw std::logic_error("Undeclared helper join");
            pop();
        } else {
            if(after+4>parent.sp) throw std::logic_error("Lost helper stack");
            parent.pc=resume;
            parent.next_sp=after+4;
        }
    }
    bool operator==(const Progress&) const = default;
};
inline void verify_execution(unsigned pc,Routine owner,bool irq,bool original,Time core_steps) {
    auto body=region(pc);
    auto expected=(!original && !irq && body)?body->owner:Routine::None;
    if(owner!=expected || core_steps!=unsigned(!irq && expected==Routine::None))
        throw std::logic_error("Missing conversion or disguised fallback");
}

struct Counts {
    std::array<Time,owner_count> steps{},entries{},exits{},abandoned{},cancelled{};
    // The verification builds fill these two. The player leaves them empty.
    std::map<std::pair<unsigned,unsigned>,Time> edges;
    std::map<unsigned,Time> transfers;
    bool operator==(const Counts&) const = default;
};
// Original calls made within a helper do not create registered owners.
// Preserve only their physical return words, never local register saves.
struct NestedReturn {
    unsigned slot,resume;
    bool operator==(const NestedReturn&) const = default;
};
struct Snapshot {
    Progress progress;
    ConsoleState state;
    MainImage cpu;
private:
    // A different caller can have a legal stack of its own. Keep the
    // exact captured frames separate from the mutable resume state.
    // These records never enter cartridge saves or historic frame hashes.
    friend class Machine;
#ifdef PSII_REFERENCE_BOARD
    friend struct Original;
#endif
    std::array<Continuation,Progress::capacity> captured_stack{};
    unsigned captured_depth{};
    std::vector<NestedReturn> nested;
    Counts counts;
    bool reset_entry{};
    MainImage captured_cpu;
    Drums capturedDrums{};
    std::array<std::uint8_t,280> capturedProgram{};
    std::array<std::uint8_t,4> capturedSoundStack{};
    bool nativeDrums{true};
};

class Machine;
struct Output {
    virtual ~Output()=default;
    virtual std::uint8_t frame(const Machine&,unsigned index) {return 0;}
    virtual Options settings(Options current) {return current;}
    virtual void sample(Stereo) {}
    virtual void sample_at(Time, Stereo value) { sample(value); }
    virtual void speaker_sample(Time at,Stereo /*raw*/,Stereo heard) { sample_at(at,heard); }
    virtual void save(const Image&) {}
    virtual void slot_event(SlotEvent,unsigned,const Image&) {}
    virtual void rom_write(unsigned /*pc*/,unsigned /*address*/,Time) {}
    virtual void discard() {}
};
struct Observer {
    virtual ~Observer()=default;
    virtual void completed(const Machine&,unsigned,Routine,bool) {}
    virtual void dispatch(const Machine&,unsigned pc) {}
    virtual void access(const Machine&,const MainCycle&) {}
    virtual void sound(const Machine&,const SoundAccess&) {}
    virtual void grant(const Machine&,bool) {}
    virtual void video(const Machine&,VideoEvent) {}
    virtual void interrupt(const Machine&,unsigned,bool) {}
    virtual void exception(const Machine&,unsigned) {}
};

// Joined on the main thread. Events carry their original console times,
// which may precede the most recent 68000 callback. Merge in clock order.
struct BoardObserver {
    virtual ~BoardObserver()=default;
    virtual void sound_at(Time,const SoundAccess&)=0;
    virtual void sound_at_detail(Time t,const SoundAccess& op,std::uint16_t,bool) { sound_at(t,op); }
    virtual void grant_at(Time,bool)=0;
};
#ifdef PSII_REFERENCE_BOARD
// One writer per test machine. Read only after the board has settled.
struct DrumAudit {
    Time count{};
    std::vector<std::pair<Time,SoundState>> original;
    std::vector<std::pair<Time,Drums>> native;
    void observe(Time at,const SoundBus& board) {
        if(board.native) {
            if(count==board.drums.completed) return;
            native.emplace_back(at,board.drums);
        } else {
            const auto& state=board.cpu.checkpoint();
            if(count==state.core.instr_count) return;
            original.emplace_back(at,state);
        }
        ++count;
    }
};
#endif
struct WorkerConfig {
    void (*place)(unsigned){};
    unsigned index{};
    bool dedicated{};
    bool synchronous{};
    bool speaker{};
    unsigned spins{};                   // looks before sleeping, or the usual number
#ifdef PSII_REFERENCE_BOARD
    DrumAudit* audit{};
#endif
    // Optional host measurement, owned by the caller of flush.
    std::uint64_t* wait_ns{};
};
class SoundWorker;

class Machine final : public MainBus, public VideoHost {
    friend class Playback; // Copy a settled board at driver entry for host audio.
    friend class GameText; // Refresh the two field text caches while paused.
    const Cartridge& cartridge;
    Output& out;
    Observer* watch{};
    ConsoleState s;
#ifdef PSII_REFERENCE_BOARD
    MainCpu cpu;
    void original_step(unsigned sp,unsigned opcode);
#else
    NativeMain cpu;
#endif
#ifdef PSII_REFERENCE_BOARD
    // A reset can unwind a converted step while the video processor
    // still owns the bus. Its visible registers live until vector reload.
    Working in_flight{};
    friend struct Original;
    bool original{},directed{};
    std::optional<Entry> work_call;
#else
    static constexpr bool original=false,directed=false;
    static constexpr std::optional<Entry> work_call{};
#endif
    bool restored{},stale_calls{},staleDrums{};
    bool reset_entry=true;
    unsigned exception_vector{};
    Progress progress;
    Counts counts;
    std::vector<NestedReturn> nested;
    void dispatch();
    void check_selection(unsigned dest,bool full,const Site* known_dest=nullptr,const Continuation* irq=nullptr) const;
    void check_destination(bool full,const Site* known_dest=nullptr) const;
    void start_frame(unsigned caller,unsigned dest,unsigned slot,unsigned target,FrameKind kind);
    Options award_rules();
    void cancel_calls();
    void start_root(unsigned entry);
    void accept_interrupt(unsigned sp);
    const Site* converted_step(const Site&,unsigned sp);
#ifndef PSII_REFERENCE_BOARD
    void skip_wait();
#endif
    unsigned pc{};
    bool single_phase{};
    bool stopped{},active{},frame_due{},resetting{};
    std::optional<Image> pending;
    std::unique_ptr<SoundWorker> board;
    BoardObserver* events{};
    WorkerConfig config;
    bool coherent{true};
    unsigned cached_pc{~0u};
    const Site* cached_site{};
    mutable std::array<bool,Progress::capacity> frame_checked{};
    void refresh_fast_clock();
#ifdef PSII_REFERENCE_BOARD
    void advance_single_phase(Time end);
#endif
    void sync_board(Time);
    void sync_beam();
    void advance_group(Time);
    void publish_frame();
    std::uint16_t port(MainCycle);
    std::uint16_t devices(MainCycle);
    void sync_mix();
    void wait_video();
    void reset_pulse();
    void run_until(Time);
    void commit();
public:
    Machine(const Cartridge&,const Image&,Output&,Observer* =nullptr,bool single_phase=false);
    ~Machine();
    // Switch before the first instruction. The single-phase and ordinary
    // paths remain available for observers that inspect intermediate state.
    void pipeline(BoardObserver* =nullptr, WorkerConfig ={});
    void synchronize();
    const Video& live_video() const { return s.video; }
    const SoundBus& live_sound() const { return s.sound; }
    Machine(const Machine&)=delete;
    Machine& operator=(const Machine&)=delete;
    // With a worker, the entire state is observable at a frame callback,
    // after a checkpoint, or on initialization. Never race a live board.
    const ConsoleState& state() const {
        if(!coherent) throw std::logic_error("Unsettled machine observation");
        return s;
    }
    const auto& main() const {return cpu;}
    const Counts& executions() const {return counts;}
    const Progress& continuation() const {return progress;}
    unsigned instruction() const {return pc;}
    bool failed() const {return stopped;}
    void options(Options initial) {
        if(time()!=0 || !initial.valid()) throw std::logic_error("Invalid initial settings");
        progress.selected=initial;
    }
    void buttons(std::uint8_t initial) {
        if(time()!=0) throw std::logic_error("Initial buttons after power-on");
        s.ports.buttons=initial;
    }
    void step();
    void reset();
    void checkpoint(Snapshot&);
    void restore(const Snapshot&);

    Time time() const override {return s.clock.now;}
    void advance(Time end) override;
    std::uint16_t access(MainCycle) override;
    std::uint8_t interrupt_level() const override;
    void interrupt_taken(std::uint8_t level) override;
    void acknowledge(std::uint8_t level) override;
    void exception(std::uint16_t vector) override;
    std::uint16_t video_read(unsigned address) override;
    void video_event(VideoEvent event) override;
    [[gnu::always_inline]] Time video_event(Time at) {
#ifdef PSII_REFERENCE_BOARD
        // A single-phase control cannot have a worker or a deferred beam.
        if(single_phase) {
            if(at!=s.video.next) throw std::logic_error("event alignment");
            s.video.step_reference(*this);
            if(frame_due) [[unlikely]] publish_frame();
            return s.video.next;
        }
#endif
        if(at!=s.video.next) {
            if(board && s.video.next<at) s.video.finish_span(at);
            if(at!=s.video.next) throw std::logic_error("event alignment");
        }
        s.video.step(*this);
        if(frame_due) [[unlikely]] publish_frame();
        return board ? s.video.next_observable() : s.video.next;
    }
    Time input_event(Time now);
    void fm_event(Time now);
    void psg_event(Time now);
    void z80_event(Time now);
};

} // namespace psii
