// SPDX-License-Identifier: GPL-3.0-or-later
#include "fixture.h"
#include "interrupt.h"
#include "display.h"
#include "startup.h"
#include "opening.h"
#include "menu.h"
#include "text.h"
#include "crossings.h"
#include "window.h"
#include "layout.h"
#include "field.h"
#include "suspended.h"
#include "map_view.h"
#include "transactions.h"
#include "town_exit.h"
#include "town_events.h"
#include "timed_travel.h"
#include "../music_restore.h"
#include <map>

namespace frame_tests {
using music_tests::Restore;
using music_tests::Input;
using music_tests::Mode;
using music_tests::Lane;
using music_tests::Edges;

inline std::string difference(const Observation& a,const Observation& b) {
#define MEMBER(x) if(a.x!=b.x) return #x
    MEMBER(kind); MEMBER(time);
    MEMBER(cpu.pc); MEMBER(cpu.sr); MEMBER(cpu.opcode); MEMBER(cpu.prefetch);
    MEMBER(cpu.usp); MEMBER(cpu.ssp); MEMBER(cpu.input); MEMBER(cpu.output);
    MEMBER(cpu.data); MEMBER(cpu.sampled); MEMBER(cpu.fc); MEMBER(cpu.check); MEMBER(cpu.pins);
    MEMBER(op.address); MEMBER(op.value); MEMBER(op.width); MEMBER(op.function); MEMBER(op.write);
    MEMBER(refresh.cart_due); MEMBER(refresh.work_due);
    for(U i=0;i<a.cpu.d.size();++i) if(a.cpu.d[i]!=b.cpu.d[i]) return "cpu.d"+std::to_string(i);
    for(U i=0;i<a.cpu.a.size();++i) if(a.cpu.a[i]!=b.cpu.a[i]) return "cpu.a"+std::to_string(i);
#undef MEMBER
    throw std::logic_error("Unclassified observation");
}
inline void compare_bus(const std::vector<Observation>& a,const std::vector<Observation>& b,
                        size_t observations,U pc) {
    if(a==b) return;
    const size_t n=std::mismatch(a.begin(),a.end(),b.begin(),b.end()).first-a.begin();
    verification::Position{1,n<a.size()?a[n].time:b[n].time,observations+n,pc}
        .fail(n==a.size() || n==b.size() ? "missing or extra observation" : difference(a[n],b[n]));
}

struct Pair {
    Fixture original,native;
    unsigned steps{},observations{};
    bool checked{};
    explicit Pair(const Cartridge& cart):original(cart,true),native(cart){}
    static constexpr U resume=0x6218;
    void begin(U pc,W sr,Time at,Time irq=never) {
        MainRegisters r{};
        r.pc=pc;r.ssp=stack;r.sr=sr;
        for(auto bus:{&original,&native}) {
            // A real wait call returns to cartridge space. Prefetching
            // from the synthetic RAM stop would change refresh timing.
            bus->put(stack,resume,4);
            bus->begin(r,at,irq);
        }
    }
    void step() {
        const auto pc=native.w.pc;
        original.step();
        native.step();
        auto& a=original.events;
        auto& b=native.events;
        compare_bus(a,b,observations,pc);
        if(pc==0x11210 && !checked) {
            const auto i=a.size()-1;
            auto damage=[&](auto mutate,std::string field) {
                auto changed=b;
                mutate(changed[i]);
                try {compare_bus(a,changed,observations,pc);}
                catch(const std::runtime_error& e) {
                    const auto expected="frame 1 half tick "+std::to_string(a[i].time)+" event "+
                        std::to_string(observations+i)+" field "+field+" ";
                    CHECK(std::string_view(e.what()).starts_with(expected));
                    return;
                }
                throw std::logic_error("Missing directed bus difference");
            };
            damage([](auto& e){++e.time;},"time");
            damage([](auto& e){e.cpu.sr^=1;},"cpu.sr");
            damage([](auto& e){e.op.value^=1;},"op.value");
            damage([](auto& e){++e.refresh.cart_due;},"refresh.cart_due");
            checked=true;
        }
        ++steps;
        observations+=unsigned(b.size());
    }
    void poll(B value) {
        original.ram[0xf62a]=native.ram[0xf62a]=value;
        const bool read=native.w.pc==0x6b90;
        step();
        unsigned reads=0;
        for(const auto& e:native.events) if(e.kind==Observation::Bus) {
            CHECK(!e.op.write);
            if(e.op.address==0xfff62a) {
                CHECK(e.op.width==1 && e.op.value==value);
                ++reads;
            }
        }
        CHECK(reads==unsigned(read));
    }
};

void interrupt_sweep(const Cartridge& cart,Routine group=Routine::None,std::string_view lot={}) {
    // Separate the arrival time from the data and flags. For every
    // variant longer than the ordinary probe's last pulse, move an
    // interrupt by one half tick from entry through retirement.
    auto pair=std::make_unique<Pair>(cart);
    const bool window=group==Routine::Window;
    const bool panels=group==Routine::Layout;
    const bool town=group==Routine::Town || group==Routine::Room;
    const bool battle=battle_lot(lot);
    unsigned starts=0,swept_sites=0,variants=0,pulses=0;
    Time longest=0;
    for(const auto& span:registry) {
        // A battle lot can span several owners. Its name selects the spans.
        if(battle ? battle_group(span)!=lot : !battle_group(span).empty()) continue;
        if(!battle) {
            if(auto map=map_group(span);(!map.empty() || group==Routine::Boot) && map!=lot) continue;
            if(group!=Routine::None ? span.owner!=group :
               span.owner<Routine::Wait || span.owner>Routine::Selection) continue;
        }
        if(town && town_group(span)!=lot) continue;
        if(group==Routine::Field && !field_part(span,lot)) continue;
        if(panels && !layout_part(span,lot)) continue;
        U pc=span.entry;
        for(char length:span.lengths) {
            ++starts;
            bool covered=false;
            const auto slots=std::max(1u,U(region(pc)->slots));
            for(U slot=0;slot<slots;++slot) for(U v=0;v<16;++v) {
                auto run=[&](Time pulse) {
                    prepare_trial(pair->original,pc,v,slot,pulse);
                    prepare_trial(pair->native,pc,v,slot,pulse);
                    const Time start=pair->original.now;
                    pair->step();
                    return pair->original.now-start;
                };
                const Time duration=run(never);
                longest=std::max(longest,duration);
                // No isolated window variant exceeds 32 clocks. Sweep
                // the entire population, including each short strobe.
                if(!town && !battle && !window && lot!="layout" && duration<=32*m68k_cycle) continue;
                ++variants;
                covered=true;
                bool sampled=false,deferred=false;
                for(Time t=0;t<=duration+1;++t) {
                    CHECK(run(t)==duration);
                    if(pair->native.w.sampled==6) sampled=true;
                    else deferred=true;
                    ++pulses;
                }
                CHECK(sampled && deferred);
            }
            swept_sites+=covered;
            pc+=2*(length-'0');
        }
    }
    if(group==Routine::Text) CHECK(pair->checked);
    auto match=[&](U sites,U swept,U cases,U times,U clocks) {
        CHECK(starts==sites && swept_sites==swept && variants==cases && pulses==times &&
              longest==clocks*m68k_cycle);
    };
    if(lot=="lineup") match(171,171,2736,443882,80);
    else if(lot=="choices") match(181,181,2976,588478,48);
    else if(lot=="fighters") match(818,818,14176,2548604,48);
    else if(lot=="strikes") match(404,404,6576,1229234,122);
    else if(lot=="enemies") match(686,686,11312,2121490,50);
    else if(lot=="cast") match(514,514,8704,1866626,27);
    else if(lot=="ending") match(277,277,4432,803700,30);
    else if(lot=="combat") match(260,260,4160,788050,48);
    else if(lot=="turns") match(552,552,9104,1551838,33);
    else if(lot=="levels") match(204,204,3312,565140,70);
    else if(lot=="room") match(119,119,1904,359422,30);
    else if(lot=="party_desk") match(503,503,8784,1683414,50);
    else if(lot=="treatment") match(277,277,4704,928256,78);
    else if(lot=="shops") match(405,405,7056,1379000,27);
    else if(lot=="storage") match(308,308,5408,1064988,25);
    else if(lot=="travel") match(425,425,7344,1460454,30);
    else if(lot=="departures") match(264,264,4496,863370,52);
    else if(lot=="transactions") match(85,85,1360,233272,29);
    else if(lot=="interaction") match(399,399,7456,1431824,142);
    else if(lot=="story") match(487,487,7792,1419028,29);
    else if(lot=="contents") match(295,295,4752,832816,24);
    else if(lot=="population") match(120,0,0,0,24);
    else if(lot=="actors") match(1297,1,2,928,33);
    else if(lot=="obstacles") match(185,0,0,0,27);
    else if(lot=="movement") match(373,1,16,11540,70);
    else if(lot=="exploration") match(121,0,0,0,25);
    else if(lot=="triggers") match(287,0,0,0,30);
    else if(lot=="terrain") match(639,7,82,67210,80);
    else if(lot=="party_graphics") match(72,0,0,0,23);
    else if(lot=="inventory") CHECK(starts==732 && swept_sites==1 && variants==12 && pulses==21206);
    else if(lot=="techniques") CHECK(starts==471 && swept_sites==4 && variants==8 && pulses==3712);
    else if(lot=="equipment") CHECK(starts==359 && swept_sites==1 && variants==16 && pulses==11288);
    else if(lot=="layout") CHECK(starts==796 && swept_sites==796 && variants==14592 &&
                             pulses==2551718 && longest==25*m68k_cycle);
    else if(lot=="fields") CHECK(starts==504 && swept_sites==2 && variants==32 && pulses==20784);
    else if(lot=="dialogs") CHECK(starts==852 && swept_sites==7 && variants==56 && pulses==34888);
    else if(window) CHECK(starts==513 && swept_sites==513 && variants==8208 && pulses==1245028 &&
                     longest==28*m68k_cycle);
    else if(group==Routine::Text) CHECK(starts==267 && swept_sites==5 && variants==24 && pulses==14104);
    else CHECK(starts==2641 && swept_sites==19 && variants==268 && pulses==389862);
    std::cout<<swept_sites<<(town || battle || window || lot=="layout" ? " sites, " : " long sites, ")<<variants<<" variants, "<<pulses<<" half-tick interrupt arrivals matched\n";
}

void wait_sweep(const Cartridge& cart) {
    auto pair=std::make_unique<Pair>(cart);
    const auto& w=pair->native.w;
    constexpr U phases=128*133;
    U early=0,late=0;
    struct Case {U pc;W status;B value;};
    for(const auto test:{Case{0x6b8c,0x271f,0},Case{0x6b90,0x2500,0},Case{0x6b90,0x2500,128},
                         Case{0x6b94,0x2500,0},Case{0x6b94,0x2504,0},Case{0x6b96,0x2500,0}}) {
        std::map<Time,Time> alignments;
        for(U n=0;n<phases;++n) {
            const Time at=(phases+n)*m68k_cycle;
            pair->begin(test.pc,test.status,at);
            pair->poll(test.value);
            alignments.emplace(pair->native.now-at,at);
        }
        // Slide the interrupt over one example of each different duration.
        for(auto [duration,at]:alignments) {
            bool hit=false,miss=false;
            for(Time t=0;t<=duration+1;++t) {
                pair->begin(test.pc,test.status,at,at+t);
                pair->poll(test.value);
                CHECK(pair->native.now==at+duration);
                if(w.sampled==6) {hit=true;++early;} else {miss=true;++late;}
            }
            CHECK(hit && miss);
        }
    }
    CHECK(early==6081 && late==1195);
    U calls=0;
    auto run=[&](B value,U spins) {
        pair->begin(0x6b8c,W(0x2700|(calls&31)),((calls*29)%65536)*m68k_cycle);
        pair->poll(0);
        CHECK(w.sr==0x2500);
        for(U n=0;n<=spins;++n) {
            const auto flag=n<spins?value:B(0);
            CHECK(w.pc==0x6b90);
            pair->poll(flag);
            CHECK(w.pc==0x6b94 && bool(w.sr&4)==!flag);
            pair->poll(flag);
        }
        CHECK(w.pc==0x6b96);
        pair->poll(0);
        CHECK(w.pc==Pair::resume && w.ssp==stack+4);
        ++calls;
    };
    run(0,0);
    for(U value=1;value<=255;++value) for(U spins:{1,2,9,31}) run(B(value),spins);
    for(U spins:{127,128,133,4096,16384}) run(255,spins);
    CHECK(calls==1026 && pair->steps==177190);
    std::cout<<"Wait: "<<phases<<" alignments per case, "<<early<<" sampled and "<<late
             <<" deferred, "<<calls<<" calls, "<<pair->observations<<" observations\n";
}

// Let the real control path sample a pending request before the read
// and before the branch. Repeat both suffixes from a live checkpoint.
void pending_wait(const Cartridge& cart) {
    for(bool before_branch:{false,true}) for(bool another:{false,true}) {
        Edges edges;
        auto test=std::make_unique<Restore>(cart,Mode::Standard,edges);
        Input in(0x6b8c);
        in.cpu.sr=0x271f;
        in.state.ram[0xf62a]=0x20;
        auto& v=in.state.video;
        v.reg[1]=0x74;v.reg[15]=2;v.irq=true;
        // In the default phase a second assertion occurs during the
        // first sound update. Also test a single pending interrupt.
        if(!another) v.row=v.line=225;
        music_tests::put(in.state,0xfff610,0x8134,2);
        in.state.vertical.visible=before_branch?17*m68k_cycle:0;
        test->start(in,0x6b8c);
        test->suffix([&](Lane& lane) {
            lane.m.step();
            CHECK(lane.pc()==0x6b90 && lane.m.main().getSR()==0x2500);
            if(before_branch) lane.m.step();
            auto state=lane.m.main().registers();
            CHECK(lane.pc()==(before_branch?0x6b94:0x6b90) && lane.m.main().sampled_level()==6);
            for(unsigned i=0;i<=unsigned(another);++i) {
                lane.m.step();
                CHECK(lane.pc()==0x5a90 && lane.m.main().getISP()==stack-6);
                CHECK(lane.m.state().word(stack-6)==state.sr && lane.m.state().longword(stack-4)==state.pc);
                lane.until(0x5b1a);
                lane.m.step();
                CHECK(lane.m.main().registers()==state && !lane.m.state().byte(0xf62a));
            }
            if(before_branch) {
                lane.m.step();
                CHECK(lane.pc()==0x6b90);
            }
            lane.until(stop);
            CHECK(lane.m.main().getISP()==stack+4);
        });
        CHECK(edges.contains({0x5b1a,before_branch?0x6b94u:0x6b90u}));
    }
    std::cout<<"Wait interrupt, return, condition codes and restore matched\n";
}
void copy_cases(const Cartridge& cart) {
    Edges edges;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,edges);
    U count=0;
    // Exercise even the shortest suffix, copies in both overlap
    // directions, exact aliasing and the full 128-byte limits.
    for(bool fill:{false,true}) for(unsigned n=0;n<=32;++n)
        for(int delta:{-4,0,2,4,128}) {
            if(fill && delta!=128) continue;
            constexpr U source=0xff2100;
            const U dest=source+delta;
            Input in((fill?0x6d58:0x6d9a)-2*n);
            in.cpu.d[1]=0x5afe8c11;
            in.cpu.a[0]=source;
            in.cpu.a[1]=dest;
            for(unsigned i=0;i<512;++i) in.state.ram[0x2000+i]=B(i*13+1);
            auto expected=in.state.ram;
            for(unsigned i=0;i<n*4;i+=4) {
                const U pos=(source&65535)+i;
                U v=in.cpu.d[1];
                if(!fill) {
                    v=0;
                    for(unsigned j=0;j<4;++j) v=v*256+expected[pos+j];
                }
                for(unsigned j=0;j<4;++j) expected[(dest&65535)+i+j]=B(v>>(24-8*j));
            }
            test->start(in,in.cpu.pc);
            test->suffix([&](Lane& x) {
                x.until(stop);
                CHECK(x.m.main().getA(0)==source+(fill?0:n*4) && x.m.main().getA(1)==dest+n*4);
                CHECK(x.m.state().ram==expected);
            });
            ++count;
        }
    CHECK(count==198);
    for(bool fill:{false,true}) for(U word:{0,15,30,31}) {
        Input in(fill?0x6d18:0x6d5a);
        in.cpu.sr=0x2504;
        in.cpu.a[0]=0xff2000;in.cpu.a[1]=0xff2200;
        in.cpu.d[1]=0x33cc8040;
        for(U i=0;i<128;++i) in.state.ram[0x2000+i]=B(i+1);
        test->start(in,in.cpu.pc+2*word);
        test->suffix([&](Lane& lane) {
            auto before=std::make_unique<Snapshot>();
            lane.checkpoint(*before);
            before->state.video.reg[1]|=32;
            before->state.video.irq=true;
            before->state.vertical.raise(lane.m.time());
            lane.restore(*before);
            lane.m.step();
            auto state=lane.m.main().registers();
            CHECK(state.pc==in.cpu.pc+2*(word+1));
            lane.m.step();
            CHECK(lane.pc()==0x5a90);
            lane.until(0x5b1a);
            lane.m.step();
            CHECK(lane.m.main().registers()==state);
            lane.until(stop);
            for(U i=0;i<32;++i)
                CHECK(lane.m.state().longword(0x2200+i*4)==
                      (fill?in.cpu.d[1]:in.state.longword(0x2000+i*4)));
        });
    }
    std::cout<<count<<" copy and fill lengths and overlaps, 8 interrupted transfers and restores matched\n";
}
void verify(const Cartridge& cart,std::string_view group) {
    for(const auto& span:registry) if(!group.empty() && group==battle_group(span)) {
        interrupt_sweep(cart,Routine::None,group);
        return;
    }
    for(const auto& span:registry) if(!group.empty() && group==town_group(span)) {
        interrupt_sweep(cart,span.owner,group);
        if(group=="transactions") transaction_cases(cart);
        if(group=="treatment") treatment_cases(cart);
        if(group=="shops") shop_cases(cart);
        if(group=="travel") {fares_and_lessons(cart);timed_travel(cart);}
        if(group=="interaction") {talk_button(cart);leader_return(cart);}
        if(group=="story") {story_cases(cart);story_transitions(cart);}
        if(group=="contents") {chest_cases(cart);shared_chests(cart);dialogue_cases(cart);}
        if(group=="party_desk") {desk_choices(cart);desk_restarts(cart);}
        if(group=="room") {town_choices(cart);suspended_town(cart);}
        return;
    }
    for(const auto& span:registry) if(!group.empty() && group==map_group(span)) {
        interrupt_sweep(cart,span.owner,group);
        if(group=="population") map_population(cart);
        if(group=="party_graphics") map_graphics(cart);
        if(group=="actors") {
            map_choices(cart);
            map_walk(cart);
            optional_walking(cart);
            map_vehicle(cart);
            map_people(cart);
        }
        if(group=="obstacles") {paused_object(cart);map_barriers(cart);}
        if(group=="movement") {map_contact(cart);map_transitions(cart);}
        if(group=="terrain") {
            camera_edges(cart);
            view_strips(cart);
            terrain_changes(cart);
            area_load(cart);
        }
        if(group=="triggers") {
            delayed_pair(cart);
            scripted_motion(cart);
            map_encounters(cart);
        }
        if(group=="exploration") {
            map_exits(cart);
            paused_exit(cart);
            map_joins(cart);
            defeat_screen(cart);
        }
        return;
    }
    if(group=="inventory" || group=="techniques" || group=="equipment") {
        panel_and_field_sites(cart,group);
        interrupt_sweep(cart,Routine::Field,group);
        field_cases(cart,group);
    }
    else if(group=="layout" || group=="fields" || group=="dialogs") {
        panel_and_field_sites(cart,group);
        if(group=="layout") {
            panel_slots(cart);
            invalid_panels(cart);
            suspended_selections(cart);
        }
        if(group=="fields") panel_paths(cart);
        if(group=="dialogs") panel_sequence(cart);
        interrupt_sweep(cart,Routine::Layout,group);
    }
    else if(group=="window") {
        window_sites(cart);
        window_callers(cart);
        window_preemption(cart);
        latch_lengths(cart);
        window_layers(cart);
        window_script(cart);
        window_limits(cart);
        converted_tails(cart);
        interrupt_sweep(cart,Routine::Window);
    }
    else if(group=="text") {
        interrupt_sweep(cart,Routine::Text);
        text_sites(cart);
        messages(cart);
        panels(cart);
        interrupted_text(cart);
        crossings(cart);
    }
    else if(group=="wait") {wait_sweep(cart);pending_wait(cart);}
    else if(group=="copies") copy_cases(cart);
    else if(group=="interrupt") {
        static_assert(Progress::capacity==22);
        interrupt_sweep(cart);
        controller(cart);
        missed_pulse(cart);
        service_cases(cart);
        reject_irq_changes(cart);
    }
    else if(group=="display") {
        streams(cart);
        drain(cart);
        tile_rows(cart);
        color_steps(cart);
        display_boundary(cart);
    }
    else if(group=="startup") {
        reject_aliases(cart);
        power(cart);
        choices(cart);
        buckets(cart);
        dma_reset(cart);
        register_reset(cart);
    }
    else if(group=="opening") {
        effects(cart);
        party_records(cart);
    }
    else if(group=="menu") {
        keyboard(cart);
        menu_decisions(cart);
        mirrors(cart);
        publication(cart);
    }
    else throw std::logic_error("Unknown frame test");
}
}
int main(int argc,char** argv) try {
    CHECK(argc==4);
    for(auto i:{2,3}) frame_tests::verify(psii::Cartridge::load(argv[i]),argv[1]);
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
