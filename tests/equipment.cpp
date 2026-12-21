// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/replay.h"
#include "console/machine.h"
#include "equipment.h"
#include <fstream>
#include <iostream>
#include <string>

using namespace psii;
namespace {
struct Writes final : Output, Observer {
    Replay pad;
    unsigned frames{},reports{},strobes{};
    Time last{};
    unsigned target{};
    void save(const Image&) override {throw std::runtime_error("Unexpected save during exchange");}
    void rom_write(unsigned pc,unsigned address,Time t) override {
        ++reports;
        last=t;
        target=address;
        if(pad.limit) CHECK(pc==0xacfa && address==0x5b && frames==4577);
    }
    void access(const Machine& m,const MainCycle& op) override {
        if(!op.write || op.address>=0xc0000) return;
        ++strobes;
        CHECK(strobes==reports && m.time()==last && op.address==target);
        if(pad.limit) CHECK(op.width==1 && op.value==38);
    }
    std::uint8_t frame(const Machine& m,unsigned i) override {
        CHECK(i==frames);
        ++frames;
        const auto& s=m.state();
        constexpr unsigned member=0xc000+3*64;
        if(i==4574) CHECK(s.byte(member+35)==43 && s.word(member+30)==88);
        if(frames==pad.limit) {
            CHECK(s.byte(member+35)==46 && s.word(member+30)==92);
            CHECK(s.byte(member+41)==43 && s.byte(member+46)==(46|128));
            CHECK(s.byte(0xf600)==12 && !s.word(0xde54));
        }
        return frames<pad.limit?pad.at(frames):0;
    }
};

void bus(const Cartridge& rom) {
    Writes out;
    auto m=std::make_unique<Machine>(rom,blank_save(),out,&out);
    const auto before=rom.word(0x5a);
    m->advance(128*m68k_cycle);
    m->access({0x5a,0xa510,2,5,true});
    CHECK(m->time()==130*m68k_cycle && m->state().open==0xa510);
    m->access({0x5b,0x26,1,5,true});
    CHECK(m->state().open==0xa526);
    m->access({0x5a,0x14,1,5,true});
    CHECK(m->state().open==0x1426);
    CHECK(m->access({0x5a,0,2,5,false})==before);
    CHECK(rom.word(0x5a)==before && !m->state().dirty && m->state().image==blank_save());
    CHECK(out.strobes==3 && out.reports==3 && out.last==m->time());
    for(unsigned bad:{0xc0000u,0x200000u,0x204000u}) {
        bool failed=false;
        try {m->access({bad,1,1,5,true});}
        catch(const std::runtime_error&) {failed=true;}
        CHECK(failed && out.reports==3 && !m->state().dirty);
    }
}

void exchange(const Cartridge& rom,const std::filesystem::path& inputs) {
    Image image{};
    std::ifstream file(inputs/"mid.sav",std::ios::binary);
    CHECK(file.read(reinterpret_cast<char*>(image.data()),image.size()) && file.peek()==EOF && !file.bad());
    CHECK(sha256(image)=="0ee0e03698db55658696a0adb56064960a5eb543e650b15e5429649e20e9815c");
    Writes out;
    auto& pad=out.pad;
    pad=Replay::load(inputs/"mid.rec",image,rom.id());
    exchange_input(pad);
    auto m=std::make_unique<Machine>(rom,image,out,&out);
    m->buttons(pad.at(0));
    while(out.frames<pad.limit) m->step();
    CHECK(out.strobes==1 && out.reports==1 && m->state().image==image && !m->state().dirty);
    std::cout<<"Direct equipment exchange, 4876 frames, one ROM strobe and unchanged save\n";
}
}

void cartridge_writes(const Cartridge& rom,const std::filesystem::path& inputs) {
    bus(rom);
    if(!inputs.empty()) exchange(rom,inputs);
}
