// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/timing.h"

namespace psii::timing {
// Timing shared by the display and score routines. Each caller specifies
// the work, operands and addressing form at the original boundary.
struct Operations : Timing {
    U take(unsigned a=4,unsigned bytes=1) {
        U v=load(r.a[a],bytes);
        r.a[a]+=bytes;
        return v;
    }
    U field(unsigned a=3) {return r.a[a]+std::int16_t(operand());}
    U indexed(unsigned a,unsigned d=0) {
        U base=r.a[a]+std::int16_t(r.d[d]);
        clocks(2);
        return base+std::int8_t(operand());
    }
    U absolute() {
        U high=operand();
        r.input=r.prefetch;
        return high<<16|operand();
    }
    Step point(unsigned a) {
        r.a[a]=(U(r.prefetch)<<16)|W(r.a[a]);
        operand();
        r.a[a]=(r.a[a]&0xffff0000)|r.prefetch;
        operand();
        return next();
    }
    Step cursor(unsigned a,U value) {
        next();
        r.a[a]=value;
        return {};
    }
    Step advance(unsigned a,U amount) {
        next(true);
        clocks(2);clocks(2);
        r.a[a]+=amount;
        return {};
    }
    Step store_byte(U dest,B value) {
        r.output=value;
        flags(value,8);
        store(dest,value,1);
        return next();
    }
    Step send(U v,unsigned size=1) {
        r.output=size==4?W(v>>16):size==1?B(v):W(v);
        U dest=U(operand())<<16;
        dest|=r.prefetch;
        r.input=r.prefetch;
        flags(v,size==4?16:size*8);
        operand();
        if(size==4) flags(v,32);
        store(dest,v,size);
        return next();
    }
    // A memory source defers the second refill until after the write.
    Step copy_absolute(B value) {
        flags(value,8);
        U dest=U(operand())<<16;
        store(dest|r.prefetch,value,1);
        operand();
        return next();
    }
    Step write_field(U value,unsigned a=3,bool from_memory=false,unsigned size=1) {
        r.output=size==1?B(value):W(value);
        if(from_memory) flags(value,size*8);
        U dest=field(a);
        flags(value,size*8);
        store(dest,value,size);
        return next();
    }
    Step append(unsigned a,U v,unsigned size) {
        r.output=size==4?W(v>>16):size==1?B(v):W(v);
        if(size==4) {
            store(r.a[a],v>>16,2);
            flags(v,16);
            store(r.a[a]+2,v,2,false,true);
        } else {
            flags(v,size*8);
            store(r.a[a],v,size,false,true);
        }
        r.a[a]+=size;
        flags(v,size*8);
        return next(false,false);
    }
    Step relative(bool take=true,Exit kind=Exit::Next) {
        clocks(2);
        if(take) jump(r.pc+2+std::int16_t(r.prefetch));
        else {clocks(2);operand();next();}
        return {kind};
    }
    Step call() {
        const U target=r.pc+2+std::int16_t(r.prefetch),resume=r.pc+4;
        clocks(2);
        r.ssp-=4;
        store(r.ssp,resume,4);
        jump(target);
        return {Exit::Call,resume};
    }
    Step repeat(unsigned d) {
        clocks(2);
        W left=r.d[d];
        if(left) {
            r.pc+=std::int16_t(r.prefetch);
            r.prefetch=fetch();
            assign(d,left-1);
            return next();
        }
        assign(d,left-1);
        r.fc=6;clocks(2);strobe(r.pc+4);clocks(2);
        jump(r.pc+4);
        return {};
    }

    Step compare(U value,U against,unsigned bits=8) {
        sum(value,against,bits,true,true);
        return next();
    }
    Step change(unsigned d,unsigned amount,bool subtract=false,unsigned bits=8) {
        U value=sum(r.d[d],amount,bits,subtract);
        next();
        assign(d,value,bits);
        return {};
    }
    Step combine(unsigned d,U value,unsigned bits=8) {
        if(bits==32) next(true);
        flags(value,bits);
        if(bits==32) clocks(4); else next();
        assign(d,value,bits);
        return {};
    }
    Step keep(unsigned d,unsigned bits=8) {
        U bits_to_keep=bits==32?immediate():literal();
        return combine(d,r.d[d]&bits_to_keep,bits);
    }
    void prepare_write() {
        r.pc+=2;
        r.input=r.data=fetch(true);
    }
    Step replace_byte(U dest,B value) {
        r.fc=5;clocks(2);
        r.opcode=r.prefetch;
        r.prefetch=r.data;
        strobe(dest,true,value,true);
        clocks(2);
        return {};
    }
    Step adjust(U dest,U amount,bool subtract=false,bool quick=false) {
        U value=sum(load(dest,1),amount,8,subtract);
        prepare_write();
        if(quick) r.output=W(value);
        return replace_byte(dest,value);
    }
    enum class Bit { Test, Set, Clear, Toggle };
    Step flag(U dest,unsigned index,Bit action=Bit::Test) {
        B v=load(dest,1),bit=1u<<(index&7);
        if(action==Bit::Test) next(); else prepare_write();
        r.sr=(r.sr&~Zero)|((v&bit)?0:Zero);
        if(action==Bit::Test) return {};
        return replace_byte(dest,action==Bit::Set?v|bit:action==Bit::Toggle?v^bit:v&~bit);
    }
    Step system_flag() {
        B n=literal();
        return flag(absolute(),n);
    }
    Step register_flag(unsigned d,bool clear=false) {
        const unsigned n=literal()&31;
        next(true);
        r.sr=(r.sr&~Zero)|((r.d[d]&(1u<<n))?0:Zero);
        clocks(clear?4:2);
        if(clear) r.d[d]&=~(1u<<n);
        return {};
    }
    Step adjust_word(U dest,bool decrease=true) {
        return write_back(dest,sum(load(dest,2),1,16,decrease),false);
    }
    Step product(unsigned d,W factor) {
        U v=U(W(r.d[d]))*factor;
        flags(v,32);
        assign(d,0);
        next(true);
        clocks(34+2*std::popcount(factor));
        r.d[d]=v;
        return {};
    }
};
} // namespace psii::timing
