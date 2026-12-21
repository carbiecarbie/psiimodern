// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/video.h"
#include <stdexcept>
#include <algorithm>

namespace psii {

[[gnu::always_inline]] inline Video::Pixel Video::plane(unsigned index,unsigned x,unsigned y) const {
    if(!index) {
        const auto window=[&](unsigned regno,unsigned pos,unsigned unit) {
            const unsigned split=(reg[regno]&31)*unit;
            return (pos>=split)==bool(reg[regno]&128);
        };
        if(window(17,x,16) || window(18,y,8)) {
            const unsigned base=(reg[3]&(wide()?0x3c:0x3e))*1024;
            const unsigned offset=(y/8)*(wide()?64:32)+x/8;
            return tile(word(base+2*offset),x,y);
        }
    }
    static constexpr unsigned sizes[]{32,64,0,128};
    unsigned w=sizes[reg[16]&3],h=sizes[(reg[16]>>4)&3];
    if(!w || !h || w*h>4096) throw std::logic_error("Unsupported plane size");
    unsigned px=x-hscroll[index];
    unsigned pos=index;
    if(reg[11]&4) {
        const unsigned shift=hscroll[index]&15;
        pos=x<shift ? 40 : ((x-shift)/16)*2+index;
    }
    const unsigned vertical=pos<40 ? scroll[pos] : wide()?(scroll[38]&scroll[39]):0;
    unsigned py=y+vertical;
    unsigned base=index ? (reg[4]&7)*8192 : (reg[2]&56)*1024;
    unsigned offset=((py/8)&(h-1))*w+((px/8)&(w-1));
    return tile(word(base+2*offset),px,py);
}

void Video::prepare_line(VideoHost& host) {
    sprites.fill({});
    if(!display()) return;
    unsigned y=line;
    switch(reg[11]&3) {
    case 0:y=0;break;
    case 1:y&=7;break;
    case 2:y&=~7u;break;
    }
    unsigned base=(reg[13]&63)*1024+y*4;
    hscroll={static_cast<Word>(word(base)&1023),static_cast<Word>(word(base+2)&1023)};

    unsigned id=0,count=0,cells=0;
    bool seen_nonzero=false;
    const unsigned limit=wide()?20:16;
    for(unsigned n=0;n<4*limit && id<4*limit;n++) {
        const auto* info=&sprite_cache[id*4];
        const unsigned entry=table()+8*id;
        const unsigned sy=((info[0]&1)<<8)|info[1];
        const unsigned rows=(info[2]&3)+1,cols=((info[2]>>2)&3)+1;
        const unsigned offset=line+128-sy;
        if(offset<rows*8) {
            if(++count>limit) {
                overflow=true;
                report(host,VideoEvent::SpriteLimit,id,count);
                break;
            }
            const unsigned sx=word(entry+6)&511;
            if(!sx && seen_nonzero) break;
            seen_nonzero|=sx!=0;
            const Word name=word(entry+4);
            const unsigned row=(name&4096)?rows-1-offset/8:offset/8;
            for(unsigned c=0;c<cols;c++) {
                if(++cells>limit*2) {
                    report(host,VideoEvent::SpriteLimit,id,cells);
                    return;
                }
                unsigned col=(name&2048)?cols-1-c:c;
                Word pattern=(name&0xf800)|((name+col*rows+row)&2047);
                for(unsigned dx=0;dx<8;dx++) {
                    const unsigned x=sx-128+c*8+dx;
                    if(x>=columns()) continue;
                    auto pixel=tile(pattern,dx,offset);
                    if(!pixel.ink) continue;
                    if(!sprites[x].ink) sprites[x]=pixel;
                    else if(!collision) {
                        collision=true;
                        report(host,VideoEvent::Collision,x,line);
                    }
                }
            }
        }
        id=info[3]&127;
        if(!id) break;
    }
}

// A quiet run has no writes, queued backdrop updates, DMA or status edges.
// Render the due dots only, in the same order. Use the exact pixel path for
// display transitions, column scroll, narrow windows or a masked left edge.
void Video::paint(unsigned l,unsigned r,Time first){
    auto* dest=image.data()+line*width;
    if(first>=blank_from || first+4*(r-l-1)<enable+61){
        std::fill(dest+l,dest+r,palette[backdrop]);return;
    }
    static constexpr unsigned size[]{32,64,0,128};
    unsigned w=size[reg[16]&3],h=size[(reg[16]>>4)&3];
    if((reg[11]&4)||(reg[0]&32)||!display()|| first<enable+121 ||
       first+4*(r-l-1)>=blank_from || r-l<10 || !w || !h || w*h>4096){
        for(unsigned x=l;x<r;x++){phase=first+4*(x-l);visible(x);}
        return;
    }
    std::array<Byte,320> layers[2];
    bool vwindow=(line>=(reg[18]&31u)*8)==bool(reg[18]&128);
    for(unsigned k=0;k<2;k++){
        unsigned y=line+scroll[k];
        unsigned base=k?(reg[4]&7)*8192u:(reg[2]&56)*1024u;
        unsigned origin=base+2*((y/8)&(h-1))*w;
        unsigned mask=w-1;
        unsigned scrollx=hscroll[k];
        for(unsigned x=l;x<r;){
            const bool win=!k && (vwindow || ((x>=(reg[17]&31u)*16)==bool(reg[17]&128)));
            const unsigned px=win?x:x-scrollx,py=win?line:y;
            const auto adr=win?((reg[3]&60)*1024+2*((line/8)*64+x/8)):(origin+2*((px/8)&mask));
            const Word name=word(adr);
            unsigned tileAddr=(name&2047)*32+4*((py^(name&4096?7:0))&7);
            unsigned row=(unsigned(ram[tileAddr])<<24)|(unsigned(ram[tileAddr+1])<<16)|
                         (unsigned(ram[tileAddr+2])<<8)|ram[tileAddr+3];
            const unsigned flags=((name>>9)&48)|((name>>8)&128);
            unsigned n=std::min(8-(px&7),r-x);
            if(!k)n=std::min(n,16-(x&15));
            const auto flip=name&2048?0u:7u;
            for(unsigned i=0;i<n;i++){
                unsigned shade=(row>>(4*(((px+i)&7)^flip)))&15;
                layers[k][x+i]=shade?flags|shade:0;
            }
            x+=n;
        }
    }
    for(unsigned x=l;x<r;x++){
        unsigned a=layers[0][x],b=layers[1][x],best=(a && (a>=128||b<128))?a:b;
        auto sp=sprites[x];
        if(sp.ink && (sp.priority||best<128))best=sp.ink;
        dest[x]=palette[best?(best&63):backdrop];
    }
}

} // namespace psii
