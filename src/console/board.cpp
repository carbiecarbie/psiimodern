// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/board.h"
#include <chrono>
#if defined(__aarch64__)
namespace { inline void relax() {__asm__ volatile("isb sy");} }
#else
#include <immintrin.h>
namespace { inline void relax() {_mm_pause();} }
#endif

namespace psii {

SoundWorker::SoundWorker(SoundBus& bus, Timeline& times, bool trace, WorkerConfig config)
    :sound(bus),clock(times),tracing(trace),sync_mode(config.synchronous),
     // A burst of FM writes can require hundreds of short round trips
     // per frame. Give live playback the longer bounded spin on both
     // sides before sleeping. No core reservation or clock change.
     spins(config.spins?config.spins:config.dedicated || config.speaker ? 4000 : 180),wait_ns(config.wait_ns) {
    if(tracing) records.reserve(16384);
    else samples.reserve(1024);
    if(config.speaker) speaker=std::make_unique<Speaker>(sound.mixer,clock);
#ifdef PSII_REFERENCE_BOARD
    audit=config.audit;
#endif
    if(!sync_mode) thread=std::thread([this,config]{ run(config); });
}
SoundWorker::~SoundWorker() {
    if(sync_mode) return;
    goal.value.store(never,std::memory_order_seq_cst);
    if(goal.waiting.load(std::memory_order_seq_cst)) goal.value.notify_one();
    thread.join();
}

void SoundWorker::submit(Time t) {
    if(t<=sent) return;
    sent=t;
    worker_sent=t;
    goal.value.store(t,std::memory_order_seq_cst);
    if(goal.waiting.load(std::memory_order_seq_cst)) goal.value.notify_one();
}

// Coalesce already elapsed work only. A barrier before every shared
// strobe prevents a newer target from superseding an earlier deadline.
void SoundWorker::run(WorkerConfig config) try {
    if(config.place) config.place(config.index);
    Time at=0;
    for(;;) {
        unsigned n=0;
        auto next=goal.value.load(std::memory_order_acquire);
        while(next==at) {
            if(++n<spins) relax();
            else {
                goal.waiting.store(true,std::memory_order_seq_cst);
                next=goal.value.load(std::memory_order_seq_cst);
                if(next==at) goal.value.wait(at,std::memory_order_acquire);
                goal.waiting.store(false,std::memory_order_relaxed);
            }
            next=goal.value.load(std::memory_order_acquire);
        }
        if(next==never) return;
        advance(next);
        at=next;
        done.value.store(at,std::memory_order_seq_cst);
        if(done.waiting.load(std::memory_order_seq_cst)) done.value.notify_one();
    }
} catch(...) {
    failure=std::current_exception();
    done.value.store(never,std::memory_order_seq_cst);
    if(done.waiting.load(std::memory_order_seq_cst)) done.value.notify_one();
}

void SoundWorker::flush(Time t, Output& out, BoardObserver* observer) {
    if(t<sent || t==never) throw std::logic_error("Sound deadline reversal");
    if(sync_mode) {
        if(t>sent) {
            sent=t;
            advance(t);
        }
    } else {
        using Clock=std::chrono::steady_clock;
        const auto before=wait_ns ? Clock::now() : Clock::time_point{};
        // Submit the first nonzero deadline to the worker so thread placement
        // and any startup error are observed before inline tail execution.
        if(worker_sent==0 && t>0) submit(t);
        auto at=done.value.load(std::memory_order_acquire);
        if(at==never) std::rethrow_exception(failure);
        if(at!=worker_sent) {
            for(unsigned n=0;;) {
                if(at==never) std::rethrow_exception(failure);
                if(at==worker_sent) break;
                if(at>worker_sent) throw std::logic_error("Missed sound deadline");
                if(++n<spins) relax();
                else {
                    done.waiting.store(true,std::memory_order_seq_cst);
                    const auto check=done.value.load(std::memory_order_seq_cst);
                    if(check==at) done.value.wait(at,std::memory_order_acquire);
                    done.waiting.store(false,std::memory_order_relaxed);
                }
                at=done.value.load(std::memory_order_acquire);
            }
        }
        // Now done.value == worker_sent (acquired), so the worker is strictly
        // inside its wait loop and will not touch board state until the next
        // submit(). Run the remaining tail [sent, t] inline to avoid waking
        // the worker for bursts of short FM/PSG/BUSREQ syncs.
        if(t>sent) {
            advance(t);
            sent=t;
        }
        if(wait_ns) *wait_ns+=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-before).count();
    }
    // The main thread alone touches the host, trace buffers and display.
    if(!tracing) {
        if(speaker) {
            for(const auto& e:samples) out.speaker_sample(e.at,e.sample,e.heard);
        } else {
            for(const auto& e:samples) out.sample_at(e.at,e.sample);
        }
        samples.clear();
        return;
    }
    for(const auto& e:records) switch(e.kind) {
    case Record::Sample:
        if(speaker) out.speaker_sample(e.at,e.sample,e.heard);
        else out.sample_at(e.at,e.sample);
        break;
    case Record::Access: observer->sound_at_detail(e.at,e.op,e.pc,e.fm_busy); break;
    case Record::Grant: observer->grant_at(e.at,e.op.value!=0); break;
    }
    records.clear();
}
void SoundWorker::push(Record e) {
    if(records.size()>=524288) throw std::logic_error("Sound event buffer exhausted");
    records.push_back(e);
}

void SoundWorker::finish_mix(Time end,Output& out) {
    sound.mixer.advance(end,[&](Stereo value) {
        if(speaker) out.speaker_sample(end,value,speaker->sample());
        else out.sample(value);
    });
}

// Sound CPU transactions can observe FM status. Advance both chips through
// that time before each transfer, FM first on a tie, using the same mixer.
template<bool HasSpeaker>
void SoundWorker::synth_impl(Time end) {
    auto emit_sample=[&](Time at,Stereo value) {
        if(!tracing) {
            if(samples.size()>=524288) [[unlikely]] throw std::logic_error("Sound event buffer exhausted");
            Stereo heard{};
            if constexpr (HasSpeaker) heard=speaker->sample();
            samples.push_back({at,value,heard});
        } else {
            Record e{Record::Sample,at,value,{}};
            if constexpr (HasSpeaker) e.heard=speaker->sample();
            push(e);
        }
    };
    const bool safe_step=end<never-24*fm_step && sound.mixer.last<=clock.fm &&
                         sound.mixer.last<=clock.psg && clock.fm-sound.mixer.last<=fm_step;
    auto sample=[&](Time at) {
        if(safe_step && at-sound.mixer.last<=psg_step) [[likely]]
            sound.mixer.advance_step(at,[&](Stereo value){ emit_sample(at,value); });
        else
            sound.mixer.advance(at,[&](Stereo value){ emit_sample(at,value); });
    };
    auto fm=clock.fm, psg=clock.psg;
    while(fm<=end) {
        if(safe_step && end-fm>=23*fm_step && sound.fm.can_fast_scan()) {
            const Time fm0=fm;
            Stereo out[24];
            sound.fm.step_scan_fast(out);
            const Stereo prev_fm=sound.mixer.fm;

            // Precompute exact 24-slot FM integer sums split at the single
            // Speaker wrap edge (sp_wrap = 23 - slot). Speaker::sample() never
            // reads left/right/area/slot until fm_scan_finish() appends history.
            unsigned sp_slot=0, sp_wrap=23;
            Time t_wrap=0;
            std::int64_t pre_l=0, pre_r=0, post_l=0, post_r=0;
            bool wrap_done=!HasSpeaker;
            if constexpr (HasSpeaker) {
                sp_slot=speaker->current_slot();
                sp_wrap=23u-sp_slot;
                t_wrap=fm0+Time(sp_wrap)*fm_step;
                if(sp_wrap==23u) {
                    pre_l=std::int64_t(prev_fm.left)+
                          3*(std::int64_t(out[0].left)+out[4].left+out[8].left+
                             out[12].left+out[16].left+out[20].left)+
                          (std::int64_t(out[3].left)+out[7].left+out[11].left+
                           out[15].left+out[19].left)-24;
                    pre_r=std::int64_t(prev_fm.right)+
                          3*(std::int64_t(out[0].right)+out[4].right+out[8].right+
                             out[12].right+out[16].right+out[20].right)+
                          (std::int64_t(out[3].right)+out[7].right+out[11].right+
                           out[15].right+out[19].right)-24;
                } else {
                    pre_l=prev_fm.left-1;
                    pre_r=prev_fm.right-1;
                    for(unsigned i=0;i<sp_wrap;++i) {
                        pre_l+=out[i].left-1;
                        pre_r+=out[i].right-1;
                    }
                    for(unsigned i=sp_wrap;i<23u;++i) {
                        post_l+=out[i].left-1;
                        post_r+=out[i].right-1;
                    }
                }
            }

            // Keep Mixer state in registers across the scan; skip unchanged FM
            // and PSG slots unless a 48 kHz sample boundary falls due, emitting
            // samples at their exact reference edge timestamp.
            Time m_last=sound.mixer.last;
            Time m_phase=sound.mixer.phase;
            std::int64_t m_l=sound.mixer.left;
            std::int64_t m_r=sound.mixer.right;
            Stereo cur_fm=prev_fm;
            std::int16_t cur_psg=sound.mixer.psg;
            std::int64_t lval=(cur_fm.left-1)*320+cur_psg;
            std::int64_t rval=(cur_fm.right-1)*320+cur_psg;
            auto calc_due=[&]() -> Time {
                return m_last+(Mixer::frequency-m_phase+Mixer::rate-1)/Mixer::rate;
            };
            Time sample_due=calc_due();

            auto advance_const=[&](Time t_end) {
                if(t_end<=m_last) return;
                while(t_end>=sample_due) [[unlikely]] {
                    const Time t_fm=(sample_due<=fm0) ? fm0
                        : fm0+((sample_due-fm0+fm_step-1)/fm_step)*fm_step;
                    const Time t_hit=(t_fm<t_end) ? t_fm : t_end;
                    const Time rem=(t_hit-m_last)*Mixer::rate;
                    const Time part=Mixer::frequency-m_phase;
                    const auto w1=static_cast<std::int64_t>(part);
                    m_l+=w1*lval;
                    m_r+=w1*rval;
                    auto convert=[](std::int64_t sum) {
                        auto v=sum/static_cast<std::int64_t>(Mixer::frequency);
                        return static_cast<std::int16_t>(std::clamp<std::int64_t>(v,-32768,32767));
                    };
                    const Stereo s{convert(m_l),convert(m_r)};
                    const Time rem2=rem-part;
                    const auto w2=static_cast<std::int64_t>(rem2);
                    m_phase=rem2;
                    m_l=w2*lval;
                    m_r=w2*rval;
                    m_last=t_hit;
                    emit_sample(t_hit,s);
                    sample_due=calc_due();
                    if(t_hit==t_end) return;
                }
                const Time rem=(t_end-m_last)*Mixer::rate;
                const auto w=static_cast<std::int64_t>(rem);
                m_l+=w*lval;
                m_r+=w*rval;
                m_phase+=rem;
                m_last=t_end;
            };

            auto run_psg_before=[&](Time limit) {
                while(psg<limit) {
                    if(psg>=sample_due) [[unlikely]] advance_const(psg);
                    const std::int16_t next_psg=sound.psg.tick();
                    if(next_psg!=cur_psg) {
                        advance_const(psg);
                        if constexpr (HasSpeaker) speaker->psg_edge(psg,cur_psg);
                        cur_psg=next_psg;
                        lval=(cur_fm.left-1)*320+cur_psg;
                        rval=(cur_fm.right-1)*320+cur_psg;
                    }
                    psg+=psg_step;
                }
            };

            // Only these 12 indices can differ from their predecessor in out[0..23].
            static constexpr unsigned change_idx[12]{0,3,4,7,8,11,12,15,16,19,20,23};
            for(unsigned k=0;k<12;++k) {
                const unsigned idx=change_idx[k];
                const Time t_i=fm0+Time(idx)*fm_step;
                if constexpr (HasSpeaker) {
                    if(!wrap_done && t_wrap<t_i) {
                        run_psg_before(t_wrap);
                        advance_const(t_wrap);
                        speaker->fm_scan_finish(t_wrap,pre_l,pre_r,cur_psg);
                        wrap_done=true;
                    }
                }
                const bool fm_chg=(out[idx]!=cur_fm);
                const bool do_wrap=HasSpeaker && !wrap_done && t_wrap==t_i;
                if(fm_chg || do_wrap || idx==23u) {
                    run_psg_before(t_i);
                    advance_const(t_i);
                    if constexpr (HasSpeaker) {
                        if(do_wrap) {
                            speaker->fm_scan_finish(t_wrap,pre_l,pre_r,cur_psg);
                            wrap_done=true;
                        }
                    }
                    if(fm_chg) {
                        cur_fm=out[idx];
                        lval=(cur_fm.left-1)*320+cur_psg;
                        rval=(cur_fm.right-1)*320+cur_psg;
                    }
                }
            }
            if constexpr (HasSpeaker) {
                if(sp_slot!=0) speaker->fm_scan_post(post_l,post_r,sp_slot);
            }
            sound.mixer.last=m_last;
            sound.mixer.phase=m_phase;
            sound.mixer.left=m_l;
            sound.mixer.right=m_r;
            sound.mixer.fm=cur_fm;
            sound.mixer.psg=cur_psg;
            fm=fm0+24*fm_step;
            continue;
        }
        while(psg<fm) {
            sample(psg);
            if constexpr (HasSpeaker) speaker->psg_edge(psg,sound.mixer.psg);
            sound.mixer.psg=sound.psg.tick();
            psg=safe_step ? (psg+psg_step) : later(psg,psg_step);
        }
        sample(fm);
        if constexpr (HasSpeaker) speaker->fm_edge(fm,sound.mixer);
        sound.mixer.fm=sound.fm.tick();
        fm=safe_step ? (fm+fm_step) : later(fm,fm_step);
    }
    while(psg<=end) {
        sample(psg);
        if constexpr (HasSpeaker) speaker->psg_edge(psg,sound.mixer.psg);
        sound.mixer.psg=sound.psg.tick();
        psg=safe_step ? (psg+psg_step) : later(psg,psg_step);
    }
    clock.fm=fm;
    clock.psg=psg;
}
void SoundWorker::synth(Time end) {
    if(speaker) synth_impl<true>(end);
    else synth_impl<false>(end);
}
int SoundWorker::transfer(Time at,unsigned type,std::uint16_t addr,std::uint8_t data) {
    // When not tracing or auditing, Z80 RAM accesses (< 0x4000) and bus-grant
    // edges cannot observe or affect FM, PSG, Mixer, or Speaker state, so defer
    // synthesis to FM port accesses (>= 0x4000) or the end of advance().
#ifdef PSII_REFERENCE_BOARD
    const bool need_synth=tracing || audit || (type<2 && addr>=0x4000);
#else
    const bool need_synth=tracing || (type<2 && addr>=0x4000);
#endif
    if(need_synth) synth(at);
    if(type>=2) {
        sound.pins.grant=type==3;
        if(tracing) push({Record::Grant,at,{},{0,std::uint8_t(sound.pins.grant),false,false}});
        return 0;
    }
    SoundAccess op{addr,data,type==1,false};
    op.value=sound.transfer(op);
    if(tracing) {
        std::uint16_t pc=0;
        if(sound.native) pc=sound.drums.pc;
        push({Record::Access,at,{},op,pc,sound.fm.busy()});
    }
    return op.value;
}
int SoundWorker::callback(void* user,Time at,unsigned type,std::uint16_t addr,std::uint8_t data) {
    auto& w=*static_cast<SoundWorker*>(user);
    try { return w.transfer(at,type,addr,data); }
    catch(...) { w.bus_error=std::current_exception(); return -1; }
}
void SoundWorker::advance(Time end) {
    if(clock.z80<=end) {
        if(end-clock.z80>steady_frame*2) throw std::logic_error("Sound work exceeded two frames");
        const auto n=unsigned((end-clock.z80)/z80_edge+1);
        auto& pins=sound.pins;
        if(sound.native) {
#ifdef PSII_REFERENCE_BOARD
            if(audit) {
                struct Bus {
                    SoundWorker& board;
                    Time at;
                    std::uint8_t sound_read(std::uint16_t a) {return board.transfer(at,0,a,0);}
                    void sound_write(std::uint16_t a,std::uint8_t v) {board.transfer(at,1,a,v);}
                } bus{*this,clock.z80};
                for(unsigned i=0;i<n;++i,bus.at+=z80_edge) {
                    sound.drums.edge(bus,pins.request,pins.reset);
                    if(pins.grant!=sound.drums.lines.grant)
                        transfer(bus.at,2+sound.drums.lines.grant,0,0);
                    audit->observe(bus.at,sound);
                }
            } else
#endif
            {
                bus_error=nullptr;
                // When not tracing, Z80 RAM (< 0x4000) is unshared during advance(),
                // so pass direct RAM access to avoid callback overhead and batch loops.
                auto* direct=(!tracing && !pins.grant) ? sound.ram.data() : nullptr;
                pins.grant=sound.drums.step_block(clock.z80,z80_edge,n,pins.request,pins.reset,pins.grant,this,callback,direct);
                if(bus_error) std::rethrow_exception(bus_error);
            }
        }
#ifdef PSII_REFERENCE_BOARD
        else if(audit) {
            // RZ80's grouped driver only exposes its exit. Use its
            // single-edge API here for an independent retirement history.
            for(unsigned i=0;i<n;++i) {
                const auto at=clock.z80+i*z80_edge;
                synth(at);
                const bool held=pins.grant;
                sound.edge([&](SoundAccess op){if(tracing) push({Record::Access,at,{},op});});
                if(held!=pins.grant && tracing)
                    push({Record::Grant,at,{},{0,std::uint8_t(pins.grant),false,false}});
                audit->observe(at,sound);
            }
        }
        else try {
            bus_error=nullptr;
            pins.grant=sound.cpu.stream_block(clock.z80,n,pins.input(),pins.grant,this,callback);
        } catch(...) {
            if(bus_error) std::rethrow_exception(bus_error);
            throw;
        }
#endif
        clock.z80=later(clock.z80,n*z80_edge);
    }
    synth(end);
}

} // namespace psii
