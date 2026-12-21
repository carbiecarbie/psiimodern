// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/native_main.h"
#include "console/processors.h"
#include "check.h"
#include <iostream>
#include <memory>
#include <vector>

namespace {
using namespace psii;
struct Event {
    enum Kind { Advance, Access, Interrupt, Acknowledge } kind;
    Time time;
    Working visible;
    MainCycle op;
    bool operator==(const Event&) const = default;
};
struct Board final : MainBus {
    Time now{};
    unsigned level{},waitAddress{},waits{};
    MainCpu* original{};
    NativeMain* player{};
    std::vector<Event> trace;
    Time time() const override {return now;}
    Working visible() const {return player ? player->boundary() : original->boundary();}
    void advance(Time end) override {
        now=end;
        trace.push_back({Event::Advance,now,visible(),{}});
    }
    std::uint8_t interrupt_level() const override {return level;}
    void interrupt_taken(std::uint8_t n) override {
        CHECK(n==6);
        trace.push_back({Event::Interrupt,now,visible(),{}});
    }
    void acknowledge(std::uint8_t n) override {
        CHECK(n==6);
        trace.push_back({Event::Acknowledge,now,visible(),{}});
        level=0;
    }
    std::uint16_t access(MainCycle op) override {
        if(waits && op.address==waitAddress) advance(now+waits*m68k_cycle);
        // Synthetic vectors. Use a high return PC so the two halves differ.
        if(!op.write) switch(op.address) {
        case 0: op.value=0xff;break;
        case 2: op.value=0xfe00;break;
        case 4: case 120: op.value=0;break;
        case 6: op.value=0x206;break;
        case 122: op.value=vertical_entry;break;
        default: op.value=std::uint16_t(op.address^0x465a);
        }
        trace.push_back({Event::Access,now,visible(),op});
        return op.value;
    }
};
void compare(const Board& a,const Board& b) {
    CHECK(a.trace.size()==b.trace.size() && !a.trace.empty());
    for(unsigned i=0;i<a.trace.size();++i) {
        if(a.trace[i]!=b.trace[i]) std::cerr<<"Board event "<<i<<" at "<<a.trace[i].time<<"\n";
        CHECK(a.trace[i]==b.trace[i]);
    }
    CHECK(a.now==b.now && a.visible()==b.visible());
}
}

void native_cycles() {
    Board a,b;
    auto reference=std::make_unique<MainCpu>(a);
    NativeMain native(b);
    a.original=reference.get();
    b.player=&native;
    MainRegisters initial{};
    initial.sr=0x2704;
    initial.ssp=0xfffe00;
    initial.pc=0x206;
    reference->initialize(initial);
    native.initialize(initial);
    CHECK(a.visible()==b.visible());
    constexpr unsigned irq_bus[]={0xfffdfe,0xfffdfa,0xfffdfc,120,122,vertical_entry,vertical_entry+2};
    constexpr unsigned reset_bus[]={0,2,4,6,0x206,0x208};
    for(unsigned phase=0;phase<10;++phase) for(unsigned slot=0;slot<=std::size(irq_bus);++slot) {
        a.now=b.now=phase*m68k_cycle;
        a.level=b.level=6;
        a.waits=b.waits=slot?3:0;
        a.waitAddress=b.waitAddress=slot?irq_bus[slot-1]:0;
        initial.pc=0x10786;
        initial.sr=0x231b;
        initial.opcode=0x4e71; // One synthetic NOP to sample the pending level.
        initial.prefetch=0x2040;
        reference->initialize(initial);
        reference->setClock(phase);
        reference->execute();
        a.trace.clear();b.trace.clear();
        b.now=a.now;
        native.restore({reference->boundary(),b.now});
        auto saved=native.checkpoint();
        CHECK(native.accepting());
        reference->execute();
        native.service_interrupt();
        compare(a,b);
        CHECK(native.getPC()==vertical_entry && native.getISP()==initial.ssp-6);
        b.now=saved.at;b.level=6;b.trace.clear();
        native.restore(saved);
        native.service_interrupt();
        compare(a,b);

        // Preserve queue latches until reset has fetched both vectors.
        a.trace.clear();b.trace.clear();
        a.waitAddress=b.waitAddress=slot?reset_bus[(slot-1)%std::size(reset_bus)]:0;
        a.level=b.level=phase&1?6:0;
        reference->reset();
        native.reload_vectors();
        compare(a,b);
        CHECK(native.getPC()==0x206 && native.getSR()==0x2700);
    }
    std::cout<<"Native reset and IRQ, 10 phases with and without stalls, restore matched\n";
}
