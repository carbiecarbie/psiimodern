// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/video.h"
#include "check.h"
#include <iostream>
#include <vector>
#include <memory>

namespace {
using namespace psii;
struct Record {
    char tag;
    Time at;
    unsigned address,value;
    bool operator==(const Record&) const = default;
    friend std::ostream& operator<<(std::ostream& o,const Record& r) {
        return o<<r.tag<<' '<<r.at<<' '<<r.address<<' '<<r.value;
    }
};

struct Test : VideoHost {
    Video video;
    std::vector<Record> output;
    unsigned id{},length{};
    bool wide{},on{};
    void event(char type,unsigned a=0,unsigned b=0) {
        output.push_back({type,video.phase,a,b});
    }
    std::uint16_t video_read(unsigned a) override {
        return 0x202+((a>>1)&63)*2;
    }
    void video_event(VideoEvent e) override {
        if(e.kind==VideoEvent::Store && id!=2) event('W',e.address,e.value);
        if(e.kind==VideoEvent::Source) event('D',e.address,e.value);
        if(e.kind==VideoEvent::BusFree) event('E');
    }
    void tick() {
        auto p=video.phase;
        if(id==4 && video.sub==5 && video.refresh()) event('R',video.slot);
        video.step(*this);
        if(id>=5 && id<=9 && p>=103 && p<103+video.columns()*4 && (p-103)%4==0) {
            unsigned x=(p-103)/4;
            output.push_back({'X',p,x,video.image[4*320+x]});
        }
    }
    void idle(unsigned phases) {while(phases--) tick();}
    void port(bool control,bool write,unsigned value=0) {
        auto start=video.phase;
        unsigned wait=0;
        while(!control && (write?video.full():!video.can_read())) {
            CHECK(video.phase-start<4096);
            tick();
            wait=static_cast<unsigned>(video.phase-start)-1;
        }
        idle(video.phase==start?9:8);
        if(control) video.control(value);
        else if(write) video.write(value);
        else value=video.read();
        output.push_back({'A',start,wait,value});
        idle(12);
    }
    void ctrl(unsigned cmd) { port(true,true,cmd); }
    void data(unsigned value) {port(false,true,value);}
    void status(unsigned phases,bool vertical) {
        unsigned last=~0u;
        while(phases--) {
            tick();
            unsigned shown=video.status(0)&(vertical?0x8c:0x302);
            if(vertical && video.irq_enabled()) shown|=0x300;
            if(shown!=last) output.push_back({vertical?'V':'B',video.phase-1,shown,0});
            last=shown;
        }
    }

    void configure(unsigned h40,unsigned active) {
        wide=h40;
        on=active;
        length=wide?1680:1368;
        video.control(0x8004);
        video.control(active?0x8154:0x8114);
        video.control(wide?0x8c81:0x8c00);
        for(unsigned reg:{0x8f02,0x8230,0x8407,0x855c,0x8d3c}) video.control(reg);
        video.slot=0;video.row=4;
        video.hblank=true;video.vblank=false;
    }
    void dma(bool sprite,unsigned initial) {
        for(unsigned reg:{0x9320,0x9400,0x9500,0x96fc,0x977f}) video.control(reg);
        video.control(sprite?0x7800:0xc000);
        event('I',initial);
        video.control(sprite?0x82:0x80);
        for(unsigned p=0;p<6*length;p++) {
            const unsigned unit=wide?4:5;
            const unsigned clock=(initial+p*unit)%14;
            if(p>=24 && video.request && clock>=7 && clock<7+unit) {
                video.grant();
                event('G');
            }
            tick();
        }
        CHECK(!video.busy() && !video.length() && video.source()==0xfff840);
        CHECK(video.address==(sprite?0xb840:64));
        if(!sprite) for(unsigned i=0;i<32;i++) event('P',2*i,video.palette[i]);
    }
    void run(unsigned which,unsigned h40,unsigned active,unsigned initial) {
        id=which;
        configure(h40,active);
        switch(id) {
        case 0:
            video.control(0x4000); video.control(0);
            for(unsigned i=0;i<6;i++) data(0x1122+i);
            idle(200);
            ctrl(0);ctrl(0);
            port(false,false);port(false,false);
            idle(length*2);
            break;
        case 1:case 11:
            for(unsigned command:{0x9328,0x9400,0x9500,0x9600,0x9780,0x7000,0x80}) video.control(command);
            if(id==11) idle(62*8+2-9);
            data(0x1122);
            status(4*length,false);
            if(id==11) {
                unsigned at_poll=0;
                for(auto& row:output)
                    if(row.tag=='B' && row.at<62*8+2+28) at_poll=row.address;
                CHECK(at_poll==0x202);
            }
            CHECK(!video.busy() && !video.length() && video.reg[21]==40 && video.address==0x3052);
            break;
        case 2:case 3: dma(id==3,initial); break;
        case 4: idle(length);CHECK(video.next==ntsc_line);break;
        case 5:case 6:case 7:case 8:case 9:
            video.palette[0]=14;video.palette[1]=0xe00;
            video.palette[2]=0xe0;video.palette[3]=0xeee;
            if(id==6 || id==9) std::fill_n(video.ram.begin(),32,0x11);
            if(id==7 || id==8) {
                for(int i=0;i<32;i++) video.ram[32+i]=(i<16?0x11:0x22)+(i%2)*0x11;
            }
            if(id==7) {
                for(int i=0;i<64;i++) video.ram[0xc001+i*2]=1;
                video.ram[0xf001]=3;
                video.scroll[0]=2;
            }
            if(id==8) {
                const unsigned count=h40?21:17;
                for(unsigned i=0;i<count;i++) {
                    unsigned table=0xb800+8*i;
                    video.write_byte(table+1,128);
                    video.write_byte(table+3,i+1<count?i+1:0);
                    video.write_byte(table+5,1);
                    video.write_byte(table+6,(136+10*i)>>8);
                    video.write_byte(table+7,(136+10*i)&255);
                }
            }
            if(id==5) {idle(350);ctrl(0x8701);idle(320);ctrl(0x8700);}
            if(id==9) {idle(350);ctrl(0x8114);idle(320);ctrl(0x8154);}
            idle(length-video.phase);
            if(id==8) event('A',0,video.status(0));
            break;
        case 10:
            video.row=223;
            video.control(0x8174);
            status(2*length,true);
            break;
        default: throw std::logic_error("Invalid case");
        }
    }
};
}

int main() try {
    std::vector<Record> expected;
    unsigned cases=0,mismatches=0,events=0,h=0,on=0,id=0;
    auto compare=[&] {
        if(expected.empty()) return;
        auto trial=std::make_unique<Test>();
        trial->run(id,h,on,expected.front().tag=='I'?expected.front().address:0);
        const auto& actual=trial->output;
        const auto n=std::min(expected.size(),actual.size());
        auto mismatch=std::mismatch(expected.begin(),expected.begin()+n,actual.begin());
        unsigned k=mismatch.first-expected.begin();
        if(k!=n || expected.size()!=actual.size()) {
            std::cerr<<"Case "<<id<<" H"<<(h?40:32)<<" display "<<on<<", event "<<k<<'\n';
            if(k<expected.size()) std::cerr<<"  signals "<<expected[k]<<'\n';
            if(k<actual.size()) std::cerr<<"  player  "<<actual[k]<<'\n';
            ++mismatches;
        }
        ++cases;
        events+=expected.size();
        expected.clear();
    };
    Record row;
    while(std::cin>>row.tag>>row.at>>row.address>>row.value) {
        if(row.tag=='C') {
            compare();
            id=row.at;h=row.address;on=row.value;
        } else expected.push_back(row);
    }
    compare();
    std::cout<<cases<<" video cases, "<<events<<" signal events, "<<mismatches<<" discrepancies\n";
    CHECK(std::cin.eof() && cases==33 && !mismatches);
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
