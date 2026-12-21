// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/processors.h"
#include <bit>
#include <cstddef>
#include <cstring>
extern "C" {
#include "phases.h"
}

namespace psii {
// Keep the full expanded pin representation after every phase. A table covers
// the eight contiguous active-low outputs, verified against the reference.
inline void expand_pins(z80_t& state, std::uint64_t input,std::uint64_t out){
    using U=std::uint64_t;
    static_assert(sizeof(bool)==1 && std::endian::native==std::endian::little);
    static_assert(offsetof(z80_pins_t,busack_n)==offsetof(z80_pins_t,m1_n)+7);
    static_assert(offsetof(z80_pins_t,data_drive)==offsetof(z80_pins_t,addr)+3);
    static_assert(offsetof(z80_pins_t,wait_n)==1&&offsetof(z80_pins_t,reset_n)==5);
    static constexpr auto lut=[](){
        std::array<U,256> v{};
        for(unsigned j=0;j<256;j++){
            unsigned a=(j&159)|((j&32)<<1)|((j&64)>>1);
            for(unsigned i=0;i<8;i++)v[j]|=U(!((a>>i)&1))<<(8*i);
        }
        return v;
    }();
    auto& p=state.pins;
    p.data_in=Z80_GET_DATA(input);
    p.wait_n=!(input&Z80_WAIT);p.int_n=!(input&Z80_INT);p.nmi_n=!(input&Z80_NMI);
    p.busreq_n=!(input&Z80_BUSREQ);p.reset_n=!(input&Z80_RES);
    std::uint32_t addr=std::uint32_t((out&0xffffff)|((out>>15)&0x01000000));
    std::memcpy((char*)&p+offsetof(z80_pins_t,addr),&addr,4);
    unsigned code=((out>>24)&63)|((out>>28)&64)|((out>>29)&128);
    std::memcpy((char*)&p+offsetof(z80_pins_t,m1_n),&lut[code],8);
}

bool SoundCpu::stream_block(Time stamp,unsigned n,std::uint64_t lines,bool grant,void* user,
                  int(*bus)(void*,uint64_t,unsigned,uint16_t,uint8_t)){
    if(!n)return grant;
    if(n>steady_frame || stamp>=never-Time(n)*z80_edge)
        throw std::logic_error("Invalid Z80 interval");
    constexpr auto inputs=Z80_BUSREQ|Z80_RES|Z80_INT|Z80_NMI|Z80_WAIT;
    auto& s=state;
    PhaseBlock ctx{};
    // No generator cache is serialized or carried across board work.
    // Derive the entry step and held bus from the canonical chip.
    z80f_init(&ctx.frame,&s.core);
    ctx.previous=(s.pins&~inputs)|(lines&inputs);
    ctx.left=ctx.total=n;ctx.first=stamp;ctx.spacing=z80_edge;
    ctx.read=s.reading;ctx.write=s.writing;ctx.grant=grant;
    ctx.user=user;ctx.bus=bus;
    s.pins=run_phases(&ctx);
    if(ctx.bad||ctx.left)throw std::logic_error("failed Z80 substep or unsupported IO");
    s.reading=ctx.read;s.writing=ctx.write;
    expand_pins(s.core,ctx.intervalIn,ctx.rawOut);
    return ctx.grant;
}

void SoundCpu::expand_state(std::uint64_t interval_in,std::uint64_t raw_out) {
    expand_pins(state.core,interval_in,raw_out);
}

} // namespace psii
