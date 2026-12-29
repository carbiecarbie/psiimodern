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

void Video::measure_sprites() {
    sprite_min=width;
    sprite_max=0;
    for(unsigned x=0;x<width;++x) if(sprites[x]!=Pixel{}) {
        if(sprite_min==width) sprite_min=Word(x);
        sprite_max=Word(x+1);
    }
}

void Video::prepare_line(VideoHost& host) {
    // Only clear the span written by the previous line; all other entries are already zero.
    if(sprite_min<sprite_max) {
        std::fill(sprites.begin()+sprite_min,sprites.begin()+sprite_max,Pixel{});
        sprite_min=width;
        sprite_max=0;
    }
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
    const unsigned cols_max=columns();
    const unsigned limit=wide()?20:16;
    const unsigned tbl=table();
    for(unsigned n=0;n<4*limit && id<4*limit;n++) {
        const auto* info=&sprite_cache[id*4];
        const unsigned sy=((info[0]&1)<<8)|info[1];
        const unsigned rows=(info[2]&3)+1;
        const unsigned offset=line+128-sy;
        if(offset<rows*8) {
            if(++count>limit) {
                overflow=true;
                report(host,VideoEvent::SpriteLimit,id,count);
                break;
            }
            const unsigned entry=tbl+8*id;
            const unsigned sx=word(entry+6)&511;
            if(!sx && seen_nonzero) break;
            seen_nonzero|=sx!=0;
            const unsigned cols=((info[2]>>2)&3)+1;
            const Word name=word(entry+4);
            const unsigned row=(name&4096)?rows-1-offset/8:offset/8;
            const unsigned yrow=((name&4096)?(offset^7):offset)&7;
            const bool hflip=(name&2048)!=0;
            const Byte pal=static_cast<Byte>((name>>9)&48);
            const bool prio=(name&0x8000)!=0;
            for(unsigned c=0;c<cols;c++) {
                if(++cells>limit*2) {
                    report(host,VideoEvent::SpriteLimit,id,cells);
                    return;
                }
                const unsigned col=hflip?cols-1-c:c;
                const unsigned addr=((name+col*rows+row)&2047)*32+yrow*4;
                const unsigned b0=ram[addr],b1=ram[addr+1],b2=ram[addr+2],b3=ram[addr+3];
                if(!(b0|b1|b2|b3)) continue;
                const unsigned x0=sx-128+c*8;
                // Decode all 8 nibbles once from the 4 VRAM bytes.
                const Byte nibs[8]{
                    Byte(hflip?(b3&15):(b0>>4)), Byte(hflip?(b3>>4):(b0&15)),
                    Byte(hflip?(b2&15):(b1>>4)), Byte(hflip?(b2>>4):(b1&15)),
                    Byte(hflip?(b1&15):(b2>>4)), Byte(hflip?(b1>>4):(b2&15)),
                    Byte(hflip?(b0&15):(b3>>4)), Byte(hflip?(b0>>4):(b3&15))
                };
                for(unsigned dx=0;dx<8;dx++) {
                    const unsigned x=x0+dx;
                    if(x>=cols_max) continue;
                    const Byte nib=nibs[dx];
                    if(!nib) continue;
                    if(!sprites[x].ink) {
                        sprites[x]={Byte(nib|pal),prio};
                        if(x<sprite_min) sprite_min=Word(x);
                        if(x+1>sprite_max) sprite_max=Word(x+1);
                    } else if(!collision) {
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
       first+4*(r-l-1)>=blank_from || r-l<4 || !w || !h || w*h>4096){
        for(unsigned x=l;x<r;x++){phase=first+4*(x-l);visible(x);}
        return;
    }
    // Single-buffer composite: fill Plane B first, overlay Plane A / Window
    // directly with zero-row skip and unrolled 8-pixel tile decode, then
    // overlay sprites only across [sprite_min, sprite_max).
    std::array<Byte,320> buf;
    const unsigned mask=w-1;

    // 1. Plane B into buf[l..r)
    {
        const unsigned y=line+scroll[1];
        const unsigned origin=(reg[4]&7)*8192u+2*((y/8)&(h-1))*w;
        const unsigned scrollx=hscroll[1];
        const Byte* const vram=ram.data();
        for(unsigned x=l;x<r;) {
            const unsigned px=x-scrollx;
            const unsigned adr=origin+2*((px/8)&mask);
            const Word name=Word((vram[adr&65535]<<8)|vram[(adr+1)&65535]);
            const unsigned tileAddr=(name&2047)*32+4*((y^(name&4096?7:0))&7);
            const unsigned b0=vram[tileAddr],b1=vram[tileAddr+1],b2=vram[tileAddr+2],b3=vram[tileAddr+3];
            const unsigned n=std::min(8-(px&7),r-x);
            if(!(b0|b1|b2|b3)) {
                std::fill_n(&buf[x],n,Byte{0});
                x+=n;
                continue;
            }
            const Byte flags=Byte(((name>>9)&48)|((name>>8)&128));
            const bool hflip=(name&2048)!=0;
            if(n==8) {
                auto put=[flags](unsigned s)->Byte {return s?Byte(flags|s):Byte{0};};
                if(!hflip) {
                    buf[x+0]=put(b0>>4); buf[x+1]=put(b0&15);
                    buf[x+2]=put(b1>>4); buf[x+3]=put(b1&15);
                    buf[x+4]=put(b2>>4); buf[x+5]=put(b2&15);
                    buf[x+6]=put(b3>>4); buf[x+7]=put(b3&15);
                } else {
                    buf[x+0]=put(b3&15); buf[x+1]=put(b3>>4);
                    buf[x+2]=put(b2&15); buf[x+3]=put(b2>>4);
                    buf[x+4]=put(b1&15); buf[x+5]=put(b1>>4);
                    buf[x+6]=put(b0&15); buf[x+7]=put(b0>>4);
                }
            } else {
                const unsigned row=(b0<<24)|(b1<<16)|(b2<<8)|b3;
                const unsigned flip=hflip?0u:7u;
                for(unsigned i=0;i<n;++i) {
                    const unsigned s=(row>>(4*(((px+i)&7)^flip)))&15;
                    buf[x+i]=s?Byte(flags|s):Byte{0};
                }
            }
            x+=n;
        }
    }

    // 2. Overlay Plane A and/or Window directly onto buf[l..r).
    // Split [l, r) once into contiguous Plane A and Window segments so the
    // inner tile loops need no per-tile window checks or 16-pixel splitting.
    auto overlay=[&](unsigned seg_l,unsigned seg_r,bool is_win) {
        if(seg_l>=seg_r) return;
        const unsigned y=is_win?line:(line+scroll[0]);
        const unsigned origin=is_win?((reg[3]&60)*1024u+2*(line/8)*64u)
                                    :((reg[2]&56)*1024u+2*((y/8)&(h-1))*w);
        const unsigned scrollx=is_win?0u:unsigned(hscroll[0]);
        const Byte* const vram=ram.data();
        for(unsigned x=seg_l;x<seg_r;) {
            const unsigned px=x-scrollx;
            const unsigned adr=is_win?(origin+2*(x/8)):(origin+2*((px/8)&mask));
            const Word name=Word((vram[adr&65535]<<8)|vram[(adr+1)&65535]);
            const unsigned tileAddr=(name&2047)*32+4*((y^(name&4096?7:0))&7);
            const unsigned b0=vram[tileAddr],b1=vram[tileAddr+1],b2=vram[tileAddr+2],b3=vram[tileAddr+3];
            const unsigned n=std::min(8-(px&7),seg_r-x);
            // Transparent Plane A/Window tile leaves Plane B untouched.
            if(!(b0|b1|b2|b3)) { x+=n; continue; }
            const Byte flags=Byte(((name>>9)&48)|((name>>8)&128));
            const bool hflip=(name&2048)!=0;
            const bool high=(name&0x8000)!=0;
            auto blend=[&](unsigned at,unsigned s) {
                if(s && (high || buf[at]<128)) buf[at]=Byte(flags|s);
            };
            if(n==8) {
                if(!hflip) {
                    blend(x+0,b0>>4); blend(x+1,b0&15);
                    blend(x+2,b1>>4); blend(x+3,b1&15);
                    blend(x+4,b2>>4); blend(x+5,b2&15);
                    blend(x+6,b3>>4); blend(x+7,b3&15);
                } else {
                    blend(x+0,b3&15); blend(x+1,b3>>4);
                    blend(x+2,b2&15); blend(x+3,b2>>4);
                    blend(x+4,b1&15); blend(x+5,b1>>4);
                    blend(x+6,b0&15); blend(x+7,b0>>4);
                }
            } else {
                const unsigned row=(b0<<24)|(b1<<16)|(b2<<8)|b3;
                const unsigned flip=hflip?0u:7u;
                for(unsigned i=0;i<n;++i)
                    blend(x+i,(row>>(4*(((px+i)&7)^flip)))&15);
            }
            x+=n;
        }
    };

    const bool vwindow=(line>=(reg[18]&31u)*8)==bool(reg[18]&128);
    if(vwindow) {
        overlay(l,r,true);
    } else {
        const unsigned split=(reg[17]&31u)*16u;
        const bool right_win=(reg[17]&128)!=0;
        const unsigned mid=std::clamp(split,l,r);
        overlay(l,mid,!right_win);
        overlay(mid,r,right_win);
    }

    // 3. Overlay sprites only across the active sprite span for this line.
    if(sprite_min<sprite_max) {
        const unsigned sl=std::max(l,unsigned(sprite_min));
        const unsigned sr=std::min(r,unsigned(sprite_max));
        for(unsigned x=sl;x<sr;++x) {
            const auto sp=sprites[x];
            if(sp.ink && (sp.priority || buf[x]<128)) buf[x]=sp.ink;
        }
    }

    // 4. Branchless palette lookup: non-zero buf[x] always has low nibble 1..15,
    // so (buf[x] & 63) == 0 if and only if buf[x] == 0 (backdrop).
    std::array<Word,64> pal=palette;
    pal[0]=palette[backdrop];
    for(unsigned x=l;x<r;++x) dest[x]=pal[buf[x]&63];
}

} // namespace psii
