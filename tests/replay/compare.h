// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "frame.h"

namespace verification {

struct Position {
    unsigned frame;
    Time time;
    std::uint64_t event;
    unsigned pc{},prior_pc{};
    // A directed trace can span several latches. Ordinary replay already
    // partitions events by frame and leaves this view empty.
    std::span<const Event> timeline{};
    [[noreturn]] void fail(const std::string& field) const {
        unsigned at_frame=frame;
        for(size_t i=0;i<event && i<timeline.size();++i)
            if(timeline[i].kind==Event::Pad) at_frame=timeline[i].a+2;
        throw std::runtime_error("frame "+std::to_string(at_frame)+" half tick "+std::to_string(time)+
            " event "+std::to_string(event)+" field "+field+
            " PC "+std::to_string(pc)+" previous PC "+std::to_string(prior_pc));
    }
};

inline void compare_events(std::span<const Event>,std::span<const Event>,Position);

inline void compare_steps(const std::vector<Retired>& a,const std::vector<Retired>& b,
                          Position pos,std::span<const Event> x={},std::span<const Event> y={}) {
    auto [i,j]=std::mismatch(a.begin(),a.end(),b.begin(),b.end());
    if(i==a.end() && j==b.end()) return compare_events(x,y,pos);
    auto& step=i==a.end()?*j:*i;
    pos.pc=step.pc;if(i!=a.begin()) pos.prior_pc=(i-1)->pc;
    pos.time=j==b.end()?step.at:std::min(step.at,j->at);
    // Use the merged device stream for the global event index. A bus
    // discrepancy before retirement takes precedence over a later result.
    auto prefix=[&](std::span<const Event> stream) {
        auto end=std::find_if(stream.begin(),stream.end(),[&](const auto& e) {
            return e.at>pos.time || (e.at==pos.time && e.kind==Event::Dispatch);
        });
        return stream.first(end-stream.begin());
    };
    auto prior=prefix(x);
    compare_events(prior,prefix(y),pos);
    pos.event+=prior.size();
    std::ostringstream field;
    field<<"completed instruction PC $"<<std::hex<<step.pc;
    if(i!=a.begin()) field<<" after $"<<(i-1)->pc<<" at "<<std::dec<<(i-1)->at;
    if(i==a.end() || j==b.end()) pos.fail(field.str()+" missing step");
#define STEP(member) if(i->member!=j->member) pos.fail(field.str()+" " #member)
    STEP(pc); STEP(at); STEP(interrupt);
    STEP(state.pc); STEP(state.d); STEP(state.a); STEP(state.ssp); STEP(state.usp);
    STEP(state.sr); STEP(state.opcode); STEP(state.prefetch); STEP(state.pins);
    STEP(state.sampled); STEP(state.check); STEP(state.data); STEP(state.fc);
    STEP(state.input); STEP(state.output);
#undef STEP
    pos.fail(field.str());
}

inline void compare_events(std::span<const Event> x,std::span<const Event> y,Position pos) {
    if(x.size()==y.size() && (x.empty()||!std::memcmp(x.data(),y.data(),x.size()*sizeof(Event)))) return;
    auto [a,b]=std::mismatch(x.begin(),x.end(),y.begin(),y.end());
    pos.event+=a-x.begin();
    pos.pc=a==x.end()?b->pc:a->pc;
    if(a!=x.begin()) pos.prior_pc=(a-1)->pc;
    pos.time=a==x.end()?b->at:b==y.end()?a->at:std::min(a->at,b->at);
    if(a==x.end() || b==y.end()) pos.fail("missing or extra event");
    if(a->kind!=b->kind) pos.fail("kind");
    if(a->pc!=b->pc) pos.fail("PC");
    if(a->at!=b->at) pos.fail("time (other "+std::to_string(b->at)+")");
    if(a->phase!=b->phase) pos.fail("phase");
    if(a->a!=b->a) pos.fail("a");
    if(a->b!=b->b) pos.fail("b");
    if(a->c!=b->c) pos.fail("c");
    pos.fail("d");
}

inline void compare_state(const ConsoleState& a,const ConsoleState& b,Position pos,const char* where) {
    const bool mixed=a.sound.native!=b.sound.native;
    if(!mixed) {
        if(a==b) return;
    } else {
        if(a.clock==b.clock && a.refresh==b.refresh && a.vertical==b.vertical &&
           a.ports==b.ports && a.sound.ram==b.sound.ram && a.sound.pins==b.sound.pins &&
           a.sound.fm==b.sound.fm && a.sound.psg==b.sound.psg && a.sound.mixer==b.sound.mixer &&
           a.video==b.video && a.ram==b.ram && a.image==b.image &&
           a.dirty==b.dirty && a.saving==b.saving && a.open==b.open &&
           a.control==b.control && a.high==b.high && a.reset_at==b.reset_at &&
           a.resets==b.resets) {
            auto& control=a.sound.native?b.sound:a.sound;
            auto& drum=a.sound.native?a.sound:b.sound;
            drum_test::inspect(control.cpu.checkpoint(),drum.drums,{pos.frame,pos.event,pos.time});
            return;
        }
    }
    // Diagnose only when equality failed. A new member automatically
    // participates in the default equality even before it is named here.
#define FIELD(name) if(a.name!=b.name) pos.fail(std::string(where)+" " #name)
    FIELD(clock.now); FIELD(clock.video); FIELD(clock.z80); FIELD(clock.input);
    FIELD(clock.fm); FIELD(clock.psg); FIELD(clock); FIELD(refresh); FIELD(vertical); FIELD(ports);
    if(mixed) {
        auto& control=a.sound.native?b.sound:a.sound;
        auto& drum=a.sound.native?a.sound:b.sound;
        drum_test::inspect(control.cpu.checkpoint(),drum.drums,{pos.frame,pos.event,pos.time});
    } else {
        FIELD(sound.cpu); FIELD(sound.drums);
    }
    FIELD(sound.ram); FIELD(sound.pins.grant); FIELD(sound.pins.request);
    FIELD(sound.pins.reset); FIELD(sound.pins); FIELD(sound.fm); FIELD(sound.psg); FIELD(sound.mixer.phase);
    FIELD(sound.mixer); FIELD(video.row); FIELD(video.slot); FIELD(video.sub);
    FIELD(video.phase); FIELD(video.request); FIELD(video.granted); FIELD(video.claim);
    FIELD(video.receiving); FIELD(video.pending); FIELD(video.fifo); FIELD(video.read_due);
    FIELD(video.ram); FIELD(video.scroll); FIELD(video.palette); FIELD(video.reg);
    FIELD(video.image); FIELD(video); FIELD(ram); FIELD(image);
    FIELD(dirty); FIELD(saving); FIELD(open); FIELD(control); FIELD(high);
    FIELD(reset_at); FIELD(resets);
#undef FIELD
    if(!mixed) pos.fail(std::string(where)+" state");
}

inline void compare_frame(const FrameProof& a,const FrameProof& b,Position pos,std::uint64_t end) {
    pos.pc=a.instruction;
    pos.time=a.boundary.clock.now;
    compare_state(a.boundary,b.boundary,pos,"before pad");
    if(a.count!=b.count) pos.fail("frame number");
    if(a.at_boundary!=b.at_boundary) pos.fail("sample count at boundary");
    if(a.registers!=b.registers) pos.fail("68000 registers");
    if(a.working!=b.working) pos.fail("in-flight 68000 state");
    if(a.level!=b.level) pos.fail("interrupt level");
    if(a.instruction!=b.instruction) pos.fail("instruction");
    pos.time=a.after.state.clock.now;
    pos.event=end;
    compare_state(a.after.state,b.after.state,pos,"after instruction");
    if(a.after.cpu!=b.after.cpu) pos.fail("68000 internal state");
    if(a.samples!=b.samples) pos.fail("sample count after instruction");
    if(a.writes!=b.writes) pos.fail("save publications");
}

struct Proof {
    std::unique_ptr<FrameProof> frame{std::make_unique<FrameProof>()};
    std::vector<Event> events;
    std::uint64_t prior{},previous_samples{};
    std::string fingerprint,expected;

    std::string row() {
        auto& p=*frame;
        auto& s=p.boundary;
        const auto& post=p.after.state;
        unsigned samples=0,nonzero=0,stores=0,draws=0,holds=0;
        Position pos{p.count,0,prior};
        for(const auto& e:events) {
            if(e.at<pos.time || e.at>post.clock.now) pos.fail("ordered device time");
            pos.time=e.at;
            if(e.kind==Event::Sample) {
                if(e.phase!=previous_samples+samples) pos.fail("sample index");
                ++samples;
                if(e.a || e.b) ++nonzero;
            }
            if(e.kind==Event::Main && (e.d&256) && e.a>=0xfff636 && e.a<0xfff63a) ++stores;
            if(e.kind==Event::Dispatch && e.pc==0x6b98) ++draws;
            if(e.kind==Event::Pad) {
                if(e.a!=p.count-1 || e.b!=s.ports.buttons || e.c!=post.ports.buttons ||
                   e.at!=s.clock.now || previous_samples+samples!=p.at_boundary || holds)
                    pos.fail("pad boundary");
                ++holds;
            }
            ++pos.event;
        }
        if(!holds || !samples || previous_samples+samples!=p.samples) pos.fail("incomplete frame");
        CHECK(post.sound.mixer.last*Mixer::rate/Mixer::frequency==p.samples);
        CHECK(post.sound.mixer.last*Mixer::rate%Mixer::frequency==post.sound.mixer.phase);
        auto id=p.fingerprint();
        if(id!=fingerprint) pos.fail("reduced frame SHA-256");
        // Match the earlier recorder's field order, including its three
        // adjacent decimal status words. No raw memory is persisted.
        Codec saved;
        saved.snapshot(p.after);
        auto trace=sha256({reinterpret_cast<const Byte*>(events.data()),events.size()*sizeof(Event)});
        std::ostringstream out;
        out<<p.count<<' '<<s.clock.now<<' '<<post.clock.now<<' '<<p.at_boundary<<' '<<p.samples
           <<' '<<pos.event<<' '<<events.size()<<' '<<samples<<' '<<nonzero
           <<' '<<stores<<' '<<draws<<' '<<s.longword(0xf636)<<' '<<post.longword(0xf636)
           <<' '<<+s.ports.buttons<<' '<<+post.ports.buttons<<' '<<s.word(0xde54)
           <<' '<<s.word(0xc608)<<s.word(0xc60a)<<s.word(0xc60c)
           <<' '<<post.sound.mixer.last<<' '<<post.sound.mixer.phase<<' '<<id<<' '
           <<observation(p)<<' '<<saved.digest()<<' '<<trace;
        return out.str();
    }
    void check(const std::string& actual) {
        if(expected.empty()) return;
        if(expected.size()==64) {
            if(expected!=fingerprint)
                Position{frame->count,frame->boundary.clock.now,prior}.fail("historical frame hash");
            return;
        }
        if(expected==actual) return;
        constexpr const char* names[]={"number","boundary time","instruction time","boundary samples",
            "samples","event count","frame events","frame samples","nonzero samples","seed writes",
            "draws","boundary seed","post seed","pad","next pad","window","status","mixer clock",
            "mixer phase","frame hash","boundary state","instruction state","event digest"};
        std::istringstream a(expected),b(actual);
        unsigned column=0;
        std::string l,r;
        while((a>>l) && (b>>r) && l==r) ++column;
        Position{frame->count,frame->boundary.clock.now,prior}.fail(
            std::string("history ")+(column<std::size(names)?names[column]:"format"));
    }
};

} // namespace verification
