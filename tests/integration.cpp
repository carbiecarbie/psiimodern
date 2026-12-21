// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/machine.h"
#include "check.h"
#include "original.h"
#include <cstring>
#include <iostream>
#include <memory>

using namespace psii;
namespace {
struct Record {
    Time at;
    unsigned pc,tag,a,b,c;
    bool operator==(const Record&) const = default;
};

struct Beam {
    Time write{},next{};
    unsigned row{},slot{},sub{};
    bool operator==(const Beam&) const = default;
};

struct Host final : Observer, Output {
    std::vector<Record> records;
    std::vector<Stereo> samples;
    std::vector<Time> frames;
    std::vector<Image> images;
    std::vector<Record> cold;
    Beam width_change{};
    bool released{};
    std::uint8_t mask{};
    bool observing{};
    void sample(Stereo s) override {if(observing) samples.push_back(s);}
    void save(const Image& image) override {images.push_back(image);}
    std::uint8_t frame(const Machine& m,unsigned index) override {
        frames.push_back(m.time());
        return (index&1)?mask:0;
    }
    void add(const Machine& m,unsigned tag,unsigned a=0,unsigned b=0,unsigned c=0) {
        if(observing) records.push_back({m.time(),m.instruction(),tag,a,b,c});
    }
    void access(const Machine& m,const MainCycle& op) override {
        add(m,1,op.address,op.value,op.width|(op.write<<8));
        if(!op.write) return;
        if(!released && (op.address==0xa11100 || op.address==0xa11200)) {
            CHECK(op.width==2);
            cold.push_back({m.state().clock.input,m.instruction(),op.address,unsigned(op.value)>>8,0,0});
            if(op.address==0xa11100 && !op.value) released=true;
        }
        if(!width_change.next && op.address==0xc00004 && (op.value&0xff01)==0x8c01) {
            const auto& v=m.state().video;
            CHECK(op.width==2 && v.wide() && v.frames==77);
            width_change={m.time(),v.next,v.row,v.slot,v.sub};
        }
    }
    void sound(const Machine& m,const SoundAccess& op) override {
        add(m,2,op.address,op.value,op.main+2*op.write);
    }
    void grant(const Machine& m,bool grant) override {
        add(m,3,grant);
        if(!released) {
            const auto& pins=m.state().sound.pins;
            cold.push_back({m.time(),m.instruction(),3,grant,pins.request,pins.reset});
        }
    }
    void video(const Machine& m,VideoEvent e) override {add(m,4,e.kind,e.address,e.value);}
    void interrupt(const Machine& m,unsigned level,bool ack) override {add(m,5,level,ack);}
    void dispatch(const Machine& m,unsigned) override {add(m,6,m.main().getSR(),m.main().sampled_level());}
    void clear() {samples.clear();records.clear();}
};

struct Pair {
    Host h;
    Machine m;
    Pair(const Cartridge& rom,bool slow):m(rom,blank_save(),h,&h,slow) {}
    void check(Pair& other) {
        CHECK(m.state()==other.m.state());
        CHECK(m.main().registers()==other.m.main().registers());
        CHECK(m.main().sampled_level()==other.m.main().sampled_level());
        CHECK(h.records==other.h.records && h.samples==other.h.samples);
        CHECK(h.images==other.h.images && h.frames==other.h.frames);
        CHECK(h.cold==other.h.cold && h.released==other.h.released);
        CHECK(h.width_change==other.h.width_change);
        h.clear();other.h.clear();
    }
};

void pad() {
    Ports p;
    CHECK(p.read(0)==0xa0 && !p.read(6));
    p.write(4,64);
    p.buttons=0xff;
    p.write(1,64);
    CHECK(p.read(1)==64);
    p.write(1,0);
    CHECK(p.read(1)==0);
    p.buttons=16|32|128;
    CHECK(p.read(1)==3);
    p.write(1,64);
    CHECK(p.read(1)==0x6f);
    CHECK(p.read(2)==0x7f);
    p.write(6,64);
    CHECK(p.read(6)==64);
    p.buttons=0;
    CHECK(p.read(1)==0x7f);
}

void cold_bus(const Host& h) {
    // During the first request software restarts the Z80 without dropping
    // BUSREQ. Check the release and re-grant within that single request.
    const auto& events=h.cold;
    CHECK(h.released && events.size()==8);
    for(unsigned i=1;i<events.size();i++) CHECK(events[i-1].at<events[i].at);
    auto control=[&](unsigned i,unsigned pc,unsigned address,unsigned bit) {
        const auto& e=events[i];
        CHECK(e.tag==address && e.pc==pc && e.a==bit);
    };
    auto grant=[&](unsigned i,bool held,bool reset) {
        const auto& e=events[i];
        CHECK(e.tag==3 && e.a==held && e.b && e.c==reset);
    };
    control(0,0x5dba,0xa11100,1);
    control(1,0x5dc2,0xa11200,1);
    grant(2,true,false);
    control(3,0x5de8,0xa11200,0);
    grant(4,false,true);
    control(5,0x5df8,0xa11200,1);
    grant(6,true,false);
    control(7,0x5e00,0xa11100,0);
}

void first_wide_frame(const Host& h) {
    // Frame 76 ended at H248. Until the width write, each serial half
    // clock costs five half master ticks. H40 then takes four. Whole
    // intervening lines cost the same in both modes. Both writes land
    // before H165 and outside the nonuniform horizontal sync interval.
    const Time origin=h.frames.at(76)+(256-248)*8*5;
    auto boundary=[&](const Beam& b) {
        CHECK(b.row>=1 && b.row<224 && b.slot<133 && b.sub<8);
        const Time position=8*b.slot+b.sub;
        const Time lines=262-192+b.row;
        CHECK(b.next==origin+lines*ntsc_line+5*position);
        return b.next+(165*8-position)*4+(223-b.row)*ntsc_line;
    };
    const auto& local=h.width_change;
    CHECK(local.write<local.next && local.next-local.write<=5);
    CHECK(boundary(local)==h.frames.at(77));
    // v3 completed write at V117 H25. BlastEm advances to a whole slot
    // for control writes. Preserve the separate times on both machines.
    constexpr Time stamp=139264888;
    const Beam blast{stamp,origin+((stamp-origin+39)/40)*40,117,25,0};
    CHECK(boundary(blast)==139994440);
    const auto delta=std::int64_t(boundary(local))-std::int64_t(boundary(blast));
    CHECK(delta==std::int64_t(8*local.slot+local.sub)-std::int64_t(8*blast.slot+blast.sub));
    CHECK(delta==17);
    std::cout<<"Width transition at V"<<local.row<<" H"<<local.slot<<" phase "<<local.sub
             <<", boundary difference "<<delta<<" half ticks\n";
}

// Stop inside the callback, before a later synchronization can mask a stale clock.
void sound_cuts(const Cartridge& rom) {
    struct Cut final : Output, Observer {
        unsigned reads{};
        bool inject{};
        void sound(const Machine& m,const SoundAccess& op) override {
            const auto& s=m.state();
            CHECK(!op.write && m.time()==30+120*reads);
            CHECK(s.clock.z80==m.time()+z80_edge);
            CHECK(s.clock.video==s.video.next && s.video.next>m.time());
            if(inject) throw std::runtime_error("injected sound fault");
            CHECK(s.sound.drums.lines.read && s.sound.drums.falling);
            CHECK(s.sound.drums.elapsed==m.time()/z80_edge);
            ++reads;
        }
    };
    for(bool control:{false,true}) for(bool original:{false,true}) {
        Cut cut;
        cut.inject=original;
        auto m=std::make_unique<Machine>(rom,blank_save(),cut,&cut,control);
        if(original) Original::reference_drums(*m);
        m->access({0xc00004,0x8154,2,5,true});
        m->access({0xc00004,0x8c81,2,5,true});
        m->access({0xa11200,0x100,2,5,true});
        try {
            m->advance(270);
            CHECK(!original && cut.reads==3);
        } catch(const std::runtime_error& e) {
            CHECK(original && m->time()==30 && std::string_view(e.what())=="injected sound fault");
        }
    }
}

void init(const Cartridge& rom) {
    auto a=std::make_unique<Pair>(rom,false),b=std::make_unique<Pair>(rom,true);
    const auto& s=a->m.state();
    CHECK(s.sound.native && s.sound.drums==Drums{} && s.sound.drums.flags==64);
    CHECK(s.sound.cpu.checkpoint().core.rf[RFP_AF]==64);
    for(unsigned i=0;i<std::size(s.sound.cpu.checkpoint().core.rf);i++)
        if(i!=RFP_AF) CHECK(!s.sound.cpu.checkpoint().core.rf[i]);
    CHECK(s.clock.now==0 && s.sound.fm==Fm{} && s.sound.psg==Psg{});
    CHECK(s.video==Video{} && s.image==blank_save());
    CHECK(std::all_of(s.ram.begin(),s.ram.end(),[](auto x){return !x;}));
    CHECK(std::all_of(s.sound.ram.begin(),s.sound.ram.end(),[](auto x){return !x;}));
    while(s.video.frames<115) {
        a->m.step();
        b->m.step();
        if(a->h.frames.size()!=b->h.frames.size()) throw std::runtime_error("Frame drift");
    }
    a->check(*b);
    CHECK(a->h.frames[0]==steady_frame-5640);
    CHECK(s.video.wide());
    cold_bus(a->h);
    CHECK(s.sound.drums.completed && !s.sound.cpu.checkpoint().core.cycle);
    first_wide_frame(a->h);
    auto snapshot=std::make_unique<Snapshot>();
    a->m.checkpoint(*snapshot);
    // Restore to fresh cores, interleave two systems with different
    // phases, memories, input latches, save buffers and audio.
    auto c=std::make_unique<Pair>(rom,false),d=std::make_unique<Pair>(rom,true);
    auto& copy=snapshot->state;
    copy.clock.z80+=7;copy.clock.fm+=1;copy.clock.psg+=13;
    copy.clock.video+=3;copy.video.next+=3;
    copy.image.fill(0);
    copy.dirty=true;
    copy.ram[0x1e00]^=0x8d;
    copy.sound.ram[0x1e00]^=0x77;
    copy.sound.psg.write(0x87);copy.sound.psg.write(0x90);
    c->m.restore(*snapshot);d->m.restore(*snapshot);
    c->h.mask=d->h.mask=1;
    a->h.observing=b->h.observing=c->h.observing=d->h.observing=true;
    for(unsigned j=0;j<14;j++) {
        auto target=116+j;
        while(a->m.state().video.frames<target || c->m.state().video.frames<target) {
            if(a->m.state().video.frames<target) a->m.step();
            if(c->m.state().video.frames<target) c->m.step();
        }
        while(b->m.state().video.frames<target) b->m.step();
        while(d->m.state().video.frames<target) d->m.step();
        CHECK(a->h.frames.back()+3==c->h.frames.back());
        CHECK(a->h.frames.back()==a->h.frames[114]+(j+1)*steady_frame);
        CHECK(a->h.samples!=c->h.samples && a->h.records!=c->h.records);
        a->check(*b);c->check(*d);
    }
    CHECK(a->h.images.empty() && c->h.images.size()==1 && c->h.images[0]==Image{});
    CHECK(a->m.state().image==blank_save());
    std::cout<<"115 continuous frames and 14 settled frames on each phase, all device states match\n";
}
}
void cartridge_writes(const Cartridge& rom,const std::filesystem::path& inputs);
int main(int argc,char** argv) try {
    CHECK(argc==2 || argc==3);
    pad();
    const auto rom=Cartridge::load(argv[1]);
    cartridge_writes(rom,argc==3?argv[2]:"");
    sound_cuts(rom);
    init(rom);
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
