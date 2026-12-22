// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "workers.h"
#include "checkpoints.h"
#include "branches.h"
#include "../equipment.h"
#include <chrono>
#include <exception>
#include <charconv>
#include <iostream>
#include <optional>

namespace verification {
using Clock=std::chrono::steady_clock;

struct Run {
    fs::path source,known;
    unsigned limit{};
    Placement placement{};
    bool control{}, shift{}, reset{}, outputs{}, drumProbe{}, exchange{}, family{};
    unsigned jobs{3};   // routes of a family running at once
    // Deliberate damage, for the negative controls only. A probe is a handoff
    // that must be refused. The clean handoff follows on the same frame.
    std::string fault;
    std::vector<std::string> probes;
    explicit Run(int argc,char** argv) {
        for(int i=4;i<argc;++i) {
            std::string_view arg=argv[i];
            if(arg=="--exchange") exchange=true;
            else if(arg=="--control") control=true;
            else if(arg=="--family") family=true;
            else if(arg=="--outputs") outputs=true;
            else if(arg=="--drum-probe") drumProbe=true;
            else if(arg=="--dedicated" || arg=="--spread") {
                CHECK(!placement);
                placement=arg=="--dedicated" ? place<Policy::Pin> : place<Policy::Spread>;
            }
            else if(arg=="--shift") shift=true;
            else if(arg=="--reset") reset=true;
            else {
                CHECK(++i<argc);
                if(arg=="--initial") source=argv[i];
                else if(arg=="--expected") known=argv[i];
                else if(arg=="--fault") fault=argv[i];
                else if(arg=="--probe") probes.push_back(argv[i]);
                else if(arg=="--limit" || arg=="--jobs") {
                    auto& value=arg=="--limit" ? limit : jobs;
                    std::string_view n=argv[i];
                    auto [p,ec]=std::from_chars(n.data(),n.data()+n.size(),value);
                    CHECK(ec==std::errc{} && p==n.end() && value);
                } else throw std::runtime_error("Unknown verification option");
            }
        }
        if(control && placement==place<Policy::Spread>) placement=place<Policy::Pair>;
        CHECK(family || (jobs==3 && fault.empty() && probes.empty()));
        CHECK(jobs<=3);
        CHECK(!(shift||reset) || (control && known.empty() && limit>=129));
    }
};

inline Image initial(const fs::path& file) {
    if(file.empty()) return blank_save();
    Image value;
    std::ifstream in(file,std::ios::binary);
    CHECK(in.read(reinterpret_cast<char*>(value.data()),value.size()) && in.peek()==EOF && !in.bad());
    return value;
}
inline void check_passes(Lanes& group,const Position& pos) {
    auto& a=*group[1];
    auto& b=*group[2];
    compare_steps(a.history,b.history,pos,a.events,b.events);
    auto& player=*group[0];
    auto& counts=a.machine.executions();
    if(player.at_latch!=a.at_latch) pos.fail("continuations at latch");
    if(player.pf->after.progress!=a.pf->after.progress ||
       player.machine.continuation()!=a.machine.continuation()) pos.fail("continuations after step");
    if(player.machine.executions()!=counts || counts.steps!=a.retired ||
       counts.edges!=a.transfers || counts.transfers!=a.destinations) pos.fail("registered execution counts");
    check_balance(a.machine,pos);
    if(a.retired!=b.retired) pos.fail("original retirement totals");
    CHECK(b.machine.executions()==Counts{});
    // begin is the first event after the latch. Keep diagnostics aligned
    // with the actual pad event and the completed instruction boundary.
    CHECK(a.begin && a.begin<=a.events.size() && a.events[a.begin-1].kind==Event::Pad);
    Position pad{pos.frame,pos.time,pos.event+a.begin-1};
    Position end{pos.frame,a.pf->after.state.clock.now,pos.event+a.events.size()};
    for(unsigned i:{0u,2u}) {
        auto& x=*group[i];
        compare_frame(*a.pf,*x.pf,pad,end.event);
        if(a.stereo!=x.stereo) end.fail("PCM samples");
        if(a.store.image()!=x.store.image()) end.fail("logical save");
    }
    a.events.clear();
}

// A known stale observer used the enclosing instruction's entry PC here.
// Change only a copy. Check each projection against the other real lane.
inline void stale_pc(const Pass& a,const Pass& original,Time prior) {
    const auto& frame=*a.pf;
    CHECK(frame.count==1763 && frame.registers.pc==0xba844 && frame.working.pc==0xba844);
    const Position pos{frame.count,frame.boundary.clock.now,prior+a.begin-1};
    const auto end=prior+original.events.size();
    auto compare=[&](auto change,const char* field) {
        auto altered=std::make_unique<FrameProof>(frame);
        change(*altered);
        try {compare_frame(*altered,*original.pf,pos,end);}
        catch(const std::runtime_error& e) {
            CHECK(std::string(e.what()).starts_with("frame 1763 half tick "+std::to_string(pos.time)+
                  " event "+std::to_string(pos.event)+" field "+field));
            return;
        }
        throw std::runtime_error("Stale replay PC accepted");
    };
    compare([](auto& f){f.registers.pc=0xba842;},"68000 registers");
    compare([](auto& f){f.working.pc=0xba842;},"in-flight 68000 state");
    std::cout<<"Rejected both stale replay PCs at zero-based frame 1762\n";
}

// Separate test only. Vary memory and divider phases after the cold upload.
// No campaign recording ever imports a state or supplies a reset. Only the
// short matrix copies a proved state, within one process (family.h).
inline void vary(Lanes& group,const Run& run,unsigned f) {
    if(f==115 && run.reset) for(auto& pass:group) pass->machine.reset();
    if(f<115 || f>=129 || !run.shift) return;
    for(auto& pass:group) {
        auto& state=pass->pf->after.state;
        if(f==115) {
            state.clock.z80+=7;
            state.clock.fm+=1;
            state.clock.psg+=13;
            state.clock.video+=3;
            state.video.next+=3;
            state.ram[0x1e00]^=0x8d;
            state.sound.ram[0x1e00]^=0x77;
            state.sound.psg.write(0x87);
            state.sound.psg.write(0x90);
        }
        if(f==115 || pass.get()==group[1].get()) pass->machine.restore(pass->pf->after);
    }
}

// One place builds a lane, for a complete boot and for a branch.
inline std::unique_ptr<Pass> make_lane(const Cartridge& cart,const Replay& pad,const fs::path& folder,
                                       unsigned i,const Run& run,bool grouped=false) {
    const bool sync_sound=run.control || run.placement==place<Policy::Spread>;
    WorkerConfig placement{run.placement,3+i,run.placement==place<Policy::Pin>,sync_sound};
    return std::make_unique<Pass>(cart,pad,folder,i!=0,run.control && i==2 && !grouped,placement,i==2);
}
// Player path, detailed converted path, original program. Agreement between
// the lanes proves little if the last one silently runs like the others.
inline void check_mode(const Pass& pass,unsigned i,const Run& run) {
    const bool original=i==2,single=original && run.control;
    const bool sync_sound=run.control || run.placement==place<Policy::Spread>;
    if(Original::mode(pass.machine)!=Original::Mode{original,single,original,i!=0,!single,!single && sync_sound} ||
       pass.reference!=original || pass.trace!=(i!=0))
        throw std::runtime_error("Wrong execution mode in lane "+std::to_string(i));
}

// Everything one recording carries from frame to frame.
struct Route {
    std::string name;       // empty outside a family
    std::size_t id{};       // position in the family's list
    fs::path dir;
    Image image{};
    Replay pad;
    unsigned end{};
    Lanes lanes;
    Committed done;         // rows inherited from a donor
    std::uint64_t total{};  // events up to the last checked frame
    std::string lineage="power-on 0 -";

    void boot(const Cartridge& cart,const Run& run) {
        CHECK(fs::create_directory(dir));
        for(unsigned i=0;i<3;++i) {
            auto folder=dir/std::to_string(i);
            CHECK(fs::create_directory(folder));
            if(!run.source.empty()) CHECK(fs::copy_file(run.source,folder/"psii.sav"));
            lanes[i]=make_lane(cart,pad,folder,i,run);
            CHECK(lanes[i]->store.image()==image);
            check_mode(*lanes[i],i,run);
        }
    }
    // Take the donor's checked rows from this run and name their origin.
    void inherit(const Route& from,unsigned f,bool damage) {
        std::ifstream in(from.dir/"ledger.txt",std::ios::binary);
        std::ostringstream text;
        text<<in.rdbuf();
        CHECK(in && text);
        auto rows=text.str();
        CHECK(std::count(rows.begin(),rows.end(),'\n')==f && rows.back()=='\n');
        const auto at=rows.find_last_of('\n',rows.size()-2)+1;
        const std::string_view last(rows.data()+at,rows.size()-at-1);
        CHECK(last.starts_with(std::to_string(f)+' '));
        lineage=from.name+' '+std::to_string(f)+' '+
            sha256({reinterpret_cast<const Byte*>(last.data()),last.size()});
        if(damage) rows[rows.find(' ')+1]^=1;
        std::ofstream out(dir/"ledger.txt",std::ios::binary);
        out<<rows;
        out.close();
        CHECK(out);
    }
};

// What a family does between the frames of a route that others branch from.
struct Donor {
    virtual ~Donor()=default;
    virtual void proceed()=0;
    virtual void abandon()=0;   // a route failed: start no other
    virtual bool due(const Route&,unsigned f)=0;
    virtual bool preserve() const=0;
    virtual void disturb(Route&,unsigned f)=0;
    virtual void hand(Route&,unsigned f,Writer&)=0;
};

struct Alarm {
    Donor* family;
    int before=std::uncaught_exceptions();
    ~Alarm() { if(family && std::uncaught_exceptions()>before) family->abandon(); }
};

inline void replay(Route& route,const Run& run,Donor* family=nullptr) {
    // Closing these joins threads. The alarm comes after them, so that it
    // acts first, and before anything is opened, so that it covers all of it.
    std::optional<Execution> workers;
    std::optional<Writer> writer;
    const Alarm alarm{family};
    const auto begin=Clock::now();
    auto elapsed=[&]{return std::chrono::duration<double>(Clock::now()-begin).count();};
    const auto& image=route.image;
    const auto& pad=route.pad;
    const auto& dir=route.dir;
    auto& lanes=route.lanes;
    auto& total=route.total;
    const unsigned n=route.end;
    unsigned strobes=0;
    if(route.done.events!=total) throw std::runtime_error("Event total differs from the ledger");
    std::ifstream expected;
    if(!run.known.empty()) {
        expected.open(run.known,std::ios::binary);
        CHECK(expected.good());
    }
    workers.emplace(lanes,run.placement);
    writer.emplace(dir/"ledger.txt",run.placement,route.done);
    auto& a=*lanes[1];
    std::ofstream output,pcm;
    if(run.outputs) {
        output.open(dir/"outputs.txt");
        pcm.open(dir/"stereo.pcm",std::ios::binary);
        CHECK(output && pcm);
    }
    Time emitted=0;
    std::vector<Stereo> pending;
    for(unsigned f=route.done.rows+1;f<=n;++f) {
        if(family) family->proceed();
        try {workers->advance(f);}
        catch(...) {
            if(family) family->abandon();
            writer->wait(f-1);
            throw;
        }
        writer->wait(f-1);
        if(run.exchange) {
            constexpr unsigned member=0xc000+3*64;
            const auto& s=a.pf->boundary;
            if(f==4575) CHECK(s.byte(member+35)==43 && s.word(member+30)==88);
            for(size_t j=0;j<a.events.size();++j) {
                const auto& ev=a.events[j];
                if(ev.kind!=Event::Main || !(ev.d&256) || ev.a>=0xc0000) continue;
                const auto frame=f-(j<a.begin);
                CHECK(++strobes==1 && frame==4577 && ev.pc==0xacfa &&
                      ev.a==0x5b && ev.b==38 && ev.c==1);
                std::cout<<"One ROM write at $ACFA to $5B, frame "<<frame
                         <<" (zero-based), event "<<total+j<<" half tick "<<ev.at<<'\n';
            }
            if(f==n) {
                CHECK(n==4876 && strobes==1 && s.byte(member+35)==46 && s.word(member+30)==92);
                CHECK(s.byte(member+41)==43 && s.byte(member+46)==(46|128));
                CHECK(s.byte(0xf600)==12 && !s.word(0xde54));
                for(auto& lane:lanes) CHECK(!lane->pf->writes && lane->pf->after.state.image==image);
                std::cout<<"Armor 43 to 46, defense 88 to 92, back in town, unchanged saves\n";
            }
        }
        if(family) family->disturb(route,f);
        check_passes(lanes,{f,a.pf->boundary.clock.now,total});
        std::string want;
        if(expected.is_open()) CHECK(std::getline(expected,want) && !want.empty());
        // Only the original owns the opaque chip bytes in the historical
        // ledger. All three states and both event streams just matched,
        // and the independent player fingerprint must match this row too.
        auto& original=*lanes[2];
        if(run.drumProbe && f==1763) stale_pc(a,original,total);
        if(run.outputs) {
            // Independent history from the original. The callback ends a
            // frame even when the enclosing instruction produces more PCM.
            auto& pixels=original.pf->boundary.video.image;
            pending.insert(pending.end(),original.stereo.begin(),original.stereo.end());
            const auto count=original.pf->at_boundary-emitted;
            CHECK(count>0 && count<=pending.size());
            static_assert(sizeof(Stereo)==4);
            pcm.write(reinterpret_cast<const char*>(pending.data()),4*count);
            output<<sha256({reinterpret_cast<const Byte*>(pixels.data()),sizeof pixels})<<' '
                  <<sha256({reinterpret_cast<const Byte*>(pending.data()),4*count})<<' '
                  <<sha256(original.pf->after.state.image)<<'\n';
            emitted+=count;
            pending.erase(pending.begin(),pending.begin()+count);
        }
        CHECK(original.reference && !original.pf->boundary.sound.native &&
              a.pf->boundary.sound.native && lanes[0]->pf->boundary.sound.native);
        total+=original.events.size();
        // The writer keeps the original lane's proof unless told to copy it.
        const bool branch=family && family->due(route,f);
        writer->submit(original,std::move(workers->reduced),std::move(want),
                      f==n || run.shift || (branch && family->preserve()));
        if(branch) family->hand(route,f,*writer);
        if(run.shift || run.reset) vary(lanes,run,f);
        if(f==n || f%20000==0 || f==1000 || f==16000) {
            writer->wait(f);
            std::ostringstream text;
            text<<"checked "<<f<<" events "<<total<<" samples "<<a.pf->samples
                <<" half_ticks "<<a.pf->after.state.clock.now<<" seconds "<<elapsed();
            say(route.name,text.str());
        }
    }
    const auto written=writer->settle(n);
    if(written.rows!=n || written.events!=total || written.samples!=a.pf->samples)
        throw std::runtime_error("Event total differs from the ledger");
    writer->close(n);
    if(run.outputs) {output.close();pcm.close();CHECK(output && pcm);}
    std::ofstream edges(dir/"edges.txt");
    for(auto [from,to]:a.edges.sorted()) edges<<std::hex<<from<<' '<<to<<'\n';
    edges.close();
    CHECK(edges);
    std::ofstream counts(dir/"executions.txt");
    auto& actual=a.machine.executions();
    for(unsigned k=0;k<owner_count;++k) {
        counts<<std::hex<<identity(Routine(k))<<std::dec<<' '<<actual.entries[k]<<' '
              <<actual.steps[k]<<' '<<actual.exits[k]<<' '<<actual.abandoned[k]
              <<' '<<actual.cancelled[k]<<'\n';
    }
    counts.close();
    CHECK(counts);
    auto report=[&](const char* file,const auto& observations) {
        std::ofstream out(dir/file);
        for(auto [pair,total]:observations)
            out<<std::hex<<pair.first<<' '<<pair.second<<' '<<std::dec<<total<<'\n';
        out.close();
        CHECK(out);
    };
    report("transfers.txt",a.transfers);
    report("interrupts.txt",a.interrupts);
    const auto& control=*lanes[2];
    CHECK(a.choices==control.choices);
    std::ofstream observed(dir/"observed.txt");
    for(unsigned k=0;k<owner_count;++k)
        observed<<std::hex<<identity(Routine(k))<<' '<<std::dec<<control.retired[k]<<'\n';
    observed.close();
    CHECK(observed);
    std::ofstream independent(dir/"original-selectors.txt");
    for(const auto& [change,count]:control.choices) {
        auto [pc,raw,target]=change;
        independent<<std::hex<<pc<<' '<<raw<<' '<<target<<' '<<std::dec<<count<<'\n';
    }
    independent.close();
    CHECK(independent);
    std::ofstream choices(dir/"selectors.txt");
    for(const auto& [change,count]:a.choices) {
        auto [pc,raw,target]=change;
        choices<<std::hex<<pc<<' '<<raw<<' '<<target<<std::dec<<' '<<count<<'\n';
    }
    choices.close();
    CHECK(choices);
    std::ofstream active(dir/"active.txt");
    const auto& progress=a.machine.continuation();
    for(unsigned i=0;i<progress.depth;++i) {
        const auto& f=progress.stack[i];
        active<<std::hex<<i<<' '<<identity(f.owner)<<' '<<unsigned(f.kind)<<' '
              <<f.entry<<' '<<f.pc<<' '<<f.target<<' '<<f.tail<<' '<<f.caller<<'\n';
    }
    active.close();
    CHECK(active);
    report("requests.txt",a.requests);
    if(n==pad.limit && expected.is_open()) CHECK(expected.peek()==EOF && !expected.bad());
    for(auto& entry:lanes) {
        auto& s=entry->pf->after.state;
        CHECK(s.image==entry->store.image() && !s.dirty && !s.saving);
        CHECK(consistent(s.image) || (s.image==blank_save() && !entry->pf->writes));
        CHECK(s.resets==unsigned(run.reset));
    }
    // Neither the ledger nor the other reports contain this count.
    std::ofstream publications(dir/"publications.txt");
    for(auto& entry:lanes) publications<<entry->pf->writes<<'\n';
    publications.close();
    CHECK(publications);
    std::ofstream lineage(dir/"lineage.txt");
    lineage<<route.lineage<<' '<<n-route.done.rows<<'\n';
    lineage.close();
    CHECK(lineage);
    std::ostringstream text;
    text<<"verified "<<n<<" of "<<pad.limit<<" writes "<<a.pf->writes
        <<" save "<<sha256(a.store.image())<<" seconds "<<elapsed();
    say(route.name,text.str());
}

inline void verify(const Cartridge& cart,const fs::path& path,const fs::path& dir,const Run& run) {
    Route route;
    route.dir=dir;
    route.image=initial(run.source);
    route.pad=Replay::load(path,route.image,cart.id());
    if(run.exchange) {
        exchange_input(route.pad);
        rewind_exchange(cart,route.image,route.pad);
    }
    CHECK(route.pad.original());
    route.end=run.limit ? run.limit : route.pad.limit;
    CHECK(route.end>0 && route.end<=route.pad.limit);
    if(run.drumProbe) CHECK(run.control && !run.shift && !run.reset && route.end==1800 && run.source.empty());
    // An unreadable history must not leave an opened save store behind.
    if(!run.known.empty()) CHECK(std::ifstream(run.known,std::ios::binary).good());
    route.boot(cart,run);
    replay(route,run);
}

} // namespace verification
