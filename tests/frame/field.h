// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "layout.h"

namespace frame_tests {
inline void field_selectors(const Cartridge& cart) {
    Edges seen;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,seen);
    std::set<U> handlers;
    U slots=0;
    for(auto t:field_tables) for(U i=0;i<t.count;++i) {
        const U raw=t.first+i;
        auto in=screen(t.read);
        put(in.state,stack,0x7d8a);
        put(in.state,t.address,raw,t.pc==0x9b36 || t.pc==0xa624 ? 1 : 2);
        if(t.phase()) {
            // Enter through the main panel selector to keep D1 live.
            U panel=0;
            for(auto entry:field_tables) {
                if(entry.pc==t.pc) break;
                panel+=entry.phase();
            }
            put(in.state,0xde80,panel,2);
        } else if(t.pc==0x9a2a) in.cpu.d[1]=1;
        // Zero bypasses the item table in play. Supply it just before
        // scaling to exercise the physical first slot separately.
        if(t.pc==0x9b36) in.cpu.pc=i ? 0x9b00 : 0x9b30;
        if(t.pc==0xa624) in.cpu.pc=0xa612;
        test->start(in,t.pc);
        U slot=t.pc+4+4*i;
        U dest=slot+2+std::int16_t(cart.word(slot+2));
        test->suffix([&](Lane& l) {
            CHECK(W(l.m.main().getD(t.phase()))==4*(i+t.phase()));
            const auto before=l.m.executions();
            l.m.step();
            CHECK(l.pc()==slot && l.m.main().getISP()==stack);
            l.m.step();
            CHECK(l.pc()==dest && l.m.state().longword(stack)==0x7d8a && l.m.main().getISP()==stack);
            CHECK(l.m.executions().entries==before.entries && l.m.executions().exits==before.exits);
            if(slot==0xa3dc) {
                CHECK(dest==0xa3e4);
                l.m.step();
                CHECK(l.pc()==0x110c0 && l.m.main().getISP()==stack);
            }
        });
        handlers.insert(dest);
        ++slots;
    }
    CHECK(slots==68 && handlers.size()==62 && seen.contains({0xa3e0,0xa3e8}));
    CHECK(test->converted.m.executions().transfers.empty());
    // Use the actual record flags. Some non-table keys have their own
    // handlers. The two escaping keys are tested as failures below.
    for(U key:{0,23,108,124,125}) {
        auto in=screen(0x9b00);
        put(in.state,0xde68,key,1);
        const U dest=key==108?0xa200:key==124?0xa250:key==125?0xa25e:0x9b96;
        test->start(in,dest);
        CHECK(!test->converted.trace.reached(0x9b36));
    }
    std::cout<<slots<<" menu slots, 62 handlers, discard tail and five item bypasses matched\n";
}

inline void field_contact(const Cartridge& cart) {
    Edges seen;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,seen);
    for(bool contact:{false,true}) {
        auto in=screen(0x9bfe);
        put(in.state,0xe42a,3,2);
        for(U record:{0xe400,0xe800}) {
            put(in.state,record+30,256,2);
            put(in.state,record+32,256,2);
        }
        put(in.state,0xe800,contact,2);
        put(in.state,0xe802,128,1);
        put(in.state,0xe82c,1,2);
        test->start(in,0x71d0);
        test->suffix([&](Lane& l){
            if(!l.original) {
                auto p=l.m.continuation();
                CHECK(p.top().owner==Routine::Movement && p.top().entry==0x71d0 &&
                      p.top().caller==0x9c0c && p.top().target==0x9c10);
            }
            l.until(0x9c10);
            CHECK(l.m.main().getD(4)==(contact?U(-2):0));
            l.until(stop);
        });
    }
    CHECK(seen.contains({0x7222,0x9c10}) && seen.contains({0x7276,0x9c10}));
    std::cout<<"Both converted contact returns restored through the field caller\n";
}

inline void reject_field(const Cartridge& cart) {
    U faults=0,isolated=0;
    auto reject=[&](const Input& in,std::string_view why) {
        auto lane=std::make_unique<Lane>(cart);
        lane->start(in);
        Original::awaiting_publication(lane->m,Image{});
        const auto before=lane->m.executions();
        try {lane->m.step();}
        catch(const std::runtime_error& e) {
            if(!std::string_view(e.what()).starts_with(why)) throw;
            CHECK(!lane->saved && lane->discarded==1 && lane->m.failed());
            CHECK(lane->trace.steps.empty() && !lane->m.time() && lane->m.executions()==before);
            CHECK(lane->m.state().ram==in.state.ram);
            ++faults;
            return;
        }
        throw std::logic_error("Accepted invalid menu input");
    };
    Fixture bus(cart);
    U panel=0;
    for(auto t:field_tables) {
        const U n=t.count+t.phase();
        auto invalid=[&](U pc,U value,bool wrong_base=false) {
            auto in=screen(pc);
            in.cpu.d[t.phase()]=value;
            if(t.pc==0x9a2a) in.cpu.d[1]=1;
            if(!wrong_base) reject(in,"Invalid saved field index");
            bus.begin(in.cpu,0);
            if(wrong_base) bus.w.prefetch^=4;
            const auto before=bus.w;
            try {execute_routine(Routine::Field,bus.w,bus);}
            catch(const std::logic_error& e) {
                CHECK(std::string_view(e.what())=="Invalid field index");
                CHECK(before==bus.w && !bus.now && bus.events.empty());
                ++isolated;
                return;
            }
            throw std::logic_error("Accepted invalid isolated menu offset");
        };
        invalid(t.pc-6,n);
        invalid(t.pc-6,16384+t.phase());
        if(t.phase()) invalid(t.pc-6,0);
        for(U pc:{t.pc-4,t.pc}) {
            invalid(pc,n*4);
            invalid(pc,4*t.phase()+2);
            invalid(pc,1024+4*t.phase());
            if(t.phase()) invalid(pc,0);
        }
        invalid(t.pc,t.phase()*4,true);
        auto in=screen(t.read);
        if(t.phase()) {
            put(in.state,0xde80,panel++,2);
            put(in.state,0xde58,n,2);
            reject(in,"Invalid field phase");
        } else if(t.pc==0x9b36) {
            for(U key:{126,127}) for(U pc:{0x9ac4,0x9b02}) {
                in.cpu.pc=pc;
                put(in.state,t.address,key,1);
                reject(in,"Invalid field item");
            }
        } else if(t.pc==0xa624) {
            for(U pc:{0xa5d4,0xa5f8,0xa614}) {
                in.cpu.pc=pc;
                put(in.state,t.address,52,1);
                reject(in,"Invalid field technique");
            }
        } else {
            put(in.state,t.address,n,2);
            reject(in,t.pc==0x9a2a?"Invalid field choice":"Invalid field action");
        }
    }
    CHECK(panel==5 && isolated==123 && faults==128);
    for(U pc:{0x99ee,0x9a24,0x9a26,0x9a2a,0x9a2e}) {
        auto in=screen(pc);
        in.cpu.sr=0x2700;
        in.cpu.d[1]=5;
        reject(in,"Invalid pending field phase");
    }
    for(U pc:{0x9ac8,0x9b00,0x9b06,0x9b12,0x9b2c}) {
        auto in=screen(pc);
        if(pc<0x9b06) put(in.state,0xde68,127,1);
        else in.cpu.d[0]=127;
        reject(in,"Invalid field item");
    }
    for(U pc:{0xa5d8,0xa5fc,0xa602,0xa612,0xa618,0xa61c}) {
        auto in=screen(pc);
        in.cpu.sr=0x2700;
        if(pc==0xa5fc || pc==0xa618 || pc==0xa61c) in.cpu.d[0]=pc==0xa61c?13:52;
        else put(in.state,0xde66,52,1);
        reject(in,"Invalid field technique");
    }
    CHECK(faults==144);
    std::cout<<faults<<" invalid field inputs rejected before publication, "<<isolated
             <<" rejected before isolated bus, register or clock changes\n";
}

// The field loop supplies the physical call. Between decisions
// we supply the result of the preceding panel, without advancing its
// display animation. Each console retains its own party, costs and clock.
struct FieldRun {
    Edges seen;
    Restore lanes;
    explicit FieldRun(const Cartridge& cart):lanes(cart,Mode::Standard,seen) {}
    static Input menu(U choice,U phase,U sub=0) {
        auto in=WindowFrames::background();
        in.cpu.pc=0x7d86;
        in.caller=0x2a8;
        in.cpu.ssp=0xfffdfc;
        put(in.state,in.cpu.ssp,0x2ac);
        in.state.ports.direction={64,64,64};
        in.state.ram[0xf600]=12;
        put(in.state,0xc600,1,2);
        put(in.state,0xc60a,1,2);
        put(in.state,0xde80,choice,2);
        put(in.state,0xde58,phase,2);
        put(in.state,0xde5a,sub,2);
        put(in.state,0xde62,1,2);
        for(U p:{0xc000,0xc040}) {
            put(in.state,p+2,12,2);
            put(in.state,p+4,50,2);
            put(in.state,p+6,30,2);
        }
        return in;
    }
    auto& state() {return lanes.changed.state;}
    auto& trace() {return lanes.converted.trace;}
    void run(const Input& in) {
        lanes.start(in,0x99d2);
        lanes.suffix([](Lane& l){l.until(0x7d8a);});
    }
    void next(U button=0) {
        for(auto l:{&lanes.reference,&lanes.converted,&lanes.player}) {
            auto in=menu(0,0);
            in.state=l->m.state();
            put(in.state,0xde10,0);put(in.state,0xde14,0);
            put(in.state,0xcd00,0);
            in.state.ram[0xf603]=B(button);
            l->start(in);
        }
        lanes.suffix([](Lane& l){l.m.step();l.until(0x7d8a);});
    }
    // Supply the active input panel for each remaining level. Leave
    // the counters to the real layout exits, including the subphase.
    void cancel(std::initializer_list<U> panels) {
        for(U key:panels) {
            const auto depth=state().word(0xde58)+state().word(0xde5a);
            for(auto l:{&lanes.reference,&lanes.converted,&lanes.player}) {
                auto in=menu(0,0);
                in.cpu.pc=0x7d8e;
                in.state=l->m.state();
                put(in.state,0xde10,0);put(in.state,0xde14,0);
                put(in.state,0xcd00,0);
                put(in.state,0xde54,key,2);
                put(in.state,0xde56,2,2);
                in.state.ram[0xf603]=16;
                l->start(in);
            }
            lanes.suffix([](Lane& l){l.until(0x7d92);});
            CHECK(trace().reached(0x11090));
            CHECK(state().word(0xde58)+state().word(0xde5a)==depth-1);
        }
        field();
    }
    U frames{};
    void field() {
        // Close-all with zero synthetic window records. Continue through
        // the rest of the loop and a real update with neutral input.
        CHECK(!state().word(0xde58) && !state().word(0xde54));
        lanes.suffix([](Lane& l){
            l.until(0x7d6a,60000);
            l.m.step();
            l.until(0x7d8a,60000);
            // A pending service can return before the next latch.
            if(l.trace.pictures.empty()) {
                l.m.step();
                l.until(0x7d8a,60000);
            }
            CHECK(l.trace.pictures.size()==1);
            const auto& s=l.m.state();
            CHECK(!s.word(0xde04) && !s.word(0xde10) && !s.word(0xde58) && !s.word(0xde54));
            CHECK(s.byte(0xf600)==12 && !s.word(0xf602));
        });
        frames=state().video.frames;
    }
};

inline void inventory_decisions(const Cartridge& cart) {
    auto f=std::make_unique<FieldRun>(cart);
    auto& s=f->state();
    // The pad edge alone is insufficient while another owner is busy.
    for(U blocker:{0,0xde70,0xde10,0xde54,0xcd10,0xf750,0xc710,0xf603}) {
        auto in=f->menu(0,0);
        in.state.ram[0xf603]=32;
        if(blocker==0xf603) in.state.ram[blocker]=0;
        else if(blocker) in.state.ram[blocker]=1;
        f->run(in);
        CHECK(s.word(0xde58)==!blocker && f->trace().reached(0x9a0c)==!blocker);
    }
    for(U panel:{0,4}) {
        auto in=f->menu(panel,1);
        f->run(in);
        CHECK(f->trace().reached(0x9a2e + 4*panel) && s.word(0xde58)==2);
        CHECK(s.word(0xde10)==(panel?58:2));
        f->next();
        CHECK(s.word(0xde10)==8 && s.word(0xcd00)==35 && s.word(0xde5a)==1);
        f->next();
        CHECK(s.word(0xde58)==2 && !s.word(0xde5a));
        f->cancel({panel?58u:2u,1});
    }
    for(U count:{0,15,16}) {
        auto in=f->menu(0,4);
        put(in.state,0xde88,1,2);
        put(in.state,0xde68,17,1);
        in.state.ram[0xc027]=2;
        in.state.ram[0xc028]=17;
        in.state.ram[0xc029]=18;
        in.state.ram[0xc067]=B(count);
        for(U i=0;i<count;++i) in.state.ram[0xc068+i]=2;
        f->run(in);
        CHECK(s.word(0xde10)==6 && s.word(0xde5a)==1);
        f->next();
        CHECK(s.word(0xde8c)==(count==16) && s.word(0xde5a)==2);
        f->next();
        const bool full=count==16;
        CHECK(s.byte(0xc027)==(full?2:1) && s.byte(0xc028)==(full?17:18));
        CHECK(s.byte(0xc067)==(full?16:count+1));
        if(full) {
            CHECK(s.byte(0xc077)==2 && f->trace().reached(0x110c0));
            f->cancel({5,5,3,2,1});
            CHECK(s.byte(0xc077)==2 && s.byte(0xc027)==2);
        }
        else {
            CHECK(s.byte(0xc068+count)==17 && !s.byte(0xc029));
            f->field();
            CHECK(s.byte(0xc068+count)==17 && s.byte(0xc027)==1);
        }
    }
    // Giving an item to its owner still removes and appends it. The
    // restricted item stays put even with room in the recipient's bag.
    for(bool same:{false,true}) for(U key:{12,17}) {
        auto in=f->menu(0,4);
        put(in.state,0xde88,1,2);
        put(in.state,0xde62,same?0:1,2);
        put(in.state,0xde68,key,1);
        in.state.ram[0xc027]=2;
        in.state.ram[0xc028]=B(key);
        in.state.ram[0xc029]=18;
        f->run(in);
        f->next();
        const bool refused=key==12;
        CHECK(s.word(0xde8c)==refused && s.word(0xcd00)==(refused?15:same?36:8));
        CHECK(s.byte(0xc028)==key && s.byte(0xc029)==18 && !s.byte(0xc067));
        f->next();
        CHECK(f->trace().reached(0xa358)==!refused);
        if(refused) {
            CHECK(s.byte(0xc027)==2 && s.byte(0xc028)==key && s.byte(0xc029)==18);
            CHECK(!s.byte(0xc067) && f->trace().reached(0x110c0));
        } else {
            CHECK(s.byte(0xc027)==(same?2:1) && s.byte(0xc028)==18);
            CHECK(s.byte(0xc029)==(same?key:0) && s.byte(0xc067)==!same);
            CHECK(s.byte(0xc068)==(same?0:key));
            f->field();
        }
    }
    std::cout<<"Transfer to self, another member and both restricted item refusals matched\n";
    auto use=f->menu(0,4);
    put(use.state,0xde68,17,1);
    use.state.ram[0xc027]=1;
    use.state.ram[0xc028]=17;
    f->run(use);
    CHECK(s.word(0xde10)==6);
    f->next();
    CHECK(s.word(0xde5a)==3);
    f->next();
    CHECK(!s.byte(0xc027) && !s.byte(0xc028) && s.word(0xc042)==12);
    f->next();
    CHECK(s.word(0xde5e)==30);
    for(U i=0;i<30;++i) f->next();
    CHECK(s.word(0xc042)==12 && !s.word(0xde5e));
    f->next();
    CHECK(s.word(0xc042)==32 && s.word(0xc002)==12);
    f->next(32);
    f->field();
    CHECK(s.word(0xc042)==32 && !s.byte(0xc027));
    window_faults(*f,0x7d6e);
    std::cout<<"Opening, seven denials, first and last choice, empty, transfer to 0/15/16, use and return matched\n";
}

inline void technique_decisions(const Cartridge& cart) {
    auto f=std::make_unique<FieldRun>(cart);
    auto& s=f->state();
    f->run(f->menu(1,2));
    CHECK(s.word(0xde10)==11 && s.word(0xde12)==12 && s.word(0xde14)==15);
    f->next();
    f->field();
    auto party=f->menu(1,2);
    put(party.state,0xde92,1,2);
    put(party.state,0xde9a,1,2);
    f->run(party);
    CHECK(s.longword(0xc618)==1);
    f->next();
    CHECK(s.word(0xc608)==1 && !s.word(0xc60a));
    f->next(32);
    f->field();
    CHECK(s.word(0xc608)==1);
    constexpr U key=39;
    U cost=cart.byte(0x1356d+8*key);
    CHECK(cost>0);
    for(U mode:{0,1,2,3}) {
        // Exact cost, one point short, unavailable member, capped heal.
        auto in=f->menu(2,3);
        put(in.state,0xde66,key,1);
        put(in.state,0xc006,mode==1?cost-1:cost,2);
        if(mode==2) put(in.state,0xc042,0,2);
        if(mode==3) put(in.state,0xc042,45,2);
        f->run(in);
        if(mode==1) {
            CHECK(!s.byte(0xde66) && s.word(0xcd00) && s.word(0xc006)==cost-1);
            f->next();
            f->field();
            CHECK(s.word(0xc006)==cost-1 && s.word(0xc042)==12);
            continue;
        }
        CHECK(s.word(0xde10)==6 && s.word(0xc006)==cost);
        f->next();
        if(mode==2) {
            CHECK(s.word(0xc006)==cost && s.word(0xde5a)==2);
            f->next();
            CHECK(f->trace().reached(0x110c0) && s.word(0xc006)==cost);
            f->cancel({18,18,2,1});
            CHECK(s.word(0xc006)==cost);
            continue;
        }
        CHECK(!s.word(0xc006) && s.word(0xde5a)==3 && f->trace().reached(0xaa6a));
        f->next();
        CHECK(s.word(0xde5e)==30);
        for(U i=0;i<31;++i) f->next();
        CHECK(s.word(0xc042)==(mode==3?50:32) && s.word(0xc002)==12);
        f->next(16);
        f->field();
        CHECK(!s.word(0xc006) && s.word(0xc042)==(mode==3?50:32));
    }
    window_faults(*f,0x7d6e);
    std::cout<<"Status panels, party order, technique target, cost "<<cost
             <<", insufficient points, rejection, capped healing and return matched\n";
}

inline void equipment_decisions(const Cartridge& cart) {
    auto f=std::make_unique<FieldRun>(cart);
    auto& s=f->state();
    constexpr U key=46;
    U flags=cart.byte(0x12d75+16*key);
    CHECK((flags&8) && flags!=255);
    U denied=0;
    while(flags&(1u<<denied)) ++denied;
    for(U member:{denied,3u}) {
        U base=0xc000+member*64;
        auto in=f->menu(4,2);
        put(in.state,0xde60,member,2);
        put(in.state,base+2,12,2);
        put(in.state,base+26,21,2);
        put(in.state,base+28,21,2);
        put(in.state,base+30,50,2);
        in.state.ram[base+39]=1;
        in.state.ram[base+40]=key;
        in.state.ram[0xde68]=key;
        f->run(in);
        CHECK(s.word(0xde58)==3 && s.word(0xde7c)==50);
        f->next();
        if(member==denied) {
            CHECK(s.word(0xde58)==3 && s.word(0xcd00) && s.byte(base+40)==key);
            f->next();
            CHECK(f->trace().reached(0x110c0) && s.word(base+30)==50 && !s.byte(base+35));
        } else {
            CHECK(s.word(0xde58)==4);
            f->next();
            CHECK(s.word(0xde58)==5 && s.byte(base+40)==(key|128) && s.byte(base+35)==key);
            f->next();
            CHECK(f->trace().reached(0xad1a) && f->trace().reached(0xad1e));
            CHECK(s.word(base+30)==50+cart.byte(0x12d77+16*key) && s.word(0xde58)==3);
        }
        f->cancel({26,58,1});
        CHECK(s.byte(base+40)==(member==denied?key:key|128));
        CHECK(s.word(base+30)==50+(member==denied?0:cart.byte(0x12d77+16*key)));
    }
    window_faults(*f,0x7d6e);
    std::cout<<"Equipment eligibility, refusal, mark, changed stats and nested close matched\n";
}

// Integrity checks prove the mirror and checksum, not that an item
// can be acquired. Supply the use phase after a real slot and item read.
inline void edited_inventory(const Cartridge& cart) {
    for(U key:{125,126,127}) {
        Image data{};
        for(U base:{0,4096}) {
            data[base+3]=19;
            data[base+5]=19;
            data[base+39]=1;
            data[base+40]=key;
            data[base+924]=1;
            W sum=0;
            for(U n=0;n<926;++n) sum+=data[base+n];
            data[base+926]=sum>>8;
            data[base+927]=B(sum);
        }
        CHECK(consistent(data) && repairable(data));
        for(bool control:{true,false}) {
            auto lane=std::make_unique<Lane>(cart,control);
            auto in=screen(0xd71e);
            in.state.image=data;
            lane->start(in);
            lane->until(stop);
            CHECK(lane->m.state().byte(0xc028)==key);
            in=screen(0xf906);
            in.state.ram=lane->m.state().ram;
            put(in.state,stack,stop);
            lane->start(in);
            lane->until(stop);
            CHECK(lane->m.state().byte(0xde68)==key);
            in=screen(0x7d86);
            in.state.ram=lane->m.state().ram;
            put(in.state,0xde58,4,2);
            lane->start(in);
            const auto dest=key==125 ? 0xa25e : 0x9b3a+4*key;
            if(control || key==125) {
                lane->until(dest);
                continue;
            }
            try {lane->until(dest);}
            catch(const std::runtime_error& e) {
                if(!std::string_view(e.what()).starts_with("Invalid field item")) throw;
                CHECK(!lane->saved && lane->discarded==1 && lane->m.failed());
                continue;
            }
            throw std::logic_error("Accepted edited item outside the dispatch table");
        }
    }
    std::cout<<"Edited slots: valid special item and both out-of-table keys checked\n";
}

inline void field_cases(const Cartridge& cart,std::string_view lot) {
    if(lot=="inventory") {
        field_selectors(cart);
        field_contact(cart);
        reject_field(cart);
        edited_inventory(cart);
        inventory_decisions(cart);
    } else if(lot=="techniques") technique_decisions(cart);
    else equipment_decisions(cart);
}
} // namespace frame_tests
