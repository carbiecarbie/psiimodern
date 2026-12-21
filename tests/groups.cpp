// SPDX-License-Identifier: GPL-3.0-or-later
// Compare the optional batching path to the independent one-edge interface.
// No game program or derived data is needed.
#include "console/board.h"
#include "check.h"
#include "original.h"
#include <iostream>
#include <tuple>
#include <vector>

namespace {
using namespace psii;
struct Probe final : Output, BoardObserver {
    using Access=std::tuple<Time,unsigned,unsigned,unsigned>;
    std::vector<Access> changes;
    std::vector<std::pair<Time,Stereo>> samples;
    void sample_at(Time at,Stereo sample) override { samples.emplace_back(at,sample); }
    void sound_at(Time t,const SoundAccess& op) override {
        changes.emplace_back(t,op.write,op.address,op.value);
    }
    void grant_at(Time t,bool held) override { changes.emplace_back(t,2,held,0); }
    void clear() { samples.clear(); changes.clear(); }
};

struct Reference : Output {
    Timeline clock;
    SoundBus s{.native=false};
    Probe trace;
    void z80_event(Time at) {
        const bool grant=s.pins.grant;
        s.edge([&](SoundAccess op){trace.sound_at(at,op);});
        if(grant!=s.pins.grant) trace.grant_at(at,s.pins.grant);
    }
    void sample(Time t) {
        s.mixer.advance(t,[&](Stereo v) { trace.sample_at(t,v); });
    }
    void fm_event(Time t) { sample(t); s.mixer.fm=s.fm.tick(); }
    void psg_event(Time t) { sample(t); s.mixer.psg=s.psg.tick(); }
    Time video_event(Time) { throw std::logic_error("Unexpected video event"); }
    Time input_event(Time) { throw std::logic_error("Unexpected controller event"); }
};

void phases(unsigned shift) {
    Reference a;
    auto& t=a.clock;
    t.fm+=shift%3;
    t.psg+=shift%13;
    t.z80+=shift%15;
    // Synthetic load/store, read and short branch like the ownership sweep.
    const std::uint8_t program[]{0x3e,0x61,0x32,0x80,0x01,0x3a,0x80,0x01,0x18,0xf6};
    std::copy(std::begin(program),std::end(program),a.s.ram.begin());
    Probe observed,sync_observed;
    SoundBus b=a.s, b_sync=a.s;
    Timeline clock=t, clock_sync=t;
    SoundWorker board(b,clock,true,{});
    SoundWorker sync_board(b_sync,clock_sync,true,{nullptr,0,false,true});
    auto cut=[&](Time end) {
        t.advance(end,a);
        board.flush(end,observed,&observed);
        sync_board.flush(end,sync_observed,&sync_observed);
        CHECK(clock.z80==t.z80 && clock.fm==t.fm && clock.psg==t.psg);
        CHECK(clock_sync.z80==t.z80 && clock_sync.fm==t.fm && clock_sync.psg==t.psg);
        CHECK(a.s.cpu==b.cpu && a.s.cpu==b_sync.cpu);
        CHECK(a.s==b && a.s==b_sync);
        CHECK(a.trace.samples==observed.samples && a.trace.changes==observed.changes);
        CHECK(a.trace.samples==sync_observed.samples && a.trace.changes==sync_observed.changes);
        a.trace.clear();
        observed.clear();
        sync_observed.clear();
    };
    auto control=[&](unsigned reg,bool on) {
        a.s.control(reg,on);
        b.control(reg,on);
        b_sync.control(reg,on);
    };
    cut(495);
    control(0xa11200,true);
    for(unsigned i=0;i<100;++i) cut(t.z80);
    cut(3000+shift*7);
    control(0xa11100,true);
    bool held=false;
    for(unsigned i=0;i<96;++i) {
        cut(t.z80);
        held|=b.pins.grant;
    }
    CHECK(held && b.pins.grant);
    // Reset while ownership is changing and compare both released buses.
    control(0xa11200,false);
    cut(t.now+375);
    control(0xa11200,true);
    cut(t.now+750);
    control(0xa11100,false);
    for(unsigned i=0;i<64;++i) cut(t.z80);
    for(auto n:{37,56,713,1901,5267,8192,32571}) cut(t.now+n);
    control(0xa11200,false);
    for(unsigned i=0;i<45;++i) cut(t.z80);
        CHECK(a.s==b && a.s==b_sync);
    CHECK(!b.pins.grant && !b_sync.pins.grant);
}

#ifdef PSII_REFERENCE_BOARD
void sound_pin_cuts() {
    const auto rom=Original::empty_cartridge();
    // Load 0x61, store it at 0x180, read it back and branch to zero.
    static constexpr std::uint8_t program[]{0x3e,0x61,0x32,0x80,0x01,0x3a,0x80,0x01,0x18,0xf6};
    // Inspect the packed pins inside the callback, including a BUSACK
    // transition in each direction. A later checkpoint could hide stale pins.
    struct PinProbe final : Output, Observer {
        unsigned reads{},writes{},grants{},releases{};
        std::vector<std::pair<Time,std::uint64_t>> events;
        void sound(const Machine& m,const SoundAccess& op) override {
            const auto pins=m.state().sound.cpu.checkpoint().pins;
            CHECK(!op.main && (pins&Z80_MREQ) && Z80_GET_ADDR(pins)==op.address);
            CHECK((pins&(Z80_WR|Z80_RD))==(op.write?Z80_WR:Z80_RD));
            // Require exactly one transaction per strobe even if both
            // schedulers were to duplicate or omit the same access.
            constexpr unsigned order[]{0,1,2,3,4,0x180,5,6,7,0x180,8,9};
            const unsigned n=reads+writes;
            if(!n) {
                // Power-on fetch before reset is released.
                CHECK(m.time()==2*z80_edge && !op.write && op.address==0);
            } else {
                const auto i=(n-1)%std::size(order);
                CHECK(op.address==order[i] && op.write==(i==5));
            }
            CHECK(op.value==(op.address==0x180 ? 0x61 : program[op.address]));
            if(op.write) {
                CHECK(Z80_GET_DATA(pins)==op.value);
                ++writes;
            } else ++reads;
            events.emplace_back(m.time(),pins);
        }
        void grant(const Machine& m,bool held) override {
            const auto pins=m.state().sound.cpu.checkpoint().pins;
            CHECK(bool(pins&Z80_BUSACK)==held);
            CHECK(held==(grants==releases));
            if(held) ++grants; else ++releases;
            events.emplace_back(m.time(),pins);
        }
    };
    auto run=[&](bool control) {
        PinProbe probe;
        auto m=std::make_unique<Machine>(rom,blank_save(),probe,&probe,control);
        Original::reference_drums(*m);
        auto snap=std::make_unique<Snapshot>();
        m->checkpoint(*snap);
        std::copy(std::begin(program),std::end(program),snap->state.sound.ram.begin());
        m->restore(*snap);
        m->access({0xc00004,0x8154,2,5,true});
        m->access({0xc00004,0x8c81,2,5,true});
        m->advance(40*z80_edge);
        m->access({0xa11200,0x100,2,5,true});
        m->advance(340*z80_edge);
        m->access({0xa11100,0x100,2,5,true});
        m->advance(460*z80_edge);
        m->access({0xa11100,0,2,5,true});
        m->advance(660*z80_edge);
        // Initial fetch, five loops and the first seven accesses of loop six.
        CHECK(probe.reads==62 && probe.writes==6);
        CHECK(probe.grants==1 && probe.releases==1);
        return probe.events;
    };
    const auto expected=run(false);
    CHECK(run(true)==expected);
}

void z80_fast_match() {
    // Compare phase-by-phase z80f_tick + expand_state against SoundBus::edge
    // across normal execution, memory writes/reads, BUSREQ/BUSACK and RESET.
    const std::uint8_t program[]{0x3e,0x61,0x32,0x80,0x01,0x3a,0x80,0x01,0x18,0xf6};
    SoundBus a{.native=false}, b{.native=false};
    std::copy(std::begin(program),std::end(program),a.ram.begin());
    std::copy(std::begin(program),std::end(program),b.ram.begin());
    z80f_t frame{};
    std::uint64_t interval_in=0, raw_out=0;
    bool active=false, dirty=false;
    auto sync_back=[&] {
        if(!dirty) return;
        b.cpu.expand_state(interval_in,raw_out);
        dirty=false;
    };
    auto step_fast=[&](std::vector<std::tuple<bool,unsigned,unsigned>>& accesses) {
        auto& st=b.cpu.raw_state();
        if(!active) {
            z80f_init(&frame,&st.core);
            active=true;
        }
        constexpr auto inputs=Z80_BUSREQ|Z80_RES|Z80_INT|Z80_NMI|Z80_WAIT;
        std::uint64_t prior=(st.pins&~inputs)|(b.pins.input()&inputs);
        const std::uint64_t raw=z80f_tick(&frame,prior);
        const auto& p=st.core.pins;
        const bool sel=(raw&Z80_MREQ) && p.ctl_drive && p.addr_drive;
        bool rd=sel && (raw&Z80_RD);
        const bool wr=sel && (raw&Z80_WR);
        if(rd && st.core.res2 && st.core.phi==1 && st.core.t_state==1) rd=false;
        std::uint64_t out_pins=raw;
        if(rd) {
            std::uint8_t byte;
            if(st.reading) byte=static_cast<std::uint8_t>(Z80_GET_DATA(prior));
            else {
                SoundAccess op{static_cast<std::uint16_t>(Z80_GET_ADDR(raw)),0,false,false};
                op.value=b.transfer(op);
                accesses.emplace_back(false,op.address,op.value);
                byte=op.value;
            }
            Z80_SET_DATA(out_pins,byte);
            Z80_SET_DATA(prior,byte);
        }
        if(wr && !st.writing) {
            SoundAccess op{static_cast<std::uint16_t>(Z80_GET_ADDR(raw)),
                           static_cast<std::uint8_t>(Z80_GET_DATA(raw)),true,false};
            b.transfer(op);
            accesses.emplace_back(true,op.address,op.value);
        }
        st.reading=rd;
        st.writing=wr;
        st.pins=out_pins;
        b.pins.grant=(raw&Z80_BUSACK)!=0;
        interval_in=prior;
        raw_out=raw;
        dirty=true;
    };
    auto check_edges=[&](unsigned n) {
        for(unsigned i=0;i<n;++i) {
            std::vector<std::tuple<bool,unsigned,unsigned>> ea,eb;
            a.edge([&](SoundAccess op){ea.emplace_back(op.write,op.address,op.value);});
            step_fast(eb);
            CHECK(ea==eb && a.pins.grant==b.pins.grant);
            if(i%17==16 || i+1==n) {
                sync_back();
                CHECK(a==b);
            }
        }
    };
    check_edges(40);
    a.control(0xa11200,true); b.control(0xa11200,true);
    check_edges(300);
    a.control(0xa11100,true); b.control(0xa11100,true);
    check_edges(120);
    CHECK(a.pins.grant && b.pins.grant);
    a.control(0xa11200,false); b.control(0xa11200,false);
    check_edges(40);
    a.control(0xa11200,true); b.control(0xa11200,true);
    a.control(0xa11100,false); b.control(0xa11100,false);
    check_edges(200);
    sync_back();
    CHECK(a==b);
}
#endif

struct Screen : VideoHost {
    Video v;
    std::vector<VideoEvent> events;
    std::uint16_t video_read(unsigned a) override { return a^0xaabb; }
    void video_event(VideoEvent e) override { events.push_back(e); }
    void step_to(Time end,bool batch,Screen* control=nullptr) {
        const auto initial=v.phase;
        Time calls=0;
        while(v.next<end) {
            const auto first=events.size();
            if(batch && v.next_observable()>v.next)
                v.finish_span(std::min(v.next_observable(),end));
            else v.step(*this);
            if(control) {
                control->v.step_reference(*control);
                ++calls;
                CHECK(v==control->v && events.size()==control->events.size());
                CHECK(std::equal(events.begin()+first,events.end(),control->events.begin()+first));
            }
        }
        if(control) CHECK(calls==v.phase-initial && events==control->events);
    }
};

void lines() {
    auto a=std::make_unique<Screen>(),b=std::make_unique<Screen>();
    auto c=std::make_unique<Screen>(), control=std::make_unique<Screen>();
    auto interior=std::make_unique<Screen>();
    auto& v=a->v;
    v.control(0x8154); v.control(0x8c81);
    v.line=v.row=0; v.slot=0;
    unsigned r=27;
    auto next=[&]{r=r*1664525+1013904223;return r>>16;};
    for(auto& x:v.ram) x=next();
    for(auto& x:v.palette) x=next()&0xeee;
    for(auto& x:v.scroll) x=next()&1023;
    for(auto& x:v.sprite_cache) x=next();
    *b=*a;
    *c=*a;
    *control=*a;
    *interior=*a;
    unsigned spans=0;
    auto sync=[&](Time end) {
        a->step_to(end,false,control.get());
        b->step_to(end,true);
        while(c->v.next<end) {
            const auto stop=std::min(end-1,c->v.next+spans%16);
            if(c->v.short_span(stop)) ++spans;
            else c->v.step(*c);
        }
        while(interior->v.next<end) {
            Time now=interior->v.next;
            if(interior->v.step_reference_interior(end-1,now)) {
                CHECK(interior->v.next>now);
            } else {
                interior->v.step_reference(*interior);
            }
        }
        CHECK(v==b->v && a->events==b->events);
        CHECK(v==c->v && a->events==c->events);
        CHECK(v==interior->v && a->events==interior->events);
    };
    auto issue=[&](unsigned command) {
        for(auto p:{a.get(),b.get(),c.get(),control.get(),interior.get()}) p->v.control(command);
    };
    Time end=0;
    for(unsigned line=0;line<550;++line) {
        if(line%13==0) issue(0x8700|(next()&63));
        if(line%17==0) issue(0x8100|((line%34)?0x54:0x14));
        if(line%23==0) issue(0x8000|((line%46)?32:0));
        if(line%29==0) issue(0x8b00|(next()&7));
        if(line%31==0) issue(0x9100|(next()&159));
        if(line%37==0) issue(0x9200|(next()&159));
        if(line%41==0) issue(0x9000|((next()&1)?0x01:0x11));
        if(line%43==0) {
            issue(0x4000); issue(0);
            auto word=next();
            for(auto p:{a.get(),b.get(),c.get(),control.get(),interior.get()}) p->v.write(word);
        }
        for(unsigned n=0;n<5;++n) sync(end+(n+1)*1000+next()%950);
        end+=ntsc_line;
        sync(end);
    }
    CHECK(spans>100000);
}

void reference_transfers() {
    // At H40 slot 26 a refresh suppresses a fetch. Each pending bus
    // condition must still reach transfer() and latch that refresh.
    auto full=std::make_unique<Screen>(), control=std::make_unique<Screen>();
    for(auto flag:{&Video::reading,&Video::writing,&Video::fill,&Video::granted}) {
        auto& v=full->v;
        v.control(0x8154); v.control(0x8c81);
        v.slot=26; v.sub=3; v.refresh_last=false;
        v.*flag=true;
        *control=*full;
        v.step(*full);
        control->v.step_reference(*control);
        CHECK(v.refresh_last && control->v.refresh_last);
        CHECK(v==control->v && full->events==control->events);
        v.*flag=false;
    }
}

void short_cuts() {
    auto ref=std::make_unique<Screen>(), fast=std::make_unique<Screen>();
    auto& v=ref->v;
    v.control(0x8154); v.control(0x8c81);
    v.line=v.row=0; v.next=400; v.phase=100;
    v.palette[2]=0xe00;
    // Exercise each possible dot position and both adjacent half ticks.
    // In particular, slot 164, subphase 7 must not absorb the line edge.
    for(unsigned slot:{0u,5u,6u,12u,13u,163u,164u,165u,166u,176u,177u,178u,182u,229u,
                       230u,231u,234u,245u,246u,247u,254u,255u})
        for(unsigned sub=0;sub<8;++sub)
            for(unsigned dt=0;dt<=16;++dt) {
                v.slot=slot; v.sub=sub; v.next=400; v.phase=100;
                v.line=v.row=0;
                v.changes[0]={100+dt/4,2};
                v.backdrop=0;
                *fast=*ref;
                const auto stop=v.next+dt;
                if(!fast->v.short_span(stop)) {
                    CHECK(v==fast->v);
                    continue;
                }
                CHECK(dt<16);
                ref->step_to(stop+1,false);
                CHECK(v==fast->v && ref->events==fast->events);
            }

    Video blank;
    for(unsigned mode=0;mode<256;++mode)
        for(unsigned width=0;width<256;++width) {
            blank.reg[1]=mode;
            blank.reg[12]=width;
            CHECK(blank.wide()==bool((mode&4) && (width&1)));
        }
    blank.reg[1]=blank.reg[12]=0;
    blank.control(0x8154); blank.control(0x8c81);
    blank.slot=100; blank.next=1000;
    auto blocked=[&](auto change) {
        auto sample=std::make_unique<Video>(blank);
        change(*sample);
        const auto before=std::make_unique<Video>(*sample);
        CHECK(!sample->short_span(1015) && *sample==*before);
    };
    for(blank.sub=0;blank.sub<8;++blank.sub) {
        blocked([](Video& x){x.reg[12]=0;});
        blocked([](Video& x){x.reg[1]&=~4;});
        blocked([](Video& x){x.used=1;});
        blocked([](Video& x){x.writing=true;});
        blocked([](Video& x){x.reading=true;});
        blocked([](Video& x){x.available=2;});
        blocked([](Video& x){x.claim=1;});
        blocked([](Video& x){x.granted=true;});
        blocked([](Video& x){x.fill=true;});
        blocked([](Video& x){x.request=true;});
        blocked([](Video& x){x.receiving=true;});
        blocked([](Video& x){x.release=true;});
        blocked([](Video& x){x.armed=true;});
        blocked([](Video& x){x.half_read=true;});
        blocked([](Video& x){x.claim=x.phase;});
        blocked([](Video& x){x.available=x.phase;});
    }
    blank.sub=0;
    // Each individual bit can distinguish a finite deadline from never.
    for(Time bit=1;bit;bit<<=1) {
        blocked([&](Video& x){x.claim=never^bit;});
        blocked([&](Video& x){x.available=never^bit;});
        blocked([&](Video& x){x.available=bit; x.claim=~bit;});
    }
    for(unsigned bits:{2u,32u,19u,49u,51u}) {
        blank.reg[16]=bits;
        CHECK(!blank.short_span(1015));
    }
    blank.reg[16]=0;
    blank.next=never-16;
    CHECK(!blank.short_span(never-1));
    blank.next=1000;
    CHECK(!blank.short_span(999) && blank.short_span(1015));
}

void video_modes() {
    auto ref=std::make_unique<Screen>(), fast=std::make_unique<Screen>();
    auto control=std::make_unique<Screen>();
    auto& v=ref->v;
    // Mode 4, narrow mode 5 and wide mode 5 with vertical requests
    // enabled. Cover both active heights, jumps, sync and line wrap.
    for(unsigned mode:{0u,1u,2u}) {
        v.reg[1]=mode?0x24:0x20;
        v.reg[12]=mode==2;
        for(unsigned row:{191u,192u,218u,223u,224u,234u,511u})
            for(unsigned slot:{0u,4u,5u,6u,100u,133u,146u,147u,164u,165u,177u,178u,182u,
                               229u,230u,246u,248u,254u,255u})
                for(unsigned sub=0;sub<8;++sub) {
                    v.row=v.line=row; v.slot=slot; v.sub=sub;
                    v.phase=100; v.next=400; v.crossed_top=true;
                    v.hblank=v.vblank=v.irq=false;
                    ref->events.clear();
                    *fast=*ref;
                    *control=*ref;
                    const bool handled=fast->v.short_span(415);
                    if(!handled) {
                        CHECK(v==fast->v);
                        fast->step_to(416,false);
                    }
                    CHECK(!handled || mode==2);
                    ref->step_to(416,false,control.get());
                    CHECK(v==fast->v && ref->events==fast->events);
                    if(!slot && sub==3 && row==v.lines()) CHECK(v.irq_enabled());
                }
    }
    // The console rejects horizontal interrupts at register write.
    v.control(0x8a02);
    try {v.control(0x8010);}
    catch(const std::logic_error& e) {
        CHECK(std::string_view(e.what())=="Unsupported video mode or interrupt");
        return;
    }
    throw std::logic_error("Unsupported horizontal interrupt accepted");
}

void drum_bailout() {
    // Zero-filled work RAM makes the first call invalid. The grouped worker
    // must fail on the same edge and expose the same partially retired state.
    struct Zero {
        std::uint8_t sound_read(std::uint16_t) {return 0;}
        void sound_write(std::uint16_t,std::uint8_t) {}
    } zero;
    Drums a,b;
    auto invalid=[](auto run) {
        try {run();}
        catch(const std::logic_error& e) {
            CHECK(std::string_view(e.what())=="Invalid drum continuation");
            return;
        }
        throw std::logic_error("Missing invalid drum continuation");
    };
    invalid([&]{for(int i=0;i<128;++i)a.edge(zero,false,false);});
    invalid([&]{b.step_block(15,15,128,false,false,false,nullptr,
        [](void*,std::uint64_t,unsigned,std::uint16_t,std::uint8_t){return 0;});});
    CHECK(a.elapsed==85 && a==b);
}

void failure() {
    Probe log;
    SoundBus bus;
    Timeline t;
    SoundWorker board(bus,t,true,{[](unsigned){ throw std::runtime_error("worker start"); }});
    try { board.flush(100,log,&log); }
    catch(const std::runtime_error& e) { CHECK(std::string_view(e.what())=="worker start"); return; }
    throw std::logic_error("Missing worker failure");
}
}

int main() try {
    static_assert(sizeof(Timeline)==6*sizeof(Time));
    for(unsigned n=0;n<120;++n) phases(n);
#ifdef PSII_REFERENCE_BOARD
    sound_pin_cuts();
    z80_fast_match();
#endif
    lines();
    reference_transfers();
    short_cuts();
    video_modes();
    drum_bailout();
    failure();
    std::cout<<"Grouped clock and video checks passed\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
