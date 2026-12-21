// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/operations.h"

namespace psii::timing {
struct Display : Operations {
    Step add_request() {
        W amount=literal();
        U dest=address();
        W value=sum(load(dest,2),amount,16);
        return write_back(dest,value,false,true);
    }
    Step compare_panel_key() {
        B choice=literal();
        return compare(load(address(),1),choice);
    }
    Step queue_close() {
        W request=literal();
        flags(request,16);
        prepare_write();
        r.output=request;
        r.a[1]-=2;
        r.fc=5;clocks(2);
        r.opcode=r.prefetch;
        r.prefetch=r.data;
        strobe(r.a[1],true,request);
        clocks(2);
        return {};
    }
    Step field_menu();
    Step inventory();
    Step give_item();
    Step techniques();
    Step order_party();
    Step technique_points();
    Step equipment();
    Step choose_equipment();
    Step contact_direction(unsigned index=6);
    Step item_flag();
    Step stat_change(U dest,bool decrease);
    Step replace_stat(W value);
    U previous(unsigned a,unsigned bytes) {
        clocks(2);
        r.a[a]-=bytes;
        return load(r.a[a],bytes);
    }
    Step clear_previous() {
        const B index=literal();
        clocks(2);
        return flag(--r.a[2],index,Bit::Clear);
    }
    Step layout();
    Step party_panels();
    Step detail_panels();
    Step choice_panels();
    Step panel_exit();
    Step window();
    Step window_request();
    Step window_message();
    Step window_numbers();
    Step window_draw();
    Step window_restore();
    Step window_tiles();
    Step text();
    Step text_fields();
    Step digits();
    Step boot();
    Step objects();
    Step sprites();
    Step perspective();
    Step title_objects();
    Step title();
    Step intro();
    Step party();
    Step disk();
    Step naming();
    Step cell(unsigned index);
    Step selection();
    Step start_story();
    Step field_literal(unsigned size,unsigned a=0) {
        if(size!=4) return write_field(literal(),a,false,size);
        return long_field(immediate(),a);
    }
    Step long_field(U value,unsigned a=0) {
        r.output=W(value>>16);
        U dest=field(a);
        // The first strobe still carries C and V. A nonzero upper
        // word clears Z. The lower strobe uses ordinary word flags.
        r.sr=(r.sr&~Negative)|((value>>31)?Negative:0);
        if(value>>16) r.sr&=~Zero;
        store(dest,value>>16,2);
        flags(value,16);
        store(dest+2,value,2,false,true);
        flags(value,32);
        return next(false,false);
    }
    Step compare_field(unsigned a=0,unsigned bytes=2) {
        W value=literal();
        return compare(load(field(a),bytes),value,8*bytes);
    }
    Step limit_byte(U dest,B bits) {
        B value=load(dest,1)&bits;
        flags(value,8);
        prepare_write();
        r.output=value;
        return replace_byte(dest,value);
    }
    Step limit_local() {
        B bits=literal();
        return limit_byte(address(),bits);
    }
    Step behavior_index() {
        const auto site=region(r.pc+2);
        if(!site || W(r.d[0])>=site->slots) throw std::logic_error("Invalid object phase");
        return logical_shift(0,2,false,8,true);
    }
    Step object_flag(Bit action=Bit::Test,unsigned a=0) {
        B bit=literal();
        return flag(field(a),bit,action);
    }
    Step copies();
    Step interrupt();
    Step pause();
    Step pads();
    Step startup_video();
    Step dma();
    Step return_from_interrupt();
    Step video();
    Step blocks();
    Step expand(unsigned base);
    Step queue();
    Step tiles();
    Step codes();
    Step fade();
    Step cycle();
    Step map_tiles();
    Step compare_local() {
        W value=literal();
        return compare(load(address(),2),value,16);
    }
    Step indexed_word(U value,unsigned a,unsigned index,bool from_memory=false) {
        r.output=W(value);
        if(from_memory) flags(value,16);
        U dest=indexed(a,index);
        flags(value,16);
        store(dest,value,2);
        return next();
    }
    Step restore_row() {
        U address=load(r.ssp,4);
        r.ssp+=4;
        return move(0,address,32);
    }
    Step prepend_pair(U v,unsigned a) {return prepend_long(v,r.a[a]);}
    Step prepend_long(U v,U& dest) {
        flags(v,32);
        prepare_write();
        r.output=W(v);
        r.fc=5;
        clocks(2);
        strobe(dest-2,true,W(v));
        clocks(2);
        dest-=4;
        clocks(2);
        r.opcode=r.prefetch;
        r.prefetch=r.data;
        strobe(dest,true,W(v>>16));
        clocks(2);
        return {};
    }
    Step change_color(bool subtract,bool quick) {
        const W delta=quick?2:literal();
        U dest=r.a[0];
        W v=take(0,2);
        return write_back(dest,sum(v,delta,16,subtract),false,!quick);
    }

    Step logical_shift(unsigned d,unsigned count,bool right=false,unsigned bits=16,bool arithmetic=false) {
        U v=r.d[d]&mask(bits);
        next(true);
        clocks((bits==32?4:2)+2*count);
        bool carry=false,overflow=false;
        for(unsigned i=0;i<count;++i) {
            carry=v&(right?1u:1u<<(bits-1));
            U shifted=right?v>>1:v<<1;
            if(arithmetic && right) shifted|=v&(1u<<(bits-1));
            if(arithmetic && !right) overflow|=bool((v^shifted)&(1u<<(bits-1)));
            v=shifted;
        }
        flags(v,bits,carry,overflow,count!=0);
        assign(d,v,bits);
        return {};
    }
    Step copy_to_port(unsigned from,unsigned through) {
        U v=take(from,4);
        return transfer_pair(v,through,false);
    }
    Step transfer_pair(U v,unsigned through,bool advance) {
        r.output=W(v>>16);
        flags(v,16);
        store(r.a[through],v>>16,2);
        flags(v,32);
        store(r.a[through]+2,v,2,false,advance);
        if(advance) r.a[through]+=4;
        return next(false,!advance);
    }
    Step rotate_address(unsigned d) {
        const W high=std::rotl(W(r.d[d]),2);
        next(true);
        clocks(6);
        flags(high,16,high&1);
        assign(d,high);
        return {};
    }

    Step local_point(unsigned a) {
        r.a[a]=U(std::int16_t(r.prefetch));
        operand();
        return next();
    }
    Step write_word(unsigned a,W value) {
        r.output=value;
        flags(value,16);
        store(r.a[a],value,2);
        return next();
    }
    Step negate(unsigned d,unsigned bits=16) {
        U v=sum(0,r.d[d],bits,true);
        next();
        assign(d,v,bits);
        return {};
    }
    Step local_flag(Bit action=Bit::Test) {
        B bit=literal();
        return flag(address(),bit,action);
    }
    // The relative table base is part of the instruction, but its
    // permissible destinations come from the reviewed declaration.
    Step dispatch_offset(U offset,bool save,U base=0) {
        const U here=r.pc;
        const U dest=(base?base:here+2)+std::int8_t(r.prefetch)+std::int16_t(offset);
        const auto site=region(here);
        if(!site || !site->slots || !site->allows(here,dest))
            throw std::logic_error("Invalid display selector");
        clocks(2);
        r.pc+=2;
        clocks(4);
        r.pc=dest-2;
        r.prefetch=fetch();
        if(save) {
            r.ssp-=4;
            store(r.ssp,here+4,4);
        }
        next();
        return save ? Step{Exit::Call,here+4} : Step{};
    }

    // Both vertical service and the tile reader save all eight data
    // registers. The reader leaves A2 and A6 available to its caller.
    Step preserve(bool reading,bool restore) {
        literal();
        U sp=r.ssp;
        for(int i=0;i<15;++i) {
            const int reg=restore?i:14-i;
            if(reading && (reg==10 || reg==14)) continue;
            U& value=reg<8?r.d[reg]:r.a[reg-8];
            if(restore) {
                value=(load(sp,2)<<16)|W(value);
                value=(value&0xffff0000)|load(sp+2,2);
                sp+=4;
            } else {
                sp-=4;
                store(sp,value,4,true);
            }
        }
        if(restore) load(sp,2); // The final read looks one word ahead.
        r.ssp=sp;
        return next();
    }

    Step local_call() {
        const U resume=r.pc+2;
        const U entry=resume+std::int8_t(r.opcode);
        clocks(2);
        r.ssp-=4;
        store(r.ssp,resume,4);
        jump(entry);
        return {Exit::Call,resume};
    }
    Step quick_advance(unsigned a,U amount) {
        next(true);
        clocks(4);
        r.a[a]+=amount;
        return {};
    }
    Step port_address(U value,unsigned a) {
        r.output=W(value>>16);
        store(r.a[a],value>>16,2);
        flags(value,16);
        store(r.a[a]+2,value,2,false,true);
        flags(value,32);
        return next(false,false);
    }
    // A memory source exposes different intermediate flags from a
    // register source. Keep the two writes and address update separate.
    Step copy_pair(unsigned source,unsigned destination) {
        return transfer_pair(take(source,4),destination,true);
    }
};
} // namespace psii::timing
