// SPDX-License-Identifier: GPL-3.0-or-later
// Compile this fixture once per engine. Compare the bus histories in
// separate processes, with no reference library on the converted side.
#include "console/sound_bus.h"
#include "console/cartridge.h"
#include "check.h"
#include <array>
#include <bit>
#include <iostream>
#include <vector>

using namespace psii;
namespace {
using Byte=std::uint8_t;
constexpr unsigned loaded=6830, command=0x1fff;
struct Hit {
#ifdef PSII_REFERENCE_BOARD
    SoundBus board{.native=false};
#else
    SoundBus board;
#endif
    std::array<Byte,8192> expected{};
    unsigned time{},fm=fm_step,port{},command_reads{},tail{},reads{},writes{};
    std::vector<Byte> data;
    Bytes history;
    std::vector<unsigned> locations;
    bool started{};
    void edge() {
        time+=z80_edge;
        while(fm<=time) {board.fm.tick();fm+=fm_step;}
        board.edge([&](SoundAccess op){
            auto a=op.address;
            for(unsigned shift:{0u,8u,16u,24u}) history.push_back(Byte(time>>shift));
            history.push_back(Byte(a));
            history.push_back(Byte(a>>8));
            history.push_back(op.write);
            history.push_back(op.value);
            if(a<0x4000) {
                CHECK(a<8192);
                if(op.write) {
                    CHECK((a>=0x1fec && a<0x1ff0) || a>=0x1ffd);
                    expected[a]=op.value;
                    if(a==command) {CHECK(!op.value);started=true;}
                } else {
                    ++reads;
                    CHECK(expected[a]==op.value);
                    if(a==command) ++command_reads;
                    if(a>=280 && a<0x1fec) {
                        locations.push_back(a);
                        tail+=a>=loaded;
                    }
                }
            } else if(op.write) {
                if(a==0x4000) port=op.value;
                else {
                    CHECK(a==0x4001);
                    if(port==0x2a) data.push_back(op.value);
                    else CHECK(port==0x2b);
                }
                ++writes;
            } else CHECK(a==0x4000);
        });
#ifdef PSII_REFERENCE_BOARD
        auto& core=board.cpu.checkpoint().core;
        CHECK(!core.iff1 && !core.iff2 && !core.nmi_pending && !core.halted);
#endif
    }
    void steps(unsigned n) {while(n--) edge();}
    void acquire() {
        board.control(0xa11100,true);
        for(unsigned n=0;n<80 && !board.pins.grant;++n) edge();
        CHECK(board.pins.grant);
    }
    void store(unsigned a,Byte byte) {
        CHECK(board.pins.grant);
        board.transfer({std::uint16_t(a),byte,true,true});
        expected[a&8191]=byte;
    }
    void start(const Cartridge& rom,Byte request,int history) {
        if(history==1) for(unsigned i=loaded;i<0x1fec;++i)
            board.ram[i]=expected[i]=Byte(17*i+29);
        steps(100);
        board.control(0xa11200,true);
        acquire();
        for(unsigned i=0;i<loaded;++i) store(i,rom.byte(0xbdc2a+i));
        board.control(0xa11200,false);
        steps(32);
        board.control(0xa11200,true);
        acquire();
        board.control(0xa11100,false);
        steps(2500);
        CHECK(command_reads && !started && !board.ram[command] && data.empty());
        acquire();
        if(history==2) {
            // Intervening writes through the mirror and a retained command.
            for(unsigned i=loaded;i<0x1fec;++i) store(i+8192,Byte(i*39+5));
        }
        store(command,request);
        if(history==2) {
            board.control(0xa11200,false);
            steps(48);
            CHECK(board.ram[command]==request);
            board.control(0xa11200,true);
            acquire();
            CHECK(board.ram[command]==request);
        }
        board.control(0xa11100,false);
    }
    void finish(unsigned base,unsigned count,unsigned divider) {
        unsigned idle=0;
        for(unsigned n=0;n<2000000 && idle<600;++n) {
            edge();
            if(data.size()==count) ++idle;
        }
        CHECK(started && idle==600 && data.size()==count && locations.size()==count);
        CHECK(board.ram==expected && !board.ram[command] && !board.ram[0x1ffd]);
        CHECK(board.ram[0x1ffe]==divider);
        for(unsigned i=0;i<count;++i) {
            CHECK(locations[i]==base+i);
            CHECK(data[i]==expected[base+i]/2);
        }
        CHECK(tail==(base+count>loaded ? base+count-loaded : 0));
    }
};
void prove(const Cartridge& rom) {
    // Seven low bits choose in ascending priority. High bit alone takes
    // the eighth setup. Read the parameters from the identified cartridge.
    constexpr unsigned sites[]{0xba,0xc5,0xa4,0x99,0xe6,0xd0,0xdb,0xaf};
    unsigned total=0,over=0;
    for(unsigned i=0;i<8;++i) {
        auto offset=0xbdc2a+sites[i];
        auto pair=[&](unsigned n){return rom.byte(offset+n)+256u*rom.byte(offset+n+1);};
        const auto base=pair(1),count=pair(4);
        std::array<std::vector<Byte>,3> heard;
        for(int history=0;history<3;++history) {
            Hit h;
            h.start(rom,Byte(0x80u|(1u<<i)),history);
            h.finish(base,count,rom.byte(offset+7));
            std::cout<<i<<' '<<history<<' '<<h.time<<' '<<sha256(h.history)<<'\n';
            heard[history]=std::move(h.data);
            total+=count;
            over+=h.tail;
            CHECK(h.tail==(i==4 ? 495u : 0u));
        }
        if(i==4) {
            CHECK(heard[0]!=heard[1] && heard[1]!=heard[2] && heard[0]!=heard[2]);
            for(unsigned k=0;k<count-495;++k) CHECK(heard[0][k]==heard[1][k] && heard[1][k]==heard[2][k]);
        } else CHECK(heard[0]==heard[1] && heard[1]==heard[2]);
    }
    for(unsigned value=0;value<256;++value) {
        Hit h;
        h.start(rom,Byte(value),0);
        h.steps(3200);
        if(value<128) {CHECK(!h.started && h.data.empty());continue;}
        unsigned i=std::countr_zero(value);
        CHECK(h.started && !h.data.empty());
        auto site=0xbdc2a+sites[i];
        CHECK(h.locations.front()==rom.byte(site+1)+256u*rom.byte(site+2));
        CHECK(h.board.ram[0x1ffe]==rom.byte(site+7));
    }
    std::cout<<rom.id()<<" 256 command values, 24 full hits, "<<total
        <<" sample writes, "<<over<<" past upload, history affects only the forced long setup\n";
}
}
int main(int argc,char** argv) try {
    CHECK(argc==3);
    for(int i=1;i<=2;++i) prove(Cartridge::load(argv[i]));
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
