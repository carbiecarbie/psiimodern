// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/video.h"
#include <array>

namespace psii::app::scenery {
// Nominal display levels for the discrete model, precomputed for the 11-bit
// CRAM slice (bits 1..11) so presentation maps each pixel with one table lookup.
inline constexpr std::array<std::uint32_t,2048> color_table=[] {
    constexpr unsigned level[]{0,49,87,119,146,174,206,255};
    std::array<std::uint32_t,2048> table{};
    for(unsigned i=0;i<table.size();++i)
        table[i]=0xff000000u|(level[i&7]<<16)|(level[(i>>4)&7]<<8)|level[(i>>8)&7];
    return table;
}();

inline std::uint32_t color(unsigned raw) {
    return color_table[(raw>>1)&0x7ffu];
}

// Read only a stable, wide field. Scroll entries and pattern names belong
// to a private copy at presentation time. Reject unsupported arrangements.
inline Video::Pixel layer(const Video& v,unsigned k,unsigned x,unsigned y) {
    const unsigned sizes[]{32,64,0,128};
    auto w=sizes[v.reg[16]&3],h=sizes[(v.reg[16]>>4)&3];
    if(!w || !h || w*h>4096) return {};
    unsigned base=k?(v.reg[4]&7)*8192u:(v.reg[2]&56)*1024u;
    x-=v.hscroll[k];y+=v.scroll[k];
    auto offset=base+2*(((y/8)&(h-1))*w+((x/8)&(w-1)));
    unsigned name=256*v.ram[offset]+v.ram[offset+1];
    if(name&2048) x^=7;
    if(name&4096) y^=7;
    unsigned ink=(v.ram[(name&2047)*32+(y&7)*4+(x&7)/2]>>((x&1)?0:4))&15;
    return {std::uint8_t(ink?ink|((name>>9)&48):0),bool(name&32768)};
}
struct Preview final:VideoHost {
    std::uint16_t video_read(unsigned) override {return 0;}
    void video_event(VideoEvent) override {}
};
inline bool window(const Video& v,unsigned x,unsigned y) {
    return ((x>=(v.reg[17]&31u)*16)==bool(v.reg[17]&128)) ||
           ((y>=(v.reg[18]&31u)*8)==bool(v.reg[18]&128));
}

} // namespace psii::app::scenery
