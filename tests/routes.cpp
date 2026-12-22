// SPDX-License-Identifier: GPL-3.0-or-later
// Local endpoint evidence. The private table uses half master ticks throughout.
#include "app/replay.h"
#include "app/save_store.h"
#include "console/machine.h"
#include "check.h"
#include "reference_dump.h"
#include "original.h"
#include "replay/branches.h"
#include <chrono>
#include <fstream>
#include <iostream>

using namespace psii;
namespace {
// What the observer has accumulated since power-on. A branched capture copies
// all of it. The recording, save store and output files stay its own.
struct Seen {
    unsigned frames{}, writes{}, publications{}, stack{}, pc{}, sr{};
    Time request{never}, taken{never}, ack{never}, boundary{}, last{};
    bool handler{}, returning{};
    bool operator==(const Seen&) const = default;
};
struct Route final : Output, Observer, BoardObserver, Seen {
    SaveStore& store;
    Replay pad;
    std::ofstream log;
    std::unique_ptr<reference::Dump> dump;
    const Machine* machine_ptr{};

    Route(SaveStore& s, Replay input, const std::filesystem::path& table, bool more=false)
        : store(s), pad(std::move(input)), log(table,more ? std::ios::app : std::ios::trunc) {
        log.exceptions(std::ios::failbit | std::ios::badbit);
    }
    template<class... Fields> void row(char kind, Time t, Fields... fields) {
        log << kind << ' ' << frames << ' ' << t;
        ((log << ' ' << +fields), ...);
        log << '\n';
    }
    void video(const Machine& m, VideoEvent e) override {
        if (frames==pad.limit) return;
        if (dump) dump->video(m,e);
        if (e.kind==VideoEvent::Boundary) {
            const auto& v=m.live_video();
            CHECK(e.row==v.lines() && e.slot==(v.wide()?165:248));
            boundary=m.time();
        }
        if (e.kind==VideoEvent::Interrupt) request=m.time();
    }
    std::uint8_t frame(const Machine& m, unsigned i) override {
        const auto& s=m.state();
        CHECK(i==frames && boundary==m.time() && s.ports.buttons==pad.at(i));
        CHECK(i<=77 || boundary==last+steady_frame);
        last=boundary;
        if (dump) dump->frame(m,i);
        row('F',boundary,s.ports.buttons,s.byte(0xf600),s.word(0xc640),
            s.word(0xe40a),s.word(0xe40e),s.word(0xde54),s.word(0xde50),
            s.longword(0xcd00),s.word(0xf602),s.word(0xe428),s.word(0xfff0),
            s.word(0xf750),s.byte(0xc710),s.word(0xde10),s.word(0xde04));
        ++frames;
        // Only the physical pad changes, after the picture and state are sampled.
        return frames<pad.limit ? pad.at(frames) : 0;
    }
    void interrupt(const Machine& m, unsigned level, bool acknowledged) override {
        CHECK(level==6);
        if (acknowledged) {
            CHECK(taken<=m.time() && ack==never);
            ack=m.time();
        } else {
            CHECK(request<=m.time() && taken==never);
            taken=m.time();
        }
    }
    void dispatch(const Machine& m, unsigned address) override {
        const auto& cpu=m.main();
        if (returning) {
            CHECK(address==pc && cpu.getSR()==sr && cpu.getISP()==stack+6);
            row('T',m.time(),address);
            handler=false;
        }
        returning=handler && cpu.getIRD()==0x4e73;
        switch (address) {
        case 0x5a90: {
            CHECK(!handler && request<=taken && taken<=ack && ack<=m.time());
            handler=true;
            stack=cpu.getISP();
            const_cast<Machine&>(m).synchronize();
            if (dump) dump->entry(m);
            const auto& s=m.state();
            pc=s.longword(stack+2);
            sr=s.word(stack);
            row('H',m.time(),pc,sr,s.byte(0xf62a),s.longword(0xf636),request,taken,ack,
                s.byte(0xf600),s.word(0xf63a));
            request=taken=ack=never;
            break;
        }
        case 0x38fc:
            if ((cpu.getA(0)&65535)==0xe400) row('C',m.time());
            break;
        // Bracket both combat calls with their actual dispatch and caller stack.
        case 0x8768: case 0x876e: case 0x8774:
            row('L',m.time(),address,cpu.getISP());
            break;
        case 0x8a92: case 0xd700: case 0xd610: case 0xd712: case 0xd71e: case 0xd75c:
        case 0xd280: case 0xd288: case 0xd28c: case 0xd6d4: case 0xd6fe: case 0xf428:
            row('I',m.time(),address,cpu.getD(0));
            break;
        }
    }
    void access(const Machine& m, const MainCycle& op) override {
        if (frames==pad.limit) return;
        if (dump) dump->access(m,op);
        const auto a=op.address;
        if (!op.write && (a==0xa10003 || a==0xa10005)) {
            const_cast<Machine&>(m).synchronize();
            const auto& p=m.state().ports;
            unsigned port=(a-0xa10003)/2;
            CHECK(op.width==1 && m.time()>=last && p.buttons==pad.at(frames));
            row('R',m.time(),m.instruction(),port,p.direction[port],p.data[port],op.value);
        }
        if (!op.write) return;
        if (a>=0x200000 && a<0x204000) {
            CHECK(op.width==1 && (a&1));
            ++writes;
        }
        if (a>=0xe00000 && (a&65535)==0xf62a && m.instruction()!=0x5b10) {
            const_cast<Machine&>(m).synchronize();
            row('W',m.time(),m.instruction(),op.width,m.state().byte(0xf62a));
        }
    }
    void sound(const Machine& m,const SoundAccess& op) override {
        if (dump && frames<pad.limit) dump->sound(m,op);
    }
    void grant(const Machine& m,bool held) override {
        if (dump && frames<pad.limit) dump->grant(m,held);
    }
    void sound_at(Time,const SoundAccess&) override {}
    void sound_at_detail(Time t,const SoundAccess& op,std::uint16_t pc_at,bool) override {
        if (dump && frames<pad.limit) dump->sound_at(t,op,pc_at);
    }
    void grant_at(Time t,bool held) override {
        if (dump && frames<pad.limit) dump->grant_at(*machine_ptr,t,held);
    }
    void save(const Image& image) override {
        store.store(image);
        ++publications;
    }
};
}


namespace {
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;

// One recording, its cartridge store and its console.
struct Capture {
    fs::path root;
    std::unique_ptr<SaveStore> store;
    std::unique_ptr<Route> test;
    std::unique_ptr<Machine> m;
    Clock::time_point start=Clock::now();

    // Install the console under a new observer, still at power-on.
    void console(const Cartridge& cart,bool original) {
        m=std::make_unique<Machine>(cart,store->image(),*test,test.get());
        test->machine_ptr=m.get();
        if(original) Original::select(*m);
        else m->pipeline(test.get(),WorkerConfig{.synchronous=true});
    }
    void boot(const Cartridge& cart,const Image& image,Replay input,bool original,bool observe) {
        CHECK(!fs::exists(root/"route.txt") && input.original());
        store=std::make_unique<SaveStore>(root);
        CHECK(!store->used_backup() && store->image()==image);
        test=std::make_unique<Route>(*store,std::move(input),root/"route.txt");
        console(cart,original);
        m->buttons(test->pad.at(0));
        if(observe) test->dump=std::make_unique<reference::Dump>(root/"equivalent.bin",*m);
    }
    // Start where the donor has completed a whole instruction. Later events
    // of the one that latched the pad still belong to the shared stretch.
    void branch(const Cartridge& cart,Capture& from,const Replay& input) {
        auto snap=std::make_unique<Snapshot>();
        from.m->checkpoint(*snap);
        const auto& state=snap->state;
        const auto& name=root.filename().string();
        if(state.dirty || state.saving) verification::refuse(name,"cartridge save pending");
        CHECK(fs::create_directory(root));
        for(const char* file:{"psii.sav","psii.sav.bak"})
            if(fs::exists(from.root/file)) CHECK(fs::copy_file(from.root/file,root/file));
        store=std::make_unique<SaveStore>(root);
        CHECK(!store->used_backup());
        if(store->image()!=state.image) verification::refuse(name,"store image");
        from.test->log.flush();
        CHECK(fs::copy_file(from.root/"route.txt",root/"route.txt"));
        test=std::make_unique<Route>(*store,input,root/"route.txt",true);
        console(cart,false);
        static_cast<Seen&>(*test)=*from.test;
        m->restore(*snap);
        test->dump=std::make_unique<reference::Dump>(root/"equivalent.bin",*from.test->dump);
        auto live=std::make_unique<Snapshot>();
        m->checkpoint(*live);
        if(!Original::same(*live,*snap)) verification::refuse(name,"restored machine");
        if(!(static_cast<Seen&>(*test)==static_cast<Seen&>(*from.test)) || !test->dump->pending(*from.test->dump))
            verification::refuse(name,"observer");
    }
    void step() {
        m->step();
        CHECK(m->time()<(Time(test->pad.limit)+2)*steady_frame);
    }
    std::string finish(bool original) {
        m->synchronize();
        CHECK(m->state().sound.native==!original);
        CHECK(bool(m->state().sound.drums.elapsed)==!original);
        CHECK(bool(m->state().sound.cpu.checkpoint().core.cycle)==original);
        if(original) CHECK(m->executions()==Counts{});
        CHECK(!m->failed() && !m->state().resets && !test->handler);
        CHECK(m->state().image==store->image());
        // The attract and poll recordings never enter cartridge initialization.
        CHECK(consistent(store->image()) || (!test->writes && store->image()==blank_save()));
        test->row('E',test->last,test->writes,test->publications);
        test->log.close();
        if(test->dump) test->dump->close();
        std::ostringstream text;
        text<<test->frames<<" frames, "<<test->writes<<" cartridge writes, "
            <<test->publications<<" save callbacks, "
            <<std::chrono::duration<double>(Clock::now()-start).count()<<" s";
        return text.str();
    }
};

// Capture the listed recordings, running each shared stretch once.
void family(const Cartridge& cart,const fs::path& listing,const fs::path& root,unsigned jobs) {
    const auto image=blank_save();
    verification::Branches branches(listing,image,cart.id());
    std::vector<std::unique_ptr<Capture>> cases;
    CHECK(fs::is_directory(root));
    for(const auto& b:branches.list) {
        cases.push_back(std::make_unique<Capture>());
        cases.back()->root=root/b.name;
        CHECK(!fs::exists(cases.back()->root));
    }
    branches.run(jobs,[&](std::size_t id) {
        const auto& spec=branches.list[id];
        auto& run=*cases[id];
        run.start=Clock::now();
        if(!id) {
            CHECK(fs::create_directory(run.root));
            run.boot(cart,image,spec.pad,false,true);
        }
        const unsigned begin=run.test->frames;
        for(auto done=begin;done<spec.pad.limit;) {
            run.step();
            if(run.test->frames==done) continue;
            CHECK(run.test->frames==++done);
            branches.proceed();
            for(auto child:spec.children) if(branches.list[child].frame==done) {
                cases[child]->branch(cart,run,branches.list[child].pad);
                branches.release(child);
            }
        }
        const auto text=run.finish(false);
        verification::say(spec.name,text+", "+std::to_string(begin)+" inherited");
        cases[id].reset();
    });
}
}

int main(int argc,char** argv) try {
    if(argc==5 && std::string_view(argv[4])=="--family") {
        family(Cartridge::load(argv[1]),argv[2],argv[3],2);
        return 0;
    }
    const bool original=argc==5 && std::string_view(argv[4])=="--original";
    CHECK(argc==4 || original || (argc==5 && std::string_view(argv[4])=="--reference"));
    auto cart=Cartridge::load(argv[1]);
    Capture run;
    run.root=argv[3];
    const auto source=run.root/"psii.sav";
    auto image=fs::exists(source)?Replay::initial(source):blank_save();
    run.boot(cart,image,Replay::load(argv[2],image,cart.id()),original,argc==5);
    while(run.test->frames<run.test->pad.limit) run.step();
    std::cout<<run.finish(original)<<'\n';
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
