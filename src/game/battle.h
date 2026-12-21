// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/town.h"
#include <array>

namespace psii::timing {
Step battle_presentation(Working&,MainBus&,Presentation);
// Battles, their scene objects and the ending share the party records,
// the enemy groups and the battle windows. Each step stops at a real
// interruptible boundary.
struct Battle : Town {
    Step update(Routine owner);
    Step lineup();
    Step cursors();
    Step scenery();
    Step fighters();
    Step member_command();
    Step choose_weapon();
    Step weapon_range();
    Step attack_one();
    Step attack_group();
    Step strikes();
    Step member_target();
    Step enemy_target();
    Step choose_group();
    Step physical_accuracy();
    Step roll_to_hit();
    Step technique_target();
    Step technique_accuracy();
    Step physical_damage();
    Step weapon_damage();
    Step apply_damage();
    Step technique_damage();
    Step living_in_group();
    Step group_total();
    Step enemies();
    Step cast();
    Step ending();
    Step combat();
    Step living();
    Step turns();
    Step levels();
    Step cleanup();

    U pop(unsigned bytes) {
        const U value=load(r.ssp,bytes);
        r.ssp+=bytes;
        return value;
    }
    // List each group in restore order. Saving pushes it in reverse.
    // Each group contains one data register followed by address registers.
    // The two masks only validate the queue. They never select registers.
    template<unsigned data,unsigned... addresses>
    Step transfer_registers(bool restore) {
        constexpr W push=(1u<<(15-data))|(...|(1u<<(7-addresses)));
        constexpr W pop_mask=(1u<<data)|(...|(1u<<(8+addresses)));
        if(r.prefetch!=(restore?pop_mask:push))
            throw std::logic_error("Invalid battle register list");
        const std::array group{&r.d[data],&r.a[addresses]...};
        literal();
        U sp=r.ssp;
        if(restore) {
            for(auto* value:group) {
                *value=(load(sp,2)<<16)|W(*value);
                *value=(*value&0xffff0000)|load(sp+2,2);
                sp+=4;
            }
            load(sp,2); // The final read looks one word ahead.
        } else {
            for(auto it=group.end();it!=group.begin();) {
                --it;
                sp-=4;
                store(sp,**it,4,true);
            }
        }
        r.ssp=sp;
        return next();
    }
    Step lineup_registers(bool restore) {
        return transfer_registers<7,0,1,2,3,4,5,6>(restore); // D7 and A0-A6.
    }
    Step reveal_registers(bool restore) {
        return transfer_registers<5,1,2,3>(restore); // D5 and A1-A3.
    }
    // A long move from memory shows the low word's flags while the
    // destination is formed, then the flags of the whole value.
    Step copy_long(U value,unsigned a) {return copy_long_to(value,[&]{return field(a);});}
    Step copy_long_indexed(U value,unsigned a,unsigned index) {
        return copy_long_to(value,[&]{return indexed(a,index);});
    }
    template<class F> Step copy_long_to(U value,F destination) {
        r.output=W(value>>16);
        flags(value,16);
        const U dest=destination();
        flags(value,32);
        store(dest,value,4);
        return next();
    }
    Step add_long(U dest,U amount,bool subtract=false) {
        return write_back(dest,sum(load(dest,4),amount,32,subtract),true);
    }
    Step adjust_at(U dest,unsigned amount,bool subtract) {
        return write_back(dest,sum(load(dest,2),amount,16,subtract),false);
    }
    Step adjust_field(unsigned a,bool subtract) {
        const W amount=literal();
        const U dest=field(a);
        return write_back(dest,sum(load(dest,2),amount,16,subtract),false,true);
    }
    Step mask_at(unsigned a,bool displaced,unsigned size,bool set) {
        const W bits=literal();
        const U dest=displaced?field(a):r.a[a];
        const U old=load(dest,size);
        const W value=set?old|bits:old&bits;
        flags(value,8*size);
        if(size==2) return write_back(dest,value,false);
        prepare_write();
        r.output=B(value);
        return replace_byte(dest,B(value));
    }
    Step mask_next(unsigned a,bool set) {
        const W bits=literal();
        const U dest=r.a[a];
        const W old=take(a,2);
        const W value=set?old|bits:old&bits;
        flags(value,16);
        return write_back(dest,value,false);
    }
    // A logical result written back to memory also stays in the
    // output latch, unlike an addition.
    Step merge_byte(U dest,U value,bool set) {
        const B old=load(dest,1);
        const B result=set?old|B(value):old&B(value);
        flags(result,8);
        prepare_write();
        r.output=result;
        return replace_byte(dest,result);
    }
    Step bit_at(unsigned a,Bit action) {
        const B bit=literal();
        return flag(r.a[a],bit,action);
    }
    Step register_bit(unsigned d,Bit action) {
        const unsigned n=literal()&31;
        next(true);
        const U bit=1u<<n;
        r.sr=(r.sr&~Zero)|((r.d[d]&bit)?0:Zero);
        clocks(action==Bit::Test ? 2 : action==Bit::Clear ? (n>15?6:4) : (n>15?4:2));
        if(action==Bit::Set) r.d[d]|=bit;
        if(action==Bit::Clear) r.d[d]&=~bit;
        if(action==Bit::Toggle) r.d[d]^=bit;
        return {};
    }
    Step compare_long(unsigned d,U value) {
        sum(r.d[d],value,32,true,true);
        next(true);
        clocks(2);
        return {};
    }
    // The word is sign-extended and compared with the whole address.
    Step compare_address(unsigned a,U value) {
        sum(r.a[a],U(std::int16_t(value)),32,true,true);
        next(true);
        clocks(2);
        return {};
    }
};
} // namespace psii::timing
