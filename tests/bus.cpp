// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/bus.h"
#include "game/timing.h"
#include "check.h"
#include <array>
#include <iostream>
#include <random>
#include <vector>

using namespace psii;
namespace {
// Randomized differential test verifying that MainBus inline fast-path clocks
// and ROM/Work-RAM strobes match pure-virtual MainBus behavior bit-for-bit
// across refresh windows, IRQ transitions, open-bus latch, and RAM wraparound.
void fast_bus_differential() {
    struct MockBus final : MainBus {
        Time now{};
        Time event_at{1000};
        Refresh refresh{};
        VerticalRequest vertical{};
        bool irq_enabled{};
        bool victory{};
        std::uint16_t open{};
        std::array<std::uint8_t,4096> rom{};
        std::array<std::uint8_t,65536> ram{};
        bool enable_fast{};
        unsigned fast_hits{}, slow_hits{};

        void sync_fast() {
            if(!enable_fast) { fast_now=nullptr; return; }
            fast_now=&now;
            fast_limit=event_at;
            fast_irq_on=irq_enabled;
            fast_irq_visible=vertical.visible;
            fast_rom=rom.data();
            fast_rom_size=static_cast<std::uint32_t>(rom.size());
            fast_ram=ram.data();
            fast_open=&open;
            fast_victory=victory;
            fast_cart_refresh_at=refresh.cart_due*m68k_cycle;
            fast_work_refresh_at=std::min(refresh.cart_due,refresh.work_due)*m68k_cycle;
        }
        Time time() const override { return now; }
        void advance(Time until) override {
            ++slow_hits;
            now=until;
            if(now>=event_at) event_at=now+300+((now/m68k_cycle)%200)*m68k_cycle;
            sync_fast();
        }
        std::uint8_t interrupt_level() const override {
            return irq_enabled ? vertical.level(now) : 0;
        }
        std::uint16_t access(MainCycle op) override {
            ++slow_hits;
            unsigned w=refresh.wait(now/m68k_cycle,op.address);
            if(w) advance(later(now,w*m68k_cycle));
            std::uint16_t res=0;
            const bool pair=op.width==2;
            if(op.address<rom.size()) {
                res=op.write ? op.value : (pair ? std::uint16_t((rom[op.address]<<8)|rom[op.address+1]) : rom[op.address]);
            } else if(op.address>=0xe00000) {
                const unsigned off=op.address&65535u;
                if(!op.write) res=pair ? std::uint16_t((ram[off]<<8)|ram[(off+1)&65535u]) : ram[off];
                else {
                    if(pair) ram[off]=std::uint8_t(op.value>>8);
                    ram[(off+pair)&65535u]=std::uint8_t(op.value);
                    res=op.value;
                }
            }
            const std::uint16_t driven=op.write ? op.value : res;
            if(pair) open=driven;
            else if(op.address&1) open=std::uint16_t((open&0xff00u)|driven);
            else open=std::uint16_t((open&0xffu)|(driven<<8));
            sync_fast();
            return res;
        }
    };

    std::mt19937 rng(0x68000b55u);
    MockBus ref, fast;
    fast.enable_fast=true;
    for(auto& b:ref.rom) b=static_cast<std::uint8_t>(rng());
    for(auto& b:ref.ram) b=static_cast<std::uint8_t>(rng());
    fast.rom=ref.rom;
    fast.ram=ref.ram;
    ref.sync_fast();
    fast.sync_fast();

    Working wr{}, wf{};
    timing::Timing tr{wr,ref}, tf{wf,fast};
    for(unsigned iter=0;iter<50000;++iter) {
        const unsigned op=rng()%100;
        if(op<45) {
            const unsigned n=1+(rng()%16);
            tr.clocks(n);
            tf.clocks(n);
        } else if(op<70) {
            const bool byte=(rng()&1)!=0;
            const std::uint32_t addr=byte ? (rng()%ref.rom.size()) : ((rng()%(ref.rom.size()-1))&~1u);
            const bool poll=(rng()&3)==0;
            CHECK(tr.strobe(addr,false,0,byte,poll)==tf.strobe(addr,false,0,byte,poll));
        } else if(op<95) {
            const bool write=(rng()&1)!=0;
            const bool byte=(rng()&1)!=0;
            const unsigned raw=rng()%65536;
            const std::uint32_t addr=0xe00000u|(byte ? raw : (raw&~1u));
            const std::uint16_t val=byte ? std::uint16_t(rng()&255u) : std::uint16_t(rng()&65535u);
            const bool poll=(rng()&3)==0;
            CHECK(tr.strobe(addr,write,val,byte,poll)==tf.strobe(addr,write,val,byte,poll));
        } else {
            // Toggle IRQ / raise / clear / victory flag
            const unsigned k=rng()%4;
            if(k==0) { ref.irq_enabled=fast.irq_enabled=!ref.irq_enabled; }
            else if(k==1) { ref.vertical.raise(ref.now); fast.vertical.raise(fast.now); }
            else if(k==2) { ref.vertical.clear(); fast.vertical.clear(); }
            else { ref.victory=fast.victory=!ref.victory; }
            fast.sync_fast();
        }
        CHECK(ref.now==fast.now && ref.open==fast.open && ref.refresh==fast.refresh &&
              wr.pins==wf.pins && wr.sampled==wf.sampled && wr.check==wf.check);
    }
    CHECK(ref.ram==fast.ram);
    CHECK(fast.slow_hits<ref.slow_hits/4);
}
} // namespace

int main() try {
    Refresh r;
    std::vector<Time> delays;
    for (Time t=0;t<680;) {
        auto delay=r.wait(t,0x100);
        if (delay) { CHECK(delay==2); delays.push_back(t); }
        t+=4+delay;
    }
    CHECK((delays==std::vector<Time>{128,258,384,514,640}));
    // Independently measured 126/130 alternation, VDP access at the
    // deadline, and the chip-model window after a long idle.
    for(Time n=120;n<=280;n++) {
        Refresh one;
        auto c=n%128;
        CHECK(one.wait(n,0x100)==(n<128 ? 0u : c<17 ? 2u : c==17 ? 1u : 0u));
    }
    r={};
    CHECK(!r.wait(130,0xc00000) && !r.wait(135,0));
    for (Time n=0;n<270;n++) {
        Refresh one;
        auto phase=(n+21)%133;
        CHECK(one.wait(n,0xff1234)==(phase<15 ? 3u : phase<20 ? 20-phase : 0u));
        if (n>=112 && n<=126) {
            CHECK(!one.wait(n+115,0xff0010));
            CHECK(one.wait(n+116,0xff0010)==3);
        }
    }
    for (unsigned high=0;high<64;high++) {
        for (unsigned low=0;low<1024;low++) {
            CHECK(video_status(0xfc00|low,(high<<10)|1023)==(high<<10|low));
        }
    }
    fast_bus_differential();
    std::cout<<"Independent refresh domains, interrupted refresh and status bus passed\n";
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
