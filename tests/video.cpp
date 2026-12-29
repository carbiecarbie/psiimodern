// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/video.h"
#include "check.h"
#include <iostream>
#include <memory>
#include <random>
#include <string_view>
#include <vector>

using namespace psii;
namespace {
struct System final : VideoHost {
    Video v;
    unsigned tag=0;
    std::vector<VideoEvent> trace;
    std::uint16_t video_read(unsigned a) override {
        return (a^tag)&65535;
    }
    void video_event(VideoEvent e) override {trace.push_back(e);}
    void step() { v.step(*this); }
    void run(unsigned ticks) {while(ticks--) step();}
    template<class Predicate>
    void until(Predicate reached, unsigned limit=2000000) {
        while(!reached()) {
            CHECK(limit--);
            step();
        }
    }
    void start(unsigned t,bool wide=true) {
        tag=t;
        v.row=5;
        v.line=5;
        v.slot=0;
        v.vblank=false;
        v.control(0x8004);v.control(0x8154);
        v.control(wide?0x8c81:0x8c00);
        v.control(0x855c);v.control(0x8f02);
        v.control(0x8700|(t&63));
    }
    void same(const System& other) const {
        CHECK(tag==other.tag && v==other.v && trace==other.trace);
    }
    void restore_test(unsigned ticks) {
        auto resumed=std::make_unique<System>();
        resumed->v=v;
        resumed->tag=tag;
        resumed->trace=trace;
        run(ticks);
        resumed->run(ticks);
        same(*resumed);
    }
    void begin(unsigned code) {
        v.control(0x9320);v.control(0x9400);v.control(0x9500);v.control(0x96fc);
        v.control(code==2?0x9780:0x977f);
        v.control(code==1?0xc000:0x7800);
        v.control(code==1?0x80:0x82);
        if(code==2) v.write(tag);
        else {
            until([&]{return v.request;});
            run(16);
            v.grant();
        }
    }
};

void traffic() {
    auto sys=std::make_unique<System>();
    auto& v=sys->v;
    sys->start(0x5e42);
    CHECK((v.status(0x9400)&0xfc00)==0x9400);
    v.control(0x8f04);
    v.control(0x4200);v.control(0);
    for(int i=0;i<4;i++) v.write(0x2400+i);
    CHECK(v.full() && (v.status(0)&256));
    sys->restore_test(40);
    CHECK(v.full() && v.fifo[v.head].high);
    sys->until([&]{return !v.full();});
    v.write(0x7134);
    CHECK(v.address==0x214);
    sys->until([&]{return !v.used && !v.writing;});
    CHECK(v.word(0x210)==0x7134 && v.word(0x20e)==0);
    v.control(0x0200);v.control(0);
    sys->until([&]{return v.half_read;});
    sys->restore_test(300);
    CHECK(v.fetched);
    sys->restore_test(460);
    CHECK(v.read()==0x2400);
    sys->until([&]{return v.can_read();});
    CHECK(v.read()==0x2401);
    v.control(0x8f02);
    v.control(0x4001);v.control(0);
    v.write(0x1234);
    sys->until([&]{return !v.used && !v.writing;});
    CHECK(v.word(0)==0x3412);
}

void transfers(unsigned mode) {
    auto a=std::make_unique<System>(),b=std::make_unique<System>();
    auto solo=std::make_unique<System>();
    a->start(0x248e);b->start(0x6ac4,false);
    a->begin(mode);b->begin(mode);
    solo->start(a->tag);solo->begin(mode);
    if(mode!=2) {
        a->until([&]{return a->v.receiving;});
        solo->until([&]{return solo->v.receiving;});
    } else {
        a->until([&]{return a->v.fill;});
        solo->until([&]{return solo->v.fill;});
        CHECK(a->v.status(0)&2);
    }
    a->restore_test(200);
    solo->run(200);
    CHECK(a->v.busy() && a->v.length()<32);
    for(int i=0;i<11000;i++) {a->step(); b->step();}
    solo->run(11000);
    a->same(*solo);
    CHECK(!a->v.busy() && !a->v.length() && !b->v.length());
    CHECK(a->v.reg[21]==32 && b->v.reg[21]==32);
    if(mode==1) CHECK(a->v.palette!=b->v.palette);
    else CHECK(a->v.ram!=b->v.ram && a->v.sprite_cache!=b->v.sprite_cache);
    if(mode==2) {
        CHECK(a->v.address==0xb842 && a->v.ram[0xb841]==0x24);
        CHECK(!(a->v.status(0)&2));
    }
}

void frames() {
    auto a=std::make_unique<System>();
    a->until([&]{return a->v.row!=192;});
    CHECK(a->v.next==1205 && a->v.row==193);
    a->until([&]{return a->v.frames==1;});
    CHECK(a->v.next==steady_frame-2*2820+5);
    a->v.control(0x8004);a->v.control(0x8134);a->v.control(0x8c81);
    a->until([&]{return a->v.frames==3;});
    auto origin=a->v.next;
    for(unsigned i=1;i<=14;i++) {
        a->until([&]{return a->v.frames==3+i;});
        CHECK(a->v.next-origin==steady_frame*i);
        CHECK(a->v.irq_enabled());
        a->v.acknowledge();
    }
}

void chunks() {
    unsigned mode,lo,hi,source,dest,end;
    std::array<unsigned,5> regs{};
    for(int i=0;i<3;i++) {
        auto s=std::make_unique<System>();
        auto& v=s->v;
        s->start(0x2468);
        CHECK(std::cin>>mode>>lo>>hi);
        v.control(mode==2?0x8f01:0x8f02);
        for(unsigned j=0;j<5;j++) {
            CHECK(std::cin>>regs[j]);
            v.control(0x9300+j*256+regs[j]);
        }
        CHECK(std::cin>>dest>>source>>end);
        v.control(lo);
        v.control(hi);
        const auto count=v.length();
        if(mode==2) {
            CHECK(v.armed && (v.command&15)==1);
            v.write(0x3210);
        } else {
            CHECK(v.source()==source*2 && (v.command&15)==(mode?1:3));
            s->until([&]{return v.request;});
            v.grant();
        }
        CHECK(v.address==dest);
        s->until([&]{return !v.busy() && !v.used && !v.writing;},9000000);
        CHECK(!v.length() && (v.address&65535)==end);
        unsigned reads=0;
        for(auto e:s->trace) if(e.kind==VideoEvent::Source) {
            CHECK(e.address==2*(source+reads));
            ++reads;
        }
        CHECK(reads==(mode==2?0:count));
    }
    CHECK((std::cin>>std::ws).eof());
}

void priority() {
    auto a=std::make_unique<System>();
    auto& v=a->v;
    a->start(0);
    v.control(0x8230);v.control(0x8407);v.control(0x8d3c);
    v.palette[1]=0x0e;v.palette[2]=0xe0;v.palette[3]=0xe00;
    for(unsigned tile=1;tile<=3;tile++) std::fill_n(v.ram.begin()+tile*32,32,tile*17);
    for(unsigned i=0;i<16;i+=2) {
        v.ram[0xc001+i]=1;
        v.ram[0xe001+i]=2;
    }
    v.ram[0xe000]=128;
    v.ram[0xc004]=128;
    for(unsigned i=0;i<2;i++) {
        auto base=0xb800+i*8;
        v.write_byte(base+1,128);v.write_byte(base+3,1-i);
        v.write_byte(base+5,3);v.write_byte(base+7,144);
    }
    a->run(1650);
    CHECK(v.image[5*320]==0xe0 && v.image[5*320+8]==0x0e);
    CHECK(v.image[5*320+16]==0x0e && (v.status(0)&32));
    CHECK(!(v.status(0)&32));
}

// Randomized differential test verifying that finish_span()/paint() and
// sparse-sprite prepare_line() match per-dot step() bit-for-bit across
// scroll offsets, window splits, tile flips, priorities, and sprite spans.
void paint_differential() {
    std::mt19937 rng(0x71de0f45u);
    auto a=std::make_unique<System>(), b=std::make_unique<System>();
    for(unsigned round=0;round<60;++round) {
        a->v=Video{}; a->trace.clear();
        a->start(0x100+round);
        auto& v=a->v;
        v.control(0x8230); // Plane A at 0xc000
        v.control(0x8328); // Window at 0xa000
        v.control(0x8407); // Plane B at 0xe000
        v.control(0x8d3c); // HScroll at 0xf000
        static constexpr unsigned sizes[]{0x00,0x01,0x10,0x11,0x03,0x30};
        v.control(0x9000|sizes[rng()%6]);
        v.control(0x9100|(rng()&0x9f)); // random horizontal window split & side
        v.control(0x9200|(rng()&0x9f)); // random vertical window split & side
        v.backdrop=static_cast<Video::Byte>(rng()&63);
        for(unsigned i=0;i<64;++i) v.palette[i]=static_cast<Video::Word>((rng()&0xeee));
        v.scroll[0]=static_cast<Video::Word>(rng()&1023);
        v.scroll[1]=static_cast<Video::Word>(rng()&1023);
        // Populate pattern tiles 0..127 (leaving ~40% zero rows to test zero-skip)
        for(unsigned t=0;t<128;++t) {
            for(unsigned row=0;row<8;++row) {
                const bool zero=(rng()%5)<2;
                for(unsigned byte=0;byte<4;++byte)
                    v.ram[t*32+row*4+byte]=zero?0:static_cast<Video::Byte>(rng());
            }
        }
        // Populate nametables A, B, Window and hscroll
        for(unsigned addr=0xa000;addr<0x10000;addr+=2) {
            const unsigned entry=((rng()&1)<<15)|((rng()&3)<<13)|((rng()&3)<<11)|(rng()&127);
            v.ram[addr]=static_cast<Video::Byte>(entry>>8);
            v.ram[addr+1]=static_cast<Video::Byte>(entry);
        }
        // Random sprites on half the rounds (testing empty-line and active-line spans)
        const unsigned nspr=(round&1)?(1+rng()%12):0;
        for(unsigned i=0;i<nspr;++i) {
            const unsigned base=0xb800+i*8;
            const unsigned sy=128+(v.line-(rng()%8));
            const unsigned sx=120+(rng()%340);
            const unsigned sz=rng()&15;
            const unsigned link=(i+1<nspr)?(i+1):0;
            const unsigned pat=((rng()&1)<<15)|((rng()&3)<<13)|((rng()&3)<<11)|(rng()&127);
            v.write_byte(base+0,Video::Byte(sy>>8));
            v.write_byte(base+1,Video::Byte(sy));
            v.write_byte(base+2,Video::Byte(sz));
            v.write_byte(base+3,Video::Byte(link));
            v.write_byte(base+4,Video::Byte(pat>>8));
            v.write_byte(base+5,Video::Byte(pat));
            v.write_byte(base+6,Video::Byte(sx>>8));
            v.write_byte(base+7,Video::Byte(sx));
        }
        // Advance past enable pipeline delay into steady display
        a->run(200);
        b->v=a->v; b->trace=a->trace;
        // Run 3 scanlines: `a` via single-phase step(), `b` via next_observable/finish_span
        const Time target=a->v.next+3*ntsc_line;
        while(a->v.next<target) a->step();
        while(b->v.next<target) {
            const Time obs=b->v.next_observable();
            if(obs>b->v.next) {
                const Time stop=std::min(obs,target);
                // Also split spans at random mid-line boundaries to test partial tiles
                const Time mid=b->v.next+((rng()%64)+1)*4;
                b->v.finish_span(std::min(stop,mid));
            } else {
                b->step();
            }
        }
        CHECK(a->v==b->v && a->trace==b->trace);
    }
}
}

int main(int argc,char** argv) try {
    if(argc==2 && std::string_view(argv[1])=="--chunks") {chunks();return 0;}
    traffic();frames();priority();paint_differential();
    for(unsigned mode=0;mode<3;mode++) transfers(mode);
    return 0;
} catch (const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
