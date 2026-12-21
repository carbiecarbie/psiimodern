// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "crossings.h"

namespace frame_tests {
// These are instruction probes with synthetic register values. The
// complete window cases below use the actual video ports and callers.
inline void window_sites(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    Fixture source(cart);
    U sites=0,outcomes=0,returns=0,calls=0,tails=0;
    for(auto& span:registry) if(span.owner==Routine::Window) {
        U pc=span.entry;
        for(auto length:span.lengths) {
            const auto site=region(pc);
            ++sites;
            std::set<U> dests;
            const bool branch=site->flow==Flow::Branch;
            for(U v=0;v<16 && dests.size()<1+unsigned(branch);++v) {
                prepare_trial(source,pc,v,0,never);
                Input in(pc);
                in.cpu=source.w;
                in.state.ram=source.ram;
                if(site->stack_change>0) in.cpu.ssp-=4;
                if(pc==0x9546) {
                    in.caller=0x5ba0;
                    put(in.state,stack,0x5ba4);
                    put(in.state,stack+4,stop);
                }
                pair->start(in);
                if(site->stack_change>0) {
                    // Enter after a local push. The real return is
                    // above the row word pair that is about to be read.
                    pair->b.checkpoint(pair->y);
                    auto& f=pair->y.progress.top();
                    f.sp=stack;f.target=stop;
                    Original::match_frames(pair->y);
                    pair->b.restore(pair->y);
                }
                pair->a.m.step();
                pair->b.m.step();
                pair->check();
                const auto dest=pair->b.pc();
                CHECK(site->flow==Flow::Return ? dest==stop : site->allows(pc,dest));
                if(site->flow==Flow::Tail) CHECK(dest==0x6d38 && pair->y.progress.top().tail==pc);
                dests.insert(dest);
            }
            if(branch) {
                CHECK(dests.contains(pc+site->size) && dests.contains(site->target));
                outcomes+=2;
            }
            calls+=site->flow==Flow::Call;
            returns+=site->flow==Flow::Return;
            tails+=site->flow==Flow::Tail;
            pc+=2*(length-'0');
        }
    }
    CHECK(sites==513 && outcomes==112 && returns==21 && tails==1 && calls==38);
    CHECK(pair->visits.size()==569);
    const auto& counts=pair->b.m.executions();
    CHECK(counts.transfers.size()==1 && counts.transfers.at(stop)==returns);
    CHECK(counts.edges.at({0x9546,0x6d38})==1);
    std::cout<<sites<<" window sites, "<<outcomes<<" branch outcomes, "<<calls
             <<" calls, one tail, "<<returns<<" forced test stops, zero internal fallback\n";
}

inline void damaged_window(const Cartridge& cart,const Snapshot& good) {
    for(U i=0;i<8;++i) {
        auto bad=std::make_unique<Snapshot>(good);
        auto& f=bad->progress.top();
        CHECK(f.tail==0x9546 && f.owner==Routine::Copies);
        auto why="Stale routine tail";
        switch(i) {
        case 0: f.tail=0x9544;break;
        case 1: f.tail|=0x1000000;break;
        case 2: f.owner=Routine::Window;why="Invalid continuation owner";break;
        case 3: f.caller|=0x1000000;why="Unregistered caller";break;
        case 4: f.caller=f.caller==0x5ba0 ? 0x5baa : 0x5ba0;why="Stale converted call";break;
        case 5: f.sp-=4;why="Broken routine continuation";break;
        case 6: f.target+=2;why="Changed stacked return";break;
        case 7:
            // Keep the physical word consistent so the independent
            // inherited-return check must reject this value.
            f.target=0x86ac;put(bad->state,f.sp,f.target);
            why="Wrong inherited return";
            break;
        }
        reject_checkpoint(cart,*bad,stale_call);
        Original::match_frames(*bad);
        reject_checkpoint(cart,*bad,why);
    }
}

inline void window_callers(const Cartridge& cart) {
    Edges seen;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,seen);
    struct Route {U request,call;};
    for(auto [request,call]:{Route{16,0x5ba0},Route{20,0x5baa},Route{24,0x5c0a},Route{0,0x86a6}}) {
        auto in=request ? pending(0x6b8c,request) : screen(call);
        in.cpu.ssp=0xfffe00;
        put(in.state,in.cpu.ssp,stop);
        put(in.state,0xde04,1,2);
        put(in.state,0xde10,0x8001,2);
        put(in.state,0xdf0a,4,2);
        for(U i=0;i<64;++i) in.state.ram[0xe000+i]=B(i+1);
        test->start(in,call);
        const U before=test->reference.m.main().getISP();
        const U resume=call+4;
        test->suffix([&](Lane& l) {
            CHECK((l.m.main().getSR()&0x700)==(request?0x600:0x700));
            l.m.step();
            CHECK(l.pc()==0x937a && l.m.main().getISP()==before-4);
            l.until(0x9546);
            const auto depth=l.m.continuation().depth;
            const auto totals=l.m.executions();
            l.m.step();
            CHECK(l.pc()==0x6d38 && l.m.main().getISP()==before-4);
            CHECK(l.m.state().longword(before-4)==resume);
            if(l.original) return;
            auto p=l.m.continuation();
            auto& f=p.top();
            CHECK(p.depth==depth && f.kind==FrameKind::Converted && f.owner==Routine::Copies);
            CHECK(f.entry==0x937a && f.tail==0x9546 && f.caller==call &&
                  f.sp==before-4 && f.target==resume);
            auto& after=l.m.executions();
            CHECK(after.exits[unsigned(Routine::Window)]==totals.exits[unsigned(Routine::Window)]+1);
            CHECK(after.entries[unsigned(Routine::Copies)]==totals.entries[unsigned(Routine::Copies)]+1);
            CHECK(after.transfers==totals.transfers);
        });
        damaged_window(cart,test->changed);
        test->suffix([&](Lane& l) {
            l.until(resume);
            CHECK(l.m.main().getISP()==before);
            for(U i=0;i<64;++i) CHECK(!l.m.state().byte(0xe000+i));
            if(request) l.until(stop,60000);
        });
        CHECK(seen.contains({call,0x937a}) && seen.contains({0x6d58,resume}));
    }
    std::cout<<"Three real interrupt callers and the foreground close preserved four slots, "
             <<"64 checkpoint faults rejected before save publication\n";
}

inline void window_preemption(const Cartridge& cart) {
    Edges visits;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,visits);
    for(bool lowered:{false,true}) {
        auto in=screen(0x86a6);
        in.cpu.ssp=0xfffe00;
        if(lowered) in.cpu.sr=0x2500; // deliberately weaken the original mask
        put(in.state,0xde10,1,2);
        put(in.state,0xde40,2,2);
        put(in.state,0xdf00,cart.word(0x13768),2);
        put(in.state,0xdf06,cart.pointer(0x1376a));
        put(in.state,0xdf0a,cart.byte(0x1376e),2);
        put(in.state,0xdf0c,cart.byte(0x1376f),2);
        test->start(in,0x97c6);
        test->capture();
        for(auto snap:{&test->original,&test->changed,&test->plain}) {
            snap->state.video.irq=true;
            snap->state.vertical.raise(snap->state.clock.now);
            snap->state.ram[0xf62a]=20;
        }
        test->rewind();
        test->suffix([&](Lane& l) {
            l.m.step();
            CHECK(l.m.main().getISP()==0xfffe00-12);
            if(lowered) {
                l.until(vertical_entry,4);
                const auto saved=l.m.state().longword(l.m.main().getISP()+2);
                l.until(0x5baa);
                l.m.step();
                CHECK(l.pc()==0x937a && (l.m.main().getSR()&0x700)==0x600);
                if(!l.original) {
                    auto& p=l.m.continuation();
                    U windows=0;
                    for(U i=0;i<p.depth;++i) windows+=p.stack[i].owner==Routine::Window;
                    CHECK(windows==3);
                }
                l.until(vertical_return,60000);
                l.m.step();
                CHECK(l.pc()==saved);
            }
            l.until(0x86aa);
            CHECK(l.m.main().getISP()==0xfffe00 && l.m.state().word(0xde40)==(lowered?0:1));
            CHECK(l.m.state().byte(0xf62a)==(lowered?0:20));
            CHECK(l.m.main().sampled_level()==(lowered?0:6));
        });
        CHECK(test->converted.trace.reached(0x5baa)==lowered);
    }
    std::cout<<"Foreground update held level six pending. Forced lower mask allowed a nested window update\n";
}

// Start the next real wait at the previous return. Only the directed
// caller, stack slot and specified requests are supplied. Each lane
// retains its own RAM, video, sound, clocks and pending events.
struct WindowFrames {
    Edges seen;
    Restore lanes;
    U frames{};
    bool continuing{};
    explicit WindowFrames(const Cartridge& cart):lanes(cart,Mode::Standard,seen) {}
    static Input background() {
        auto in=screen(0x6b8c,220);
        in.cpu.ssp=0xfffe00;
        put(in.state,in.cpu.ssp,stop);
        put(in.state,0xde00,0xff0000);
        put(in.state,0xf72c,0x8500,2);
        auto& v=in.state.video;
        v.reg[2]=0x30;v.reg[4]=7;v.reg[13]=0x2f;v.reg[16]=1;
        // Synthetic patterns and palette make each changed position
        // visible even on a console that has not run the opening.
        for(U i=0;i<0x600;++i) for(U j=0;j<32;++j)
            v.ram[32*i+j]=B((i%15+1)*17);
        for(U i=0;i<64;++i) put(in.state,0xfb00+2*i,(i%8)*0x222,2);
        for(U i=0;i<2048;++i) {
            v.ram[0xc000+2*i]=0;
            v.ram[0xc001+2*i]=B(1+i%15);
        }
        return in;
    }
    template<class Prepare> void next(Prepare prepare) {
        for(auto l:{&lanes.reference,&lanes.converted,&lanes.player}) {
            auto in=background();
            if(frames || continuing) in.state=l->m.state();
            prepare(in.state);
            in.state.ram[0xf62a]=20;
            l->start(in);
        }
        lanes.suffix([&](Lane& l) {
            l.until(stop,60000);
            CHECK(l.frames==frames+1 && l.trace.pictures.size()==1);
            if(l.detailed) CHECK(l.trace.reached(0x5baa) && l.trace.reached(0x937a));
        });
        ++frames;
    }
    void next() {next([](ConsoleState&){});}
    auto& state() {return lanes.changed.state;}
    auto& trace() {return lanes.converted.trace;}
    U port(U pc,bool write) {
        U n=0;
        for(auto& e:trace().events) if(e.kind==verification::Event::Main && e.pc==pc &&
                  e.a==0xc00000 && bool(e.d&256)==write) {
            CHECK(e.c==2);
            ++n;
        }
        return n;
    }
};

// Mutate one captured update at a time. Anchor failures to the first
// affected event, including the sample and the picture boundary.
template<class Film> void window_faults(Film& film,U pc=0x97d2) {
    using namespace verification;
    const auto& trace=film.trace();
    const auto& clean=trace.events;
    auto find=[&](auto predicate) {
        const auto it=std::find_if(clean.begin(),clean.end(),predicate);
        CHECK(it!=clean.end());
        return size_t(it-clean.begin());
    };
    const auto pad=find([](auto e){return e.kind==Event::Pad;});
    const auto sample=find([](auto e){return e.kind==Event::Sample;});
    const auto write=find([&](auto e){return e.kind==Event::Main && e.pc==pc && (e.d&256);});
    CHECK(trace.latches.size()==1 && trace.latches[0].frame==film.frames &&
          trace.latches[0].event==pad && trace.latches[0].time==clean[pad].at);
    trace.compare(trace);
    auto reject=[&](auto check,size_t index,std::string field) {
        auto expected="frame "+std::to_string(film.frames+(index>pad))+" half tick "+std::to_string(clean[index].at)+
                      " event "+std::to_string(index)+" field "+field;
        try {check();} catch(const std::runtime_error& e) {
            if(!std::string_view(e.what()).starts_with(expected))
                throw std::logic_error("Expected "+expected+", got "+e.what());
            return;
        }
        throw std::logic_error("Missed window mutation");
    };
    auto event=[&](size_t i,auto change,const char* field) {
        auto changed=trace;
        change(changed.events,i);
        reject([&]{trace.compare(changed);},i,field);
    };
    CHECK(pad+1<clean.size() && clean[pad+1].kind!=Event::Pad);
    event(pad,[](auto& v,size_t i){v.erase(v.begin()+i);},"kind");
    event(pad,[](auto& v,size_t i){std::swap(v[i],v[i+1]);},"kind");
    event(write,[](auto& v,size_t i){++v[i].at;},"time");
    event(write,[](auto& v,size_t i){v[i].b^=1;},"b");
    event(sample,[](auto& v,size_t i){v[i].a^=1;},"a");
    event(pad,[](auto& v,size_t i){++v[i].at;},"time");
    auto picture=[&](auto change,const char* field) {
        auto altered=trace;
        change(altered.pictures.at(0));
        reject([&]{trace.compare(altered);},pad,std::string("music frame ")+field);
    };
    picture([](auto& s){s.sound.pins.request=!s.sound.pins.request;},"sound.pins.request");
    picture([](auto& s){s.video.ram[0xc082]^=1;},"video.ram");
    picture([](auto& s){s.video.image[320*8+8]^=1;},"video.image");
    picture([](auto& s){s.ram[0xde41]^=1;},"ram");
    if(pc==0x7d6e) {
        for(U index:{0xc003,0xc007,0xc01f,0xc023,0xc027,0xc028,0xde58,0xde5a,0xde68})
            picture([&](auto& s){s.ram[index]^=1;},"ram");
        std::cout<<"Nine field cost, inventory, equipment and phase faults localized\n";
    }
    if(pc==0x11080) {
        for(U index:{0xde10,0xde50,0xde54,0xde56,0xde58,0xcd00,0xcd12,0xf602,0xf603})
            picture([&](auto& s){s.ram[index]^=1;},"ram");
        std::cout<<"Nine additional layout, cursor, message and pad faults localized\n";
    }
    std::cout<<"Ten first-error window controls matched frame, event, half tick and field\n";
}

inline void latch_lengths(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    auto in=screen(0x6b90,223);
    in.state.video.slot=164;
    pair->start(in);
    pair->a.m.step();
    pair->b.m.step();
    pair->check();
    const auto& clean=pair->a.trace;
    CHECK(clean.latches.size()==1 && clean.latches[0].event==4 && clean.latches[0].time==32);
    const auto& end=clean.steps.back();
    auto mismatch=[&](auto edit,bool reference,bool extra,const std::string& field) {
        auto bad=clean;
        edit(bad);
        const auto prefix=extra ? "frame 2 half tick "+std::to_string(end.at)+" event "+
                                  std::to_string(clean.events.size()) :
                                  "frame 1 half tick 32 event 4";
        try {
            if(reference) bad.compare(clean);
            else clean.compare(bad);
        } catch(const std::runtime_error& e) {
            CHECK(std::string_view(e.what()).starts_with(prefix+" field "+field));
            return;
        }
        throw std::logic_error("Accepted trace change");
    };
    for(bool ref:{false,true}) {
        const std::string side=ref?"reference ":"comparison ";
        auto lengths=[&](auto member,std::string field) {
            mismatch([&](auto& t){(t.*member).clear();},ref,false,side+"missing "+field);
            mismatch([&](auto& t){auto& v=t.*member;v.push_back(v.front());},ref,true,side+"extra "+field);
        };
        using music_tests::Trace;
        lengths(&Trace::pictures,"picture");
        lengths(&Trace::boundaries,"boundary");
        lengths(&Trace::latches,"position");
        mismatch([](auto& t){++t.latches[0].event;},ref,false,side+"position event");
        mismatch([](auto& t){++t.latches[0].time;},ref,false,side+"position time");
        mismatch([](auto& t){++t.latches[0].frame;},ref,false,side+"position frame");
        mismatch([](auto& t){t.latches[0].pc+=2;},ref,false,side+"position PC");
        mismatch([](auto& t){t.pictures[0].ram[0xde41]^=1;},ref,false,"music frame ram");
        mismatch([](auto& t){t.boundaries[0].sr^=1;},ref,false,"completed instruction PC $6b90 state.sr");
    }
    clean.compare(pair->b.trace);
    // The controller latch and the next event can share a clock value.
    // At that instant the picture comes after the pad and before the
    // following event, even if that later event also differs.
    auto same=clean;
    const auto pad=clean.latches[0].event;
    CHECK(pad+1<same.events.size());
    same.events[pad+1].at=same.events[pad].at;
    auto changed=same;
    changed.events[pad+1].b^=1;
    auto first=[&](std::string_view why) {
        try {same.compare(changed);}
        catch(const std::runtime_error& e) {
            CHECK(std::string_view(e.what()).starts_with(why));
            return;
        }
        throw std::logic_error("Missed equal-time change");
    };
    first("frame 2 half tick 32 event 5 field b ");
    changed.pictures[0].ram[0xde41]^=1;
    first("frame 1 half tick 32 event 4 field music frame ram ");
    std::cout<<"Both sides rejected 12 length and 12 position, RAM or status changes\n";
}

inline void window_layers(const Cartridge& cart) {
    auto film=std::make_unique<WindowFrames>(cart);
    auto& f=*film;
    auto& s=f.state();
    // Delay the same request on each axis separately.
    f.next([](ConsoleState& m) {put(m,0xde10,1,2);put(m,0xf71c,1,2);});
    CHECK(!s.word(0xde40) && s.word(0xde10)==1 && !f.port(0x99c2,false));
    f.next([](ConsoleState& m) {put(m,0xf71c,0,2);put(m,0xf71e,15,2);});
    CHECK(!s.word(0xde40) && s.word(0xde10)==1 && !f.port(0x99c2,false));
    const auto plain=s.video.ram;
    const auto original_picture=s.video.image;
    auto plane=[&] {return std::vector<B>(s.video.ram.begin()+0xc000,s.video.ram.begin()+0xd000);};
    const auto original=plane();
    f.next([](ConsoleState& m) {put(m,0xf71e,16,2);});
    CHECK(s.word(0xde40)==4 && f.port(0x99c2,false)==99 && s.longword(0xde00)==0xff00c6);
    for(U row=0;row<11;++row) for(U col=0;col<9;++col) {
        U pos=0xc082+row*128+col*2;
        CHECK(s.word(2*(row*9+col))==256*plain[pos]+plain[pos+1]);
    }
    for(U remaining=4;remaining;--remaining) {
        f.next();
        CHECK(s.word(0xde40)==remaining-1);
        CHECK(f.port(0x9814,true)==9*(9-2*remaining));
    }
    CHECK(s.word(0xde04)==1 && !s.word(0xde10));
    window_faults(f);
    f.next();
    const auto first=plane();
    const auto first_picture=s.video.image;
    CHECK(first!=original);
    // The second panel covers part of the first. Queue a close while
    // opening. It must wait for the last strip and restore the first.
    f.next([](ConsoleState& m) {put(m,0xde10,2,2);});
    CHECK(f.port(0x99c2,false)==88 && s.word(0xde40)==3);
    f.next([](ConsoleState& m) {put(m,0xde12,0x8001,2);});
    CHECK(s.word(0xde40)==2 && s.word(0xde10)==2);
    f.next();f.next();
    CHECK(s.word(0xde04)==2 && s.word(0xde10)==0x8001 && plane()!=first);
    f.next();
    CHECK(s.word(0xde04)==1 && s.word(0xde40)==4 && s.video.image!=first_picture);
    for(U remaining=4;remaining;--remaining) {
        f.next();
        CHECK(s.word(0xde40)==remaining-1);
    }
    CHECK(!s.word(0xde10) && plane()==first && s.longword(0xde00)==0xff00c6);
    f.next();
    CHECK(s.video.image==first_picture);
    f.next([](ConsoleState& m){put(m,0xde10,0x8001,2);});
    CHECK(!s.word(0xde04) && s.word(0xde40)==5);
    for(U n=0;n<5;++n) f.next();
    CHECK(!s.word(0xde10) && plane()==original && s.longword(0xde00)==0xff0000);
    f.next();
    CHECK(s.video.image!=first_picture && s.video.image==original_picture);
    std::cout<<f.frames<<" display latches, two alignment delays, 187 captured words, "
             <<"overlap and queued close restored both backgrounds\n";
}

inline void window_script(const Cartridge& cart) {
    auto film=std::make_unique<WindowFrames>(cart);
    auto& f=*film;
    // Use each console's own output from the converted reader and
    // the matching unmodified processor. No text literals in the test.
    auto in=WindowFrames::background();
    in.state.video.row=in.state.video.line=192;
    in.cpu.pc=0x110ee;
    put(in.state,0xcd00,1,2);
    put(in.state,0xcd16,0x4082,2);
    put(in.state,0xcd18,0x4082,2);
    for(auto l:{&f.lanes.reference,&f.lanes.converted,&f.lanes.player}) l->start(in);
    f.lanes.suffix([](Lane& l){l.until(stop);});
    auto& s=f.state();
    CHECK(s.word(0xcd10)==1 && s.longword(0xcd12)==0xffffcd40);
    CHECK(!s.video.frames);
    f.continuing=true;
    // Reuse the peripheral state on the first display call as well.
    for(U i=0;i<3;++i) {
        U glyph=s.byte(0xcd40+i);
        f.next();
        CHECK(s.longword(0xcd12)==0xffffcd41+i && f.port(0x9634,true)==1 && f.port(0x9646,true)==1);
        CHECK(s.video.ram[0xc083+2*i]==cart.byte(0x12bc8+2*glyph));
        CHECK(s.video.ram[0xc103+2*i]==cart.byte(0x12bc9+2*glyph));
    }
    // Supply a delayed break, a clear and a terminator in RAM.
    f.next([&](ConsoleState& m){
        put(m,0xcd12,0xff2100);
        put(m,0xcd1e,1,2);
        put(m,0xcd1c,2,2);
        put(m,0x2100,cart.byte(0x11235),1);
        put(m,0x2101,cart.byte(0x1124b),1);
        put(m,0x2102,cart.byte(0x1125f),1);
    });
    CHECK(s.longword(0xcd12)==0xff2100 && !s.word(0xcd1e));
    f.next();
    CHECK(s.longword(0xcd12)==0xff2101 && s.word(0xcd1e)==3 && s.word(0xcd1a)==1);
    f.next();
    CHECK(s.longword(0xcd12)==0xff2102 && f.port(0x96d4,true)==96 && !s.word(0xcd1a));
    f.next([](ConsoleState& m) {put(m,0xcd20,1,2);});
    CHECK(!s.word(0xcd20) && s.word(0xcd10) && s.longword(0xcd12)==0xff2102);
    f.next([&](ConsoleState& m) {
        put(m,0xcd12,0xff2200);put(m,0xcd20,1,2);
        for(U i=0;i<3;++i) put(m,0x2200+i,m.byte(0xcd40+i),1);
        put(m,0x2203,cart.byte(0x1125f),1);
    });
    CHECK(f.port(0x9634,true)==3 && !s.word(0xcd20) && s.longword(0xcd12)==0xff2203);
    std::cout<<"Reader to renderer: three single glyphs, delayed break, clear, terminator and burst matched\n";
}

// Every tail now lands in converted code, so no helper takes over a
// caller's slot. The field exit at $7DF2 and the leader test at $DDA6
// hand theirs on to converted routines and have their own cases.
inline void converted_tails(const Cartridge& cart) {
    Edges seen;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,seen);
    U total=0,inherited=0,battle=0;
    for(auto& span:registry) {
        U address=span.entry;
        for(char count:span.lengths) {
            const U pc=address;
            address+=2*(count-'0');
            auto site=region(pc);
            if(site->flow!=Flow::Tail && site->flow!=Flow::ConditionalTail) continue;
            CHECK(region(site->target) && cart.word(pc)!=0);
            inherited+=inherited_exit(pc);
            ++total;
            // The mode and object tables used to hand these slots to
            // original battle and scene code. Step each on the console.
            // The field exit at $7DF2 has its own cases.
            if((site->owner!=Routine::Boot && site->owner!=Routine::Objects) || inherited_exit(pc)) continue;
            const auto to=region(site->target)->owner;
            if(to<Routine::Lineup || to>Routine::Turns) continue;
            CHECK(site->flow==Flow::Tail);
            auto in=screen(pc);
            if(site->owner==Routine::Boot) {
                in.cpu.pc=0x29e;
                in.state.ram[0xf600]=B((pc-0x2ae)/2);
            } else {
                in.cpu.pc=0x318;
                in.cpu.a[0]=0xffffe000;
                put(in.state,0xe000,(pc-0x67e)/4,2);
            }
            test->start(in,pc);
            test->suffix([&](Lane& l) {
                const auto before=l.m.main().getISP();
                const auto prior=l.m.executions();
                l.m.step();
                CHECK(l.pc()==site->target && l.m.main().getISP()==before);
                if(l.original) return;
                auto p=l.m.continuation();
                auto& f=p.top();
                CHECK(f.kind==FrameKind::Converted && f.owner==to && f.sp==before &&
                      f.tail==pc && f.helper()==site->target && region(f.entry)->owner==site->owner);
                CHECK(l.m.executions().transfers==prior.transfers);
            });
            test->rewind();
            test->capture();
            auto bad=std::make_unique<Snapshot>(test->changed);
            bad->progress.top().tail=0x9546; // a real tail, but to a converted fill
            Original::match_frames(*bad);
            reject_checkpoint(cart,*bad,"Stale routine tail");
            ++battle;
        }
    }
    CHECK(total==219 && inherited==2 && battle==34);
    std::cout<<total<<" tails, two inherited exits among them, all land in converted code. "
             <<battle<<" former tails to original battle code restored, wrong origins rejected\n";
}

inline void window_limits(const Cartridge& cart) {
    auto film=std::make_unique<WindowFrames>(cart);
    auto& f=*film;
    auto& s=f.state();
    // The full-width flag captures first and draws on the next call.
    f.next([](ConsoleState& m) {
        put(m,0xde04,15,2);put(m,0xde00,0xff4000);
        put(m,0xde10,0x201,2);
    });
    CHECK(s.word(0xde04)==15 && s.word(0xde40)==1 && s.word(0xde44)==8);
    CHECK(s.longword(0xde00)==0xff40c6 && f.port(0x99c2,false)==99 && !f.port(0x9814,true));
    f.next();
    CHECK(!s.word(0xde04) && !s.word(0xde40) && s.longword(0xde00)==0xff0000);
    CHECK(f.port(0x9814,true)==63 && !s.word(0xde10));
    f.next([](ConsoleState& m){put(m,0xde10,0x8001,2);});
    CHECK(!s.word(0xde04) && !s.word(0xde10) && !s.word(0xde40));

    // Supply a replacement close directly while a strip is pending,
    // separately from the queued close in the overlapping-window case.
    f.next([](ConsoleState& m){put(m,0xde10,1,2);});
    CHECK(s.word(0xde40)==4);
    f.next([](ConsoleState& m){put(m,0xde10,0x8001,2);});
    CHECK(f.trace().reached(0x954c) && !f.trace().reached(0x94ee) && s.word(0xde40)==3);
    for(U i=0;i<3;++i) f.next();
    CHECK(!s.word(0xde40) && !s.word(0xde10) && s.longword(0xde00)==0xff0000);

    // Cancel with a saved row on the real supervisor stack, just
    // before a data write. The next strip is still pending in RAM.
    auto in=WindowFrames::background();
    put(in.state,0xde10,1,2);
    in.state.ram[0xf62a]=20;
    f.lanes.start(in,0x97d2);
    f.lanes.capture();
    const auto& top=f.lanes.changed.progress.top();
    CHECK(top.owner==Routine::Window && top.next_sp+4==top.sp && s.word(0xde40)==5);
    reset_side(f.lanes);
    CHECK(s.word(0xde40)==5 && f.lanes.changed.progress.depth==1 && s.resets==1);
    CHECK(f.lanes.changed.progress.top().kind==FrameKind::Root);
    f.lanes.suffix([](Lane& l){l.until(stop,60000);});
    CHECK(s.word(0xde40)==4);
    std::cout<<"Full-width delay, index wrap, empty close, replacement close and pending strip reset matched\n";
}
} // namespace frame_tests
