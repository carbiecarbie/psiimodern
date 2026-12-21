// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "menu.h"

namespace frame_tests {
// Each service invocation represents one update with no message or
// panel pending. Start where the room would call the service loop.
inline Input desk(U number,U phase) {
    auto in=screen(0xaee4);
    put(in.state,stack,0x83f0);
    put(in.state,stack+4,stop);
    in.caller=0x83ec;
    put(in.state,0xf760,number,2);
    put(in.state,0xde58,phase,2);
    return in;
}

inline void desk_choices(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    for(U phase:{0,1}) {
        auto in=desk(2,phase);
        in.state.ram[0xf600]=16;
        put(in.state,0xf762,3,2);
        pair->prove(in,0x83f0);
        const auto& s=pair->y.state;
        CHECK(s.byte(0xf600)==(phase?16:12) && s.word(0xde58)==phase*2);
        CHECK(s.word(0xde10)==phase*62 && !pair->b.trace.reached(0xaf24));
    }
    for(bool alone:{false,true}) {
        auto in=desk(1,6);
        auto& s=in.state;
        put(s,0xdec4,1,2);
        put(s,0xde5a,1,2);
        put(s,0xc604,5,2);
        put(s,0xc600,3,2);
        put(s,0xc608,0x00000002);
        put(s,0xc60c,0x00050003);
        s.ram[0xc737]=alone;
        pair->prove(in,0x83f0);
        const auto& start=pair->y.state;
        const U last=!alone;
        CHECK(pair->b.trace.reached(0xb1ac) && pair->b.trace.reached(0xf550));
        CHECK(start.word(0xc600)==last && start.longword(0xc608)==last && !start.longword(0xc60c));
        CHECK(start.word(0xde5a)==2);
        // Resume the same phase with the player's choice made.
        put(s,0xc600,last,2);
        put(s,0xc608,last);
        put(s,0xc60c,0);
        put(s,0xde5a,2,2);
        put(s,0xde60,4,2);
        pair->prove(in,0x83f0);
        const auto& end=pair->y.state;
        CHECK(end.word(0xc600)==last+1 && end.word(0xc60a+2*last)==4);
        CHECK(end.word(0xc608)==0 && (!last || end.word(0xc60a)==1));
    }

    // Enter the actual save service with an occupied slot, including
    // both blank spellings. Compare both physical copies, other slots
    // and every persisted byte after the load.
    auto disk=slots(cart,73);
    for(U slot=0;slot<4;++slot) {
        auto start=desk(2,8);
        start.state.image=disk;
        put(start.state,0xdebc,slot,2);
        pair->prove(start,0x83f0);
        CHECK(pair->b.trace.reached(0xb550) && pair->y.state.word(0xde58)==9);
        auto decline=desk(2,10);
        decline.state.image=disk;
        put(decline.state,0xde90,1,2);
        pair->prove(decline,0x83f0);
        CHECK(pair->y.state.word(0xde58)==6 && pair->y.state.image==disk);
        for(U name:{0u,0xc4c4c4c4u,0x00120000u}) {
            auto in=desk(2,12);
            auto& s=in.state;
            s.image=disk;
            supply(in,disk,slot);
            put(s,0xdebc,slot,2);
            put(s,0xc63c,name);
            put(s,0xc658,1,2);
            put(s,0xc640,7,2);
            put(s,0xc642,80,2);
            put(s,0xc644,144,2);
            put(s,0xc00a,12,2);
            s.ram[0xc743]=2;
            put(s,0xf766,3,2);
            pair->prove(in,0x83f0);
            const auto& saved=pair->y.state;
            CHECK(pair->b.trace.reached(0xb610) && pair->b.trace.reached(0xd610));
            CHECK(pair->b.trace.reached(0xb5de)==(name!=0x00120000));
            CHECK(saved.word(0xde58)==13 && saved.word(0xc69c)==65535);
            CHECK(saved.word(0xc65c)==3 && saved.word(0xc65a)==1);
            CHECK(saved.word(0xc646)==7 && saved.word(0xc648)==80 && saved.word(0xc64a)==144);
            CHECK(saved.word(0xc684)==12 && saved.longword(0xc680)==saved.longword(0xc63c));
            if(name==0x00120000) CHECK(saved.longword(0xc63c)==name);
            else CHECK(std::equal(&saved.ram[0xc63c],&saved.ram[0xc640],disk.begin()+1024*slot+896));
            CHECK(consistent(saved.image) && std::equal(saved.image.begin(),saved.image.begin()+4096,
                                                       saved.image.begin()+4096));
            for(U i=0;i<4;++i)
                CHECK(std::equal(disk.begin()+1024*i,disk.begin()+1024*(i+1),
                                 saved.image.begin()+1024*i)==(i!=slot));
            auto read=screen(0xd71e);
            read.state.image=saved.image;
            read.cpu.d[0]=slot;
            pair->prove(read,stop);
            const auto begin=read.state.image.begin()+1024*slot;
            const auto& loaded=pair->y.state;
            CHECK(std::equal(begin,begin+512,&loaded.ram[0xc000]));
            CHECK(std::equal(begin+512,begin+768,&loaded.ram[0xc700]));
            CHECK(std::equal(begin+768,begin+926,&loaded.ram[0xc600]));
            CHECK(loaded.image==read.state.image);
        }
    }
    std::cout<<"Room entry, party rebuilding, overwrite refusal, name reuse and all four desk saves matched\n";
}

inline void transaction_cases(const Cartridge& cart) {
    auto test=std::make_unique<music_tests::Pair>(cart);
    auto run=[&](const Input& in)->const ConsoleState& {
        test->prove(in,in.cpu.pc==0xaee4?0x83f0:stop);
        return test->y.state;
    };

    for(U funds:{0u,29u,30u,31u,0xffffffffu}) {
        auto in=screen(0xd01c);
        put(in.state,0xc620,funds);
        in.cpu.d[0]=30;
        const auto& state=run(in);
        CHECK(state.longword(0xc620)==(funds<30?funds:funds-30));
        CHECK(test->b.trace.reached(0xd022)==(funds<30));
        CHECK(test->b.m.main().getD(0)==(funds<30?~0u:0u));
    }
    // A credit compares the incoming amount with the cap.
    for(U amount:{1u,99999998u,99999999u,100000000u,0xffffffffu}) {
        auto in=screen(0xd006);
        in.cpu.d[0]=amount;
        put(in.state,0xc620,99999999);
        CHECK(run(in).longword(0xc620)==(amount>=99999999?99999999:99999999+amount));
        CHECK(test->b.trace.reached(0xd012)==(amount>=99999999));
    }

    // Search skips the equipped bit and checks all sixteen places,
    // including an entry beyond the character's recorded count.
    for(bool equipped:{false,true}) for(bool found:{false,true}) {
        auto in=screen(0xd02e);
        put(in.state,0xc600,1,2);
        put(in.state,0xc60a,3,2);
        in.cpu.d[2]=9;
        in.state.ram[0xc028+3*64+15]=(found?9:8)+(equipped?128:0);
        const auto& s=run(in);
        CHECK(s.word(0xde60)==3 && s.word(0xde84)==(found?15:16));
        CHECK(test->b.trace.reached(0xd062)!=found);
    }

    // A store can lose a party member after an item goes into her
    // bag. The first roll decides whether to take it, the next which.
    for(U shop:{5,6,7,9}) for(U trial=0;trial<7;++trial) {
        auto in=desk(shop,2);
        auto& s=in.state;
        put(s,0xde5a,1,2);
        put(s,0xc600,2,2);
        put(s,0xc60a,trial==1?4:7,2);
        put(s,0xc60c,3,2);
        put(s,0xc1ca,trial==2?9:10,2);
        put(s,0xc1c2,trial==3?0:1,2);
        s.ram[0xc1e7]=trial==4?16:0;
        const U seed=trial==5?1:trial==6?32:16;
        put(s,0xf636,seed);
        const bool eligible=trial!=1 && (trial!=2 || shop!=9) && trial!=3 && trial!=4;
        const bool taken=eligible && trial!=5;
        const auto& end=run(in);
        CHECK(test->b.trace.reached(0xd066));
        CHECK(test->b.trace.reached(0xd096)==eligible && test->b.trace.reached(0xd0a0)==taken);
        CHECK(end.word(0xc600)==(taken?1:2) && end.word(0xc606)==U(taken));
        CHECK(end.word(0xc60a)==(taken?3:s.word(0xc60a)) && end.word(0xc60c)==(taken?0:3));
        CHECK(end.word(0xc710)==(taken?0xc00:0));
        CHECK(end.byte(0xc1e7)==s.byte(0xc1e7)+taken);
        U expected=seed;
        for(unsigned i=0;i<unsigned(eligible)+unsigned(taken);++i) {
            const U product=expected*41;
            expected=U(W((product>>16)+product))<<16 | W(product);
        }
        CHECK(end.longword(0xf636)==expected);
        if(taken) {
            const auto index=(shop==9?24:(shop-5)*8)+(expected>>16)%8;
            CHECK(end.byte(0xc1e8)==cart.byte(0xd0e8+index));
        }
    }
    std::cout<<"Payments, credit cap, equipped search, four shop exits and both random draws matched\n";
}

inline void treatment_cases(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    for(bool confirm:{false,true}) for(U cash:{29,30,31}) {
        auto in=desk(3,6);
        put(in.state,0xde90,!confirm,2);
        put(in.state,0xde60,2,2);
        put(in.state,0xc084,71,2);
        put(in.state,0xde6a,30);
        put(in.state,0xc620,cash);
        pair->prove(in,0x83f0);
        const auto& s=pair->y.state;
        const bool paid=confirm && cash>=30;
        CHECK(s.word(0xc082)==(paid?71:0) && s.longword(0xc620)==cash-30*paid);
        CHECK(pair->b.trace.reached(0xd01c)==confirm && pair->b.trace.reached(0xb7d4)==paid);
    }
    for(bool special:{false,true}) for(bool healthy:{false,true}) {
        auto in=desk(4,4);
        auto& state=in.state;
        put(state,0xc600,3,2);
        put(state,0xf764,30,2);
        put(state,0xc658,special,2);
        state.ram[0xc020]=41;
        for(U i=0;i<4;++i) {
            U base=0xc000+i*64;
            put(state,0xc608+i*2,i,2);
            put(state,base+2,i==1?0:(!healthy && i==2)?45:60,2);
            put(state,base+4,60,2);
            put(state,base+6,!healthy && i==3?7:11,2);
            put(state,base+8,11,2);
        }
        pair->prove(in,0x83f0);
        const auto& s=pair->y.state;
        CHECK(s.longword(0xde6a)==(healthy?0:special?120:60));
        CHECK(pair->b.trace.reached(0xb8f4)!=healthy);
        put(state,0xde58,9,2);
        pair->prove(in,0x83f0);
        const auto& healed=pair->y.state;
        CHECK(healed.word(0xc042)==0 && healed.word(0xc082)==60 && healed.word(0xc0c6)==11);
        CHECK(pair->b.trace.reached(0xb9d8));
    }
    std::cout<<"Recovery, refusals, exact fee and treatment of living party members matched\n";
}
inline void shop_cases(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    // Pick records by their properties on this cartridge.
    auto choose=[&](auto accepts) {
        for(U key=1;key<126;++key) {
            U pos=0x12d72+16*key;
            if(accepts(cart.word(pos),cart.byte(pos+2))) return key;
        }
        throw std::logic_error("No matching shop record");
    };
    // Find a priced piece with both eligible and ineligible wearers.
    // The two stores share a purchase path. Each has a separate branch
    // for choosing to carry an item the recipient cannot use.
    U equipment=1;
    for(;equipment<126;++equipment) {
        const U p=0x12d72+16*equipment;
        const B wearers=cart.byte(p+3);
        if(cart.word(p) && wearers && wearers!=255) break;
    }
    CHECK(equipment<126);
    const U entry=0x12d72+16*equipment;
    for(U shop:{5,6}) for(U who=0;who<8;++who) {
        const U fee=cart.word(entry),base=0xc000+64*who;
        const bool fits=cart.byte(entry+3)&(1u<<who);
        for(U count:{0,16}) {
            auto in=desk(shop,6);
            auto& s=in.state;
            put(s,0xde60,who,2);
            put(s,0xc620,fee);
            s.ram[0xde68]=B(equipment);
            s.ram[base+39]=B(count);
            std::fill_n(&s.ram[base+40],count,B(1));
            pair->prove(in,0x83f0);
            const auto& done=pair->y.state;
            const bool paid=fits && !count;
            CHECK(pair->b.trace.reached(shop==5?0xbb24:0xbcba)==!count);
            CHECK(pair->b.trace.reached(0xd01c)==paid && done.longword(0xc620)==(paid?0:fee));
            CHECK(done.byte(base+39)==count+paid && done.byte(base+40)==(count?1:paid?equipment:0));
            if(fits || count) continue;
            CHECK(done.word(0xde58)==7);
            for(bool yes:{false,true}) {
                put(s,0xde58,8,2);
                put(s,0xde90,!yes,2);
                pair->prove(in,0x83f0);
                CHECK(pair->b.trace.reached(0xd01c)==yes && done.longword(0xc620)==(yes?0:fee));
                CHECK(done.byte(base+39)==yes && done.byte(base+40)==(yes?equipment:0));
            }
        }
    }
    const U item=choose([](U amount,B attributes){return amount>20 && (attributes&128);});
    const U price=cart.word(0x12d72+16*item);
    for(bool premium:{false,true}) {
        U cost=price*(1+premium);
        for(U cash:{cost-1,cost,cost+1}) for(U places:{15,16}) {
            auto buy=desk(7,15);
            auto& s=buy.state;
            s.ram[0xc020]=41;
            put(s,0xc658,premium,2);
            put(s,0xc620,cash);
            s.ram[0xde68]=B(item);
            s.ram[0xc027]=B(places);
            std::fill_n(&s.ram[0xc028],places,B(1));
            pair->prove(buy,0x83f0);
            const auto& end=pair->y.state;
            bool paid=cash>=cost && places<16;
            CHECK(pair->b.trace.reached(0xbf92) && pair->b.trace.reached(0xd01c)==(places<16));
            CHECK(end.longword(0xc620)==cash-cost*paid);
            CHECK(end.byte(0xc027)==places+paid && end.byte(0xc037)==(paid?item:s.byte(0xc037)));
            CHECK(end.longword(0xde6a)==(places<16?cost:0));
        }
        auto offer=desk(7,7);
        put(offer.state,0xc658,premium,2);
        offer.state.ram[0xc020]=41;
        offer.state.ram[0xde68]=B(item);
        pair->prove(offer,0x83f0);
        const U amount=pair->y.state.longword(0xde6a);
        CHECK(pair->b.trace.reached(0xbec0) && amount==(premium?10:price/2));
        for(bool accept:{false,true}) {
            auto sale=desk(7,9);
            auto& s=sale.state;
            put(s,0xde6a,amount);
            put(s,0xde90,!accept,2);
            put(s,0xc620,97);
            s.ram[0xde68]=s.ram[0xc028]=B(item);
            s.ram[0xc027]=2;
            s.ram[0xc029]=1;
            pair->prove(sale,0x83f0);
            const auto& end=pair->y.state;
            CHECK(pair->b.trace.reached(0xd006)==accept && end.longword(0xc620)==97+accept*amount);
            CHECK(end.byte(0xc027)==2u-accept && end.byte(0xc028)==(accept?1:item));
            CHECK(end.byte(0xc029)==!accept);
        }
    }
    // The store room uses the same sixteen-place list as a character.
    for(bool allowed:{false,true}) for(bool full:{false,true}) {
        auto key=choose([&](U,B attr){return bool(attr&32)==allowed;});
        auto deposit=desk(9,7);
        auto& s=deposit.state;
        s.ram[0xde68]=s.ram[0xc028]=B(key);
        s.ram[0xc027]=1;
        s.ram[0xc627]=full?16:0;
        pair->prove(deposit,0x83f0);
        const auto& end=pair->y.state;
        bool moved=allowed && !full;
        CHECK(pair->b.trace.reached(0xc224) && end.byte(0xc027)==!moved);
        CHECK(end.byte(0xc627)==s.byte(0xc627)+moved && end.byte(0xc628)==key*moved);
        auto take=desk(9,14);
        take.state.ram[0xc627]=1;
        take.state.ram[0xc628]=take.state.ram[0xde68]=B(key);
        take.state.ram[0xc027]=full?16:0;
        pair->prove(take,0x83f0);
        const auto& taken=pair->y.state;
        CHECK(pair->b.trace.reached(0xc2f8) && taken.byte(0xc627)==full);
        CHECK(taken.byte(0xc027)==(full?16:1) && taken.byte(0xc028)==(full?0:key));
    }
    std::cout<<"Equipment fit, overrides, purchases, sales, storage, last place, refusals and alternate prices matched\n";
}
} // namespace frame_tests
