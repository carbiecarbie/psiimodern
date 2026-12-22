// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "route.h"
#include <algorithm>

// Several recordings that begin with the same inputs from the same cartridge.
// Each shared stretch runs once. After a frame its three lanes have proved,
// a route hands a copy of itself to another and continues. The copy stays in
// memory: no state file is ever written or read. Every route still executes
// its own last frames and publishes its complete history.
namespace verification {

// Deliberate damage for replay_modes. The matrix never names one.
inline constexpr const char* probes[]={"pending","image","mode","edges","retirements","transfers",
    "interrupts","destinations","selectors","choices","requests","publications"};
inline constexpr const char* faults[]={"donor","donor-late","proof","total","prior","samples","row",
    "ram-one","ram-all","processor","drums","publications-late","publications-reset","drift",
    "boundary","slow-stop","reopen"};

inline const char* differs(const FrameProof& a,const FrameProof& b) {
    return a.count!=b.count ? "frame count" : a.writes!=b.writes ? "publications" :
           a.samples!=b.samples || a.at_boundary!=b.at_boundary ? "samples" :
           !Original::same(a.after,b.after) ? "checkpoint" : !(a.boundary==b.boundary) ? "boundary" :
           a.registers!=b.registers || a.working!=b.working || a.level!=b.level ||
           a.instruction!=b.instruction ? "processor" : nullptr;
}

class Family final : Donor {
    const Cartridge& cart;
    const Run& run;
    Branches branches;
    std::vector<std::unique_ptr<Route>> routes;

    bool fault(std::string_view name) const { return run.fault==name; }
    void proceed() override { branches.proceed(); }
    std::atomic<bool> failing{};
    void abandon() override {
        if(branches.halt()) say("","A route failed. No other route starts.");
        failing=true;
        // Leave a queued copy time to start, if anything still allowed it.
        if(fault("slow-stop")) std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    bool due(const Route& from,unsigned f) override { return branches.due(from.id,f); }
    bool preserve() const override { return !fault("proof"); }
    void disturb(Route& from,unsigned f) override {
        const bool late=fault("donor-late") || fault("slow-stop");
        if((fault("donor") && due(from,f)) || (late && due(from,f-1)))
            from.lanes[1]->pf->after.state.ram[0x1e00]^=1;
        // Hold the running copy until its donor fails, so that its worker
        // could take the queued one only after that.
        if(fault("slow-stop") && from.done.rows)
            for(unsigned i=0;!failing;++i) {
                CHECK(i<20000);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        if(fault("drift") && from.done.rows && f==from.done.rows+2) ++from.total;
    }
    void hand(Route& from,unsigned f,Writer& writer) override {
        for(auto id:branches.list[from.id].children) {
            if(branches.list[id].frame!=f) continue;
            auto& to=*routes[id];
            for(const auto& probe:run.probes) attempt(from,to,f,writer,probe);
            branch(from,to,f,writer,{});
            branches.release(id);
        }
    }

    // Compare with a new checkpoint. Only a native lane fills its drum fields,
    // so never reuse a checkpoint that another lane wrote.
    static bool current(Machine& machine,const Snapshot& expected) {
        auto live=std::make_unique<Snapshot>();
        machine.checkpoint(*live);
        return Original::same(*live,expected);
    }

    // Change one counter in the copy only.
    static void damage(Pass& b,std::string_view probe) {
        if(probe=="edges") b.edges.insert(1,2);
        if(probe=="retirements") ++b.retired[0];
        if(probe=="transfers") ++b.transfers[{1,2}];
        if(probe=="interrupts") ++b.interrupts[{1,2}];
        if(probe=="destinations") ++b.destinations[1];
        if(probe=="selectors") b.selected.set(1,2);
        if(probe=="choices") ++b.choices[{1,2,3}];
        if(probe=="requests") ++b.requests[{1,2}];
        if(probe=="publications") ++b.pf->writes;
    }
    void attempt(Route& from,const Route& to,unsigned f,Writer& writer,const std::string& probe) {
        Route scratch;
        scratch.name=to.name;
        scratch.dir=to.dir;
        scratch.dir+="."+probe;
        scratch.image=to.image;
        scratch.pad=to.pad;
        auto pending=[&](bool on) {
            if(probe=="pending") for(auto& lane:from.lanes) lane->pf->after.state.dirty=on;
        };
        pending(true);
        try {branch(from,scratch,f,writer,probe);}
        catch(const std::runtime_error& e) {
            pending(false);
            say(to.name,"probe "+probe+": "+e.what());
            return;
        }
        throw std::runtime_error("Accepted probe "+probe);
    }
    // Damage that only later comparisons can find.
    void corrupt(Pass& b,unsigned lane) const {
        if(fault("publications-late")) ++b.pf->writes;
        if(fault("publications-reset")) b.pf->writes=0;
        const bool ram=fault("ram-all") || (fault("ram-one") && lane==1);
        const bool processor=fault("processor") && lane==1;
        const bool drums=fault("drums") && lane==1;
        if(!ram && !processor && !drums) return;
        auto snap=std::make_unique<Snapshot>(b.pf->after);
        if(ram) snap->state.ram[0x1e00]^=1;
        if(processor) snap->cpu.back()^=1;
        if(drums) ++snap->state.sound.drums.elapsed;
        b.machine.restore(*snap);
    }

    void branch(Route& from,Route& to,unsigned f,Writer& writer,std::string_view probe) {
        // The donor's row for this frame is now compared and on disk.
        to.done=writer.settle(f);
        if(to.done.rows!=f || to.done.events!=from.total) refuse(to.name,"event total");
        CHECK(fs::create_directory(to.dir));
        to.inherit(from,f,fault("row"));
        for(unsigned i=0;i<3;++i) {
            auto& a=*from.lanes[i];
            const auto& state=a.pf->after.state;
            if(state.dirty || state.saving) refuse(to.name,"cartridge save pending");
            // An ordinary submission leaves the prior frame's proof here.
            if(a.pf->count!=f || !current(a.machine,a.pf->after)) refuse(to.name,"outdated frame proof");
            // The latch state is older than any live machine. Only the row
            // just written can vouch for it.
            if(fault("boundary") && i==2) a.pf->boundary.ram[0x1e00]^=1;
            if(a.pf->fingerprint()!=writer.last_fingerprint()) refuse(to.name,"frame proof differs from its row");
            const auto folder=to.dir/std::to_string(i);
            CHECK(fs::create_directory(folder));
            // The backup and any other profile file, but never the lock.
            for(const auto& file:fs::directory_iterator(from.dir/std::to_string(i))) {
                if(file.path().extension()==".lock") continue;
                CHECK(file.is_regular_file() && fs::copy_file(file.path(),folder/file.path().filename()));
            }
            if(probe=="image") fs::remove(folder/"psii.sav");
            to.lanes[i]=make_lane(cart,to.pad,folder,i,run,probe=="mode");
            auto& b=*to.lanes[i];
            if(b.store.image()!=state.image) refuse(to.name,"store image");
            check_mode(b,i,run);
            static_cast<Observed&>(b)=a;
            *b.pf=*a.pf;
            b.machine.restore(a.pf->after);
            damage(b,probe);
            check_mode(b,i,run);
            if(!current(b.machine,a.pf->after)) refuse(to.name,"restored machine");
            if(const auto* field=b.differs(a)) refuse(to.name,field);
            if(const auto* field=differs(*b.pf,*a.pf)) refuse(to.name,field);
            corrupt(b,i);
        }
        to.total=from.total;
        if(fault("total")) ++to.total;
        if(fault("prior")) ++to.done.events;
        if(fault("samples")) ++to.done.samples;
        if(fault("reopen")) CHECK(fs::remove(to.dir/"ledger.txt") && fs::create_directory(to.dir/"ledger.txt"));
        say(to.name,"from "+from.name+" after frame "+std::to_string(f));
    }

public:
    Family(const Cartridge& rom,const fs::path& list,const fs::path& dir,const Run& options)
        :cart(rom),run(options),branches(list,initial(options.source),rom.id()) {
        CHECK(run.control && run.placement==place<Policy::Pair> && !run.limit && run.known.empty() &&
              !run.outputs && !run.drumProbe && !run.exchange && !run.shift && !run.reset);
        CHECK(run.fault.empty() || std::ranges::find(faults,run.fault)!=std::end(faults));
        for(const auto& name:run.probes) CHECK(std::ranges::find(probes,name)!=std::end(probes));
        CHECK(fs::is_directory(dir));
        for(auto& b:branches.list) {
            auto route=std::make_unique<Route>();
            route->id=routes.size();
            route->name=b.name;
            route->dir=dir/b.name;
            route->image=initial(run.source);
            route->pad=b.pad;
            route->end=b.pad.limit;
            CHECK(!fs::exists(route->dir));
            routes.push_back(std::move(route));
        }
    }
    void verify() {
        routes[0]->boot(cart,run);
        branches.run(run.jobs,[&](std::size_t id) {
            auto& route=*routes[id];
            say(route.name,"started at frame "+std::to_string(route.done.rows));
            replay(route,run,this);
            routes[id].reset(); // release its three consoles
        });
    }
};
} // namespace verification
