// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/save_store.h"
#include "console/machine.h"
#include "check.h"
#include <iostream>
#include <fstream>
#include <map>
#include <chrono>
#include <string>
using namespace psii;
namespace {
struct Control final : Observer, Output, BoardObserver {
    SaveStore& store;
    unsigned writes{},flushes{},frames{},accesses{},saved_frame{};
    unsigned used{},menu{},destination=8;
    std::map<unsigned,unsigned> visits;
    std::vector<std::uint8_t> pads;
    bool restored{},cancel{},discarded{};
    explicit Control(SaveStore& opened):store(opened) {}
    void sound_at(Time,const SoundAccess&) override {}
    void grant_at(Time,bool) override {}
    void dispatch(const Machine& m,unsigned pc) override {
        switch(pc) {
        case 0x8a92:case 0xd700:case 0xd610:case 0xd712:case 0xd71e:case 0xd75c:
        case 0xd280:case 0xd288:case 0xd28c:case 0xd6d4:case 0xd6fe:
            ++visits[pc];
            if(pc==0xd610) saved_frame=frames;
            if(pc==0xd28c) destination=m.main().getD(0)&7;
            break;
        }
    }
    void access(const Machine& m,const MainCycle& op) override {
        if(!op.write && op.address>=0xa00000 && !accesses++) {
            CHECK(op.address==0xa10001 && op.width==1 && op.value==0xa0);
        }
        if(op.write && op.address>=0x200000 && op.address<0x204000) {
            CHECK(op.address%2 && op.width==1);
            ++writes;
            const_cast<Machine&>(m).synchronize();
            CHECK(m.state().image[(op.address-0x200001)/2]==op.value);
            if(cancel && writes==8192+500) throw std::runtime_error("Injected stop during save");
        }
    }
    std::uint8_t frame(const Machine& m,unsigned index) override {
        CHECK(frames++==index);
        const auto& state=m.state();
        menu=state.word(0xde54);
        restored|=visits.contains(0xd75c) && state.byte(0xf600)==12 && state.word(0xc640)==4 &&
                  state.word(0xe40a) && !state.word(0xf750) && !state.word(0xde04);
        return frames<pads.size()?pads[frames]:0;
    }
    void discard() override {discarded=true;}
    void save(const Image& image) override {
        CHECK(consistent(image));
        store.store(image);
        ++flushes;
    }
};
}
int main(int argc,char** argv) try {
    CHECK(argc==5);
    std::string name=argv[1];
    auto rom=Cartridge::load(argv[2]);
    auto started=std::chrono::steady_clock::now();
    SaveStore store(argv[3]);
    Image initial=store.image();
    Control test(store);
    test.cancel=name=="cancel";
    std::ifstream pads(argv[4],std::ios::binary);
    CHECK(pads);
    test.pads.assign(std::istreambuf_iterator<char>(pads),{});
    CHECK(!test.pads.empty());
    auto machine=std::make_unique<Machine>(rom,initial,test,&test);
    machine->pipeline(&test,WorkerConfig{.synchronous=true});
    try {
        while(test.frames<test.pads.size()) {
            machine->step();
            CHECK(machine->time()<(test.pads.size()+2)*steady_frame);
        }
    } catch(const std::exception& err) {
        std::string reason=err.what();
        if(!test.cancel || reason.find("Injected stop")==std::string::npos) throw;
        CHECK(reason.find("68000 PC")!=std::string::npos && reason.find("half tick")!=std::string::npos);
        CHECK(test.discarded && machine->failed() && test.flushes==1);
    }
    auto seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
    const auto& bytes=store.image();
    std::cout<<name<<" at "<<test.frames<<" frames, "<<test.writes<<" writes, "
             <<test.flushes<<" flushes, menu "<<test.menu<<", save frame "<<test.saved_frame
             <<", "<<seconds<<" s, SHA-256 "<<sha256(bytes)<<std::endl;
    CHECK(consistent(bytes) && test.accesses && test.visits[0xd700] && test.visits[0x8a92]);
    if(!test.cancel) {
        machine->synchronize();
        CHECK(machine->state().image==bytes);
    }
    if(name=="cold1" || name=="cold2") {
        const bool first=name=="cold1";
        CHECK(test.menu==0x37 && test.writes==(first?8192:0));
        CHECK(test.visits[0xd712]==(first?4:0));
        CHECK(test.flushes==unsigned(first));
        for(int i=0;i<4096;i+=1024) CHECK(!bytes[i+0x39c]);
    } else if(name=="save-revised" || test.cancel) {
        CHECK(test.saved_frame>4000 && test.cancel==test.discarded);
        if(!test.cancel) {
            CHECK(bytes[0x39c] && test.writes==10240 && test.flushes==2);
            for(int i=1024;i<4096;i+=1024) CHECK(!bytes[i+0x39c]);
        }
    } else if(name=="load") {
        CHECK(test.visits[0xd71e] && test.visits[0xd75c] && test.restored);
        CHECK(initial==bytes && !test.writes && !test.flushes);
    } else {
        CHECK(name=="primary" || name=="mirror");
        CHECK(test.visits[name=="primary"?0xd288:0xd280]);
        CHECK(test.destination==(name=="primary"?0:4));
        CHECK(test.writes==1024 && test.flushes==1);
    }
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
