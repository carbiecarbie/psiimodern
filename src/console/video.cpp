// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/video.h"
#include <algorithm>
#include "console/bus.h"
#include <stdexcept>

namespace psii {
namespace {
constexpr unsigned vram=1,cram=3,vsram=5;
constexpr unsigned blank=0x08,vertical=0x80;
constexpr unsigned kind(unsigned code) { return code&15; }
constexpr Time slot_start(Time phase) { return phase&~Time{7}; }
}

bool Video::active() const {
    return display() && (row<lines() || row==511);
}

bool Video::refresh() const {
    if(slot==250) return !active();
    return slot<=unsigned(wide()?154:122) && slot%32==26;
}

bool Video::accessible() const {
    if(!active()) return !refresh();
    const unsigned end=wide()?160:128;
    if(slot<end) return slot%8==2 && !refresh();
    if(slot==end+1 || slot==end+2) return true;
    return wide()?slot==232:slot==145 || slot==243;
}

void Video::control(Word data) {
    if(second) {
        second=false;
        upper=(data&7)<<14;
        address=upper|(address&0x3fff);
        command=(command&3)|((data>>2)&0x1c);
        if((data&128) && (reg[1]&16)) {
            if(!(command&1)) throw std::logic_error("Unsupported DMA read command");
            command|=32;
            if(reg[23]&128) {
                if((reg[23]&64) || kind(command)!=vram)
                    throw std::logic_error("Unsupported internal DMA");
                armed=true;
            } else {
                if(kind(command)!=cram && kind(command)!=vram && kind(command)!=vsram)
                    throw std::logic_error("Unsupported external DMA");
                claim=phase+4;
            }
        }
        if(!(command&1)) {
            if(command!=0 && command!=4 && command!=8)
                throw std::logic_error("Unsupported video read source");
            reading=true;
            read_due=slot_start(phase+3)+8;
        }
        return;
    }
    reading=half_read=fetched=false;
    available=read_due=never;
    address=upper|(data&0x3fff);
    command=(command&0x3c)|(data>>14);
    if((data&0xc000)!=0x8000) {
        second=true;
        return;
    }
    const unsigned index=(data>>8)&31;
    if(!mode5() && index>10) return;
    if(index>=reg.size()) throw std::logic_error("Unsupported video register");
    const Byte value=data&255;
    if(index==1 && bool(value&64)!=display()) {
        if(value&64) {
            enable=phase;
            blank_from=never;
        } else blank_from=phase+61;
    }
    if((index==1 && (value&0x88)) || (index==12 && (value&14)) ||
       (index==0 && (value&16)) || (index==11 && (value&8)))
        throw std::logic_error("Unsupported video mode or interrupt");
    if(index==7) {
        auto& change=changes[cursor];
        if(change.when!=never) throw std::logic_error("Backdrop latch overflow");
        change={phase+13,static_cast<Byte>(value&63)};
        cursor=(cursor+1)%changes.size();
    }
    reg[index]=value;
}

void Video::push(Word data,Time eligible) {
    if(full()) throw std::logic_error("Full video FIFO");
    auto code=kind(command);
    if(code!=vram && code!=cram && code!=vsram)
        throw std::logic_error("Unsupported video write destination");
    fifo[(head+used++)&3]={code,address,data,eligible,false};
    address=(address+increment())&0x1ffff;
}

void Video::write(Word data) {
    second=false;
    push(data,slot_start(phase?phase-1:0)+16);
    if(armed) fill_word=data;
}

Video::Word Video::read() {
    if(!fetched) throw std::logic_error("Read before video buffer ready");
    fetched=false;
    half_read=false;
    reading=true;
    read_due=slot_start(phase+3)+8;
    return buffer;
}

Video::Word Video::status(Word open) {
    second=false;
    unsigned result=unsigned(!used && phase>empty_visible)*512u+unsigned(full())*256u;
    if(irq) result|=vertical;
    if(collision) result|=32;
    if(overflow) result|=64;
    if(vblank || !display()) result|=blank;
    if(hblank) result|=4;
    if(busy()) result|=2;
    collision=overflow=false;
    return video_status(result,open);
}

void Video::grant() {
    if(!request || granted) throw std::logic_error("Unexpected video bus grant");
    granted=true;
    request=false;
    first_source=slot_start(phase)+19;
}

void Video::finish_word() {
    const unsigned count=(length()-1)&65535;
    reg[19]=count&255;
    reg[20]=count>>8;
    if(!++reg[21]) ++reg[22];
    if(!count) {
        if(granted) release=true;
        fill=false;
        command&=31;
    }
}

void Video::write_byte(unsigned addr,Byte data) {
    addr&=65535;
    ram[addr]=data;
    const unsigned relative=addr-table();
    if(relative<640 && !(relative&4))
        sprite_cache[(relative/8)*4+relative%4]=data;
}

void Video::store(VideoHost& host) {
    auto& op=pending;
    writing=false;
    unsigned addr=op.address;
    unsigned value=op.word;
    if(op.code==vram) {
        addr=(addr^unsigned(!op.high))&65535;
        value=op.high?value>>8:value&255;
        write_byte(addr,value);
    } else if(op.code==cram) {
        addr&=126;
        value&=0xeee;
        palette[addr/2]=value;
    } else if(op.code==vsram) {
        addr&=126;
        value&=0x7ff;
        if(addr/2<scroll.size()) scroll[addr/2]=value;
    } else {
        throw std::logic_error("Invalid video queue entry");
    }
    report(host,VideoEvent::Store,addr,value);
}

void Video::fetch(VideoHost& host) {
    if(used && fifo[head].eligible<=phase) {
        auto& op=fifo[head];
        pending=op;
        writing=true;
        if(op.code==vram && !op.high) {
            op.high=true;
        } else {
            dirty=op.word;
            head=(head+1)&3;
            if(!--used) {
                empty_visible=phase+2;
                if(armed) {
                    fill=true;
                    armed=false;
                    report(host,VideoEvent::Fill,address,length());
                }
            }
        }
    } else if(fill && !used) {
        pending={vram,address,fill_word,phase,false};
        // The initial word uses both byte lanes. Consecutive fill bytes
        // take the high half of that word and use the opposite address.
        pending.word=fill_word>>8;
        writing=true;
        address=(address+increment())&0x1ffff;
        finish_word();
    } else if(reading && !used && phase>=read_due) {
        if(command==0 && !half_read) {
            read_low=ram[(address^1)&65535];
            half_read=true;
            return;
        }
        if(command==0) buffer=(ram[address&65535]<<8)|read_low;
        if(command==8) buffer=palette[(address>>1)&63]|(dirty&0xf111);
        if(command==4) {
            unsigned i=(address>>1)&63;
            buffer=scroll[i<40?i:0]|(dirty&0xf800);
        }
        available=phase+12;
        address=(address+increment())&0x1ffff;
        reading=false;
    }
}

void Video::transfer(VideoHost& host) {
    if(sub==0) {
        if(writing) store(host);
    }
    if(phase==claim) {
        claim=never;
        request=true;
        report(host,VideoEvent::BusRequest);
    }
    if(phase==available) {
        available=never;
        fetched=true;
        report(host,VideoEvent::Ready,address,buffer);
    }
    if(sub==3) {
        // The arbiter samples space before a simultaneous queue drain.
        if(granted && !full() && phase>=first_source && !refresh() && !refresh_last) {
            input=host.video_read(source());
            receiving=true;
            report(host,VideoEvent::Source,source(),input);
        }
        if(accessible()) fetch(host);
        refresh_last=refresh();
    }
    if(sub==7 && receiving) {
        receiving=false;
        push(input,phase+9);
        finish_word();
        if(release) {
            granted=release=false;
            report(host,VideoEvent::BusFree);
        }
    }
}

// One phase is half a serial VRAM clock. There are eight per two-pixel
// access slot. H40 lengthens its sync interval, preserving 3420 master
// clocks per complete line in both widths.
void Video::skip_idle(Time through) {
    // Only 0, 3 and 7 can change a pin absent a pending bus request.
    // Stop before any device callback or external observation. Keep
    // nonuniform sync intervals on the single-phase path.
    if(next>through || sub==0 || sub==3 || sub==7 || claim!=never ||
       (slot>=230 && slot<=246)) return;
    const unsigned last=sub<3 ? 3 : 7;
    const unsigned period=wide()?4:5;
    const unsigned n=static_cast<unsigned>(std::min<Time>(last-sub,1+(through-next)/period));
    sub+=n;
    phase+=n;
    next=later(next,n*period);
}

// A compact table of the last 26 H40 slots. Nonuniform subperiods in slots
// 230..246 use exactly the reference arithmetic, down to half ticks.
static constexpr auto sync_times=[]{
    std::array<unsigned,26*8+1> a{};
    for(unsigned i=0;i<26*8;i++){
        const unsigned slot=230+i/8, sub=i%8;
        unsigned extra=slot>246?0:(slot==230||slot==246?6:((slot-230)%4==0?4:8));
        a[i+1]=a[i]+4+((sub+1)*extra/8)-(sub*extra/8);
    }
    return a;
}();
Time Video::next_observable() const {
    if(!wide() || used || writing || reading || available!=never || claim!=never ||
       granted || fill || request || receiving || release || armed || half_read) return next;
    if((changes[0].when & changes[1].when & changes[2].when & changes[3].when)!=never) return next;
    const unsigned pw=reg[16]&3, ph=(reg[16]>>4)&3;
    if(pw==2 || ph==2 || pw+ph>3) return next;
    unsigned distance;
    if(slot>=6 && slot<165)distance=165-slot;
    else if(slot>=166 && slot<178)distance=178-slot;
    else if(slot>=1 && slot<5)distance=5-slot;
    else if(slot>=179 && slot<=182)distance=184-slot;
    else if(slot==229)distance=1;
    else if(slot>=230 && slot<=255)
        return later(next,sync_times.back()-sync_times[8*(slot-230)+sub]);
    else return next;
    return later(next,4*(distance*8-sub));
}
void Video::finish_span(Time until) {
    if(next>=until) return;
    if(until>next_observable()) throw std::logic_error("Video span crosses observable activity");
    if(slot>=230){
        unsigned first=8*(slot-230)+sub;
        const auto goal=sync_times[first]+until-next;
        auto j=goal==sync_times.back()?208u:
            unsigned(std::lower_bound(sync_times.begin()+first,sync_times.end(),goal)-sync_times.begin());
        if(j>208)throw std::logic_error("sync edge");
        next=later(next,sync_times[j]-sync_times[first]);
        phase+=j-first;slot=(230+j/8)&255;sub=j%8;
        return;
    }
    auto count=unsigned((until-next+3)/4);
    unsigned start=8*slot+sub, finish=start+count;
    const auto first=phase;
    if(line<224 && start<1380){
        unsigned a=std::max(25u,start/4), b=std::min(345u,finish/4);
        if(a<b)paint(a-25,b-25,first+(a*4+3-start));
    }
    phase=first+count;next=later(next,4*count);
    unsigned newSlot=finish/8;
    if(slot<=182 && newSlot>=183)newSlot+=46;
    slot=newSlot&255;sub=finish%8;
}

} // namespace psii
