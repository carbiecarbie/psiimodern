// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/routines.h"
#include <bit>
#include <cstdlib>

namespace psii::timing {
using U=std::uint32_t;
using W=std::uint16_t;
using B=std::uint8_t;
enum Flag : unsigned { Carry=1, Overflow=2, Zero=4, Negative=8, Extend=16 };

// One call advances to the next interruptible boundary. All times are
// processor clocks here. Only the console bus adds refresh or device waits.
struct Timing {
    Working& r;
    MainBus& bus;
    void lines() {
        std::uint8_t level;
        if(bus.fast_now) [[likely]]
            level=(bus.fast_irq_on && *bus.fast_now>=bus.fast_irq_visible)?6:0;
        else
            level=bus.interrupt_level();
        r.check|=r.pins!=level;
        r.pins=level;
    }
    void clocks(unsigned n) {
        // When no video, input, reset or worker-offer deadline falls before
        // now + n*m68k_cycle, advancing s.clock.now inline is unobservable to
        // every other device and avoids three virtual calls per step.
        if(bus.fast_now && n<=256) [[likely]] {
            const Time next=*bus.fast_now+Time(n)*m68k_cycle;
            if(next<bus.fast_limit) [[likely]] {
                *bus.fast_now=next;
                const std::uint8_t level=(bus.fast_irq_on && next>=bus.fast_irq_visible)?6:0;
                r.check|=r.pins!=level;
                r.pins=level;
                return;
            }
        }
        bus.advance(later(bus.time(),n*m68k_cycle));
        lines();
    }
    W strobe(U address,bool write=false,W value=0,bool byte=false,bool poll=false) {
        if(!byte && (address&1)) throw std::logic_error("Unaligned routine transfer");
        if(poll) r.sampled=r.pins;
        const U a=address&0xffffffu;
        // Before the relevant refresh deadline (cart_due for ROM reads, or
        // min(cart_due, work_due) for Work RAM), transfers cannot wait or
        // trigger any side effect beyond s.open (with no observer/victory watch).
        if(bus.fast_now) [[likely]] {
            const Time now=*bus.fast_now;
            if(!write && a<bus.fast_rom_size && now<bus.fast_cart_refresh_at) [[likely]] {
                if(!byte) {
                    if(a+1u<bus.fast_rom_size) [[likely]] {
                        const W result=W((unsigned(bus.fast_rom[a])<<8)|bus.fast_rom[a+1u]);
                        *bus.fast_open=result;
                        lines();
                        return result;
                    }
                } else {
                    const W result=bus.fast_rom[a];
                    *bus.fast_open=(a&1)?W((*bus.fast_open&0xff00u)|result)
                                        :W((*bus.fast_open&0xffu)|(result<<8));
                    lines();
                    return result;
                }
            } else if(a>=0xe00000u && now<bus.fast_work_refresh_at && (!write || !bus.fast_victory)) [[likely]] {
                const unsigned off=a&65535u;
                if(!write) {
                    W result;
                    if(!byte) {
                        result=W((unsigned(bus.fast_ram[off])<<8)|bus.fast_ram[(off+1u)&65535u]);
                        *bus.fast_open=result;
                    } else {
                        result=bus.fast_ram[off];
                        *bus.fast_open=(a&1)?W((*bus.fast_open&0xff00u)|result)
                                            :W((*bus.fast_open&0xffu)|(result<<8));
                    }
                    lines();
                    return result;
                } else if(!byte || value<=0xffu) {
                    if(!byte) {
                        bus.fast_ram[off]=B(value>>8);
                        bus.fast_ram[(off+1u)&65535u]=B(value);
                        *bus.fast_open=value;
                    } else {
                        bus.fast_ram[off]=B(value);
                        *bus.fast_open=(a&1)?W((*bus.fast_open&0xff00u)|value)
                                            :W((*bus.fast_open&0xffu)|(value<<8));
                    }
                    lines();
                    return value;
                }
            }
        }
        auto result=bus.access({a,value,B(byte?1:2),r.fc,write});
        lines();
        return result;
    }
    W fetch(bool poll=false) {
        r.fc=6;
        clocks(2);
        W v=strobe(r.pc+2,false,0,false,poll);
        clocks(2);
        return v;
    }
    W operand() {
        W v=r.prefetch;
        r.pc+=2;
        r.prefetch=fetch();
        return v;
    }
    W literal() {
        W value=operand();
        r.input=r.prefetch;
        return value;
    }
    U immediate() {
        U high=operand();
        return high<<16|literal();
    }
    U address() {
        r.input=r.prefetch;
        return U(std::int16_t(operand()));
    }
    Step next(bool delayed=false,bool poll=true) {
        r.pc+=2;
        if(!delayed) r.opcode=r.prefetch;
        r.input=fetch(poll);
        if(delayed) {
            r.opcode=r.prefetch;
            r.data=r.input;
        }
        r.prefetch=r.input;
        return {};
    }
    void jump(U destination) {
        r.pc=destination-2;
        r.prefetch=fetch();
        next();
    }
    Step branch(bool take) {
        clocks(2);
        if(take) jump(r.pc+2+std::int8_t(r.opcode));
        else { clocks(2);next(); }
        return {};
    }
    U load(U addr,unsigned size) {
        r.fc=5; clocks(2);
        U v=strobe(addr,false,0,size==1);
        if(size==4) {clocks(4);v=v<<16|strobe(addr+2);}
        clocks(2);
        return v;
    }
    void store(U addr,U v,unsigned size,bool reversed=false,bool poll=false) {
        r.fc=5; clocks(2);
        if(size==4) {
            strobe(addr+(reversed?2:0),true,reversed?W(v):W(v>>16));
            clocks(4);
            strobe(addr+(reversed?0:2),true,reversed?W(v>>16):W(v),false,poll);
        } else strobe(addr,true,size==1?B(v):W(v),size==1,poll);
        clocks(2);
    }
    Step finish() {
        U target=load(r.ssp,4);
        r.ssp+=4;
        jump(target);
        return {Exit::Return};
    }
    Step interrupt_mask() {
        const W status=literal();
        clocks(4);
        if(status!=0x2500 && status!=0x2700)
            throw std::logic_error("Invalid display interrupt mask");
        r.sr=status;
        r.check=true;
        // A status change refetches the word already in the queue
        // before the ordinary refill that samples the interrupt.
        fetch();
        return next();
    }
    static constexpr U mask(unsigned bits) {return ~U{}>>(32-bits);}
    void flags(U value,unsigned bits,bool carry=false,bool overflow=false,bool extend=false) {
        r.sr=(r.sr&~(extend?31:15)) | ((value&mask(bits))?0:Zero) |
            (value&(1u<<(bits-1))?Negative:0) | (overflow?Overflow:0) |
            (carry?(extend?Carry|Extend:Carry):0);
    }
    void assign(unsigned d,U v,unsigned bits=16) {
        r.d[d]=(r.d[d]&~mask(bits))|(v&mask(bits));
    }
    Step move(unsigned d,U v,unsigned bits=16) {
        flags(v,bits);assign(d,v,bits);
        return next();
    }
    Step publish(U v,unsigned size) {
        flags(v,size==4?16:size*8);
        r.output=size==4?W(v>>16):size==1?B(v):W(v);
        U dest=address();
        flags(v,size*8);
        store(dest,v,size);
        return next();
    }
    U sum(U a,U b,unsigned bits,bool subtract=false,bool compare=false) {
        a&=mask(bits);b&=mask(bits);
        U v=subtract?a-b:a+b;
        U changed=(a^v)&(subtract?(a^b):~(a^b));
        flags(v,bits,subtract?a<b:(v&mask(bits))<a,changed&(1u<<(bits-1)),!compare);
        return v;
    }
    Step add(unsigned d,U value,unsigned bits=16) {
        if(bits==32) next(true);
        U v=sum(r.d[d],value,bits);
        if(bits==32) clocks(4); else next();
        assign(d,v,bits);
        return {};
    }
    Step shift(unsigned d,unsigned count,bool right=false,unsigned bits=16) {
        U v=r.d[d]&mask(bits);
        next(true);
        clocks((bits==32?4:2)+2*count);
        bool carry=false,overflow=false;
        U sign=1u<<(bits-1);
        for(unsigned i=0;i<count;++i) {
            carry=v&(right?1:sign);
            U shifted=right?v>>1:v<<1;
            if(bits==32) overflow|=bool((shifted^v)&sign);
            v=shifted;
        }
        flags(v,bits,carry,overflow,true);
        assign(d,v,bits);
        return {};
    }
    Step swap(unsigned d) {return move(d,std::rotl(r.d[d],16),32);}

    Step test(U value,unsigned bits=16) {
        flags(value,bits);
        return next();
    }
    Step filter(unsigned d) {
        W value=r.d[d]&literal();
        flags(value,16);
        next();
        assign(d,value);
        return {};
    }
    Step table() {
        r.a[1]=(U(r.prefetch)<<16)|W(r.a[1]);
        operand();
        r.a[1]=(r.a[1]&0xffff0000)|r.prefetch;
        operand();
        return next();
    }
    Step offset(unsigned a,U displacement) {
        next(true);
        clocks(2);clocks(2);
        r.a[a]+=std::int16_t(displacement);
        return {};
    }
    // A read-modify-write fetches ahead before the write. For a long
    // addition the low half is written first. Commit the queue on the
    // last strobe, so a frame in the middle still sees the old instruction.
    Step write_back(U dest,U v,bool wide,bool poll_write=false,bool quick=false) {
        r.pc+=2;
        r.input=r.data=fetch(!poll_write);
        if(!wide) r.output=W(v);
        else if(quick) r.output=W(v>>16);
        r.fc=5; clocks(2);
        if(wide) {strobe(dest+2,true,W(v));clocks(4);}
        r.opcode=r.prefetch;
        r.prefetch=r.data;
        strobe(dest,true,wide?W(v>>16):W(v),false,poll_write);
        clocks(2);
        return {};
    }
    Step increment(int change) {
        U dest=address();
        W value=sum(load(dest,2),std::abs(change),16,change<0);
        return write_back(dest,value,false);
    }
    // A trap stacks the next instruction's address, low word first, then
    // the status and the high word. It refills the queue from the vector
    // and samples the interrupt lines only on the last fetch.
    Step trap(unsigned vector) {
        const U resume=r.pc+2;
        const W status=r.sr;
        r.ssp-=6;
        store(r.ssp+4,W(resume),2);
        store(r.ssp,status,2);
        store(r.ssp+2,W(resume>>16),2);
        const U handler=load(4*vector,4);
        r.pc=handler-2;
        r.prefetch=fetch();
        clocks(2);
        next();
        return {Exit::Exception};
    }
    // Unsigned word division. A zero divisor sets N from the dividend's
    // top bit and Z from its high word, then traps. A quotient that cannot
    // fit leaves the register alone. The first 15 quotient bits set the
    // variable time: a shifted-out high bit skips the trial delay.
    Step divide(unsigned d,W divisor) {
        const U dividend=r.d[d];
        if(!divisor) {
            r.sr=(r.sr&~15)|((dividend>>31)?Negative:0)|((dividend>>16)?0:Zero);
            clocks(8);
            bus.exception(5);
            return trap(5);
        }
        if((dividend>>16)>=divisor) {
            clocks(6);
            flags(0x8000,16,false,true);
        } else {
            U remainder=dividend>>16;
            unsigned delay=72;
            for(int bit=15;bit>0;--bit) {
                remainder=remainder*2+((dividend>>bit)&1);
                if(remainder<65536) delay+=remainder<divisor?4:2;
                if(remainder>=divisor) remainder-=divisor;
            }
            clocks(delay);
            r.d[d]=(dividend%divisor)<<16 | (dividend/divisor);
            flags(r.d[d],16);
        }
        return next();
    }
    Step call_absolute() {
        U target=U(operand())<<16;
        target|=r.prefetch;
        r.input=r.prefetch;
        r.pc+=2;
        clocks(0); // Resample external pins at the call boundary.
        U resume=r.pc+2;
        r.pc=target-2;
        r.prefetch=fetch();
        r.ssp-=4;
        store(r.ssp,resume,4);
        next();
        return {Exit::Call,resume};
    }
};
} // namespace psii::timing
