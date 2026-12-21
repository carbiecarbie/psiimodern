// SPDX-License-Identifier: GPL-3.0-or-later
// All four main/sound choices start independently. Nothing from the
// comparison drives a machine. The player has no selection interface.
#include "replay/pass.h"
#include "replay/compare.h"
#include <iostream>
#include <functional>

namespace {
using namespace verification;

struct Changes {
    int byte{-1};
    bool persistent{},reset{};
    unsigned faults{},retried{},requests{},uploads{},returnCount{};
    void operator()(Machine& m) {
        const auto pc=m.main().getPC();
        if(pc==0x5dba) ++requests;
        if(pc==0x5dda) ++uploads;
        if(pc==0x5e08) ++returnCount;
        if(pc==0x5ddc && m.main().getA(1)==0xa00000u+byte && faults) ++retried;
        if(pc!=0x5dde || byte<0 || m.main().getA(1)!=0xa00000u+byte) return;
        if(reset) {
            if(!faults) {m.reset();++faults;}
        } else if(!faults || persistent) {
            Original::disturb_upload(m,byte);
            ++faults;
        }
    }
};

void compare(Pass& base,Pass& lane,unsigned f,Time prior) {
    Position pos{f,base.pf->boundary.clock.now,prior};
    compare_steps(base.history,lane.history,pos,base.events,lane.events);
    pos.event+=base.begin-1;
    compare_frame(*base.pf,*lane.pf,pos,prior+base.events.size());
    CHECK(base.stereo==lane.stereo && base.store.image()==lane.store.image());
}

void matrix(const Cartridge& cart,const Replay& pad,const fs::path& root,bool single,
            int fault=-1,bool reset=false,bool persistent=false) {
    CHECK(fs::create_directory(root));
    std::array<DrumAudit,4> audits;
    std::array<std::unique_ptr<Pass>,4> lanes;
    std::array<Changes,4> changes;
    for(unsigned i=0;i<4;++i) {
        const bool reference=!(i&1),native=i&2;
        WorkerConfig config;
        config.audit=&audits[i];
        lanes[i]=std::make_unique<Pass>(cart,pad,root/std::to_string(i),true,
                                        single,config,reference,reference==native);
        auto& change=changes[i];
        change.byte=fault;change.reset=reset;change.persistent=persistent;
    }
    Time prior=0;
    unsigned hits=0,commands=0,reads=0;
    bool hitAfterCommand=false;
    auto& base=*lanes.front();
    unsigned limit=fault<0 ? pad.limit : reset ? 200 : 95;
    for(unsigned f=1;f<=limit;++f) {
        for(unsigned i=0;i<4;++i) lanes[i]->advance(f,std::ref(changes[i]));
        for(unsigned i=1;i<4;++i) compare(base,*lanes[i],f,prior);
        const auto& original=audits.front().original;
        for(unsigned i=0;i<4;++i) {
            CHECK(audits[i].count==audits[0].count);
            if(i<2) CHECK(audits[i].original.size()==original.size() && audits[i].native.empty());
            else {
                const auto& actual=audits[i].native;
                const auto& control=audits[i-2].original;
                CHECK(audits[i].original.empty() && actual.size()==original.size());
                for(unsigned k=0;k<actual.size();++k) {
                    CHECK(original[k].first==actual[k].first && control[k].first==actual[k].first);
                    CHECK(audits[2].native[k]==actual[k]);
                    drum_test::inspect(control[k].second,actual[k].second,
                        {f,actual[k].second.completed,control[k].first});
                }
            }
        }
        for(auto& audit:audits) {audit.native.clear();audit.original.clear();}
        for(auto& e:base.events) {
            if(e.kind==Event::Sound && e.a==0x4001 && e.c && !e.d) {
                ++hits;
                if(commands) hitAfterCommand=true;
            }
            if(e.kind==Event::Main && e.pc==0xb99ce && e.a==0xa01fff) ++commands;
            if(hitAfterCommand && e.kind==Event::Main && e.a==0xa10003 && !(e.d&256)) ++reads;
        }
        prior+=base.events.size();
        for(auto& lane:lanes) lane->events.clear();
    }
    for(unsigned i=0;i<4;++i) {
        auto& p=*lanes[i];
        auto& change=changes[i];
        const auto& s=p.pf->after.state;
        CHECK(s.sound.native==bool(i&2) && s.resets==unsigned(reset));
        if(i&2) {
            CHECK(s.sound.drums.elapsed && !s.sound.cpu.checkpoint().core.cycle);
        } else CHECK(s.sound.cpu.checkpoint().core.cycle && !s.sound.drums.elapsed);
        if(!(i&1)) CHECK(p.machine.executions()==Counts{});
        else {
            CHECK(p.retired[unsigned(Routine::Upload)]>0);
            if(fault<0) CHECK(p.retired[unsigned(Routine::Driver)]>0);
        }
        if(persistent) {
            CHECK(change.faults>10 && change.retried && !change.returnCount &&
                  change.uploads==unsigned(fault)+1);
        } else {
            CHECK(change.faults==unsigned(fault>=0) && change.returnCount==1);
            CHECK(change.requests==1+unsigned(reset));
            if(!reset) CHECK(change.uploads==6830 && change.retried==unsigned(fault>=0));
            for(unsigned j=0;j<6830;++j) CHECK(s.sound.ram[j]==cart.byte(0xbdc2a+j));
        }
    }
    if(fault<0) CHECK(hits>1 && commands && hitAfterCommand && reads && audits[0].count>0);
    std::cout<<(single?"single":"worker")<<" four paths, "<<limit<<" frames, "
             <<prior<<" events, "<<audits[0].count<<" sound instructions, byte "<<fault
             <<", "<<changes[0].faults<<" perturbations, "
             <<hits<<" FM data writes, "<<commands<<" commands, "<<reads<<" subsequent pad reads\n";
}

struct Holder : Output, Observer {
    SaveStore& disk;
    unsigned written{},discarded{};
    Machine* rogue{};
    explicit Holder(SaveStore& store):disk(store){}
    void dispatch(const Machine&,unsigned) override {
        if(rogue) Original::unapproved_write(*rogue);
    }
    void save(const Image& image) override {disk.store(image);++written;}
    void discard() override {++discarded;}
};
void failures(const Cartridge& cart,const fs::path& folder) {
    Image last{},next{};
    next[0]=next[4096]=next[0x39f]=next[4096+0x39f]=1;
    // A test checkpoint belongs to its own engine even if both boards
    // are at power on. Neither direction may silently change the engine.
    {
        Output host;
        auto native=std::make_unique<Machine>(cart,last,host);
        auto control=std::make_unique<Machine>(cart,last,host);
        Original::reference_drums(*control);
        auto attempt=[](Machine& src,Machine& dst,bool altered) {
            const bool engine=dst.state().sound.native;
            auto snap=std::make_unique<Snapshot>();
            src.checkpoint(*snap);
            if(altered) snap->state.sound.native=!snap->state.sound.native;
            try {dst.restore(*snap);}
            catch(const std::logic_error& e) {
                CHECK(std::string_view(e.what())=="Wrong drum engine for checkpoint");
                CHECK(dst.state().sound.native==engine);
                dst.checkpoint(*snap);
                dst.restore(*snap);
                CHECK(dst.state().sound.native==engine);
                return;
            }
            throw std::logic_error("Accepted cross-engine restore");
        };
        for(bool altered:{false,true}) {
            attempt(*native,*control,altered);
            attempt(*control,*native,altered);
        }
        attempt(*control,*control,true);
        attempt(*native,*native,true);
    }
    for(int which=0;which<11;++which) {
        auto path=folder/std::to_string(which);
        {
            SaveStore disk(path);
            disk.store(last);
            Holder host(disk);
            auto m=std::make_unique<Machine>(cart,last,host,which==10?&host:nullptr,which==10);
            CHECK(m->state().sound.native);
            if(which!=10) m->pipeline();
            if(which>=9) {
                while(m->main().getPC()!=(which==9 ? 0x5ddc : 0x5dde)) {
                    m->step();
                    CHECK(m->time()<90*steady_frame);
                }
                CHECK(!host.written && disk.image()==last);
            }
            auto snap=std::make_unique<Snapshot>();
            m->checkpoint(*snap);
            switch(which) {
            case 1: snap->state.sound.drums.pc=42;break;
            case 2: ++snap->state.sound.ram[23];break;
            case 3: ++snap->state.sound.ram[0x1fee];break;
            case 4: ++snap->state.sound.drums.returnTo;break;
            case 5: ++snap->state.sound.drums.tick;break;
            }
            m->restore(*snap);
            if(which>=6 && which<=8) Original::damage_worker(*m,which-6);
            if(which==9) Original::corrupt_loader_byte(*m);
            if(which==10) host.rogue=m.get();
            Original::awaiting_publication(*m,next);
            bool rejected=false;
            try {m->step();}
            catch(const std::runtime_error& e) {
                std::string msg=e.what();
                const char* expected=which<=5 ? "Changed drum checkpoint" :
                    which==6 ? "Unmapped drum entry" : which==7 ? "Undeclared drum transfer" :
                    which==8 ? "Drum program cannot modify itself" : "Unexpected change to uploaded drum program";
                CHECK(msg.starts_with(expected));
                rejected=true;
            }
            CHECK(rejected==bool(which) && rejected==m->failed());
            CHECK(host.written==!which && host.discarded==bool(which));
            CHECK(disk.image()==(which ? last : next));
        }
        CHECK(Replay::initial(path/"psii.sav")== (which ? last : next));
    }
    std::cout<<"Six engine selection refusals, five damaged checkpoints, three worker failures, "
             <<"two illegal main writes and successful publication verified\n";
}
}
int main(int argc,char** argv) try {
    CHECK(argc==5);
    auto cart=Cartridge::load(argv[1]);
    auto pad=Replay::load(argv[2],blank_save(),cart.id());
    CHECK(pad.original() && pad.limit>=500);
    fs::path root=argv[3];
    CHECK(fs::create_directory(root));
    auto mode=std::string_view(argv[4]);
    if(mode=="failure") failures(cart,root);
    else {
        bool single=mode=="single";
        CHECK(single || mode=="worker");
        for(int byte:{0,3415,6829}) matrix(cart,pad,root/std::to_string(byte),single,byte);
        matrix(cart,pad,root/"retry",single,0,false,true);
        matrix(cart,pad,root/"reset",single,2111,true);
        matrix(cart,pad,root/"play",single);
    }
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
