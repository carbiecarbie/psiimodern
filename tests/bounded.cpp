// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/routines.h"
#include "console/cartridge.h"
#include "console/bus.h"
#include "check.h"
#ifdef REFERENCE_CORE
#include "console/processors.h"
#endif
#include <iostream>
#include <memory>
using namespace psii;
namespace {
using U=std::uint32_t;
void print(const Working& w,Time t);
struct Fixture : MainBus {
#ifdef REFERENCE_CORE
    MainCpu* cpu{};
#else
    const Working* current{};
#endif
    void observe() const {
#ifdef REFERENCE_CORE
        print(cpu->boundary(),now);
#else
        print(*current,now);
#endif
    }
    const Cartridge& rom;
    std::array<std::uint8_t,65536> ram{};
    // Scripted port inputs exercise the bus strobes in isolation. Live
    // arbitration, synthesis and the Z80 belong to the console pairs.
    std::array<std::uint8_t,8192> audio{};
    unsigned status{};
    Time now{},pulse{};
    Refresh refresh;
    explicit Fixture(const Cartridge& c):rom(c){}
    Time time() const override {return now;}
    void advance(Time t) override {CHECK(t>=now);now=t;observe();}
    std::uint8_t interrupt_level() const override {return now>=pulse?6:0;}
    void put(U a,U v,unsigned n=2) {
        for(unsigned i=n;i;--i) {ram[(a+i-1)&65535]=v;v>>=8;}
    }
    U get(U a,unsigned n) const {
        U v=0;
        for(unsigned i=0;i<n;++i) v=v*256+(a>=0xe00000?ram[(a+i)&65535]:rom.byte(a+i));
        return v;
    }
    std::uint16_t access(MainCycle c) override {
        observe();
        now+=m68k_cycle*refresh.wait(now/m68k_cycle,c.address);
        if(c.address>=0xa00000 && c.address<0xa04000) {
            auto& byte=audio[c.address&8191];
            CHECK(c.width==1);
            if(c.write) byte=c.value;
            else c.value=byte;
        } else if(c.address==0xa11100 || c.address==0xa11200 || (c.address>=0xa04000 && c.address<=0xa04003) ||
                  c.address==0xc00011) {
            if(!c.write) c.value=status;
        } else if(c.write) {
            CHECK(c.address>=0xe00000);
            put(c.address,c.value,c.width);
        } else c.value=get(c.address,c.width);
        std::cout<<"bus "<<now<<' '<<c.address<<' '<<c.value<<' '<<+c.width<<' '<<+c.function<<' '<<c.write<<'\n';
        return c.value;
    }
};
void print(const Working& w,Time t) {
    std::cout<<"cpu "<<t<<' '<<w.pc<<' '<<w.sr<<' '<<w.opcode<<' '<<w.prefetch
             <<' '<<w.ssp<<' '<<w.usp<<' '<<w.data<<' '<<w.input<<' '<<w.output
             <<' '<<+w.pins<<' '<<+w.sampled<<' '<<+w.fc<<' '<<w.check;
    for(auto v:w.d) std::cout<<' '<<v;
    for(auto v:w.a) std::cout<<' '<<v;
    std::cout<<'\n';
}
// Exercise an individual boundary, including instructions not reached
// on the recordings. Each process starts from the same synthetic inputs.
// A step is not evidence that a whole song reaches this state.
void sound_site(const Cartridge& rom,U pc,unsigned variant,unsigned slot) {
    Fixture b(rom);
    unsigned phase=1+variant*11;
    b.now=phase*m68k_cycle;
    // Sweep the sample edge through the final write of longer steps.
    b.pulse=b.now+(2+2*variant)*m68k_cycle;
    b.status=variant&1?0x81:0;
    b.audio.fill(variant&1?0x80:0);
    constexpr unsigned fills[]{0,0x95,0xff,2,0x81,0x40,0x7f,0x10};
    constexpr unsigned flags[]{0,31,9,6,4,16,8,1};
    // Each register gets a different low byte and a distinct high word.
    // Rotate zero through every DBF counter. Keep indexed words aligned.
    constexpr unsigned data[]{0,0x8e,0xfffe,0x1234,2,0x8004,0x7ffc,0x120};
    b.ram.fill(fills[variant%8]);
    Working w{};
    w.pc=pc;w.ssp=0xfffa00;
    w.sr=0x2600|flags[variant%8];
    w.opcode=rom.word(pc);
    w.prefetch=w.input=w.data=rom.word(pc+2);
    w.fc=6;
    for(unsigned k=0;k<w.a.size();++k) w.a[k]=0xff5000+k*0x400;
    for(unsigned k=0;k<w.d.size();++k)
        w.d[k]=((0xe157u+k)<<16)|data[(variant+k+(variant/8)*3)%8];
    // Counter and cursor offsets index this synthetic track, not a device.
    if(pc==0xba22e || pc==0xba236 || pc==0xba23a || pc==0xba252 || pc==0xba260)
        w.d[0]&=0xffff001e;
    auto site=region(pc);
    CHECK(site);
    if(site->slots) {
        auto& index=w.d[pc==0xba418?0:5];
        index=(index&0xffff0000)|slot*4;
    }
    if(pc==0xb9afe) CHECK(std::uint16_t(w.d[0])!=std::uint16_t(w.d[1]));
    b.put(w.ssp,pc==0xba1fa ? 0xb9eee : 0xff8000,4);
    std::cout<<"sound "<<pc<<' '<<variant<<' '<<slot<<' '<<b.now<<'\n';
#ifdef REFERENCE_CORE
    auto cpu=std::make_unique<MainCpu>(b);
    cpu->initialize(w);
    cpu->setClock(phase);
    b.cpu=cpu.get();
    cpu->execute();
    w=cpu->boundary();
    CHECK(Time(cpu->getClock())*m68k_cycle==b.now);
#else
    b.current=&w;
    const auto before=w.ssp;
    const Step result=execute_routine(site->owner,w,b);
    // A correct PC alone can conceal a wrong exit kind or return slot.
    const auto flow=site->flow;
    const auto kind=flow==Flow::Call?Exit::Call:flow==Flow::Return?Exit::Return:
                    flow==Flow::Tail?Exit::Tail:flow==Flow::Discard?Exit::Discard:Exit::Next;
    CHECK(result.kind==kind);
    CHECK(result.resume==(kind==Exit::Call ? pc+site->size : 0));
    CHECK(kind==Exit::Return ? w.pc==0xff8000 : site->allows(pc,w.pc));
    if(kind==Exit::Call) {
        CHECK(w.ssp==before-4 && b.get(w.ssp,4)==result.resume);
        CHECK(region(result.resume) && region(result.resume)->owner==site->owner);
    } else if(kind==Exit::Return || kind==Exit::Discard) {
        CHECK(w.ssp==before+4);
        if(kind==Exit::Discard) CHECK(pc==0xba1fa && w.d[0]==0xb9eee && w.pc==0xba1fc);
    } else {
        CHECK(w.ssp==before+site->stack_change);
        CHECK(region(w.pc) && (region(w.pc)->owner==site->owner)==(kind!=Exit::Tail));
    }
#endif
    print(w,b.now);
    std::cout<<"edge "<<pc<<' '<<w.pc<<'\n';
}
void sound_sites(const Cartridge& rom,bool upload) {
    for(auto& range:registry) {
        if(upload ? range.owner!=Routine::Upload : (range.entry<0xb9886 && range.entry!=0x5e0a)) continue;
        for(unsigned pc=range.entry;pc<range.end;) {
            auto site=region(pc);
            CHECK(site);
            for(unsigned slot=0;slot<std::max(1u,unsigned(site->slots));++slot)
                for(unsigned variant=0;variant<16;++variant) sound_site(rom,pc,variant,slot);
            pc+=site->size;
        }
    }
}
void run(const Cartridge& rom,U entry,U seed,unsigned phase,U exit=0xff8000) {
    Fixture b(rom);
    b.now=phase*m68k_cycle;
    b.pulse=b.now+phase*3*m68k_cycle;
    Working w{};
    w.pc=entry;w.ssp=0xfffa00;w.sr=0x2715;
    w.opcode=rom.word(entry);
    w.prefetch=w.input=w.data=rom.word(entry+2);
    w.fc=6;w.pins=b.interrupt_level();w.check=w.pins!=0;
    w.d[0]=0x8765abcd;w.d[1]=0x55664433;
    if(entry==0x116ba) {
        b.put(0xcb0a,1);
        b.put(0xe40a,8);b.put(0xe40e,8);
        b.put(0xcb0c,phase==1?255:248);
        b.put(0xc640,phase%5);
        b.put(0xcb06,1);b.put(0xcb08,2);
        b.put(0xc737,seed&1,1);
    }
    if(entry==0xf270 && phase==4) b.put(0xcc94,2);
    if(entry==0xf270 && phase!=4) exit=0xddb0;
    if(entry==0xf308) exit=0xf4be;
    b.put(0xcb30,seed,4);b.put(0xcb34,seed,4);
    b.put(0xc620,400,4);
    b.put(0xc600,phase%4);
    for(unsigned i=0;i<4;++i) {
        b.put(0xc608+2*i,i);
        b.put(0xc002+64*i,(phase==1 || i==1)?0:30);
        b.put(0xc00c+64*i,i==2?9999999:200,4);
    }
    b.put(w.ssp,exit,4);b.put(0xf636,seed,4);
#ifdef REFERENCE_CORE
    auto cpu=std::make_unique<MainCpu>(b);
    cpu->initialize(w);
    cpu->setClock(phase);
    b.cpu=cpu.get();
#else
    b.current=&w;
#endif
    for(unsigned i=0;i<512;++i) {
        auto body=region(w.pc);
        CHECK(body);
        std::cout<<"step "<<entry<<' '<<seed<<' '<<phase<<' '<<w.pc<<'\n';
#ifdef REFERENCE_CORE
        cpu->execute();
        w=cpu->boundary();
        CHECK(Time(cpu->getClock())*m68k_cycle==b.now);
#else
        if(w.pins==w.sampled) w.check=false;
        execute_routine(body->owner,w,b);
#endif
        print(w,b.now);
        if(w.pc==exit) return;
        CHECK(region(w.pc));
    }
    throw std::runtime_error("Declared exit not reached");
}
}
int main(int argc,char** argv) try {
    CHECK(argc==2 || (argc==3 && (std::string_view(argv[2])=="--sound" || std::string_view(argv[2])=="--upload")));
    auto rom=Cartridge::load(argv[1]);
    std::cout<<std::hex;
    if(argc==3) {sound_sites(rom,std::string_view(argv[2])=="--upload");return 0;}
    for(U seed:{0u,1u,0xffffffffu,0x80000000u,0x16317895u,0x12548fe3u,65535u,37u})
        for(unsigned phase:{1u,4u,9u,16u,32u,41u,54u,108u,124u})
            for(U entry:{0x6b98,0x116ba,0xf270,0xf288,0xf308})
                run(rom,entry,seed,phase,phase==4?0xff8804:0xff8000);
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
