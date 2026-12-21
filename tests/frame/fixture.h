// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../check.h"
#include "console/bus.h"
#include "console/cartridge.h"
#include "game/routines.h"
#include "game/town_paths.h"
#if !defined(PSII_NO_MAIN_CPU)
#include "console/processors.h"
#endif
#include <iostream>
#include <memory>
#include <vector>

namespace frame_tests {
using namespace psii;
using U=std::uint32_t;
using W=std::uint16_t;
using B=std::uint8_t;
constexpr U stack=0xfffa00, stop=0xff8000;

// Keep all the CPU state the device can see, including at the two
// clocks on either side of a strobe. A refresh wait is charged once.
struct Observation {
    enum Kind { Advance, Bus, Retire } kind;
    Time time;
    Working cpu;
    Refresh refresh;
    MainCycle op{};
    bool operator==(const Observation&) const = default;
};
struct Fixture final : MainBus {
    const Cartridge& cart;
    Time now{},pulse=never;
    Refresh refresh{};
    std::array<B,65536> ram{};
    std::vector<Observation> events;
    Working w{};
#if !defined(PSII_NO_MAIN_CPU)
    std::unique_ptr<MainCpu> core;
#endif
    explicit Fixture(const Cartridge& c,bool reference=false):cart(c) {
#if !defined(PSII_NO_MAIN_CPU)
        if(reference) core=std::make_unique<MainCpu>(*this);
#else
        CHECK(!reference);
#endif
    }
    void put(U a,U value,U bytes) {
        while(bytes) {ram[(a+--bytes)&65535]=B(value);value>>=8;}
    }
    U get(U a,U bytes) const {
        U value=0;
        while(bytes--) value=value*256+ram[a++&65535];
        return value;
    }
    Time time() const override {return now;}
    B interrupt_level() const override {return now>=pulse?6:0;}
    Working current() const {
#if !defined(PSII_NO_MAIN_CPU)
        if(core) return core->boundary();
#endif
        return w;
    }
    void advance(Time until) override {
        CHECK(until>=now);
        now=until;
        events.push_back({Observation::Advance,now,current(),refresh});
    }
    W access(MainCycle c) override {
        CHECK((c.width==1 || c.width==2) && (c.width==1 || !(c.address&1)));
        now+=m68k_cycle*refresh.wait(now/m68k_cycle,c.address);
        if(c.address>=0xe00000) {
            if(c.write) put(c.address,c.value,c.width);
            else c.value=W(get(c.address,c.width));
        } else if(c.address<0xc0000) {
            if(!c.write) c.value=c.width==1 ? cart.byte(c.address) : cart.word(c.address);
        } else if(!c.write) {
            // Synthetic source for port and cartridge strobes. The full
            // console tests supply the real ports, arbitration and SRAM.
            c.value=W(get(c.address,c.width));
        }
        events.push_back({Observation::Bus,now,current(),refresh,c});
        return c.value;
    }
    void begin(MainRegisters state,Time at,Time irq=never) {
        now=at;pulse=irq;refresh={};
        CHECK(now%m68k_cycle==0);
        state.opcode=cart.word(state.pc);
        state.prefetch=cart.word(state.pc+2);
        w={state,state.prefetch,state.prefetch,0,interrupt_level(),0,6,true};
#if !defined(PSII_NO_MAIN_CPU)
        if(core) {
            core->initialize(state);
            core->setClock(now/m68k_cycle);
            w=core->boundary();
        }
#endif
    }
    void step() {
        const U pc=w.pc,before=w.ssp;
        const auto site=region(pc);
        CHECK(site && w.sampled<=((w.sr>>8)&7));
        events.clear();
#if !defined(PSII_NO_MAIN_CPU)
        if(core) {
            core->execute();
            CHECK(m68k_cycle*Time(core->getClock())==now);
            w=core->boundary();
        }
#endif
#if !defined(PSII_ORIGINAL_ONLY)
        if(!reference()) {
            if(w.pins==w.sampled) w.check=false;
            const Step result=execute_routine(site->owner,w,*this);
            const auto flow=site->flow;
            const auto kind=flow==Flow::InterruptReturn ? Exit::InterruptReturn :
                            flow==Flow::Call ? Exit::Call : flow==Flow::Return ? Exit::Return :
                            flow==Flow::Tail ? Exit::Tail : flow==Flow::Restart ? Exit::Restart : Exit::Next;
            if(result.kind==Exit::Exception) {
                // A zero divisor traps to the handler with the next address stacked.
                CHECK((cart.word(pc)&0xf0c0)==0x80c0 && w.pc==cart.pointer(20) &&
                      w.ssp==before-6 && get(w.ssp+2,4)==pc+site->size);
                events.push_back({Observation::Retire,now,w,refresh});
                return;
            }
            CHECK(result.kind==kind && result.resume==(kind==Exit::Call ? pc+site->size : 0));
            CHECK(kind==Exit::InterruptReturn ? w.pc==get(before+2,4) :
                  kind==Exit::Return ? w.pc==get(before,4) : site->allows(pc,w.pc));
            if(flow==Flow::ConditionalTail) CHECK(site->leaves(w.pc)==(w.pc==site->target));
            if(kind==Exit::Call) {
                CHECK(w.ssp==before-4 && get(w.ssp,4)==result.resume);
                CHECK(region(result.resume) && region(result.resume)->owner==site->owner);
            } else if(kind==Exit::Return) CHECK(w.ssp==before+4);
            else if(kind==Exit::InterruptReturn) CHECK(w.ssp==before+6 && w.sr==get(before,2));
            else CHECK(w.ssp==before+site->stack_change);
        }
#endif
        events.push_back({Observation::Retire,now,w,refresh});
    }
    bool reference() const {
#if defined(PSII_NO_MAIN_CPU)
        return false;
#else
        return bool(core);
#endif
    }
};

inline bool field_part(const Region& span,std::string_view lot) {
    if(span.owner!=Routine::Field) return false;
    if(span.entry<0xa42e) return lot=="inventory";
    if(span.entry<0xaa6e) return lot=="techniques";
    return lot=="equipment";
}
inline std::string_view map_group(const Region& span) {
    switch(span.owner) {
    case Routine::Population: return "population";
    case Routine::Actors: return "actors";
    case Routine::Obstacles: return "obstacles";
    case Routine::Movement: return "movement";
    case Routine::Boot: if(span.entry==0x7c14) return "exploration";break;
    case Routine::Triggers: return "triggers";
    case Routine::Terrain: return "terrain";
    case Routine::PartyGraphics: return "party_graphics";
    default: break;
    }
    return {};
}
inline std::string_view town_group(const Region& span) {
    if(span.owner==Routine::Room) return "room";
    if(span.owner!=Routine::Town) return {};
    if(span.entry<0xb666) return "party_desk";
    if(span.entry<0xba54) return "treatment";
    if(span.entry<0xc044) return "shops";
    if(span.entry<0xc4ee) return "storage";
    if(span.entry<0xcbce) return "travel";
    if(span.entry<0xd006) return "departures";
    if(span.entry<0xd7be) return "transactions";
    if(span.entry<0xddd0) return "interaction";
    if(span.entry<0xe4f8) return "story";
    return "contents";
}
inline std::string_view battle_group(const Region& span) {
    switch(span.owner) {
    case Routine::Lineup: return "lineup";
    case Routine::Cursors: case Routine::Scenery: return "choices";
    case Routine::Fighters: return span.entry<0x26ec ? "fighters" : span.entry<0x2c8e ? "strikes" : "enemies";
    case Routine::Cast: return "cast";
    case Routine::Ending: return "ending";
    case Routine::Combat: case Routine::Living: return "combat";
    case Routine::Turns: return span.entry<0xf270 ? "turns" : "levels";
    case Routine::Money: if(span.entry==0xf4be) return "levels";break;
    default: break;
    }
    return {};
}
constexpr bool battle_lot(std::string_view lot) {
    for(std::string_view name:{"lineup","choices","fighters","strikes","enemies","cast","ending","combat",
                               "turns","levels"})
        if(lot==name) return true;
    return false;
}
constexpr bool battle_code(U pc) {
    return (pc>=0x796 && pc<0x9ba) || (pc>=0x180a && pc<0x36cc) || (pc>=0x4cfc && pc<0x55a2) ||
           (pc>=0x7590 && pc<0x79f2) || (pc>=0x84cc && pc<0x88e6) || (pc>=0xddb0 && pc<0xddd0) ||
           (pc>=0xeada && pc<0xf270) || (pc>=0xf328 && pc<0xf5a4);
}
inline void prepare_trial(Fixture& b,U pc,U v,U slot,Time phase) {
    constexpr B fills[]{0,0xff,0x80,0x7f,1,2,0x40,0x95};
    constexpr W values[]{0,0x8000,0xfffe,0x1234,2,0xffff,0x7ffc,0x120};
    b.ram.fill(fills[v%8]);
    b.put(stack,stop,4);
    MainRegisters r{};
    r.ssp=stack;r.pc=pc;
    r.sr=0x2700|(v<8 ? v : 31-v+8);
    for(U i=0;i<r.a.size();++i) r.a[i]=0xff2000+i*0x800;
    for(U i=0;i<r.d.size();++i)
        r.d[i]=((0xa517+i)<<16)|values[(v+i+3*(v/8))%8];
    if(pc==0xb2da || pc==0xb728 || pc==0xe83e) r.d[0]&=~1u;
    if(pc==0xb6d8 || pc==0xe02c || pc==0xe214 || pc==0xe21c) r.d[1]&=~1u;
    if((pc==0xd80c || pc==0xd9d6) && v<8)
        r.d[pc==0xd80c?6:0]=v%3*65536u+values[v];
    if(pc==0xb65e || pc==0xb660) {
        r.a[0]=desk_stack;
        r.sr=0x2700;
        r.usp=pc==0xb660 || v%2?desk_stack:0x123456;
    }
    if(pc>=0xaf1a && pc<=0xe998) {
        for(const auto& t:town_tables) {
            if(pc!=t.pc-6 && pc!=t.pc-4 && pc!=t.pc) continue;
            const auto value=t.first()+(pc==t.pc?slot:v%t.count);
            auto& index=r.d[t.reg()];
            index=(index&0xffff0000)+value*(pc==t.pc-6?1:4);
        }
    }
    if(pc==0xa7a) r.d[0]&=~1u;
    if(pc==0x7168 || pc==0x716e) r.d[1]&=~1u;
    if(map_object_code(pc)) {
        for(auto t:map_tables) {
            if(pc==t.pc-6) b.put(r.a[0]+34,v%t.count,2);
            if(pc==t.pc-2 || pc==t.pc)
                r.d[0]=(r.d[0]&0xffff0000)+(pc==t.pc?4*slot:v%t.count);
        }
    }
    if(pc>=0x99d2 && pc<0xaee4) {
        for(auto t:field_tables) {
            if(pc==t.read) b.put(t.address,t.phase()?1:t.first+v%t.count,
                                 t.pc==0xa624 || t.pc==0x9b36 ? 1 : 2);
            if(pc!=t.pc-6 && pc!=t.pc-4 && pc!=t.pc) continue;
            auto& index=r.d[t.phase()?1:0];
            const U key=(pc==t.pc ? slot : v%t.count)+t.phase();
            index=(index&0xffff0000)+(pc==t.pc-6 ? key : key*4);
        }
        if(pc==0x99ea || pc==0x99ee || pc==0x9a20) {
            b.put(0xde80,v%5,2);
            r.d[1]=(r.d[1]&0xffff0000)+1;
        }
        if(pc==0x9ac4) b.put(0xde68,v,1);
        if(pc==0xa5d4 || pc==0xa5f8) b.put(0xde66,39+v%13,1);
        if(pc==0x9c08 && v<12) r.d[6]=(r.d[6]&65535)+(v%3)*65536;
    }
    if(pc==0xf5ac || pc==0xf5b4) {
        b.put(0xde10,(b.get(0xde10,2)&0xff00)+(v*11)%layout_slots,2);
        b.put(0xde54,v,2);
    }
    if(pc==0xf5c0) r.d[0]=(r.d[0]&0xffffff00)+(v*11)%layout_slots;
    if(pc==0xf5c4 || pc==0xf5d6) r.d[0]=(r.d[0]&0xffff0000)+(v*11)%layout_slots;
    if(pc==0xf5d8) r.d[0]=(r.d[0]&0xffff0000)+4*((v*11)%layout_slots);
    if(pc==0xf5dc) r.d[0]=(r.d[0]&0xffff0000)+4*slot;
    if(pc==0xf5d2 || pc==0xf5ce) b.put(0xde54,(v*11)%layout_slots,2);
    if(pc==0x2a8) r.d[0]=(r.d[0]&0xffff0000)+8*slot;
    if(pc==0x324) r.d[0]=1+(v*17)%69;
    if(pc==0x326) {
        r.a[1]=0x67e;
        r.d[0]=(r.d[0]&0xffff0000)+4*(slot+1);
    }
    if(pc==0x386) {
        // The scheduler already rejected depths outside this range.
        b.put(r.a[0]+18,1024+v*1023,2);
        r.d[0]=U(std::int16_t(values[v%8]))*1024;
    }
    if(pc==0x4fa) r.d[0]&=~1u;
    if(pc==0xd170 || pc==0xd4f8) r.d[1]=1+v%region(pc+6)->slots;
    if(pc==0xd164) r.d[0]=(r.d[0]&0xffff0000)+4*slot;
    if(pc==0xd176 || pc==0xd4fe || pc==0xd1cc)
        r.d[1]=(r.d[1]&0xffff0000)+4*(slot+(pc!=0xd1cc));
    if(pc==0x166a || pc==0x169e || pc==0x16c0 || pc==0x1702)
        r.d[1]=r.d[2]=r.d[3]=v*17;
    if(pc==0x14f2 || pc==0x15da || pc==0x1784 ||
       pc==0x58b6 || pc==0x592c || pc==0x596a || pc==0x59fe)
        r.d[0]=v%region(pc+2)->slots;
    if(pc==0x14f4 || pc==0x15dc || pc==0x1786 ||
       pc==0x58b8 || pc==0x592e || pc==0x596c || pc==0x5a00)
        r.d[0]=(r.d[0]&0xffff0000)+4*slot;
    if(pc==0x5af4) r.d[0]=(r.d[0]&0xffff0000)+4*(slot+1);
    if(pc==0x6094) r.d[0]&=0xffff001c;
    if(pc==0x6136) r.a[3]=region(pc)->slot(slot);
    if(pc==0x61ce || pc==0x61e0) r.d[0]&=0xffff01fe;
    // Only word-addressed lookups need an even offset. Preserve odd
    // inputs for phase arithmetic and byte-indexed lookups.
    if((pc>=0x6462 && pc<=0x67f6 && (pc==0x6462 || pc==0x6472 || pc==0x6488 ||
        (pc>=0x64d4 && pc<=0x64e4) || pc==0x64fc || pc==0x6502 || pc==0x6508 ||
        pc==0x657c || pc==0x6580 || pc==0x65cc || pc==0x674e || pc==0x6786 ||
        pc==0x678a || pc==0x67f6)) || pc==0x6840 || pc==0x685e ||
        (pc>=0x689c && pc<=0x68a8) || (pc>=0x68cc && pc<=0x68d8) ||
        (pc>=0x6910 && pc<=0x6918) || (pc>=0x693c && pc<=0x6944)) r.d[0]&=~1u;
    if(pc==0x685e) r.d[2]&=~1u;
    if(battle_code(pc)) {
        // Object phases and selections. The registry holds every slot.
        auto table=[](U p){const auto s=region(p);return s && s->slots ? s : nullptr;};
        if(auto t=table(pc+6);t && b.cart.word(pc)==0x3028 && b.cart.word(pc+2)==34)
            b.put(r.a[0]+34,v%t->slots,2);
        if(auto t=table(pc+2);t && t->flow==Flow::Call) r.d[0]=(r.d[0]&0xffff0000)+v%t->slots;
        if(auto t=table(pc)) {
            const W extension=b.cart.word(pc+2);
            U base=pc+2+std::int8_t(extension);
            if(pc==0x2600) base=r.a[2]=slot<6 ? 0x25cc : 0x25a8;
            auto& index=r.d[extension>>12&7];
            index=(index&0xffff0000)+W(t->slot(slot)-base);
        }
        // Word and long reads through a data index stay aligned.
        if(pc==0x2fd0 || pc==0x2ff0) r.d[0]&=~1u;
        if(pc==0xddc4) r.d[1]&=~1u;
    }
    if(pc==0x5b1a || pc==0x5c6a) {
        b.put(stack,0x2500|(v*13&31),2);
        b.put(stack+2,stop,4);
    }
    const Time start=(1+v*11)*m68k_cycle;
    b.begin(r,start,phase==never ? never : start+phase);
}
} // namespace frame_tests
