// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "interrupt.h"
#include "display.h"
#include <string>

namespace frame_tests {
// Exercise both successors of every conditional on the complete
// console, even when ordinary data never takes one of them.
inline void text_sites(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    Fixture source(cart);
    U sites=0,branches=0,returns=0;
    for(auto& span:registry) if(span.owner==Routine::Text) {
        U pc=span.entry;
        for(auto length:span.lengths) {
            ++sites;
            const auto site=region(pc);
            const bool branch=site->flow==Flow::Branch;
            std::set<U> destinations;
            for(U variant=0;variant<16 && destinations.size()<1+unsigned(branch);++variant) {
                prepare_trial(source,pc,variant,0,never);
                Input in(pc);
                in.cpu=source.w;
                in.state.ram=source.ram;
                pair->start(in);
                pair->a.m.step();
                pair->b.m.step();
                pair->check();
                auto dest=pair->b.pc();
                CHECK(site->flow==Flow::Return ? dest==stop : site->allows(pc,dest));
                destinations.insert(dest);
            }
            if(branch) {
                CHECK(destinations.contains(pc+site->size) && destinations.contains(site->target));
                branches+=2;
            }
            if(site->flow==Flow::Return) ++returns;
            pc+=2*(length-'0');
        }
    }
    CHECK(sites==267 && branches==104 && returns==11 && pair->visits.size()==319);
    const auto& counts=pair->b.m.executions();
    CHECK(counts.transfers.size()==1 && counts.transfers.at(stop)==returns);
    std::cout<<sites<<" text starts, "<<branches<<" conditional outcomes and "<<returns
             <<" forced returns to the test stop, no fallback\n";
}

inline void messages(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    for(U key:{0,1,0x100,0x101,0x401,0x1201}) for(bool busy:{false,true}) {
        auto in=screen(0x110ee,223);
        put(in.state,0xcd00,key,2);
        for(U i=1;i<8;++i) put(in.state,0xcd00+2*i,i,2);
        put(in.state,0xcd10,busy,2);
        pair->prove(in,stop);
        auto& s=pair->y.state;
        CHECK(s.word(0xcd00)==(busy || !key ? key : 1));
        for(U i=1;i<8;++i)
            CHECK(s.word(0xcd00+2*i)==(busy || !key ? i : (i+1)%8));
        CHECK(s.word(0xcd10)==(busy || (key&255)!=0));
        if(!busy && (key&255)) CHECK(s.longword(0xcd12)==0xffffcd40);
    }
    // Synthetic script in work RAM. Obtain control tokens from the
    // cartridge and use the real lookups for every substitution.
    const auto token=[&](U pc){return cart.byte(pc+3);};
    constexpr U script=0xff2000,output=0xff3000;
    auto message=[&] {
        auto in=screen(0x11146,223);
        in.cpu.a[1]=script;
        in.cpu.a[2]=output;
        in.cpu.a[4]=0xffc608;
        return in;
    };
    for(bool indirect:{false,true}) {
        auto in=message();
        U p=script;
        for(U test:{0x1115a,0x1117c,0x11194,0x111b0,0x111ce,0x1125c})
            put(in.state,p++,token(test),1);
        put(in.state,0xde60,indirect?8:1,2);
        put(in.state,0xc60a,1,2);
        put(in.state,0xde62,2,2);
        pair->prove(in,stop);
        CHECK(pair->y.state.word(0xcd10)==1 && pair->b.m.main().getA(1)==p);
        CHECK(pair->b.trace.reached(0x1116e)==indirect);
        for(U site:{0x11176,0x1118e,0x111aa,0x111c8,0x111e6}) CHECK(pair->b.trace.reached(site));
    }
    for(bool different:{false,true}) for(bool suppress:{false,true}) {
        auto in=message();
        put(in.state,0xcd16,different,2);
        U p=script;
        for(U op:{0x11232,0x11240}) put(in.state,p++,token(op),1);
        if(suppress) put(in.state,p++,token(0x11248),1);
        put(in.state,p++,token(0x1125c),1);
        pair->prove(in,stop);
        CHECK(pair->b.m.main().getA(2)==output+2*different+2+1+(suppress?1:2)+1);
        CHECK(pair->b.trace.reached(0x11250)==(different || !suppress));
        CHECK(pair->b.m.main().getA(1)==p && pair->y.state.byte(pair->b.m.main().getA(2)-1)==token(0x1125c));
    }
    for(U value:{0,1,9,10,99,100,10000,999999}) {
        auto in=message();
        put(in.state,script,token(0x111ee),1);
        put(in.state,script+1,token(0x1125c),1);
        put(in.state,0xde6a,value);
        pair->prove(in,stop);
        auto digits=std::to_string(value);
        CHECK(pair->b.m.main().getA(2)==output+digits.size()+1);
        for(U i=0;i<digits.size();++i) CHECK(pair->y.state.byte(output+i)==1+digits[i]-'0');
    }
    CHECK(pair->b.m.executions().transfers.size()==1);
    std::cout<<"Queue, busy flag, five substitutions, control tokens and six-place messages matched\n";
}

inline void panels(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    struct Format {U pc,width;};
    unsigned runs=0;
    for(auto fmt:{Format{0x11364,2},Format{0x1135a,3},Format{0x11350,4},
                  Format{0x113b0,7},Format{0x113a6,8}}) {
        auto check=[&](U value) {
            auto in=screen(fmt.pc);
            in.cpu.a[1]=0xff2000;
            in.cpu.d[0]=value;
            pair->prove(in,stop);
            CHECK(pair->b.m.main().getA(1)==0xff2000+fmt.width);
            const auto digits=std::to_string(value);
            const U pad=fmt.width-U(digits.size());
            for(U i=0;i<fmt.width;++i) {
                U expected=i<pad ? cart.byte(0x1139f) : cart.byte(0x11393)+digits[i-pad]-'0';
                CHECK(pair->y.state.byte(0x2000+i)==expected);
            }
            ++runs;
        };
        check(0);
        for(U n=1,i=0;i<fmt.width;++i,n*=10) {check(n);check(n*10-1);}
    }
    for(bool full:{false,true}) {
        auto in=screen(0x112c4);
        for(U member=0;member<8;++member) {
            put(in.state,0xc025+64*member,full?16:member,1);
            put(in.state,0xc026+64*member,full?16:128+member,1);
        }
        pair->prove(in,stop);
        CHECK(pair->b.m.main().getA(1)==0xffffc900);
    }
    auto in=screen(0x1132a);
    put(in.state,0xde04,2,2);
    in.cpu.d[0]=13;in.cpu.d[1]=14;in.cpu.d[2]=15;
    pair->prove(in,stop);
    CHECK(pair->y.state.word(0xe040)==1 && pair->y.state.word(0xe072)==13 &&
          pair->y.state.word(0xe04a)==14 && pair->y.state.word(0xe04e)==15);
    pair->prove(screen(0x116a4),stop);
    CHECK(pair->b.m.main().getA(2)==0xffff8c00);
    CHECK(pair->b.m.executions().transfers.size()==1);
    std::cout<<runs<<" padded field cases, learned lists, window object and work area matched\n";
}

inline void interrupted_text(const Cartridge& cart) {
    Edges visits;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,visits);
    for(auto pc:{0x11198u,0x111b0u}) {
        auto in=screen(0x110ee);
        in.cpu.sr=0x2500;
        put(in.state,0xcd00,1,2);
        test->start(in,pc==0x11198?0x11194:0x11198);
        test->suffix([&](Lane& lane) {
            auto snap=std::make_unique<Snapshot>();
            lane.checkpoint(*snap);
            snap->state.video.irq=true;
            snap->state.vertical.raise(lane.m.time());
            lane.restore(*snap);
            lane.m.step();
            const auto suspended=lane.m.main().registers();
            CHECK(suspended.pc==pc && lane.m.main().sampled_level()==6);
            lane.m.step();
            CHECK(lane.pc()==vertical_entry && lane.m.state().longword(stack-4)==pc);
            lane.until(vertical_return);
            lane.m.step();
            CHECK(lane.m.main().registers()==suspended);
            lane.until(stop);
            CHECK(lane.m.state().word(0xcd10)==1 && lane.m.main().getISP()==stack+4);
        });
        CHECK(visits.contains({vertical_return,pc}));
    }
    std::cout<<"Interrupt services resumed both message boundaries and completed the script\n";
}
} // namespace frame_tests
