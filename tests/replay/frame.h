// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/replay.h"
#include "app/save_store.h"
#include "console/machine.h"
#include "../check.h"
#include "../drum_view.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <type_traits>
#include <sstream>

namespace verification {
using namespace psii;
using Byte=std::uint8_t;
namespace fs=std::filesystem;

// This is a test record only. Never pass it to the console as input.
struct Event {
    enum Kind { Dispatch, Main, Sound, Grant, VideoBus, Irq, Exception, Sample, Pad, Save } kind;
    unsigned pc;
    Time at, phase;
    unsigned a, b, c, d;
    bool operator==(const Event&) const = default;
};

static_assert(sizeof(Event)==40 && std::has_unique_object_representations_v<Event>);

struct Retired {
    Time at;
    Working state;
    unsigned pc;
    bool interrupt;
    bool operator==(const Retired&) const = default;
};

struct FrameProof {
    ConsoleState boundary;
    Snapshot after;
    MainRegisters registers;
    Working working;
    unsigned level{}, instruction{}, count{}, writes{};
    Time samples{}, at_boundary{};
    std::string fingerprint() {
        Sha256 h;
        auto append=[&](const auto& x) { h.update(&x,sizeof x); };
        const auto& s=boundary;
        append(s.clock.now); append(s.ports.buttons); append(at_boundary);
        append(registers.d); append(registers.a); append(registers.ssp); append(registers.usp);
        append(registers.pc); append(registers.sr); append(registers.opcode); append(registers.prefetch);
        append(level); append(instruction); append(s.ram); append(s.sound.ram);
        auto sound=[&](const auto& z, std::uint64_t pins, bool reading,bool writing) {
            append(z.rf); append(z.reg_i); append(z.reg_r); append(z.ir);
            append(z.iff1); append(z.iff2); append(z.im); append(z.halted);
            append(z.phi); append(z.t_state); append(z.m_cycle); append(z.cycle);
            append(pins); append(reading); append(writing);
        };
        if(s.sound.native) {
            const auto& d=s.sound.drums;
            sound(drum_test::registers(d),drum_test::pins(d),d.reading,d.writing);
#ifdef PSII_REFERENCE_BOARD
        } else {
            const auto& z=s.sound.cpu.checkpoint();
            sound(z.core,z.pins,z.reading,z.writing);
#endif
        }
        append(s.video.ram); append(s.video.palette); append(s.video.scroll);
        append(s.video.reg); append(s.video.image); append(s.image);
        append(s.dirty); append(s.saving);
        return h.finish();
    }
};

#ifdef PSII_REFERENCE_BOARD
// The historic frame hash omits internal latches. Always compare full
// states directly as well, and produce a second digest of pending work.
static_assert(std::endian::native==std::endian::little && sizeof(unsigned)==4);
static_assert(std::is_trivially_copyable_v<ConsoleState>);
// These two pointer-free embedded cores have no general portable interchange
// format here. Restrict their value representations to this pinned build.
static_assert(std::is_standard_layout_v<FmState> && std::is_trivially_copyable_v<FmState>);
static_assert(std::is_standard_layout_v<z80_t> && std::is_trivially_copyable_v<z80_t>);
struct Codec {
    Sha256 hash;
    Byte buf[1024];
    std::size_t buffered{};
    void flush() {
        if(buffered) {
            hash.update(buf,buffered);
            buffered=0;
        }
    }
    void block(const void* data,std::size_t n) {
        if(n>=sizeof(buf)) {
            flush();
            hash.update(data,n);
            return;
        }
        if(buffered+n>sizeof(buf)) flush();
        std::memcpy(buf+buffered,data,n);
        buffered+=n;
    }
    std::string digest() {
        flush();
        return hash.finish();
    }
    template<class T> void item(T& x) {
        static_assert(std::is_integral_v<T> && !std::is_same_v<T,bool>);
        block(&x,sizeof(T));
    }
    void item(bool& x) {
        Byte b=x?1:0; item(b);
    }
    template<class T,size_t N> void item(std::array<T,N>& a) {
        static_assert(std::is_integral_v<T>);
        if constexpr(std::is_same_v<T,bool>) {for(auto& x:a) item(x);}
        else block(a.data(),sizeof(T)*N);
    }
    template<class... T> void fields(T&... xs) { (item(xs),...); }
    template<class T> void core(T& obj) {
        static_assert(std::is_same_v<T,z80_t> || std::is_same_v<T,const FmState>);
        std::remove_const_t<T> copy=obj;
        __builtin_clear_padding(&copy);
        block(&copy,sizeof(T));
    }
    void video(Video& v) {
        fields(v.ram,v.palette,v.scroll,v.reg,v.sprite_cache,v.image);
        for(auto& p:v.sprites) fields(p.ink,p.priority);
        fields(v.hscroll);
        auto fifo=[&](Video::Item& i){ fields(i.code,i.address,i.word,i.eligible,i.high); };
        for(auto& i:v.fifo) fifo(i);
        fifo(v.pending);
        fields(v.writing,v.buffer,v.read_low,v.dirty,v.read_due,v.available,v.empty_visible,
               v.reading,v.half_read,v.fetched,v.head,v.used,v.command,v.address,v.upper,
               v.second,v.fill,v.armed,v.request,v.granted,v.receiving,v.release,v.fill_word,
               v.input,v.claim,v.first_source,v.row,v.line,v.slot,v.sub,v.phase,v.next,v.enable,
               v.blank_from,v.crossed_top,v.irq,v.overflow,v.collision,v.refresh_last,
               v.hblank,v.vblank,v.frames,v.backdrop);
        for(auto& c:v.changes) fields(c.when,c.value);
        fields(v.cursor);
    }
    void sound(SoundBus& b) {
        CHECK(!b.native);
        auto z=b.cpu.checkpoint();
        core(z.core); fields(z.pins,z.reading,z.writing);
        fields(b.pins.request,b.pins.reset,b.pins.grant,b.ram);
        core(b.fm.state());
        auto& p=b.psg;
        fields(p.latch,p.attenuation,p.period,p.timer,p.phase,p.noise,p.shift,p.output);
        auto& m=b.mixer;
        fields(m.last,m.phase,m.left,m.right,m.fm.left,m.fm.right,m.psg);
    }
    void state(ConsoleState& s) {
        auto& t=s.clock;
        fields(t.now,t.video,t.input,t.fm,t.psg,t.z80,s.refresh.cart_due,s.refresh.work_due,
               s.vertical.visible,s.ports.direction,s.ports.data,s.ports.buttons);
        sound(s.sound);
        video(s.video);
        fields(s.ram,s.image,s.dirty,s.saving,s.open,s.control,s.high,s.reset_at,s.resets);
    }
    void snapshot(Snapshot& snap) {
        state(snap.state);
        std::uint64_t n=snap.cpu.size();
        item(n); CHECK(n && n<=131072);
        block(snap.cpu.data(),size_t(n));
    }
};
inline std::string observation(FrameProof& pass) {
    Codec c;
    c.state(pass.boundary);
    auto& r=pass.registers;
    c.fields(r.d,r.a,r.usp,r.ssp,r.pc,r.sr,r.opcode,r.prefetch,
             pass.level,pass.instruction,pass.at_boundary);
    return c.digest();
}

#endif
} // namespace verification
