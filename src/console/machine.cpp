// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/machine.h"
#include "console/board.h"
#include <algorithm>
#include <stdexcept>
#include <sstream>

namespace psii {
using Byte=std::uint8_t;
using Word=std::uint16_t;

Byte Ports::read(unsigned r) const {
    if(!r) return 0xa0;
    if(r>=4 && r<=6) return direction[r-4];
    if(r>3) throw std::logic_error("Unsupported I/O input");
    const unsigned port=r-1;
    const auto outputs=direction[port],latch=data[port];
    unsigned pins=127;
    if(!port) {
        const bool th=!(outputs&64) || (latch&64);
        const auto pressed=buttons;
        // Physical order U D L R A B C Start. TH low grounds L and R.
        pins=th?(0x7f^((pressed&15)|((pressed>>1)&48)))
               :(0x33^((pressed&19)|((pressed>>2)&32)));
    }
    return (latch&(outputs|128)) | (pins&~outputs);
}
void Ports::write(unsigned r,Byte value) {
    if(r>=4 && r<=6) direction[r-4]=value;
    else if(r>=1 && r<=3) data[r-1]=value;
    else throw std::logic_error("Unsupported I/O output");
}

Machine::Machine(const Cartridge& cart,const Image& save,Output& output,Observer* observer,bool slow)
    :cartridge(cart),out(output),watch(observer),cpu(*this),single_phase(slow) {
    s.image=save;
    s.clock.video=0;
    MainRegisters r;
    r.ssp=cart.pointer(0);
    r.pc=cart.pointer(4);
    r.sr=0x2704;
    if(r.ssp!=0xfffe00 || r.pc!=0x206) throw std::logic_error("Unexpected reset vectors");
    r.opcode=cart.word(r.pc);
    r.prefetch=cart.word(r.pc+2);
    cpu.initialize(r);
    s.open=r.prefetch;
}

Machine::~Machine()=default;
void Machine::refresh_fast_clock() {
    if(!board || watch || (config.synchronous && events) || s.clock.now>=never-4096) {
        fast_now=nullptr;
        fast_limit=0;
        fast_irq_on=false;
        fast_irq_visible=never;
        fast_cart_refresh_at=0;
        fast_work_refresh_at=0;
        fast_rom=nullptr;
        fast_rom_size=0;
        fast_ram=nullptr;
        fast_open=nullptr;
        fast_victory=false;
        return;
    }
    fast_now=&s.clock.now;
    Time lim=std::min(std::min(s.clock.video,s.clock.input),s.reset_at);
    lim=std::min(lim,board->next_offer());
    if(lim>never-4096) lim=never-4096;
    fast_limit=lim;
    fast_irq_on=s.video.irq_enabled();
    fast_irq_visible=s.vertical.visible;
    const auto rom=cartridge.raw();
    fast_rom=rom.data();
    fast_rom_size=static_cast<std::uint32_t>(std::min<std::size_t>(rom.size(),0xc0000u));
    fast_ram=s.ram.data();
    fast_open=&s.open;
    fast_victory=bool(progress.victory);
    const Time rcart=s.refresh.cart_due;
    const Time rwork=std::min(rcart,s.refresh.work_due);
    fast_cart_refresh_at=(rcart<never/m68k_cycle) ? (rcart*m68k_cycle) : (never-4096);
    fast_work_refresh_at=(rwork<never/m68k_cycle) ? (rwork*m68k_cycle) : (never-4096);
}
void Machine::pipeline(BoardObserver* observer, WorkerConfig options) {
    if(board || active || time() || single_phase || bool(watch)!=bool(observer))
        throw std::logic_error("Invalid board launch");
    events=observer;
    config=options;
    board=std::make_unique<SoundWorker>(s.sound,s.clock,events!=nullptr,config);
    refresh_fast_clock();
}
void Machine::sync_board(Time at) {
    if(board) {
        board->flush(at,out,events);
        refresh_fast_clock();
    }
}
void Machine::synchronize() {
    sync_beam();
    sync_board(time());
    coherent=true;
}

void Machine::checkpoint(Snapshot& snapshot) {
    if(active || stopped || pending || frame_due) throw std::logic_error("Not at a checkpoint");
    if(restored && !original) check_destination(true);
    sync_beam();
    sync_board(time());
    coherent=true;
    snapshot.progress=progress;
    snapshot.captured_stack=progress.stack;
    snapshot.captured_depth=progress.depth;
    snapshot.nested=nested;
    snapshot.counts=counts;
    snapshot.reset_entry=!original && reset_entry;
    snapshot.nativeDrums=s.sound.native;
    if(s.sound.native) {
        snapshot.capturedDrums=s.sound.drums;
        std::copy_n(s.sound.ram.begin(),snapshot.capturedProgram.size(),snapshot.capturedProgram.begin());
        std::copy_n(s.sound.ram.begin()+0x1fec,4,snapshot.capturedSoundStack.begin());
    }
    snapshot.state=s;
    snapshot.cpu=cpu.checkpoint();
    snapshot.captured_cpu=snapshot.cpu;
}
void Machine::restore(const Snapshot& snapshot) {
    if(active || stopped || pending || frame_due) throw std::logic_error("Not at a checkpoint");
    if(snapshot.nativeDrums!=s.sound.native || snapshot.state.sound.native!=s.sound.native)
        throw std::logic_error("Wrong drum engine for checkpoint");
#ifndef PSII_REFERENCE_BOARD
    // Reject malformed clocks and modes while the live board is intact.
    NativeMain::validate(snapshot.cpu,snapshot.state.clock.now);
#endif
    const bool threaded=bool(board);
    if(threaded) {
        sync_board(time());
        board.reset();
    }
    progress=snapshot.progress;
    nested=snapshot.nested;
    counts=snapshot.counts;
    reset_entry=snapshot.reset_entry;
    stale_calls=progress.depth!=snapshot.captured_depth || progress.stack!=snapshot.captured_stack ||
                snapshot.cpu!=snapshot.captured_cpu;
    const auto& sound=snapshot.state.sound;
    staleDrums=sound.native && (snapshot.capturedDrums!=sound.drums ||
         !std::equal(snapshot.capturedProgram.begin(),snapshot.capturedProgram.end(),sound.ram.begin()) ||
         !std::equal(snapshot.capturedSoundStack.begin(),snapshot.capturedSoundStack.end(),sound.ram.begin()+0x1fec));
    restored=true;
    s=snapshot.state;
    s.video.measure_sprites();
    cpu.restore(snapshot.cpu);
    pc=cpu.getPC();
    cached_site=nullptr;
    frame_checked.fill(false);
    coherent=true;
    if(threaded) board=std::make_unique<SoundWorker>(s.sound,s.clock,events!=nullptr,config);
    refresh_fast_clock();
}

namespace {
struct ResetLine {};
// Moira consumes standard exceptions as possible CPU faults. Keep host
// failures distinct until control has left the instruction handler.
struct DeviceStop { std::string reason; };
}
void Machine::reset() {
    // One edge from the button, sampled by the board divider. A long
    // press must not repeatedly reset the CPU. Phase zero is controlled.
    constexpr Time period=65536*m68k_cycle;
    s.reset_at=later(time(),period-time()%period);
    refresh_fast_clock();
}
// CPU, pins and VDP stay together. All reads and writes shared with the
// sound board flush the board at the precise edge, including the input
// synchronizer and the pre-controller frame observation.
void Machine::advance_group(Time end) {
    auto& t=s.clock;
    coherent=false;
    if(end<t.now || end==never)throw std::logic_error("Bad clock deadline");
    for(;;){
        const auto stop=std::min(end,t.input);
        while(t.video<=stop){
            t.now=t.video;t.video=video_event(t.now);
            if(t.video<=stop && (s.video.sub==1||s.video.sub==4)){
                s.video.skip_idle(stop);t.video=s.video.next;
            }
        }
        if(t.input>end)break;
        t.now=t.input;
        sync_board(t.now-1);
        t.input=input_event(t.now);
    }
    t.now=end;
    if(config.synchronous && events &&
       (s.sound.pins.request && !s.sound.pins.reset)!=s.sound.pins.grant) [[unlikely]]
        sync_board(end);
    else
        board->offer(end);
    refresh_fast_clock();
}

void Machine::z80_event(Time) {
    const bool grant=s.sound.pins.grant;
    s.sound.edge([this](SoundAccess op) {
        if(watch) watch->sound(*this,op);
    });
    if(watch && s.sound.pins.grant!=grant) watch->grant(*this,!grant);
#ifdef PSII_REFERENCE_BOARD
    if(config.audit) config.audit->observe(time(),s.sound);
    if(!s.sound.native) {
        const auto pins=s.sound.cpu.checkpoint().pins;
        if((pins&Z80_IORQ) && !(pins&Z80_M1)) throw std::logic_error("Unsupported Z80 I/O");
    }
#endif
}
#ifdef PSII_REFERENCE_BOARD
void Machine::advance_single_phase(Time end) {
    auto& t=s.clock;
    if(end<t.now || end==never) throw std::logic_error("Invalid time interval");
    auto& v=s.video;
    const bool scalar_z80=!s.sound.native && !config.audit;
    bool video_deferred=false;
    auto catch_up_video=[&]() {
        if(video_deferred && t.video<=t.now) {
            v.step_reference_interior_run(t.now);
            t.video=v.next;
        }
    };
    struct FastZ80Bus {
        Machine& m;
        decltype(catch_up_video)& sync_v;
        std::uint8_t sound_read(std::uint16_t a) {
            if(!m.s.sound.pins.grant && a<0x4000) [[likely]] {
                const auto val=m.s.sound.ram[a&8191];
                if(m.watch) { sync_v(); m.watch->sound(m,{a,val,false,false}); }
                return val;
            }
            SoundAccess op{a,0,false,false};
            op.value=m.s.sound.transfer(op);
            if(m.watch) { sync_v(); m.watch->sound(m,op); }
            return op.value;
        }
        void sound_write(std::uint16_t a,std::uint8_t b) {
            if(!m.s.sound.pins.grant && a<0x4000) [[likely]] {
                m.s.sound.ram[a&8191]=b;
                if(m.watch) { sync_v(); m.watch->sound(m,{a,b,true,false}); }
                return;
            }
            SoundAccess op{a,b,true,false};
            m.s.sound.transfer(op);
            if(m.watch) { sync_v(); m.watch->sound(m,op); }
        }
    } zbus{*this,catch_up_video};
    auto step_z80=[&](Time next_other) {
        if(scalar_z80) [[likely]] {
            // The scalar edge publishes the current pin word before bus
            // callbacks, then latches read data before a grant notification.
            auto& sound=s.sound;
            sound.cpu.edge(zbus,sound.pins.input());
            const auto pins=sound.cpu.checkpoint().pins;
            const bool grant=(pins&Z80_BUSACK)!=0;
            if(grant!=sound.pins.grant) [[unlikely]] {
                sound.pins.grant=grant;
                if(watch) { catch_up_video(); watch->grant(*this,grant); }
            }
            if((pins&Z80_IORQ) && !(pins&Z80_M1)) [[unlikely]]
                throw std::logic_error("Unsupported Z80 I/O");
        } else {
            if(watch) catch_up_video();
            z80_event(next_other);
        }
    };
    for(;;) {
        // When H40 video is in quiet slots 6..163 with valid plane size, it cannot
        // emit events or interact with sound/input. Advance sound/input across the
        // chunk first, then render the video interior run in one hoisted pass.
        if(t.video==v.next && v.slot>=6 && v.slot<164 && v.wide() &&
           (v.available & v.claim)==never &&
           !(v.used | v.writing | v.reading | v.granted | v.fill | v.receiving) &&
           v.next<never-6000) [[likely]] {
            const unsigned r16=v.reg[16];
            const unsigned wc=r16&3u, hc=(r16>>4)&3u;
            if(wc!=2u && hc!=2u && wc+hc<=3u) [[likely]] {
                const unsigned max_phases=(164u-v.slot)*8u-v.sub;
                const Time video_limit=v.next+4*Time(max_phases)-1;
                const Time chunk_end=std::min(end,video_limit);
                if(t.video<t.now) throw std::logic_error("Late device event");
                video_deferred=true;
                for(;;) {
                    const Time next_other=std::min(std::min(t.input,t.psg),std::min(t.fm,t.z80));
                    if(next_other>chunk_end) break;
                    if(next_other<t.now) throw std::logic_error("Late device event");
                    t.now=next_other;
                    if(t.input==next_other) [[unlikely]] {
                        t.input=input_event(next_other);
                        if(t.input<=next_other) throw std::logic_error("Input failed to advance");
                    }
                    if(t.fm==next_other) {
                        t.fm=later(next_other,fm_step);
                        s.sound.mixer.advance(next_other,[this](Stereo sample){out.sample(sample);});
                        s.sound.mixer.fm=s.sound.fm.tick();
                    }
                    if(t.psg==next_other) [[unlikely]] {
                        t.psg=later(next_other,psg_step);
                        s.sound.mixer.advance(next_other,[this](Stereo sample){out.sample(sample);});
                        s.sound.mixer.psg=s.sound.psg.tick();
                    }
                    if(t.z80==next_other) {
                        t.z80=later(next_other,z80_edge);
                        step_z80(next_other);
                    }
                }
                video_deferred=false;
                if(t.video<=chunk_end) {
                    v.step_reference_interior_run(chunk_end);
                    t.video=v.next;
                }
                t.now=chunk_end;
                if(chunk_end==end) return;
                continue;
            }
        }
        const Time next_other=std::min(std::min(t.input,t.psg),std::min(t.fm,t.z80));
        const Time vstop=std::min(end,next_other);
        if(t.video<=vstop) {
            if(t.video<t.now) throw std::logic_error("Late device event");
            if(t.video==v.next && v.step_reference_interior(vstop,t.now)) {
                t.video=v.next;
            }
            while(t.video<=vstop) {
                if(t.video<t.now) throw std::logic_error("Late device event");
                t.now=t.video;
                t.video=video_event(t.now);
                if(t.video<=t.now) throw std::logic_error("Video failed to advance");
            }
        }
        if(next_other>end) break;
        if(next_other<t.now) throw std::logic_error("Late device event");
        t.now=next_other;
        if(t.input==next_other) [[unlikely]] {
            t.input=input_event(next_other);
            if(t.input<=next_other) throw std::logic_error("Input failed to advance");
        }
        if(t.fm==next_other) {
            t.fm=later(next_other,fm_step);
            s.sound.mixer.advance(next_other,[this](Stereo sample){out.sample(sample);});
            s.sound.mixer.fm=s.sound.fm.tick();
        }
        if(t.psg==next_other) [[unlikely]] {
            t.psg=later(next_other,psg_step);
            s.sound.mixer.advance(next_other,[this](Stereo sample){out.sample(sample);});
            s.sound.mixer.psg=s.sound.psg.tick();
        }
        if(t.z80==next_other) {
            t.z80=later(next_other,z80_edge);
            step_z80(next_other);
        }
    }
    t.now=end;
}
#endif

void Machine::run_until(Time end) {
    if(board) return advance_group(end);
    auto& t=s.clock;
#ifdef PSII_REFERENCE_BOARD
    if(single_phase) {
        advance_single_phase(end);
        return;
    }
#else
    if(single_phase) {
        t.advance(end,*this);
        return;
    }
#endif
    if(end<t.now || end==never) throw std::logic_error("Bad clock deadline");
    for(;;) {
        const Time limit=std::min(std::min(t.z80,t.fm),std::min(t.psg,t.input));
        const Time stop=std::min(end,limit);
        if(t.video<=stop && t.video==s.video.next && s.video.short_span(stop))
            t.video=s.video.next;
        else while(t.video<=stop) {
            t.now=t.video;
            t.video=video_event(t.now);
            if(t.video<=stop && (s.video.sub==1 || s.video.sub==4)) {
                s.video.skip_idle(stop);
                t.video=s.video.next;
            }
        }
        if(limit>end) break;
        t.now=limit;
        if(t.input==limit) t.input=input_event(limit);
        if(t.fm==limit) { t.fm=later(limit,fm_step);fm_event(limit); }
        if(t.psg==limit) { t.psg=later(limit,psg_step);psg_event(limit); }
        if(t.z80==limit) { t.z80=later(limit,z80_edge);z80_event(limit); }
    }
    t.now=end;
}
void Machine::advance(Time end) try {
    if(end>=s.reset_at) {
        run_until(s.reset_at);
        s.reset_at=never;
        // Cancel the interrupted instruction, including any pending
        // return. The CPU core has no later state to be copied back.
        throw ResetLine{};
    }
    run_until(end);
} catch(const std::exception& error) {
    if(!active) throw;
    throw DeviceStop{error.what()};
}
void Machine::cancel_calls() {
    for(unsigned i=0;i<progress.depth;++i)
        if(progress.stack[i].owner!=Routine::None)
            ++counts.cancelled[unsigned(progress.stack[i].owner)];
    progress=Progress{progress.selected};
    fast_victory=false;
    frame_checked.fill(false);
    nested.clear();
}
void Machine::reset_pulse() {
    resetting=true;
    cancel_calls();
    cached_site=nullptr;
    reset_entry=true;
    ++s.resets;
    out.slot_event(SlotEvent::Reset,0,s.image);
    if(pending) {
        pending.reset();
        s.dirty=true;
    }
    s.clock.input=never;
    s.control=0;
    sync_board(time());
    s.sound.control(0xa11200,false);
    const Time end=later(time(),128*m68k_cycle);
    // VDP, memory and I/O latches survive. A DMA which has requested
    // the bus may still complete while the 68000 is held.
    if(s.video.claim!=never) advance(later(time(),4*m68k_cycle));
    if(s.video.request) s.video.grant();
    advance(end);
    while(s.video.granted) advance(later(time(),m68k_cycle));
#ifdef PSII_REFERENCE_BOARD
    cpu.setClock(static_cast<moira::i64>(time()/m68k_cycle));
#endif
    cpu.reload_vectors();
    pc=cpu.getPC();
    resetting=false;
    refresh_fast_clock();
}
void Machine::sync_mix() {
    if(board) return board->finish_mix(time(),out);
    s.sound.mixer.advance(time(),[this](Stereo sample){out.sample(sample);});
}
void Machine::fm_event(Time) {
    sync_mix();
    s.sound.mixer.fm=s.sound.fm.tick();
}
void Machine::psg_event(Time) {
    sync_mix();
    s.sound.mixer.psg=s.sound.psg.tick();
}
Time Machine::input_event(Time) {
    s.sound.control(s.control,s.high);
    s.control=0;
    return never;
}
void Machine::publish_frame() {
    frame_due=false;
    sync_board(time()-1);
    sync_mix();
    // A boundary can split a word transfer or a processor instruction.
    // Sample now and publish only after that instruction succeeds.
    // A cancelled instruction cannot publish during the hold, even
    // if a long DMA crosses the next visible boundary. Leave the
    // cartridge dirty for a later successful instruction.
    if(!resetting && s.dirty && !s.saving && consistent(s.image)) {
        pending=s.image;
        s.dirty=false;
    }
    coherent=true;
    s.ports.buttons=out.frame(*this,s.video.frames-1);
    progress.selected=out.settings(progress.selected);
    if(!progress.selected.valid()) throw std::logic_error("Invalid option change");
    coherent=!board;
}
void Machine::video_event(VideoEvent e) {
    if(e.kind==VideoEvent::Boundary) frame_due=true;
    if(e.kind==VideoEvent::Interrupt && s.video.irq_enabled()) s.vertical.raise(time());
    if(watch) watch->video(*this,e);
}
void Machine::commit() {
    if(pending) {
        sync_board(time());
        out.save(*pending);
        pending.reset();
    }
}
std::uint8_t Machine::interrupt_level() const {
    return s.video.irq_enabled()?s.vertical.level(time()):0;
}
void Machine::interrupt_taken(std::uint8_t level) {
    if(watch) watch->interrupt(*this,level,false);
}
void Machine::acknowledge(std::uint8_t level) {
    if(level!=6) throw std::logic_error("Unsupported IRQ level");
    if(watch) watch->interrupt(*this,level,true);
    s.video.acknowledge();
    s.vertical.clear();
    refresh_fast_clock();
}
void Machine::exception(Word vector) {
    exception_vector=vector;
    if(watch) watch->exception(*this,vector);
}
Word Machine::video_read(unsigned a) {
    if(a<0xc0000) return cartridge.word(a);
    if(a>=0xe00000 && a<=0xffffff) return s.word(a);
    throw std::logic_error("Unsupported VDP DMA source");
}
void Machine::wait_video() {
    auto& v=s.video;
    if(v.claim==never) return;
    // Finish the issuing bus cycle and present BG on the main clock.
    advance(later(time(),7*m68k_cycle));
    if(!v.request) throw std::logic_error("Missing VDP request");
    v.grant();
    if(watch) watch->video(*this,{VideoEvent::BusGrant,v.phase,v.row,v.slot,0,0});
    while(v.granted) advance(later(time(),m68k_cycle));
}
void Machine::sync_beam(){
    if(board && s.clock.video!=s.video.next){
        s.video.finish_span(later(time(),1));
        s.clock.video=s.video.next;
        refresh_fast_clock();
    }
}
Word Machine::port(MainCycle op) {
    sync_beam();
    auto& v=s.video;
    auto a=op.address&31;
    if(a>=16 && a<24 && op.write && (a&1)) {
        sync_board(time());
        s.sound.psg.write(op.value&255);
        return 0;
    }
    if(op.width!=2) throw std::logic_error("Unsupported byte transfer to VDP");
    if(a<4) {
        if(!op.write && (v.command&1)) throw std::logic_error("VDP read in write mode");
        Time limit=later(time(),steady_frame);
        while(op.write?v.full():!v.can_read()) {
            if(time()>=limit) throw std::logic_error("VDP port did not become ready");
            advance(later(time(),m68k_cycle));
        }
        sync_beam();
        if(!op.write) return v.read();
        v.write(op.value);
        return 0;
    }
    if(a<8) {
        if(!op.write) return v.status(s.open);
        bool enabled=v.irq_enabled();
        v.control(op.value);
        if(!enabled && v.irq_enabled()) s.vertical.raise(time());
        if(!v.irq_enabled()) s.vertical.clear();
        wait_video();
        return 0;
    }
    if(a<12 && !op.write) return ((v.row&255)<<8)|v.slot;
    throw std::logic_error("Unsupported VDP port");
}
Word Machine::devices(MainCycle op) {
    const auto a=op.address;
    const auto val=op.value;
    const bool pair=op.width==2;
    if(a<0xc0000) {
        // A plain ROM cannot retain a write. The bus still sees the
        // strobe, wait and driven data (including the exchange at $ACFA).
        if(op.write) {
            out.rom_write(pc,a,time());
            return val;
        }
        return pair?cartridge.word(a):cartridge.byte(a);
    }
    if(a>=0xe00000) {
        if(!op.write) return pair?s.word(a):s.byte(a);
        if(pair) s.ram[a&65535]=val>>8;
        s.ram[(a+pair)&65535]=val;
        if(progress.victory && (s.byte(0xf600)!=20 ||
           ((a&0xfffe)==0xde58 && pc!=0xf154 && pc!=0xf302 && pc!=0xf320))) {
            progress.victory.reset();
            fast_victory=false;
        }
        return val;
    }
    if(a>=0x200000 && a<0x204000) {
        if(!pair && !(a&1)) {
            if(op.write) throw std::logic_error("Even save lane write");
            return s.open>>8;
        }
        auto& byte=s.image[(a-0x200000)>>1];
        if(op.write) {
            s.dirty=true;
            byte=val;
            s.saving=false;
            out.slot_event(SlotEvent::Write,(a>>11)&3,s.image);
        }
        return byte|(pair?s.open&0xff00:0);
    }
    if(a>=0xa10000 && a<0xa10020) {
        auto r=(a-0xa10000)/2;
        if(op.write) { s.ports.write(r,val); return val; }
        const auto b=s.ports.read(r);
        return pair?b*257:b;
    }
    if(a==0xa11100 || a==0xa11200) {
        if(!op.write) {
            if(a!=0xa11100) throw std::logic_error("Reset control read");
            sync_board(time());
            const auto word=s.sound.pins.poll(s.open);
            return pair?word:word>>8;
        }
        if(s.control) throw std::logic_error("Overlapping sound control write");
        s.control=a;
        s.high=(pair?val>>8:val)&1;
        s.clock.input=later(time(),21);
        return val;
    }
    if(a>=0xa00000 && a<0xa10000) {
        if(pair) throw std::logic_error("Unsupported word transfer to sound bus");
        SoundAccess access{static_cast<Word>(a),static_cast<Byte>(val),op.write,true};
        sync_board(time());
        if(s.sound.native && op.write && a<0xa04000 && (a&8191)<280 &&
           (pc!=0x5ddc || cartridge.byte(0xbdc2a+(a&8191))!=access.value))
            throw std::logic_error("Unexpected change to uploaded drum program");
        access.value=s.sound.transfer(access);
        if(watch) watch->sound(*this,access);
        return access.value;
    }
    if(a>=0xc00000 && a<0xc00020) return port(op);
    throw std::logic_error("Unsupported main bus address");
}

Word Machine::access(MainCycle op) {
    if(op.width!=1 && op.width!=2) throw std::logic_error("Invalid main bus width");
    s.saving=op.write && op.address>=0x200000 && op.address<0x204000;
    unsigned wait=s.refresh.wait(time()/m68k_cycle,op.address);
    if(wait) advance(later(time(),m68k_cycle*wait));
    try {
        auto result=devices(op);
        if(!op.write) op.value=result;
        if(op.width==2) s.open=op.value;
        else if(op.address&1) s.open=(s.open&0xff00)|op.value;
        else s.open=(s.open&255)|(op.value<<8);
        if(watch) watch->access(*this,op);
        if(board) refresh_fast_clock();
        return result;
    } catch(const std::exception& e) {
        std::ostringstream what;
        what<<e.what()<<" on "<<(op.write?"write":"read")<<" at $"<<std::hex<<op.address;
        if(active) throw DeviceStop{what.str()};
        throw std::runtime_error(what.str());
    }
}

// At interrupt entry the status and PC are already stacked. The first
// instruction saves D0 through A6, and the last restore puts them back
// before the interrupt return. A deeper call can move the live SP again,
// so locate the saved registers relative to the hardware frame.
void Machine::check_selection(unsigned dest,bool full,const Site* known_dest,const Continuation* irq) const {
    if(!full && (dest-0x99eau)>(0xf5dcu-0x99eau)) [[likely]] return;
    const bool in_town=dest>=0xaf1a && dest<=0xe998;
    const bool in_field=dest>=0x99ea && dest<=0xaac2;
    const bool in_layout=dest>=0xf5ac && dest<=0xf5dc;
    if(!full && !in_town && !in_field && !in_layout) return;
    const Site* site=known_dest ? known_dest : region(dest);
    const bool object=full && map_object_code(dest) && site;
    const bool town=in_town && site && site->owner==Routine::Town;
    if(!object && !town && !in_field && !in_layout) return;
    const bool stacked=irq && irq->pc!=vertical_entry && irq->pc!=vertical_return;
    const unsigned saved=stacked ? irq->sp-2-60 : 0;
    const unsigned choice=stacked ? s.word(saved+2) : cpu.getD(0)&65535;
    const unsigned phase=stacked ? s.word(saved+6) : cpu.getD(1)&65535;
    const unsigned status=irq ? irq->status : cpu.getSR();
    // Interrupt return refills the pipeline from the interrupted address.
    const unsigned extension=irq ? cartridge.word(dest+2) : cpu.getIRC();
    if(town) {
        // Some phases have a separate close path. Validate the register
        // only when processing the table, after any such branch.
        if(!town_operand(dest,choice,phase,extension))
            throw std::logic_error("Invalid town table index");
        if((dest==0xaf1a && s.word(0xf760)>=19) || (dest==0xb0ec && s.word(0xdec4)>=3) ||
           (dest==0xd864 && s.byte(0xde6e)>=4) || (dest==0xd890 && s.byte(0xde6f)>=65) ||
           (dest==0xe988 && s.byte(0xde6f)>3))
            throw std::logic_error("Invalid town selection");
        return;
    }
    if(object) {
        for(const auto& table:map_tables) {
            if(dest!=table.pc-6 && dest!=table.pc-2 && dest!=table.pc) continue;
            unsigned value=choice;
            if(dest==table.pc-6) {
                // A0 follows the eight saved data registers. The read
                // below inspects work RAM and issues no bus transaction.
                const auto record=stacked ? s.longword(saved+32) : cpu.getA(0);
                if(((record+34)&0xe00001)!=0xe00000)
                    throw std::logic_error("Invalid map object address");
                value=s.word(record+34);
            }
            if(!table.accepts(dest,value,extension)) throw std::logic_error("Invalid map object phase");
        }
        return;
    }
    // Inspect ordinary work RAM without issuing a bus transaction.
    // A forged request must fail before the claim bit or phase changes.
    // Cover resume after a reset/checkpoint as well as normal dispatch.
    if(dest>=0x99ea && dest<=0xaac2) {
        // The cursor has five rows. Each panel advances only through its
        // own phases. The cartridge scales and masks these values, so a
        // forged selection can alias a row or jump beyond the last one.
        if(dest==0x99ea && s.word(0xde58) && !field_phase(s.word(0xde80),s.word(0xde58)))
            throw std::logic_error("Invalid field phase");
        if(dest==0x9a20 && !field_phase(s.word(0xde80),phase))
            throw std::logic_error("Invalid field choice");
        if(full) {
            if(dest==0x99ee && !(status&4) && !field_phase(s.word(0xde80),phase))
                throw std::logic_error("Invalid pending field phase");
            if(dest>=0x9a24 && dest<=0x9a3e) {
                const unsigned panel=dest==0x9a24 ? choice :
                    dest<0x9a2e ? choice/4 : (dest-0x9a2e)/4;
                if(panel<5 && !field_phase(panel,phase))
                    throw std::logic_error("Invalid pending field phase");
            }
        }
        // Normal inventories and supplies have no usable 126 or 127.
        // Both pass the cartridge flag and can jump outside the item table.
        // Protect the live source until the read, then its register copy.
        if(((dest==0x9ac4 || dest==0x9b02 || (full && dest>0x9ac4 && dest<0x9b02))
            && s.byte(0xde68)>125) || (full && dest>=0x9b06 && dest<=0x9b2c && choice>125))
            throw std::logic_error("Invalid field item");
        // Field lists end at 51. Lower keys can take the borrow exit.
        // Higher keys could index another part of the cartridge after
        // the cost lookup, even though the cost itself uses six bits.
        if(((dest==0xa5d4 || dest==0xa5f8 || dest==0xa614 ||
             (full && dest>0xa5d4 && dest<0xa614 && dest!=0xa60c)) && s.byte(0xde66)>51)
            || (full && ((dest==0xa5fc && (choice&255)>51) || (dest==0xa618 && choice>51) ||
                         (dest==0xa61c && !(status&1) && choice>=13))))
            throw std::logic_error("Invalid field technique");
        // These cursors supply three or two choices. Transfer and discard
        // results are binary. A larger index could alias after masking.
        if((dest==0x9aaa && s.word(0xde88)>2) ||
           ((dest==0xa342 || dest==0xa3ce) && s.word(0xde8c)>1) ||
           (dest==0xa44c && s.word(0xde92)>1))
            throw std::logic_error("Invalid field action");
        if(full && !field_operand(dest,choice,phase,extension))
            throw std::logic_error("Invalid saved field index");
    }
    if(dest>=0xf5ac && dest<=0xf5dc) {
        // After the test, the flags (not a re-read of the high byte)
        // decide whether this path takes the retained or close exit.
        const bool pending=full && ((dest==0xf5b0 && !(status&12)) ||
                                    (dest==0xf5b2 && !(status&8)));
        if(dest==0xf5ac || dest==0xf5b4 || pending) {
            const auto request=s.word(0xde10);
            const bool valid=dest==0xf5ac ? valid_layout_request(request,s.word(0xde54)) :
                                           (request&256) || valid_layout(request&255);
            if(!valid) throw std::logic_error("Invalid layout request");
        } else if(full && (dest==0xf5bc || dest==0xf5c0 ||
                          (dest==0xf5ba && (status&4)))) {
            // Once the claim succeeds its bit no longer skips this request.
            // The cartridge uses the low byte as-is. Normal templates end
            // at 116, beyond which it could call past the panel table.
            const unsigned key=dest==0xf5c0 ? choice&255 : s.byte(0xde11);
            if(!valid_layout(key)) throw std::logic_error("Invalid claimed layout");
        } else if((dest==0xf5ce || dest==0xf5d2 ||
                   (full && (dest==0xf5c8 || (dest==0xf5b0 && (status&4))))) && !valid_layout(s.word(0xde54))) {
            throw std::logic_error("Invalid retained layout");
        } else if(full && (dest==0xf5c4 || dest==0xf5d6 || dest==0xf5d8 || dest==0xf5dc)) {
            // A restored selector must pass before publishing a pending save.
            if(dest<=0xf5d6 ? !valid_layout(choice) : !valid_layout_offset(choice))
                throw std::logic_error("Invalid saved layout index");
            if(dest==0xf5dc && extension!=16)
                throw std::logic_error("Invalid layout displacement");
        }
    }
}

// Each call owns its saved return until it returns, tail-transfers or
// explicitly discards it. Only the top frame can run. A lower frame's
// next PC and stack pointer describe its resume point.
void Machine::check_destination(bool full,const Site* known_dest) const {
    const auto dest=cpu.getPC(),sp=cpu.getISP();
    if(progress.depth>Progress::capacity) throw std::logic_error("Bad call depth");
    if(full) {
        if(!progress.selected.valid() || (progress.victory && !progress.victory->valid()))
            throw std::logic_error("Invalid saved settings");
        for(unsigned i=progress.depth;i<Progress::capacity;++i)
            if(progress.stack[i]!=Continuation{}) throw std::logic_error("Truncated continuation stack");
        if(restored && stale_calls)
            throw std::logic_error("Truncated continuation or changed checkpoint call");
        if(restored && staleDrums) throw std::logic_error("Changed drum checkpoint");
        for(auto link:nested)
            if(s.longword(link.slot)!=link.resume)
                throw std::logic_error("Changed nested helper return");
    }
    if(!known_dest && blocked(dest)) throw std::logic_error("Invalid cartridge code address (alias, operand or gap)");
    check_selection(dest,full,known_dest);
    if(reset_entry) {
        // The initial console fixture sets Z. A hardware reset clears
        // the condition codes as it reloads the vectors and pipeline.
        if(progress.depth || dest!=0x206 || sp!=0xfffe00 || cpu.getSR()!=(s.resets?0x2700:0x2704) ||
           cpu.getIRD()!=cartridge.word(dest) || cpu.getIRC()!=cartridge.word(dest+2))
            throw std::logic_error("Invalid reset entry");
        return;
    }
    if(!progress.depth) {
        if(known_dest || region(dest)) throw std::logic_error("Missing routine entry");
        return;
    }
    for(unsigned i=full ? 0 : progress.depth-1;i<progress.depth;++i) {
        const auto& frame=progress.stack[i];
        const auto body=(frame.pc==dest && known_dest) ? known_dest : region(frame.pc);
        const bool irq=frame.kind==FrameKind::Interrupt;
        const auto base=frame.sp-(irq?2:0);
        // When !full and frame_checked[i] is set, the frame's static metadata
        // (depth, rules, sp, entry, tail, caller, parent link) was already
        // validated when pushed/transferred/restored and cannot change until
        // pop, transfer, or restore. Still verify live stack RAM, next_sp,
        // owner and desk invariants on every step.
        if(!full && frame_checked[i]) [[likely]] {
            if((frame.next_sp&1) || frame.next_sp>base)
                throw std::logic_error("Broken routine continuation");
            if(frame.kind==FrameKind::Root) {
                if(frame.sp!=frame.next_sp || !body || body->owner!=frame.owner || field_exit.in_mode(frame.pc))
                    throw std::logic_error("Invalid startup continuation");
                continue;
            }
            if(s.longword(frame.sp)!=frame.target) throw std::logic_error("Changed stacked return");
            if(irq) {
                if(!body || body->owner!=frame.owner || frame.status!=s.word(base))
                    throw std::logic_error("Invalid interrupt continuation");
            } else if(frame.kind==FrameKind::Converted) {
                if(!body || frame.owner!=body->owner)
                    throw std::logic_error("Invalid continuation owner");
                if(frame.owner==Routine::Town && desk_step(frame.pc) &&
                   (!frame.at_desk(frame.next_sp) || (i+1<progress.depth ? frame.pc!=0xb654 :
                    !desk_state(frame.pc,cpu.getSR(),cpu.getA(0),cpu.getUSP()))))
                    throw std::logic_error("Invalid service restart state");
            } else {
                if(body || frame.owner!=Routine::None || frame.kind!=FrameKind::Helper)
                    throw std::logic_error("Invalid suspended transfer");
                if(frame.tail==0xdda6 && (!party_scan_step(frame.pc) || frame.next_sp!=frame.sp))
                    throw std::logic_error("Invalid inherited party search");
            }
            continue;
        }
        if(frame.depth!=i+1 || !frame.rules.valid() || (frame.sp|frame.next_sp)&1 ||
           (frame.sp&0xffffff)<0xe00000 || frame.next_sp>base ||
           (i && progress.stack[i-1].sp<=frame.sp))
            throw std::logic_error("Broken routine continuation");
        if(frame.kind==FrameKind::Root) {
            if(i || frame.target || frame.caller || frame.tail || frame.status ||
               frame.sp!=frame.next_sp || (frame.entry!=0x206 && frame.entry!=0x200) ||
               frame.owner!=Routine::Boot || !body || body->owner!=frame.owner || field_exit.in_mode(frame.pc))
                throw std::logic_error("Invalid startup continuation");
            continue;
        }
        if(s.longword(frame.sp)!=frame.target) throw std::logic_error("Changed stacked return");
        if(irq) {
            if(frame.entry!=vertical_entry || frame.caller!=frame.target || frame.tail ||
               frame.owner!=Routine::Interrupt || !body || body->owner!=frame.owner ||
               frame.status!=s.word(base))
                throw std::logic_error("Invalid interrupt continuation");
            if(full) check_selection(frame.target,true,nullptr,&frame);
        } else if(frame.kind==FrameKind::Converted) {
            auto entry=region(frame.entry);
            if(frame.tail) {
                const auto jump=region(frame.tail);
                if(!jump || !entry || (jump->flow!=Flow::Tail && jump->flow!=Flow::ConditionalTail) ||
                   jump->owner!=entry->owner)
                    throw std::logic_error("Stale routine tail");
                // The party scan keeps the same slot and pushes nothing.
                if(inherited_exit(frame.tail) && (!frame.allows_helper_tail(frame.tail,*jump) ||
                                                  (frame.tail==0xdda6 && frame.next_sp!=frame.sp)))
                    throw std::logic_error("Invalid inherited exit");
                entry=region(jump->target);
            }
            if(!entry || !body || frame.owner!=entry->owner || frame.owner!=body->owner)
                throw std::logic_error("Invalid continuation owner");
            if(full && frame.owner==Routine::Boot && (frame.caller || i || !directed) &&
               field_exit.in_mode(frame.pc)!=field_exit.called_by(frame.caller,frame.entry,frame.target))
                throw std::logic_error("Invalid field mode caller");
            // No interrupt can be taken after the desk masks level six.
            // A pending save checks even a suspended service call.
            if(frame.owner==Routine::Town && desk_step(frame.pc) &&
               (!frame.at_desk(frame.next_sp) || (i+1<progress.depth ? frame.pc!=0xb654 :
                !desk_state(frame.pc,cpu.getSR(),cpu.getA(0),cpu.getUSP()))))
                throw std::logic_error("Invalid service restart state");
            // Both arms start with the same physical caller.
            if(full && body->flow==Flow::ConditionalTail &&
               (!region(body->target) || inherited_exit(frame.pc)) &&
               (frame.tail || !frame.allows_helper_tail(frame.pc,*body) || frame.next_sp!=frame.sp))
                throw std::logic_error(region(body->target) ? "Invalid inherited exit origin" :
                                                              "Invalid conditional helper origin");
        } else {
            if(body || frame.owner!=Routine::None || frame.kind!=FrameKind::Helper ||
               (full && (frame.pc>0xffffff || blocked(frame.pc))))
                throw std::logic_error("Invalid suspended transfer");
            const auto first=region(frame.entry),jump=region(frame.tail);
            if(frame.tail ? (!jump || !first || !frame.allows_helper_tail(frame.tail,*jump) ||
                             jump->owner!=first->owner || region(jump->target)) : bool(first))
                throw std::logic_error("Invalid helper origin");
            if(frame.tail==0xdda6 && (!party_scan_step(frame.pc) || frame.next_sp!=frame.sp))
                throw std::logic_error("Invalid inherited party search");
        }
        if(full && frame.tail) {
            const auto edge=window_transfer(frame.tail);
            if(edge && (!edge->tail() || !edge->accepts(frame.target)))
                throw std::logic_error("Wrong inherited return");
        }
        if(i) {
            const auto& parent=progress.stack[i-1];
            if(parent.pc!=frame.target || parent.next_sp!=frame.sp+4)
                throw std::logic_error("Lost stacked resume address");
        }
        if(!irq && !frame.caller && (i || !directed))
            throw std::logic_error("Missing routine caller");
        if(full && !irq && frame.caller) {
            const auto link=region(frame.caller);
            const auto gate=entrance(frame.caller);
            if(link) {
                if(link->flow!=Flow::Call || !link->allows(frame.caller,frame.entry) ||
                   frame.target!=frame.caller+link->size)
                    throw std::logic_error("Stale converted call");
            } else if(gate) {
                if(!gate->accepts(frame.target) || gate->destination!=frame.entry)
                    throw std::logic_error("Stale original call");
            } else if(!work_call || work_call->source!=frame.caller ||
                      work_call->destination!=frame.entry || work_call->expected_return!=frame.target)
                throw std::logic_error("Unregistered caller");
        }
        frame_checked[i]=true;
    }
    const auto& running=progress.stack[progress.depth-1];
    if(running.pc!=dest || running.next_sp!=sp) throw std::logic_error("Incorrect resume address");
}

void Machine::start_root(unsigned entry) {
    const auto sp=cpu.getISP();
    if(progress.depth || cpu.getPC()!=entry || (entry!=0x206 && entry!=0x200) ||
       (sp&1) || (sp&0xffffff)<0xe00000)
        throw std::logic_error("Invalid startup vector");
    reset_entry=false;
    progress.push({FrameKind::Root,Routine::Boot,{},0,entry,entry,0,sp,0,sp});
    frame_checked[0]=false;
    ++counts.entries[unsigned(Routine::Boot)];
}

// Normally the victory latched the settings already. Otherwise the first
// award entry latches them, and the second one reuses them.
Options Machine::award_rules() {
    if(!progress.victory) {
        progress.victory=progress.selected;
        fast_victory=true;
    }
    return *progress.victory;
}

void Machine::start_frame(unsigned caller,unsigned dest,unsigned slot,unsigned target,FrameKind kind) {
    const auto body=region(dest);
    bool converted=kind!=FrameKind::Helper;
    if(converted!=bool(body) || (slot&1) || (slot&0xffffff)<0xe00000 ||
       s.longword(slot)!=target || (target&1))
        throw std::logic_error("Invalid routine stack");
    Routine owner=body ? body->owner : Routine::None;
    const Options rules=award_entry(dest) ? award_rules() : Options{};
    progress.push({kind,owner,rules,caller,dest,dest,0,slot,target,cpu.getISP()});
    frame_checked[progress.depth-1]=false;
    if(converted) ++counts.entries[unsigned(owner)];
}

void Machine::accept_interrupt(unsigned sp) {
    if(board) coherent=false;
    const auto saved=cpu.getSR();
    cpu.service_interrupt();
    const auto after=cpu.getISP();
    if(cpu.getPC()!=vertical_entry || after+6!=sp || s.word(after)!=saved)
        throw std::logic_error("Unexpected interrupt transfer");
    start_frame(pc,vertical_entry,after+2,pc,FrameKind::Interrupt);
    progress.top().status=saved;
    cached_site=nullptr;
#ifdef PSII_REFERENCE_BOARD
    ++counts.transfers[vertical_entry];
#endif
}

#ifdef PSII_REFERENCE_BOARD
void Machine::original_step(unsigned sp,unsigned opcode) {
    const unsigned dest=cpu.getPC(),after=cpu.getISP();
    const auto gate=work_call && pc==work_call->source ? &*work_call : entrance(pc);
    if(dest==0x200 && exception_vector) {
        if(exception_vector>=64 || cartridge.pointer(4*exception_vector)!=dest || after>=sp)
            throw std::logic_error("Invalid exception vector");
        cancel_calls();
        start_root(dest);
        ++counts.edges[{pc,dest}];
        return;
    }
    if(gate) {
        if(gate->kind==Flow::Restart) {
            // The service path resets USP, leaving the supervisor
            // stack where it was. Its old calls will never resume.
            if(pc!=0xb660 || dest!=gate->destination || after!=sp ||
               cpu.getUSP()!=0xfffe00 || cpu.getSR()!=0x2700)
                throw std::logic_error("Invalid software restart");
            cancel_calls();
            start_root(dest);
            ++counts.edges[{pc,dest}];
            return;
        }
        const auto resume=s.longword(after);
        progress.original_transfer(*gate,dest,sp,after,resume);
        if(gate->falls(dest)) return;
        // A tail from a nested original routine gives that slot to the
        // converted frame. A fall-through keeps it. A call uses a new one.
        if(gate->tail() && !nested.empty() && nested.back().slot==after) {
            if(nested.back().resume!=resume) throw std::logic_error("Wrong nested transfer");
            nested.pop_back();
        }
        start_frame(pc,dest,after,resume,FrameKind::Converted);
        ++counts.edges[{pc,dest}];
        return;
    }
    if(progress.depth) {
        auto& frame=progress.top();
        if(frame.kind!=FrameKind::Helper) throw std::logic_error("Unexpected original step");
        if(sp==frame.sp && after==sp+4) {
            auto entry=frame.helper();
            if(!helper_return(entry,pc) || dest!=frame.target || !region(dest))
                throw std::logic_error("Wrong original return");
            progress.pop();
            if(region(dest)) ++counts.edges[{pc,dest}];
            return;
        }
        // A four-byte push alone could be a local save. Only a subroutine
        // call creates a return that must survive the enclosing helper.
        if(sp==after+4 && ((opcode>>8)==0x61 || (opcode>>6)==0x13a)) {
            nested.push_back({after,s.longword(after)});
        } else if(!nested.empty() && after>nested.back().slot) {
            if(sp!=nested.back().slot || after!=sp+4 || dest!=nested.back().resume)
                throw std::logic_error("Wrong nested helper return");
            nested.pop_back();
        }
        frame.pc=dest;
        frame.next_sp=after;
    }
    if(region(dest)) throw std::logic_error("Undeclared original entry");
}
#endif

const Site* Machine::converted_step(const Site& site,unsigned sp) {
    auto& frame=progress.top();
    if(frame.owner!=site.owner || frame.pc!=pc || frame.next_sp!=sp)
        throw std::logic_error("Wrong active routine");
    if(site.flow==Flow::ConditionalTail && (!region(site.target) || inherited_exit(pc)) &&
       (!frame.can_tail(sp,sp) || !frame.allows_helper_tail(pc,site)))
        throw std::logic_error(region(site.target) ? "Invalid inherited exit origin" :
                                                     "Invalid conditional helper origin");
    const auto index=unsigned(site.owner);
    if(board) coherent=false;
#ifdef PSII_REFERENCE_BOARD
    auto& state=in_flight;
    cpu.begin(state);
#else
    auto& state=cpu.begin_inplace();
#endif
    if(pc==0x11716) [[unlikely]] frame.rules.encounters=progress.selected.encounters;
    if(site.owner==Routine::Actors && pc<0x3bba) [[unlikely]]
        progress.walking.apply(pc,state.a[0]&65535,s,progress.selected);
    auto effect=Presentation::Normal;
    if(progress.pace.active(progress.selected)) [[unlikely]]
        effect=progress.pace.prepare(pc,state,s,cartridge,progress.selected);
    auto result=execute_routine(site.owner,state,*this,frame.rules,effect);
#ifdef PSII_REFERENCE_BOARD
    cpu.end(state);
#else
    cpu.end_inplace();
#endif
    ++counts.steps[index];
    const unsigned dest=state.pc,after=state.ssp;
    if(result.kind!=Exit::Exception && site.flow!=Flow::Return &&
       site.flow!=Flow::InterruptReturn && !site.allows(pc,dest))
        throw std::logic_error("Undeclared routine destination");
    const Site* dest_body=nullptr;
    // A conditional exit comes from the same branch operation as a
    // local branch. Only its taken successor changes the owner.
    auto kind=result.kind;
    if(site.flow==Flow::ConditionalTail) {
        if(kind!=Exit::Next) throw std::logic_error("Invalid conditional transfer");
        if(site.leaves(dest)) kind=Exit::Tail;
    }
    switch(kind) {
    case Exit::Next:
        dest_body=region_near(pc,&site,dest);
        if((site.flow!=Flow::Next && site.flow!=Flow::Branch &&
            site.flow!=Flow::ConditionalTail && site.flow!=Flow::Jump) ||
           after!=sp+site.stack_change || !dest_body || dest_body->owner!=site.owner)
            throw std::logic_error("Undeclared routine transfer");
        frame.pc=dest;
        frame.next_sp=after;
        if(pc==payout_end) [[unlikely]] { progress.victory.reset(); fast_victory=false; }
        return dest_body;
    case Exit::Call: {
        const auto resume_body=region_near(pc,&site,result.resume);
        if(site.flow!=Flow::Call || result.resume!=pc+site.size || !resume_body ||
           resume_body->owner!=site.owner || after+4!=sp)
            throw std::logic_error("Undeclared routine call");
        frame.pc=result.resume;
        dest_body=region_near(pc,&site,dest);
        start_frame(pc,dest,after,result.resume,dest_body?FrameKind::Converted:FrameKind::Helper);
        break;
    }
    case Exit::InterruptReturn:
        if(site.flow!=Flow::InterruptReturn || frame.kind!=FrameKind::Interrupt ||
           pc!=vertical_return || sp+2!=frame.sp || after!=sp+6 ||
           dest!=frame.target || state.sr!=frame.status)
            throw std::logic_error("Unexpected interrupt return");
        ++counts.exits[index];
        frame_checked[progress.depth-1]=false;
        progress.pop();
        dest_body=region_near(pc,&site,dest);
        break;
    case Exit::Return:
        if(site.flow!=Flow::Return || frame.kind!=FrameKind::Converted ||
           dest!=frame.target || sp!=frame.sp || after!=sp+4)
            throw std::logic_error("Unexpected routine return");
        ++counts.exits[index];
        frame_checked[progress.depth-1]=false;
        progress.pop();
        dest_body=region_near(pc,&site,dest);
        break;
    case Exit::Tail:
        if(!site.leaves(dest) || !frame.can_tail(sp,after))
            throw std::logic_error("Unexpected tail transfer");
        if(const auto edge=window_transfer(pc);edge && (!directed || frame.caller) &&
           !edge->allows(dest,sp,after,frame.target))
            throw std::logic_error("Wrong inherited return");
        if(pc==payout_end) [[unlikely]] { progress.victory.reset(); fast_victory=false; }
        ++counts.exits[index];
        dest_body=region_near(pc,&site,dest);
        frame_checked[progress.depth-1]=false;
        if(dest_body) {
            frame.transfer(pc,dest,dest_body->owner);
            if(award_entry(dest)) frame.rules=award_rules();
            ++counts.entries[unsigned(frame.owner)];
        } else if(region(frame.target) || progress.depth>1) {
            // The dispatch stub and the original routine use one
            // physical slot. Retain the original reward cleanup too,
            // even though it resumes inside the original battle.
            frame.transfer(pc,dest,Routine::None);
        } else {
            // An isolated probe can stop at an original exit without
            // providing the surrounding mode.
            if(!directed) throw std::logic_error("Missing enclosing mode");
            progress.pop();
        }
        break;
    case Exit::Exception:
        // Only a division can trap. Its handler restarts the game, so
        // no pending call can ever return.
        if((cartridge.word(pc)&0xf0c0)!=0x80c0 || exception_vector!=5 ||
           cartridge.pointer(4*exception_vector)!=dest || dest!=0x200 || after+6!=sp ||
           s.longword(after+2)!=pc+site.size || s.word(after)!=(state.sr&0xa71f))
            throw std::logic_error("Invalid converted exception");
        cancel_calls();
        start_root(dest);
        dest_body=region(dest);
        break;
    case Exit::Restart:
        if(!desk_jump(pc,site,dest,sp,after) || !frame.at_desk(sp) ||
           !desk_state(pc,state.sr,state.a[0],state.usp) || s.longword(sp)!=frame.target)
            throw std::logic_error("Invalid converted software restart");
        cancel_calls();
        start_root(dest);
        dest_body=region(dest);
        break;
    case Exit::Discard: {
        if(site.flow!=Flow::Discard || frame.caller!=0xb9eea || frame.target!=0xb9eee ||
           frame.target!=state.d[0] || sp!=frame.sp || after!=sp+4)
            throw std::logic_error("Invalid command discard");
        ++counts.abandoned[index];
        frame_checked[progress.depth-1]=false;
        progress.pop();
        auto& outer=progress.top();
        if(outer.owner!=Routine::Sequence || outer.pc!=0xb9eee || outer.next_sp!=after)
            throw std::logic_error("Missing outer command return");
        outer.pc=dest;
        dest_body=region(dest);
        break;
    }
    default: throw std::logic_error("Undeclared stack change");
    }
#ifdef PSII_REFERENCE_BOARD
    ++counts.edges[{pc,dest}];
    if(!dest_body) ++counts.transfers[dest];
#endif
    return dest_body;
}

void Machine::dispatch() {
    if(restored && staleDrums) throw std::logic_error("Changed drum checkpoint");
    const bool irq=cpu.accepting();
#ifdef PSII_REFERENCE_BOARD
    const Time before=cpu.interpreted;
#endif
    const auto body=original ? nullptr :
        (cached_site && cached_pc==pc ? cached_site : region(pc));
#ifndef PSII_REFERENCE_BOARD
    if(!body) throw std::logic_error("Unregistered player instruction");
#endif
    if(!original && (restored || pending || reset_entry)) check_destination(true);
    if(!original && reset_entry) start_root(0x206);
    exception_vector=0;
    restored=false;
    // Victory latches both settings together, even before the initial wait.
    if(!original && !irq && pc==0xf154) {
        progress.victory=progress.selected;
        fast_victory=true;
    }
    const unsigned sp=cpu.getISP();
    Routine executed=Routine::None;
    const Site* dest_body=nullptr;
    if(irq && !original) {
        accept_interrupt(sp);
#ifdef PSII_REFERENCE_BOARD
    } else if(!body) {
        const auto opcode=cpu.getIRD();
        cpu.execute();
        cached_site=nullptr;
        if(!original) original_step(sp,opcode);
#endif
    } else {
        executed=body->owner;
        dest_body=converted_step(*body,sp);
        cached_pc=cpu.getPC();
        cached_site=dest_body;
    }
#ifdef PSII_REFERENCE_BOARD
    if(!original && (progress.depth || body || pending || (!dest_body && blocked(cpu.getPC()))))
        check_destination(bool(pending),dest_body);
    if(body || watch) verify_execution(pc,executed,irq,original,cpu.interpreted-before);
#else
    if(!irq && !dest_body) throw std::logic_error("Unregistered player destination");
    check_destination(bool(pending),dest_body);
#endif
    // Observe completed instructions, including the actual caller of the
    // shared writer. The first copy returns inside the writer at $D614.
    if(!irq && ((pc>=0xd27a && pc<=0xd75c) || pc==0xb610 || pc==0xb660)) {
        const auto dest=cpu.getPC();
        switch(pc) {
        case 0xd60e: out.slot_event(SlotEvent::NewGame,0,s.image); break;
        case 0xb660: out.slot_event(SlotEvent::Reset,0,s.image); break;
        case 0xd3dc: out.slot_event(SlotEvent::Load,cpu.getD(0)&65535,s.image); break;
        case 0xd28c: out.slot_event(SlotEvent::Repair,cpu.getD(0)&3,s.image); break;
        case 0xb610: case 0xd4e0: case 0xd27a: case 0xd712:
            out.slot_event(pc==0xb610?SlotEvent::Save:pc==0xd4e0?SlotEvent::Clear:
                           SlotEvent::Initialize,cpu.getD(5)&65535,s.image);
            break;
        case 0xd674: case 0xd6fe: case 0xd75c:
            if(dest==0xb614 || dest==0xd4e4 || dest==0xd27e ||
               dest==0xd716 || dest==0xd290 || dest==0xd3e0)
                out.slot_event(SlotEvent::Return,0,s.image);
            break;
        }
    }
    if(watch) watch->completed(*this,pc,executed,irq);
}

#ifndef PSII_REFERENCE_BOARD
// Most of the instructions the game runs are its wait for the next picture:
// a test of the request at $6B90 and a branch back while it is set. Only the
// vertical interrupt clears it. Once a turn has left the registers as it found
// them, further turns change nothing but the clock, the refresh deadlines and
// the step count, so take them together up to the last one that ends before
// any device, the interrupt or the sound board could notice. The refresh is
// still asked at each of the five transfers of a turn.
void Machine::skip_wait() {
    const auto& r=cpu.boundary();
    if(!fast_now || restored || reset_entry || pending || frame_due || s.saving ||
       !progress.depth || !cached_site || cached_pc!=pc) return;
    const auto& frame=progress.top();
    const unsigned at=unsigned(std::int32_t(std::int16_t(r.prefetch)))&0xffffff;
    if(frame.owner!=Routine::Wait || frame.pc!=pc || frame.next_sp!=r.ssp || at<0xe00000) return;
    const unsigned request=s.ram[at&65535];
    if(!request || (r.sr&~0x10)!=(0x2500u|(request&0x80?8u:0u)) || r.pins || r.sampled || r.check ||
       r.fc!=6 || r.opcode!=cartridge.word(pc) || r.prefetch!=cartridge.word(pc+2) ||
       r.input!=r.prefetch || s.open!=r.prefetch) return;
    const Time limit=fast_irq_on ? std::min(fast_limit,fast_irq_visible) : fast_limit;
    if(!limit) return;
    const Time last=(limit-1)/m68k_cycle;
    Time clock=s.clock.now/m68k_cycle;
    Refresh due=s.refresh;
    std::uint64_t turns=0;
    for(;;) {
        // Clocks before each transfer, then two more after the last one.
        Time t=clock;
        Refresh next=due;
        if(t+20<std::min(due.cart_due,due.work_due)) t+=22;
        else {
            t+=2; t+=next.wait(t,pc+4);
            t+=4; t+=next.wait(t,at);
            t+=4; t+=next.wait(t,pc+6);
            t+=6; t+=next.wait(t,pc);
            t+=4; t+=next.wait(t,pc+2);
            t+=2;
        }
        if(t>last) break;
        clock=t;
        due=next;
        ++turns;
    }
    if(!turns) return;
    s.clock.now=clock*m68k_cycle;
    s.refresh=due;
    cpu.waited(s.clock.now);
    counts.steps[unsigned(Routine::Wait)]+=2*turns;
    refresh_fast_clock();
}
#endif

void Machine::step() {
    if(stopped) throw std::logic_error("Console already stopped");
    try {
        active=true;
        pc=cpu.getPC();
#ifndef PSII_REFERENCE_BOARD
        if(pc==0x6b90) skip_wait();
#endif
        if(watch) watch->dispatch(*this,pc);
        try {
            try {
                dispatch();
            } catch(const ResetLine&) {
                reset_pulse();
            }
        } catch(const DeviceStop& stop) {
            throw std::runtime_error(stop.reason);
        }
#ifdef PSII_REFERENCE_BOARD
        if(cpu.isHalted()) throw std::logic_error("68000 halted");
#endif
        active=false;
        commit();
    } catch(const std::exception& e) {
        cpu.cancel();
        stopped=true;
        board.reset();
        pending.reset();
        out.discard();
        std::ostringstream what;
        what<<e.what()<<", 68000 PC $"<<std::hex<<pc<<std::dec<<", half tick "<<time();
        throw std::runtime_error(what.str());
    }
}
} // namespace psii
