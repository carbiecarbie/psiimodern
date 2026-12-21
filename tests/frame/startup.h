// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "display.h"

namespace frame_tests {
inline void reject_stack(const Cartridge& cart,const Snapshot& good) {
    const bool root=good.progress.depth==1;
    // A converted routine reached by a tail keeps the caller's slot.
    const bool tail=!root && good.progress.stack[good.progress.depth-1].kind==FrameKind::Converted;
    const auto startup="Invalid startup continuation",helper="Invalid helper origin";
    const std::string_view why[]{"Bad call depth","Truncated continuation stack",
        root?startup:tail?"Invalid suspended transfer":"Invalid continuation owner",
        root?startup:tail?"Stale routine tail":helper,
        root?startup:"Changed stacked return","Broken routine continuation",
        root?startup:tail?"Stale routine tail":helper,"Truncated continuation stack"};
    for(U n=0;n<8;++n) {
        auto changed=std::make_unique<Snapshot>(good);
        auto& p=changed->progress;
        auto& f=p.top();
        switch(n) {
        case 0: p.depth=Progress::capacity+1;break;
        case 1: --p.depth;break;
        case 2:
            if(root) f.caller=0xb660;
            else f.kind=tail?FrameKind::Helper:FrameKind::Converted;
            break;
        case 3: f.tail=0x326;break;
        case 4: f.target^=2;break;
        case 5: f.sp-=2;break;
        case 6: f.entry+=2;break;
        case 7: p.stack.back()=f;break;
        }
        // Capacity and trailing records are checked before the seal.
        if(n>=2 && n<=6) reject_checkpoint(cart,*changed,stale_call);
        Original::match_frames(*changed);
        reject_checkpoint(cart,*changed,why[n]);
    }
    if(!root) {
        // Each is a real, but unrelated, caller. Preserve the correct
        // stacked resume PC and require the caller's guard to fire.
        // Every mapped caller is converted, so no original one is left.
        for(U caller:{0x2a8,0x822}) {
            auto changed=std::make_unique<Snapshot>(good);
            changed->progress.top().caller=caller;
            Original::match_frames(*changed);
            reject_checkpoint(cart,*changed,"Stale converted call");
        }
    }
}

inline void power(const Cartridge& cart) {
    Edges seen;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,seen);
    const U end=cart.pointer(0x1a4);
    CHECK(end==0xbffff);
    W sum=0;
    for(U p=0x200;p<=end;p+=2) sum+=cart.word(p);
    CHECK(cart.word(0x18e)==sum);
    for(auto l:{&test->reference,&test->converted,&test->player}) {
        CHECK(l->pc()==0x206 && l->m.state().ports.read(0)==0xa0);
        l->until(0x242);
        if(l->detailed) CHECK(!l->trace.reached(0x212) && l->trace.reached(0x232));
        CHECK(l->m.main().getA(0)==0x200 && l->m.main().getD(0)==end);
        l->recording=false;
        l->until(0x250,1300000);
        CHECK(l->m.main().getA(0)==end+1 && W(l->m.main().getD(1))==sum);
    }
    test->capture();
    CHECK(test->plain.progress.depth==1 && test->plain.progress.stack[0].kind==FrameKind::Root);
    reject_stack(cart,test->changed);
    test->suffix([&](Lane& l) {
        l.until(0x27a);
        CHECK(!l.trace.reached(0x2e6) && l.m.state().byte(0xfff8)==0x80);
        CHECK(l.m.state().longword(0xfffc)==cart.pointer(0x274));
    });
    std::cout<<"Cold reset, $A0 version, full checksum, 60 Hz marker and top of RAM matched\n";
}

inline void reject_aliases(const Cartridge& cart) {
    // A 24-bit bus access could fetch the same word through an
    // unsupported 32-bit PC. It must never bypass an owner or gate.
    for(U address:{0x206,0x6b8c,0x6b8e,0x5a90,0xb660,0xb9886}) {
        auto lane=std::make_unique<Lane>(cart);
        lane->start(screen(0x6b8c));
        auto snap=std::make_unique<Snapshot>();
        lane->checkpoint(*snap);
        auto reg=lane->m.main().registers();
        reg.pc=address|0xff000000u;
        reg.opcode=cart.word(address);
        reg.prefetch=cart.word(address+2);
        lane->source.initialize(reg);
        CHECK(lane->source.getPC()==reg.pc);
        Original::replace_main(*snap,lane->source);
        reject_checkpoint(cart,*snap,"Invalid cartridge code address");
    }
    std::cout<<"Rejected six aliased PCs before instruction dispatch\n";
}

inline void reject_input(const Cartridge& cart,const Input& in,U pc) {
    auto test=std::make_unique<Lane>(cart);
    test->start(in);
    test->until(pc);
    Original::awaiting_publication(test->m,Image{});
    bool stopped=false;
    try {test->m.step();}catch(const std::runtime_error&) {stopped=true;}
    CHECK(stopped && test->m.failed() && !test->saved && test->discarded==1);
}

inline void choices(const Cartridge& cart) {
    Edges seen;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,seen);
    for(U n=0;n<7;++n) {
        auto in=screen(0x29e);
        in.state.ram[0xf600]=B(0xe3+4*n);
        test->start(in,0x2a8);
        test->suffix([&](Lane& l) {
            l.m.step();
            CHECK(l.pc()==0x2ae + n*8 && l.m.state().longword(stack-4)==0x2ac);
            l.m.step();
            CHECK(l.pc()==cart.pointer(0x2b0+n*8) && l.m.main().getISP()==stack-4);
        });
    }
    std::set<U> targets;
    for(U n=1;n<=69;++n) {
        auto in=screen(0x318);
        in.cpu.a[0]=0xffe000;
        put(in.state,0xe000,n,2);
        test->start(in,0x326);
        const U slot=0x67e + 4*n;
        const U target=slot+2+std::int16_t(cart.word(slot+2));
        targets.insert(target);
        test->suffix([&](Lane& l) {
            l.m.step();
            CHECK(l.pc()==slot && l.m.state().longword(stack-4)==0x32a);
            l.m.step();
            CHECK(l.pc()==target && l.m.main().getISP()==stack-4);
        });
    }
    CHECK(targets.size()==64);
    // This behavior can skip its state call. Its common return is
    // farther from the entry than the shorter wrappers on either side.
    auto skip=screen(0x318);
    skip.cpu.a[0]=0xffffe000;
    put(skip.state,0xe000,44,2);
    skip.state.ram[0xe003]=1;
    test->start(skip,0x50be);
    test->capture();
    CHECK(test->changed.progress.top().kind==FrameKind::Converted &&
          test->changed.progress.top().owner==Routine::Cast &&
          test->changed.progress.top().tail==0x72e);
    reject_stack(cart,test->changed);
    test->suffix([](Lane& l) {
        l.m.step();
        CHECK(l.pc()==0x32a && l.m.main().getISP()==stack);
        l.until(stop);
    });
    auto bad=screen(0x29e);
    bad.state.ram[0xf600]=28;
    reject_input(cart,bad,0x2a8);
    for(U code:{70,0x4001,0xffff}) {
        auto in=screen(0x318);
        in.cpu.a[0]=0xffe000;
        put(in.state,0xe000,code,2);
        reject_input(cart,in,0x324);
    }
    for(U p:{0x326,0x5af4,0x6136}) {
        auto in=screen(p);
        in.cpu.a[1]=0x67e;
        in.cpu.d[0]=2;
        in.cpu.a[3]=0x6170;
        reject_input(cart,in,p);
    }
    std::cout<<"Seven modes, 69 selectors, 64 behaviors, seven rejected destinations, "
                 "18 damaged startup or helper stacks and the long wrapper return matched\n";
}

inline void buckets(const Cartridge& cart) {
    Edges seen;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,seen);
    for(U pieces:{1,2}) {
        auto in=screen(0x304);
        in.cpu.ssp=0xfffe00;
        put(in.state,in.cpu.ssp,stop);
        for(U n=0;n<64;++n) {
            U addr=0xe000+64*n;
            put(in.state,addr,9,2); // An immediate return, leaving sorting to the scheduler.
            in.state.ram[addr+2]=0x30;
            put(in.state,addr+4,0xff1000);
            put(in.state,addr+8,n*3,2);
            put(in.state,addr+10,176+n,2);
            put(in.state,addr+14,168+n,2);
        }
        put(in.state,0x1000,2,2);
        in.state.ram[0x1002]=pieces;
        for(U i=0;i<pieces;++i) {
            in.state.ram[0x1003+5*i]=B(255-i);
            in.state.ram[0x1004+5*i]=5;
            put(in.state,0x1005+5*i,i+1,2);
            in.state.ram[0x1007+5*i]=B(i+2);
        }
        test->start(in,0x6a2);
        test->suffix([](Lane& l) {
            l.until(stop);
            auto& s=l.m.state();
            for(U n=0;n<64;++n) {
                U list=0xf000+16*(n/7);
                CHECK(s.word(list+2+2*(n%7))==0xe000+64*n);
                CHECK(s.word(list)==(n<63?14:2));
            }
        });
        in.state.ram=test->plain.state.ram;
        in.cpu.pc=0x4ca;
        test->start(in,0x526);
        test->suffix([&](Lane& l) {
            l.until(stop);
            auto& s=l.m.state();
            U count=std::min(80u,64*pieces);
            CHECK(s.byte(0xf62c)==count && s.byte(0xf618)==80-count);
            for(U i=0;i<count;++i) {
                U n=i/pieces,j=i%pieces,at=0xf800+i*8;
                CHECK(s.word(at)==167+n-j && s.byte(at+2)==5 && s.byte(at+3)==i+1);
                CHECK(s.word(at+4)==n*3+j+1 && s.word(at+6)==178+n+j);
            }
            CHECK(!s.longword(0xf800+8*count));
            for(U i=0;i<64;++i) CHECK(!s.word(0xf000+16*i));
        });
    }
    std::cout<<"64 occupied records, seven-pointer spill, stable piece order and sprite cap matched\n";
}

inline void dma_reset(const Cartridge& cart) {
    Edges seen;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,seen);
    auto in=screen(0x5c14,220);
    for(U i=0;i<64;++i) put(in.state,0xfb00+i*2,0x222*i,2);
    test->start(in,0x5c3c);
    test->capture();
    auto& l=test->reference;
    Time start=l.m.time(),grant=0,release=0;
    l.trace={};
    l.m.step();
    for(auto& e:l.trace.events) if(e.kind==verification::Event::VideoBus) {
        if(e.a==VideoEvent::BusGrant) grant=e.at;
        if(e.a==VideoEvent::BusFree) release=e.at;
    }
    CHECK(start<grant && grant<release);
    const auto work=test->original.state.ram;
    for(Time at:{grant+m68k_cycle,grant+40*m68k_cycle,
                 start+((release-start)/m68k_cycle-2)*m68k_cycle}) {
        CHECK(at>grant && at<release && (at-start)%m68k_cycle==0);
        test->rewind();
        for(auto s:{&test->original,&test->changed,&test->plain}) s->state.reset_at=at;
        test->rewind();
        test->suffix([&](Lane& lane) {
            lane.m.step();
            CHECK(lane.pc()==0x206 && !lane.m.continuation().depth);
            CHECK(!lane.m.state().video.granted && lane.m.state().video.length()==0);
            CHECK(lane.m.state().resets==1 && lane.m.state().ram==work);
            lane.m.step();
            if(!lane.original) CHECK(lane.m.continuation().depth==1 &&
                lane.m.continuation().stack[0].kind==FrameKind::Root);
        });
        test->start(in,0x5c3c);
        test->capture();
    }
    std::cout<<"Three resets during a granted DMA preserved RAM, transfer timing and fresh entry\n";
}

inline void register_reset(const Cartridge& cart) {
    // Put the display latch in the hold, after the post-increments
    // or loop decrement but before the reset reads the vectors.
    Edges seen;
    for(auto mode:{Mode::Standard,Mode::Worker}) for(bool copy:{false,true}) {
        auto test=std::make_unique<Restore>(cart,mode,seen);
        auto in=screen(copy?0x6d5a:0x288,223);
        in.state.video.slot=128;
        in.cpu.a[0]=0xff2000;
        in.cpu.a[1]=0xff2100;
        in.cpu.d[6]=3;
        put(in.state,0x2000,0xabcddcba);
        // Use the warm path. The next startup still performs its
        // low RAM clear, display setup and sound upload.
        in.state.ports.direction[2]=64;
        put(in.state,0xfffc,cart.pointer(0x274));
        in.state.ram[0xfff8]=0x80;
        auto& ref=test->reference;
        ref.start(in);
        ref.m.step();
        const auto duration=ref.m.time();
        CHECK(duration>m68k_cycle && !ref.frames);
        in.state.reset_at=duration-m68k_cycle;
        test->start(in,in.cpu.pc);
        test->suffix([&](Lane& lane) {
            lane.m.step();
            CHECK(lane.pc()==0x206 && !lane.m.continuation().depth);
            CHECK(lane.trace.boundaries.size()==1);
            auto& held=lane.trace.boundaries.front();
            CHECK(lane.trace.pictures.front().clock.now>in.state.reset_at);
            CHECK(held.a[0]==in.cpu.a[0]+4*copy && held.d[6]==2+unsigned(copy));
            const auto reset=lane.m.main().registers();
            CHECK(reset.a[0]==0 && reset.a[1]==0 && reset.d[6]==0 && reset.sr==0x2700);
        });
        CHECK(test->plain.state.resets==1 && test->plain.state.longword(0x2100)==(copy?0xabcddcbau:0u));
        // Checkpoint comparison includes the serialized CPU and all
        // RAM. Omit the long initialization trace between checkpoints.
        for(auto lane:{&test->reference,&test->converted,&test->player}) {
            lane->recording=false;
            lane->until(0x27a,16);
            lane->until(0x5a90,500000);
            lane->recording=true;
        }
        test->capture();
        test->suffix([](Lane& lane){
            const auto resume=lane.m.state().longword(lane.m.main().getISP()+2);
            lane.until(0x5b1a);
            lane.m.step();
            CHECK(lane.pc()==resume);
        });
    }
    std::cout<<"Last-cycle copy and loop resets matched through first interrupt on both schedulers\n";
}
} // namespace frame_tests
