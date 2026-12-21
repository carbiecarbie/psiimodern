// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/board.h"
#include "drum_view.h"
#include "drum_cuts.h"
#include "game/drum_registry.h"
#include "check.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <map>

namespace {
using namespace drum_test;
using Edges=std::map<std::pair<unsigned,unsigned>,Time>;
struct Event {
    Time at;
    enum Kind { Access, Grant, Sample } kind;
    SoundAccess op{};
    Stereo sample{};
    bool operator==(const Event&) const = default;
};
struct Trace final : Output, BoardObserver {
    std::vector<Event> events;
    void sound_at(Time t,const SoundAccess& op) override {events.push_back({t,Event::Access,op});}
    void grant_at(Time t,bool g) override {events.push_back({t,Event::Grant,{0,std::uint8_t(g)}});}
    void sample_at(Time t,Stereo s) override {events.push_back({t,Event::Sample,{},s});}
};
void compare(const std::vector<Event>& a,const std::vector<Event>& b,Time prior) {
    auto [x,y]=std::mismatch(a.begin(),a.end(),b.begin(),b.end());
    if(x==a.end() && y==b.end()) return;
    const auto stamp=x==a.end()?y->at:y==b.end()?x->at:std::min(x->at,y->at);
    Position p{unsigned(stamp/steady_frame),prior+Time(x-a.begin()),stamp};
    if(x==a.end() || y==b.end()) p.fail("count",a.size(),b.size());
    if(x->at!=y->at) p.fail("time",x->at,y->at);
    if(x->kind!=y->kind) p.fail("kind",x->kind,y->kind);
    if(x->kind==Event::Sample) {
        if(x->sample.left!=y->sample.left) p.fail("sample left",x->sample.left,y->sample.left);
        p.fail("sample right",x->sample.right,y->sample.right);
    }
    if(x->kind==Event::Grant) p.fail("grant",x->op.value,y->op.value);
    if(x->op.address!=y->op.address) p.fail("address",x->op.address,y->op.address);
    if(x->op.write!=y->op.write) p.fail("direction",x->op.write,y->op.write);
    if(x->op.main!=y->op.main) p.fail("owner",x->op.main,y->op.main);
    p.fail("data",x->op.value,y->op.value);
}

void faults(const SoundState& old,Drums d) {
    const Position p{0,11,120};
    auto reject=[](auto run,const std::string& field) {
        try {run();}
        catch(const std::runtime_error& e) {
            CHECK(std::string(e.what()).starts_with("frame 0 event 11 half tick 120 field "+field));
            return;
        }
        throw std::logic_error("Missing drum fault: "+field);
    };
    inspect(old,d,p);
    auto damage=[&](auto change,const char* field) {
        auto copy=d;
        change(copy);
        reject([&]{inspect(old,copy,p);},field);
    };
    damage([](auto& x){++x.completed;},"retired");
    damage([](auto& x){++x.pc;},"PC");
    damage([](auto& x){++x.a;},"AF");
    damage([](auto& x){x.requested=!x.requested;},"request");
    damage([](auto& x){x.granted=!x.granted;},"ownership");
    damage([](auto& x){++x.lines.data;},"pins");
    damage([](auto& x){++x.tick;},"T");
    damage([](auto& x){x.falling=!x.falling;},"half");
    damage([](auto& x){x.resetDue=!x.resetDue;},"reset due");
    for(auto kind:{Event::Sample,Event::Grant,Event::Access}) {
        std::vector<Event> baseline{{120,kind},{135,Event::Access}};
        compare(baseline,baseline,11);
        auto fault=[&](auto change,const char* field) {
            auto events=baseline;
            change(events);
            reject([&]{compare(baseline,events,11);},field);
        };
        fault([](auto& v){v.erase(v.begin());},"time");
        fault([](auto& v){v.clear();},"count");
        fault([](auto& v){std::swap(v.front(),v.back());},"time");
        fault([](auto& v){++v.front().at;},"time");
        fault([](auto& v){v.front().at=steady_frame+1;},"time");
        if(kind==Event::Sample) {
            fault([](auto& v){++v.front().sample.left;},"sample left");
            fault([](auto& v){++v.front().sample.right;},"sample right");
        }
        if(kind==Event::Grant) fault([](auto& v){++v.front().op.value;},"grant");
        if(kind==Event::Access) {
            fault([](auto& v){v.front().kind=Event::Grant;},"kind");
            fault([](auto& v){v.front().op.write=true;},"direction");
            fault([](auto& v){v.front().op.main=true;},"owner");
            fault([](auto& v){++v.front().op.value;},"data");
            fault([](auto& v){++v.front().op.address;},"address");
        }
    }
}
struct Lane {
    SoundBus s;
    Timeline t;
    Trace log;
    void z80_event(Time now) {
        bool old=s.pins.grant;
        s.edge([&](SoundAccess op){log.sound_at(now,op);});
        if(old!=s.pins.grant) log.grant_at(now,!old);
    }
    void mix(Time now) {
        s.mixer.advance(now,[&](Stereo x){log.sample_at(now,x);});
    }
    void fm_event(Time now) {mix(now);s.mixer.fm=s.fm.tick();}
    void psg_event(Time now) {mix(now);s.mixer.psg=s.psg.tick();}
    Time input_event(Time) {throw std::logic_error("unexpected latch");}
    Time video_event(Time) {throw std::logic_error("unexpected frame");}
};

struct HeldChip {Time at; bool write;};
struct Trial {
    Lane old,single,parallel;
    std::unique_ptr<SoundWorker> worker;
    unsigned checks{},busy{},samples{},beyond{},grants{};
    Time poll{},firstData{},retry{},ready{},firstSample{},total{};
    Edges* edges{};
    Cuts* cuts{};
    explicit Trial(const Cartridge& cart,unsigned command,Edges* visits=nullptr) :edges(visits) {
        old.s.native=false;
        CHECK(single.s.native && parallel.s.native);
        for(auto& b:{&old.s,&single.s,&parallel.s}) {
            for(unsigned i=0;i<6830;++i) b->ram[i]=cart.byte(0xbdc2a+i);
            for(unsigned i=6830;i<7325;++i) b->ram[i]=std::uint8_t(i*71+1);
            b->ram[0x1fff]=command;
        }
        start();
    }
    void start() {
        worker=std::make_unique<SoundWorker>(parallel.s,parallel.t,true,WorkerConfig{});
    }
    void control(unsigned port,bool value) {
        for(auto* b:{&old.s,&single.s,&parallel.s}) b->control(port,value);
    }
    void write(unsigned a,unsigned value) {
        for(auto* b:{&old.s,&single.s,&parallel.s})
            b->transfer({std::uint16_t(a),std::uint8_t(value),true,true});
    }
    void until(Time end) {
        CHECK(end>=old.t.now);
        worker->offer(end);
        while(old.t.z80<=end) {
            auto at=old.t.z80;
            const auto from=single.s.drums.site;
            const auto completed=single.s.drums.completed;
            try {old.t.advance(at,old);}
            catch(const std::logic_error& error) {
                // An illegal synthetic edge can put a strobe on a chip
                // already held in reset. All three paths must reject it
                // on this exact edge. Do not accept this in a live route.
                const std::string reason=error.what();
                CHECK(old.s.pins.reset && (reason=="Unsupported FM read" || reason=="FM write during reset"));
                auto rejects=[&](auto advance) {
                    try {advance();}
                    catch(const std::logic_error& e) {CHECK(reason==e.what());return;}
                    throw std::runtime_error("Accepted a transfer during FM reset");
                };
                rejects([&]{single.t.advance(at,single);});
                rejects([&]{worker->flush(at,parallel.log,&parallel.log);});
                CHECK(single.s.drums.elapsed==at/z80_edge && parallel.s.drums==single.s.drums);
                throw HeldChip{at,reason=="FM write during reset"};
            }
            single.t.advance(at,single);
            inspect(old.s.cpu.checkpoint(),single.s.drums,{unsigned(at/steady_frame),checks++,at});
            if(cuts) cuts->sweep(old.s,single.s.drums);
            if(edges && single.s.drums.completed!=completed) {
                auto dest=single.s.drums.site;
                CHECK(drum_site(from) && drum_site(dest) && drum_site(from)->allows(from,dest));
                ++(*edges)[{from,dest}];
            }
        }
        old.t.advance(end,old);
        single.t.advance(end,single);
        worker->flush(end,parallel.log,&parallel.log);
        CHECK(old.t.z80==parallel.t.z80 && old.t.fm==parallel.t.fm && old.t.psg==parallel.t.psg);
        compare(old.log.events,single.log.events,total);
        compare(old.log.events,parallel.log.events,total);
        inspect(old.s.cpu.checkpoint(),parallel.s.drums,{unsigned(end/steady_frame),checks,end});
        CHECK(single.s==parallel.s && single.s.ram==old.s.ram && single.s.fm==old.s.fm &&
              single.s.mixer==old.s.mixer && single.s.psg==old.s.psg && single.s.pins==old.s.pins);
        for(auto& e:old.log.events) {
            auto& op=e.op;
            if(e.kind==Event::Grant) {grants+=op.value;continue;}
            if(e.kind!=Event::Access) continue;
            if(!op.write && op.address>=6830 && op.address<7325) ++beyond;
            if(!op.write && op.address>=280 && op.address<7325 && !firstSample) firstSample=e.at;
            if(!op.write && op.address==0x4000 && firstSample) {
                if(!poll) poll=e.at;
                if(op.value&128) {if(!retry) retry=e.at;++busy;}
                else if(retry && !ready) ready=e.at;
            }
            if(op.write && op.address==0x4001 && firstSample) {
                if(!samples) firstData=e.at;
                ++samples;
            }
        }
        total+=old.log.events.size();
        for(auto log:{&old.log,&single.log,&parallel.log}) log->events.clear();
    }
    void boot() {
        until(900);
        control(0xa11200,true);
    }
};
void occupy_fm(Trial& t) {
    t.boot();
    t.until(16870);
    t.control(0xa11100,true);
    t.until(17200);
    CHECK(t.old.s.pins.grant);
    t.write(6830,0xa6);
    t.write(0x4001,0x5b);
}
void begin_hit(Trial& t) {
    occupy_fm(t);
    t.until(17500);
    t.control(0xa11100,false);
}
void experiment(const Cartridge& cart,Edges& edges) {
    {
        Trial projection(cart,0x90);
        projection.boot();
        for(Time at=915;at<=5000;at+=15) {
            projection.until(at);
            if(projection.single.s.drums.pending==Drums::Result::Amplitude) break;
        }
        auto damaged=projection.single.s.drums;
        CHECK(damaged.pending==Drums::Result::Amplitude);
        ++damaged.result;
        try {
            inspect(projection.old.s.cpu.checkpoint(),damaged,{0,11,120});
            throw std::logic_error("Accepted a changed pending result");
        } catch(const std::runtime_error& e) {
            CHECK(std::string(e.what()).starts_with("frame 0 event 11 half tick 120 field next AF"));
        }
    }
    Trial t(cart,0x90,&edges);
    begin_hit(t);
    faults(t.old.s.cpu.checkpoint(),t.single.s.drums);
    for(Time end=17760;end<4700000;end+=65521) t.until(end);
    std::cout<<cart.id()<<" steps "<<t.checks<<" transfers "<<t.total<<" first sample "
        <<t.firstSample<<" poll "<<t.poll<<" data "<<t.firstData<<" tail "<<t.beyond
        <<" samples "<<t.samples<<" busy "<<t.busy<<" retry "<<t.retry<<" ready "<<t.ready<<std::endl;
    CHECK(t.samples==513 && t.beyond==495 && t.grants==1 && t.busy==3);
    CHECK(t.poll==17550 && t.retry==17550 && t.ready==20520 && t.firstData==21810);
    CHECK(!t.single.s.drums.returnTo && t.single.s.drums.site>=0x68 &&
          t.single.s.drums.site<=0x96 && !t.single.s.drums.remaining);
}

void complete(const Cartridge& cart,Edges& edges) {
    Cuts cuts;
    constexpr unsigned choices[]{0xba,0xc5,0xa4,0x99,0xe6,0xd0,0xdb,0xaf};
    for(unsigned i=0;i<8;++i) {
        auto address=0xbdc2a+choices[i];
        auto pair=[&](unsigned offset){return cart.byte(address+offset)+256u*cart.byte(address+offset+1);};
        const auto count=pair(4);
        for(unsigned history=0;history<3;++history) {
            Trial t(cart,0x80|(1u<<i),&edges);
            if(history==0) t.cuts=&cuts;
            if(!history) for(auto b:{&t.old.s,&t.single.s,&t.parallel.s})
                std::fill(b->ram.begin()+6830,b->ram.begin()+7325,0);
            t.boot();
            if(history==2) {
                t.until(8000);
                t.control(0xa11100,true);
                t.until(8800);
                CHECK(t.old.s.pins.grant);
                for(unsigned j=6830;j<7325;++j) t.write(8192+j,std::uint8_t(j*39+5));
                t.write(0x1fff,0x80|(1u<<i));
                t.control(0xa11200,false);
                t.until(9800);
                t.control(0xa11200,true);
                t.until(10500);
                t.control(0xa11100,false);
            }
            for(Time end=65497;end<30000000 && t.samples<count;end+=65497) t.until(end);
            t.until(t.old.t.now+25000);
            CHECK(t.samples==count && t.beyond==(i==4?495:0));
            CHECK(t.single.s.drums.source==pair(1)+count && !t.single.s.drums.remaining);
            CHECK(t.single.s.ram[0x1ffe]==cart.byte(address+7) && !t.single.s.ram[8191]);
        }
    }
    // Low bit wins when multiple bits are set. Interrupt the first hit
    // with a replacement, then silence it with a nonzero low command.
    Trial t(cart,0xff,&edges);
    t.boot();
    t.until(60000);
    CHECK(t.samples>0 && t.single.s.ram[0x1ffe]==cart.byte(0xbdc2a+0xba+7));
    for(unsigned cmd:{0x84,1,0x80}) {
        t.control(0xa11100,true);
        t.until(t.old.t.now+800);
        t.write(0x1fff,cmd);
        t.control(0xa11100,false);
        t.until(t.old.t.now+30000);
        auto before=t.samples;
        t.until(t.old.t.now+30000);
        CHECK((t.samples==before)==(cmd==1));
        CHECK(t.single.s.ram[8191]==(cmd==1));
    }
    CHECK(!drum_site(0,Processor::Main,Space::SoundRam));
    CHECK(!drum_site(0,Processor::Sound,Space::Cartridge));
    for(unsigned pc=0;pc<8192;++pc) if(auto site=drum_site(pc)) {
        CHECK(std::any_of(cuts.seen[pc].begin(),cuts.seen[pc].end(),[](bool b){return b;}));
        std::cout<<"site "<<pc<<' '<<site->size<<' '<<unsigned(site->group)<<'\n';
        for(unsigned dst=0;dst<drumSites.size();++dst)
            if(site->allows(pc,dst)) CHECK(edges.contains(std::make_pair(pc,dst)));
    }
    for(auto [pair,n]:edges)
        std::cout<<"visit "<<pair.first<<' '<<pair.second<<' '<<n<<'\n';
    CHECK(edges.size()==106);
    CHECK(cuts.count==5028);
    std::cout<<cuts.count<<" reset and request sweeps across all drum sites\n";
    std::cout<<cuts.brief<<" short pulses, "<<cuts.restart<<" restart fetches, "
             <<cuts.multi<<" from the stack setup, "<<cuts.released<<" released cuts\n";
    CHECK(cuts.brief==6704 && cuts.restart>cuts.multi && cuts.multi && cuts.released);
}

void resume_delay(const Cartridge& cart) {
    Trial t(cart,0x90);
    t.boot();
    for(Time now=10020;now<14160;now+=15) {
        t.until(now);
        const auto& d=t.single.s.drums;
        if(d.site==0xf9 && d.part==4 && d.tick==3 && d.falling) break;
    }
    CHECK(t.single.s.drums.site==0xf9 && t.single.s.drums.part==4);
    auto onEntry=t.old,stored=t.single,thread=t.parallel;
    const Time cut=t.old.t.now;
    // The frame samples state just before the next sound edge. Resume each
    // lane at its own cut. Leave nothing in the worker except its deadline.
    t.until(cut+20233);
    auto expected=t.single.s;
    auto actual=t.old.s;
    t.worker.reset();
    t.old=onEntry;t.single=stored;t.parallel=thread;
    t.start();
    t.until(cut+15);
    t.until(cut+20233);
    CHECK(expected==t.single.s && actual==t.old.s);
}

void order() {
    struct Coincidence {
        unsigned n{};
        Time video_event(Time) {CHECK(++n==1);return never;}
        Time input_event(Time) {CHECK(++n==2);return never;}
        void fm_event(Time) {CHECK(++n==3);}
        void psg_event(Time) {CHECK(++n==4);}
        void z80_event(Time) {CHECK(++n==5);}
    } devices;
    Timeline t;
    t.video=t.input=t.fm=t.psg=t.z80=480;
    t.advance(479,devices);
    CHECK(!devices.n);
    t.advance(480,devices);
    CHECK(devices.n==5 && t.now==480);
}

// No cartridge required. Observe the actual reset pins on both boards,
// then mutate observations only. Reject an invalid site, a bus violation
// and a program write through each alias independently.
void synthetic() {
    order();
    Lane old,current;
    old.s.native=false;
    CHECK(current.s.native);
    for(Time at=z80_edge;at<=900;at+=z80_edge) {
        old.t.advance(at,old);
        current.t.advance(at,current);
        inspect(old.s.cpu.checkpoint(),current.s.drums,{0,at/z80_edge,at});
    }
    faults(old.s.cpu.checkpoint(),current.s.drums);
    CHECK(drum_site(0) && !drum_site(42) && !drum_site(0x38) && !drum_site(0x66));
    CHECK(!drum_site(0,Processor::Main,Space::SoundRam));
    CHECK(!drum_site(0,Processor::Sound,Space::Cartridge));
    auto reject=[](auto operation,const char* reason) {
        try {operation();}
        catch(const std::logic_error& e) {CHECK(e.what()==std::string_view(reason));return;}
        throw std::runtime_error("Drum fault went undetected");
    };
    auto& bus=current.s;
    reject([&]{bus.transfer({0x1fff,1,true,true});},"Sound bus access without ownership");
    for(unsigned addr:{0,279,8192,8192+279})
        reject([&]{bus.transfer({std::uint16_t(addr),1,true,false});},"Drum program cannot modify itself");
    CHECK(bus.ram==old.s.ram);
    auto& d=bus.drums;
    d={};
    d.site=42;d.tick=4;d.falling=true;d.elapsed=1;
    reject([&]{current.z80_event(915);},"Unmapped drum entry");
    d={};
    d.pc=9;d.tick=4;d.falling=true;d.elapsed=1;
    d.resetSample=true;
    reject([&]{current.z80_event(915);},"Undeclared drum transfer");
    d={};
    d.pc=9;d.tick=4;d.falling=true;d.elapsed=1;
    d.resetDue=true;
    current.z80_event(915);
    CHECK(d.idle && !d.resetDue && !d.pc);
    std::cout<<"Reset pins, event and register faults, registry, ownership and mirrored writes checked\n";
}

void cost(const Cartridge& cart) {
    using Clock=std::chrono::steady_clock;
    for(bool native:{false,true}) for(bool threaded:{false,true}) {
        Lane lane;
        lane.s.native=native;
        for(unsigned i=0;i<6830;++i) lane.s.ram[i]=cart.byte(0xbdc2a+i);
        lane.s.ram[8191]=0x90;
        lane.t.advance(900,lane);
        lane.s.control(0xa11200,true);
        const auto begin=Clock::now();
        std::unique_ptr<SoundWorker> board;
        if(threaded) board=std::make_unique<SoundWorker>(lane.s,lane.t,false,WorkerConfig{});
        constexpr unsigned seconds=1;
        for(Time now=65536;now<=Mixer::frequency*seconds;now+=65536) {
            if(board) board->flush(now,lane.log,nullptr);
            else lane.t.advance(now,lane);
            lane.log.events.clear();
        }
        auto wall=std::chrono::duration<double>(Clock::now()-begin).count();
        CHECK(!lane.s.ram[8191]);
        std::cout<<(native?"Native":"Original")<<(threaded?" worker ":" single ")
                 <<wall<<" s per simulated second\n";
    }
}

void busy_sweep(const Cartridge& cart) {
    // The earliest cut predates the handback at 17500. Hold the grant
    // until then, or longer if the second request overlaps the first.
    unsigned cuts=0,controls=0,rejected=0;
    for(int i=-12;i<=12;++i) for(int skew:{-1,0,1}) for(int lines=0;lines<4;++lines) {
        const Time edge=17550+i*z80_edge+skew;
        Trial t(cart,0x90);
        occupy_fm(t);
        if(edge>17500) {
            t.until(17500);
            t.control(0xa11100,false);
        }
        t.until(edge-1);
        // The FM write needs chip clocks before its busy latch is set.
        CHECK(t.old.s.fm.busy() && t.single.s.fm.busy() && t.parallel.s.fm.busy());
        if(lines&1) t.control(0xa11100,true);
        if(lines&2) t.control(0xa11200,false);
        try {
            t.until(edge);
            t.until(edge+1);
            if(edge<=17500) {
                t.until(17500);
                if(!(lines&1)) t.control(0xa11100,false);
            }
            t.until(edge+480);
            if(lines&2) t.control(0xa11200,true);
            t.control(0xa11100,false);
            t.until(edge+4700);
            if(!lines) {
                CHECK(t.busy==3 && t.poll==17550 && t.retry==17550 &&
                      t.ready==20520 && t.firstData==21810);
                ++controls;
            }
        } catch(HeldChip e) {
            CHECK((lines&2) && !e.write && e.at==17550 && e.at>=edge && e.at<=edge+480);
            ++rejected;
        }
        ++cuts;
    }
    CHECK(cuts==300 && controls==75 && rejected==18);
    std::cout<<cuts<<" additional first busy poll cuts, "<<controls
             <<" matched controls and "<<rejected<<" refused reads during reset\n";
}

void sweep(const Cartridge& cart) {
    unsigned cuts=0,blockedReads=0,blockedWrites=0;
    // One complete low/high cycle on either side of busy clearance. Include
    // an ownership handoff and reset together as well as independently.
    for(Time center:{14160u,17550u,20520u,21810u}) {
        for(int i=-12;i<=12;++i) for(int skew:{-1,0,1}) for(int lines=0;lines<4;++lines) {
            Trial t(cart,0x90);
            Time edge=center+i*z80_edge+skew;
            try {
                if(center<=17550) t.boot();
                else begin_hit(t);
                t.until(edge-1);
                if(lines&1) t.control(0xa11100,true);
                if(lines&2) t.control(0xa11200,false);
                t.until(edge);
                t.until(edge+1);
                t.until(edge+480);
                if(lines&2) t.control(0xa11200,true);
                t.control(0xa11100,false);
                t.until(edge+2520);
            } catch(HeldChip e) {
                CHECK((lines&2) && e.at>=edge && e.at<=edge+480);
                ++(e.write?blockedWrites:blockedReads);
            } catch(...) {
                std::cerr<<"edge "<<edge<<" lines "<<lines<<" at "<<t.old.t.now<<'\n';
                throw;
            }
            ++cuts;
        }
    }
    std::cout<<cuts<<" cuts on both schedulers, rejected during FM reset "
             <<blockedReads<<" reads and "<<blockedWrites<<" writes\n";
    CHECK(cuts==1200 && blockedReads==18 && blockedWrites==18);
    Trial test(cart,0x90);
    test.boot();
    for(auto* b:{&test.old.s,&test.single.s,&test.parallel.s}) {
        try {b->transfer({0x1fff,0,true,true});throw std::runtime_error("Illegal writer");}
        catch(const std::logic_error& e) {CHECK(b->ram[0x1fff]==0x90);}
    }
}
}
int main(int argc,char** argv) try {
    if(argc==2 && std::string_view(argv[1])=="--synthetic") {
        synthetic();
        return 0;
    }
    CHECK(argc==3);
    order();
    for(int i=1;i<=2;++i) {
        auto cart=Cartridge::load(argv[i]);
        Edges edges;
        experiment(cart,edges);
        complete(cart,edges);
        resume_delay(cart);
        sweep(cart);
        busy_sweep(cart);
        cost(cart);
    }
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
