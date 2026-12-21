// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/routines.h"
#include "game/town_paths.h"
#include <Moira.h>
#ifdef PSII_REFERENCE_BOARD
extern "C" {
#include <z80.h>
#include <z80_fast.h>
}
#endif
#include <array>
#include <cstring>
#include <span>
#include <stdexcept>
#include <vector>

namespace psii {

// Only instruction boundaries are CPU checkpoints. Preserve the fine-grained
// machine state alongside this image, never a host stack or a bus pointer.
class MainCpu final : public moira::Moira {
    MainBus& bus;
    const Working* active{};
    const Working* cached{};
    std::uint32_t entry_pc0{}, entry_usp{}, entry_a0{}, prev_pc0{};
    Time interpreted{};
    friend class Machine;
    void flush_cached() {
        if(!cached) return;
        const auto& w=*cached;
        cached=nullptr;
        std::memcpy(reg.d,w.d.data(),sizeof(w.d));
        std::memcpy(reg.a,w.a.data(),sizeof(w.a));
        reg.usp=w.usp;
        reg.sp=w.ssp;
        reg.sr.t1=false;
        reg.sr.t0=false;
        reg.sr.s=true;
        reg.sr.m=false;
        reg.sr.ipl=static_cast<moira::u8>((w.sr>>8)&7);
        reg.sr.x=(w.sr>>4)&1;
        reg.sr.n=(w.sr>>3)&1;
        reg.sr.z=(w.sr>>2)&1;
        reg.sr.v=(w.sr>>1)&1;
        reg.sr.c=w.sr&1;
        reg.prev_pc0=prev_pc0;
        moira::Moira::setPC(w.pc);
        moira::Moira::setPC0(w.pc);
        queue.ird=w.opcode;
        queue.irc=w.prefetch;
        queue.edb=w.data;
        readBuffer=w.input;
        writeBuffer=w.output;
        reg.ipl=w.sampled;
        ipl=w.pins;
        fcl=w.fc&3;
        flags=w.check?moira::State::CHECK_IRQ:0;
    }
    bool accepting() const {
        if(cached) return cached->sampled>((cached->sr>>8)&7);
        return reg.ipl>reg.sr.ipl;
    }
    void service_interrupt();
    void reload_vectors();
    void begin(Working& w) {
        if(cached==&w) [[likely]] {
            if(active || accepting() || Time(clock)*m68k_cycle!=bus.time())
                throw std::logic_error("Unexpected processor state on routine entry");
            entry_pc0=w.pc;
            entry_usp=w.usp;
            entry_a0=w.a[0];
            w.check=w.check && (w.pins!=w.sampled);
            cached=nullptr;
            active=&w;
            return;
        }
        if(cached) flush_cached();
        if(active || (flags&~moira::State::CHECK_IRQ) || accepting() || !reg.sr.s || reg.sr.m ||
           reg.pc0!=moira::Moira::getPC() || Time(clock)*m68k_cycle!=bus.time())
            throw std::logic_error("Unexpected processor state on routine entry");
        std::memcpy(w.d.data(),reg.d,sizeof(w.d));
        std::memcpy(w.a.data(),reg.a,sizeof(w.a));
        w.usp=reg.usp;
        w.ssp=reg.sp;
        w.pc=moira::Moira::getPC();
        w.sr=std::uint16_t((reg.sr.t1<<15)|(reg.sr.t0<<14)|(reg.sr.s<<13)|(reg.sr.m<<12)|
                           (reg.sr.ipl<<8)|(reg.sr.x<<4)|(reg.sr.n<<3)|(reg.sr.z<<2)|
                           (reg.sr.v<<1)|reg.sr.c);
        w.opcode=queue.ird;
        w.prefetch=queue.irc;
        w.data=queue.edb;
        w.input=readBuffer;
        w.output=writeBuffer;
        w.pins=ipl;
        w.sampled=reg.ipl;
        w.fc=fcSource==0 ? static_cast<std::uint8_t>(4|fcl) : getFC();
        w.check=bool(flags&moira::State::CHECK_IRQ) && (w.pins!=w.sampled);
        entry_pc0=reg.pc0;
        entry_usp=reg.usp;
        entry_a0=reg.a[0];
        active=&w;
    }
    void end(const Working& w) {
        active=nullptr;
        const Time now=bus.time();
        if(now%m68k_cycle) throw std::logic_error("Off-clock routine exit");
        // The wait, protected video transfers and interrupt return change
        // the priority as well as the condition codes. These routines only
        // enter and leave in supervisor mode, with tracing off.
        if((w.sr&~0x071f)!=0x2000 ||
           !valid_user_stack(entry_pc0,entry_usp,w.usp,entry_a0,w.sr,w.pc))
            throw std::logic_error("Unexpected processor mode on routine exit");
        prev_pc0=entry_pc0;
        // Moira's direct clock query must see the retired instruction even
        // when the next converted step reuses the register cache.
        clock=static_cast<moira::i64>(now/m68k_cycle);
        cached=&w;
    }
    void cancel() {active=nullptr; cached=nullptr;}
    void sync(int cycles) override;
    std::uint16_t transact(std::uint32_t addr, std::uint8_t width,
                           bool write, std::uint16_t value = 0);
    std::uint8_t read8(std::uint32_t address) const override;
    std::uint16_t read16(std::uint32_t address) const override;
    std::uint32_t read32(std::uint32_t) const override;
    void write8(std::uint32_t address, std::uint8_t value) const override;
    void write16(std::uint32_t address, std::uint16_t value) const override;
    void write32(std::uint32_t, std::uint32_t) const override;
    void willInterrupt(std::uint8_t level) override { bus.interrupt_taken(level); }
    void willExecute(moira::M68kException, std::uint16_t vector) override { bus.exception(vector); }
    moira::IrqMode readIrqVector(std::uint8_t, std::uint8_t*) const override;
public:
    explicit MainCpu(MainBus& attached) : bus(attached) {}
    // Construct a synthetic initial condition, distinct from restoring a live CPU.
    void initialize(const MainRegisters& state);
    // Count entries to the actual core independently of the routine dispatcher.
    void execute() {
        if(cached) flush_cached();
        if(!accepting()) ++interpreted;
        moira::Moira::execute();
    }
    std::uint32_t getPC() const { return cached ? cached->pc : moira::Moira::getPC(); }
    std::uint32_t getPC0() const { return cached ? cached->pc : moira::Moira::getPC0(); }
    std::uint32_t getPrevPC0() const { return cached ? prev_pc0 : moira::Moira::getPrevPC0(); }
    std::uint32_t getSP() const { return cached ? cached->ssp : moira::Moira::getSP(); }
    std::uint8_t getCCR() const { return cached ? cached->sr&31 : moira::Moira::getCCR(); }
    std::uint8_t getIPL() const { return cached ? cached->pins : moira::Moira::getIPL(); }
    std::uint8_t getFC() const { return cached && !fcSource ? cached->fc : moira::Moira::getFC(); }
    std::uint16_t getEDB() const { return cached ? cached->data : moira::Moira::getEDB(); }
    std::uint32_t getISP() const { return cached ? cached->ssp : moira::Moira::getISP(); }
    std::uint32_t getUSP() const { return cached ? cached->usp : moira::Moira::getUSP(); }
    std::uint16_t getSR() const { return cached ? cached->sr : moira::Moira::getSR(); }
    std::uint16_t getIRD() const { return cached ? cached->opcode : moira::Moira::getIRD(); }
    std::uint16_t getIRC() const { return cached ? cached->prefetch : moira::Moira::getIRC(); }
    std::uint32_t getD(int n) const { return cached ? cached->d[n] : moira::Moira::getD(n); }
    std::uint32_t getA(int n) const { return cached ? (n==7 ? cached->ssp : cached->a[n]) : moira::Moira::getA(n); }
    bool isHalted() const { return cached ? false : moira::Moira::isHalted(); }
    void setD(int n, std::uint32_t v) { if(cached) flush_cached(); moira::Moira::setD(n, v); }
    void setA(int n, std::uint32_t v) { if(cached) flush_cached(); moira::Moira::setA(n, v); }
    void setPC(std::uint32_t v) { if(cached) flush_cached(); moira::Moira::setPC(v); }
    void setPC0(std::uint32_t v) { if(cached) flush_cached(); moira::Moira::setPC0(v); }
    void setSR(std::uint16_t v) { if(cached) flush_cached(); moira::Moira::setSR(v); }
    void setUSP(std::uint32_t v) { if(cached) flush_cached(); moira::Moira::setUSP(v); }
    void setISP(std::uint32_t v) { if(cached) flush_cached(); moira::Moira::setISP(v); }
    void setClock(moira::i64 v) { if(cached) flush_cached(); moira::Moira::setClock(v); }
    MainRegisters registers() const {
        if(active) return *active;
        if(cached) return *cached;
        MainRegisters s{};
        std::memcpy(s.d.data(),reg.d,sizeof(s.d));
        std::memcpy(s.a.data(),reg.a,sizeof(s.a));
        s.usp=moira::Moira::getUSP();
        s.ssp=moira::Moira::getISP();
        s.pc=moira::Moira::getPC();
        s.sr=status_register();
        s.opcode=queue.ird;
        s.prefetch=queue.irc;
        return s;
    }
    Working boundary() const {
        if(active) return *active;
        if(cached) return *cached;
        Working w{};
        std::memcpy(w.d.data(),reg.d,sizeof(w.d));
        std::memcpy(w.a.data(),reg.a,sizeof(w.a));
        w.usp=moira::Moira::getUSP();
        w.ssp=moira::Moira::getISP();
        w.pc=moira::Moira::getPC();
        w.sr=status_register();
        w.opcode=queue.ird;
        w.prefetch=queue.irc;
        w.data=queue.edb;
        w.input=readBuffer;
        w.output=writeBuffer;
        w.pins=ipl;
        w.sampled=reg.ipl;
        w.fc=fcSource==0 ? static_cast<std::uint8_t>((reg.sr.s?4:0)|fcl) : getFC();
        w.check=bool(flags&moira::State::CHECK_IRQ);
        return w;
    }
    std::uint16_t status_register() const {
        if(cached) return cached->sr;
        return std::uint16_t((reg.sr.t1<<15)|(reg.sr.t0<<14)|(reg.sr.s<<13)|(reg.sr.m<<12)|
                             (reg.sr.ipl<<8)|(reg.sr.x<<4)|(reg.sr.n<<3)|(reg.sr.z<<2)|
                             (reg.sr.v<<1)|reg.sr.c);
    }
    std::uint8_t sampled_level() const { return active?active->sampled:(cached?cached->sampled:reg.ipl); }
    std::vector<std::uint8_t> checkpoint();
    void restore(std::span<const std::uint8_t> image);
};

#ifdef PSII_REFERENCE_BOARD
struct SoundState {
    z80_t core{};
    std::uint64_t pins{};
    bool reading{}, writing{};
};

class SoundCpu {
    SoundState state{};
public:
    SoundCpu();
    bool stream_block(Time start, unsigned phases, std::uint64_t lines, bool grant, void* user,
                      int (*bus)(void*,Time,unsigned,std::uint16_t,std::uint8_t));
    bool operator==(const SoundCpu&) const;
    const SoundState& checkpoint() const { return state; }
    void restore(const SoundState& saved) { state = saved; }
    SoundState& raw_state() { return state; }
    void expand_state(std::uint64_t interval_in, std::uint64_t raw_out);
    template<class Bus>
    [[gnu::always_inline]] void edge(Bus& bus, std::uint64_t lines) {
        constexpr auto inputs = Z80_BUSREQ | Z80_RES | Z80_INT | Z80_NMI | Z80_WAIT;
        auto& s = state;
        s.pins = z80_tick(&s.core, (s.pins & ~inputs) | (lines & inputs));
        const auto& p = s.core.pins;
        bool selected = p.ctl_drive && p.addr_drive && !p.mreq_n;
        // During a full RESET cutting T1, RZ80 reports RD even for a
        // cancelled write. The independent NMOS model has MREQ without RD
        // on that edge. Keep the raw pins but do not read a device.
        const bool cancelled = s.core.res2 && s.core.phi==1 && s.core.t_state==1;
        const bool rd = selected && !p.rd_n && !cancelled;
        const bool wr = selected && !p.wr_n;
        // A read over several phases samples the device once. Hold that byte
        // on the input bus until the strobe ends, including inserted waits.
        if (rd) {
            if (!s.reading) s.core.pins.data_in = bus.sound_read(p.addr);
            Z80_SET_DATA(s.pins, s.core.pins.data_in);
        }
        if (wr && !s.writing) bus.sound_write(p.addr, p.data_out);
        s.reading = rd;
        s.writing = wr;
    }
};

#endif
} // namespace psii
