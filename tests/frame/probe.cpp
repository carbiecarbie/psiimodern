// SPDX-License-Identifier: GPL-3.0-or-later
#include "fixture.h"
#include <fstream>
#include <set>

namespace frame_tests {
// A fixed sequence of integers, independent of C++ struct padding.
// Retain timing, pipeline, bus, waits and pins at each observation.
void record(std::ostream& out,U pc,U variant,U slot,const Observation& e) {
    auto& s=e.cpu;
    auto& c=e.op;
    const U fields[]{
        pc,variant,slot,U(e.kind),U(e.time),U(e.time>>32),
        s.pc,s.sr,s.opcode,s.prefetch,s.usp,s.ssp,s.data,s.input,s.output,
        s.pins,s.sampled,s.fc,s.check,c.address,c.value,c.width,c.function,c.write,
        U(e.refresh.cart_due),U(e.refresh.cart_due>>32),U(e.refresh.work_due),U(e.refresh.work_due>>32)
    };
    auto write=[&](auto& a){out.write(reinterpret_cast<const char*>(&a),sizeof a);};
    write(fields);write(s.d);write(s.a);
}
bool included(const Region& range,std::string_view lot) {
    const auto owner=range.owner;
    if(auto group=battle_group(range);!group.empty()) return group==lot;
    if(auto group=town_group(range);!group.empty()) return group==lot;
    if(auto group=map_group(range);!group.empty()) return group==lot;
    if(owner==Routine::Field) return field_part(range,lot);
    if(owner==Routine::Layout) {
        if(range.entry<0xffd8) return lot=="layout";
        if(range.entry<0x10618) return lot=="fields";
        return lot=="dialogs";
    }
    if(lot=="window") return owner==Routine::Window;
    if(lot=="text") return owner==Routine::Text;
    if(lot=="boot") return owner==Routine::Boot;
    if(lot=="disk") return owner==Routine::Disk;
    if(lot=="naming") return owner==Routine::Naming;
    if(lot=="selection") return owner==Routine::Selection;
    if(lot=="objects") return owner==Routine::Objects;
    if(lot=="opening") return owner==Routine::TitleObjects || owner==Routine::Title || owner==Routine::Introduction;
    if(lot=="wait") return owner==Routine::Wait;
    if(lot=="copies") return owner==Routine::Copies;
    if(lot=="interrupt") return owner==Routine::Interrupt || owner==Routine::Pause;
    if(lot=="transfers") return owner==Routine::Video && range.entry<0x60ac;
    if(lot=="tiles") return owner==Routine::Video && range.entry>=0x60ac && range.entry<0x61ec;
    if(lot=="fade") return owner==Routine::Video && range.entry>=0x61ec && range.entry<0x63c2;
    if(lot=="palette") return (owner==Routine::Video && range.entry>=0x63c2) || owner==Routine::MapTiles;
    return false;
}
// Keep the live registers, latches, refresh and memory for each
// successor. Stop at the saved return or an original helper.
void continuous(Fixture& b,std::string_view lot,std::ostream& out) {
    b.ram.fill(0);
    b.put(stack,stop,4);
    MainRegisters r{};
    r.ssp=stack;
    r.sr=0x271f;
    U exit=stop;
    if(lot=="lineup") {
        // After the enemy graphics: fill two records of each kind.
        r.pc=0x8f6;r.d[6]=1;r.d[7]=2;
        r.a[1]=0x2409a;r.a[3]=0xa0a;r.a[5]=0xffffe800;r.a[6]=0xffffc200;
    }
    if(lot=="choices") {r.pc=0x18e4;r.a[0]=0xffffe000;}
    if(lot=="fighters") {r.pc=0x2148;r.a[0]=0xffffe000;}
    if(lot=="strikes") {
        // A random target among seven, the first of them alive.
        r.pc=0x2b20;r.a[0]=0xffffe000;
        b.put(0xc600,7,2);b.put(0xc002,1,2);
    }
    if(lot=="enemies") {r.pc=0x3308;r.a[0]=0xffffe000;}
    if(lot=="cast") {r.pc=0x4cfc;r.a[0]=0xffffe000;}
    if(lot=="ending") {r.pc=0x787e;r.a[3]=0x7a5a;}
    if(lot=="combat") {
        // A short tile scan with both kinds of marked byte.
        r.pc=0x88be;r.a[0]=0xff0000;r.d[1]=3;
        b.put(0,0xb5,1);b.put(1,0x5b,1);
    }
    if(lot=="turns") r.pc=0xeada;
    if(lot=="levels") r.pc=0xf4f8;
    if(lot=="room") {
        r.pc=0x8408;
        b.put(0xf762,31,2);
    }
    if(lot=="party_desk") {
        r.pc=0xaee4;
        b.put(0xf760,2,2);b.put(0xde58,2,2);
    }
    if(lot=="treatment") {
        r.pc=0xb666;r.d[1]=5;
        b.put(0xc620,30,4);b.put(0xde6a,30,4);b.put(0xc004,71,2);
    }
    if(lot=="shops") {
        r.pc=0xbd80;r.d[1]=14;
        b.put(0xc620,100000,4);b.put(0xde68,37,1);
    }
    if(lot=="storage") {
        r.pc=0xc136;r.d[1]=13;
        b.put(0xc627,1,1);b.put(0xc628,3,1);b.put(0xde68,3,1);
    }
    if(lot=="travel") {
        r.pc=0xca6e;r.d[1]=5;
        b.put(0xde6a,60,4);b.put(0xc620,60,4);b.put(0xf768,4,1);
    }
    if(lot=="departures") {r.pc=0xcbce;r.d[1]=4;}
    if(lot=="transactions") {
        r.pc=0xd066;
        b.put(0xc600,1,2);b.put(0xc60a,7,2);b.put(0xc1c2,1,2);b.put(0xf636,16,4);
    }
    if(lot=="interaction") {r.pc=0xd7be;b.put(0xde70,1,2);b.put(0xde6e,19,2);b.put(0xc002,2,2);}
    if(lot=="story") {r.pc=0xddd0;r.d[2]=2;b.put(0xc60a,1,2);b.put(0xc600,2,2);}
    if(lot=="contents") {r.pc=0xe7c0;b.put(0xde6f,1,1);b.put(0xc002,3,2);}
    if(lot=="population") r.pc=0xa6e;
    if(lot=="exploration") {
        r.pc=0x7daa;
        b.put(0xf600,20,1);
    }
    if(lot=="triggers") {
        r.pc=0x809c;
        b.put(0xc711,8,1);
        for(U i=0;i<4;++i) b.put(0xc72c+2*i,0x101,2);
    }
    if(lot=="obstacles") {
        r.pc=0x56c2;r.a[0]=0xffffe800;
        b.put(0xe82f,12,1);b.put(0xc71c,1,1);
    }
    if(lot=="actors") {
        r.pc=0x36cc;r.a[0]=0xffffe400;
        b.put(0xe40a,144,2);b.put(0xe40e,128,2);
    }
    if(lot=="movement") {
        r.pc=0x6d9c;r.a[0]=0xffffe400;
        b.put(0xf732,0x9000,2);b.put(0xf72e,0xff8000,4);
        b.put(0xf720,1024,2);b.put(0xf722,2048,2);
        b.put(0xe40a,8,2);b.put(0xe40e,8,2);
    }
    if(lot=="terrain") {
        r.pc=0x8bba;
        b.put(0xf720,1024,2);b.put(0xf722,2048,2);
        b.put(0xf724,0xffff,2);b.put(0xf726,1,2);
        b.put(0xf71e,31,2);b.put(0xf71a,31,2);
    }
    if(lot=="party_graphics") {
        r.pc=0x11808;
        b.put(0xe400,20,2);
        b.put(0xc002,1,2);
    }
    if(lot=="inventory") {
        r.pc=0x99d2;
        b.put(0xde58,1,2);
    }
    if(lot=="techniques") {r.pc=0xa560;r.d[1]=1;}
    if(lot=="equipment") r.pc=0xad3e;
    if(lot=="layout") {
        r.pc=0xf5ac;
        b.put(0xde10,2,2);
        b.put(0xde56,2,2);
        b.put(0xc600,3,2);
    }
    if(lot=="fields") r.pc=0xffd8;
    if(lot=="dialogs") r.pc=0x10fe0;
    if(lot=="window") {
        r.pc=0x937a;
        b.put(0xde00,0xff0000,4);
        b.put(0xde10,1,2);
    }
    if(lot=="text") {
        r.pc=0x110ee;
        b.put(0xcd00,1,2);
        b.put(0xcd02,0x401,2);
    }
    if(lot=="wait") r.pc=0x6b8c;
    if(lot=="copies") {
        r.pc=0x6d5a;
        r.a[0]=0xff1000;r.a[1]=0xff1200;
        for(U i=0;i<128;++i) b.ram[0x1000+i]=B(7*i);
    }
    if(lot=="interrupt") r.pc=0x5c82;
    if(lot=="transfers") {
        r.pc=0x5f04;
        r.a[0]=0xff1000;r.a[4]=0xff1200;
        for(U i=0;i<32;++i) b.ram[0x1001+i]=B(1+i);
        b.ram[0x1021]=0x80;
    }
    if(lot=="tiles") {
        r.pc=0x60ac;r.a[0]=0xff1000;
        b.put(0x1000,0x8001,2);
        // One generated eight-pixel run. Zero selects it repeatedly.
        b.ram[0x1002]=0x83;b.ram[0x1003]=0x71;b.ram[0x1005]=255;
    }
    if(lot=="fade") {
        r.pc=0x6220;
        b.put(0xf628,63,2);
        for(U i=0;i<64;++i) b.put(0xfb80+2*i,0x222*(i%8),2);
    }
    if(lot=="palette") r.pc=0x6ae0;
    if(lot=="boot") {
        r.pc=0x29e;b.ram[0xf600]=12;exit=0x7c14;
    }
    if(lot=="objects") r.pc=0x304;
    if(lot=="opening") {r.pc=0x5966;r.a[0]=0xffffe000;}
    if(lot=="disk") {
        r.pc=0xd610;r.d[5]=2;
        for(U i=0;i<2048;++i) b.ram[0xc000+i]=B(i*13+5);
    }
    if(lot=="naming") {
        r.pc=0x15d6;r.a[0]=0xffffe000;
        b.put(0xde04,1,2);b.put(0xde54,1,2);
        b.ram[0xf603]=4;
    }
    if(lot=="selection") {
        r.pc=0xd13a;
        b.put(0xde58,3,2);b.put(0xde5a,1,2);
    }
    CHECK(r.pc);
    b.begin(r,0);
    for(U i=0;b.w.pc!=exit;++i) {
        CHECK(i<20000);
        const U pc=b.w.pc;
        b.step();
        for(auto& e:b.events) record(out,pc,i,0,e);
    }
    CHECK(b.w.ssp==(exit==stop?stack+4:stack-4));
}

void exercise(const Cartridge& cart,std::string_view lot,std::ostream& log,std::ostream& path) {
#ifdef PSII_ORIGINAL_ONLY
    Fixture b(cart,true);
#else
    Fixture b(cart);
#endif
    continuous(b,lot,path);
    for(auto& span:registry) if(included(span,lot)) {
        U pc=span.entry;
        for(auto length:span.lengths) {
            const auto site=region(pc);
            CHECK(site && site->owner==span.owner);
            for(U slot=0;slot<std::max(1u,U(site->slots));++slot)
                for(U variant=0;variant<16;++variant) {
                    try {
                        prepare_trial(b,pc,variant,slot,(2+2*variant)*m68k_cycle);
                        b.step();
                        for(auto& e:b.events) record(log,pc,variant,slot,e);
                        std::cout<<std::hex<<pc<<' '<<variant<<' '<<slot<<' '<<b.w.pc<<' '<<b.events.size()<<'\n';
                    } catch(...) {
                        std::cerr<<"At $"<<std::hex<<pc<<" variant "<<variant<<" slot "<<slot<<'\n';
                        throw;
                    }
                }
            pc+=2*(length-'0');
        }
    }
}
}
int main(int argc,char** argv) try {
    CHECK(argc==5);
    std::ofstream log(argv[3],std::ios::binary);
    std::ofstream path(argv[4],std::ios::binary);
    CHECK(log && path);
    frame_tests::exercise(psii::Cartridge::load(argv[1]),argv[2],log,path);
    path.close();
    log.close();
    CHECK(log && path && std::cout);
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
