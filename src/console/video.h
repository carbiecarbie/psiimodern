// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/timebase.h"
#include <array>
#include <cstdint>

namespace psii {

struct VideoEvent {
    enum Kind { BusRequest, BusGrant, Source, BusFree, Store, Fill, Ready, Interrupt,
                Boundary, SpriteLimit, Collision } kind;
    Time phase;
    unsigned row,slot,address,value;
    bool operator==(const VideoEvent&) const = default;
};

struct VideoHost {
    virtual ~VideoHost() = default;
    virtual std::uint16_t video_read(unsigned address)=0;
    virtual void video_event(VideoEvent event)=0;
};

struct Video {
    using Byte=std::uint8_t;
    using Word=std::uint16_t;
    static constexpr unsigned width=320,height=224;
    struct Item {
        unsigned code{},address{};
        Word word{};
        Time eligible{};
        bool high{};
        bool operator==(const Item&) const = default;
    };
    struct Pixel {
        Byte ink{};
        bool priority{};
        bool operator==(const Pixel&) const = default;
    };
    struct Change {
        Time when{never};
        Byte value{};
        bool operator==(const Change&) const = default;
    };
    std::array<Byte,65536> ram{};
    std::array<Word,64> palette{};
    std::array<Word,40> scroll{};
    std::array<Byte,24> reg{};
    std::array<Byte,320> sprite_cache{};
    std::array<Word,width*height> image{};
    std::array<Pixel,width> sprites{};
    Word sprite_min{width},sprite_max{};
    std::array<Word,2> hscroll{};
    std::array<Item,4> fifo{};
    Item pending{};
    bool writing{};
    Word buffer{},read_low{},dirty{};
    Time read_due{never},available{never};
    Time empty_visible{};
    bool reading{},half_read{},fetched{};
    unsigned head{},used{},command{},address{},upper{};
    bool second{};
    bool fill{},armed{},request{},granted{},receiving{},release{};
    Word fill_word{},input{};
    Time claim{never},first_source{never};
    unsigned row{192},line{192},slot{133},sub{};
    Time phase{},next{};
    Time enable{},blank_from{};
    bool crossed_top{},irq{},overflow{},collision{},refresh_last{};
    bool hblank{},vblank{true};
    unsigned frames{};
    Byte backdrop{};
    std::array<Change,4> changes{};
    unsigned cursor{};

    Video() { reg[10]=255; }
    bool operator==(const Video&) const = default;
    bool mode5() const { return reg[1]&4; }
    // H40 requires both mode 5 (R1 bit 2) and R12 bit 0.
    bool wide() const { return (reg[1]>>2) & reg[12] & 1; }
    bool display() const { return reg[1]&64; }
    unsigned columns() const { return wide()?320:256; }
    unsigned lines() const { return mode5()?224:192; }
    bool busy() const { return armed || fill || request || granted; }
    bool full() const { return used==4; }
    bool can_read() const { return fetched; }
    bool irq_enabled() const { return irq && (reg[1]&32); }
    unsigned source() const { return ((reg[23]&127u)<<17)|(reg[22]<<9)|(reg[21]<<1); }
    unsigned length() const { return (reg[20]<<8)|reg[19]; }
    unsigned increment() const { return reg[15]+unsigned(!mode5()); }
    unsigned table() const { return ((reg[5]&(wide()?0x7e:0x7f))<<9); }
    bool active() const;
    bool refresh() const;
    bool accessible() const;
    void control(Word data);
    void write(Word data);
    Word read();
    Word status(Word open);
    void grant();
    void acknowledge() { irq=false; }
    void step(VideoHost&);
    // Single-phase reference only. H40 slots 6..163 contain no counter
    // jumps, line changes or blanking edges. With the bus quiet, a phase
    // still advances the beam and renders its dot, including palette changes.
    [[gnu::always_inline]] void step_reference(VideoHost& host) {
        if(slot>=6 && slot<164 && wide() && (available & claim)==never &&
           !(used | writing | reading | granted | fill | receiving)) [[likely]] {
            if((sub&3)==3) dot();
            next=later(next,4);
            ++phase;
            slot+=(++sub>>3);
            sub&=7;
            return;
        }
        step(host);
    }
    // Single-phase reference interior loop: still visits every video phase
    // one by one and renders every dot, avoiding redundant invariant checks
    // across consecutive H40 quiet phases up to vstop.
    [[gnu::always_inline]] bool step_reference_interior(Time vstop,Time& now) {
        if(slot>=6 && slot<164 && wide() && (available & claim)==never &&
           !(used | writing | reading | granted | fill | receiving)) [[likely]] {
            const bool active_line=line<224;
            const bool has_changes=(changes[0].when & changes[1].when & changes[2].when & changes[3].when)!=never;
            if(!active_line && !has_changes) {
                do {
                    now=next;
                    next=later(next,4);
                    ++phase;
                    slot+=(++sub>>3);
                    sub&=7;
                } while(next<=vstop && slot<164);
                return true;
            }
            do {
                now=next;
                if((sub&3)==3) {
                    if(has_changes) [[unlikely]] {
                        for(auto& ch:changes) if(ch.when<=phase) {
                            backdrop=ch.value;
                            ch.when=never;
                        }
                    }
                    if(active_line) {
                        const unsigned x=slot*2+(sub>>2)-25;
                        if(x<320) visible_impl<true>(x);
                    }
                }
                next=later(next,4);
                ++phase;
                slot+=(++sub>>3);
                sub&=7;
            } while(next<=vstop && slot<164);
            return true;
        }
        return false;
    }
#ifdef PSII_REFERENCE_BOARD
    // Single-phase reference interior run: independent per-dot renderer for
    // H40 quiet slots 6..163 (never calls paint/finish_span). Preconditions:
    // next <= vstop, slot in [6,164), wide(), bus quiet, valid plane size,
    // and slot*8 + sub + count <= 164*8.
    [[gnu::noinline]] void step_reference_interior_run(Time vstop) {
        const unsigned count=static_cast<unsigned>((vstop-next)/4)+1u;
        const bool active_line=line<224;
        const bool has_changes=(changes[0].when & changes[1].when & changes[2].when & changes[3].when)!=never;
        if(!active_line && !has_changes) {
            phase+=count;
            const unsigned end_pos=slot*8u+sub+count;
            slot=end_pos>>3;
            sub=end_pos&7u;
            next=later(next,Time(count)*4);
            return;
        }
        const unsigned first_p=3u-(sub&3u);
        if(first_p>=count) {
            phase+=count;
            const unsigned end_pos=slot*8u+sub+count;
            slot=end_pos>>3;
            sub=end_pos&7u;
            next=later(next,Time(count)*4);
            return;
        }
        const bool steady_display=!has_changes && active_line &&
            enable!=never && enable<=never-125 && phase>=enable+125 &&
            phase<blank_from && (blank_from==never || phase+count<=blank_from) &&
            !(reg[11]&4);
        if(steady_display) [[likely]] {
            const unsigned start_pos=slot*8u+sub;
            const unsigned dot_pos=(start_pos+first_p)>>2;
            const unsigned last_p=first_p+(((count-1u-first_p)>>2)<<2);
            const unsigned end_dot=(start_pos+last_p)>>2;
            const unsigned x_begin=dot_pos<25u ? 0u : dot_pos-25u;
            const unsigned x_end=end_dot<25u ? 0u : std::min(320u,end_dot-25u+1u);
            if(x_begin<x_end) {
                Word* const dst=image.data()+line*width;
                const Word bg=palette[backdrop];
                const bool mask_left=(reg[0]&32u)!=0;
                const unsigned r16=reg[16];
                const unsigned wc=r16&3u, hc=(r16>>4)&3u;
                const unsigned wshift=wc+5u-(wc==3u);
                const unsigned wmask=(1u<<wshift)-1u;
                const unsigned hmask=(1u<<(hc+5u-(hc==3u)))-1u;
                const unsigned py_a=line+scroll[0];
                const unsigned py_b=line+scroll[1];
                const unsigned row_a=((reg[2]&56u)*1024u)+2u*(((py_a>>3)&hmask)<<wshift);
                const unsigned row_b=((reg[4]&7u)*8192u)+2u*(((py_b>>3)&hmask)<<wshift);
                const unsigned win_row=((reg[3]&0x3cu)*1024u)+2u*((line>>3)<<6);
                const unsigned sx=(reg[17]&31u)*16u;
                const bool win_x_ge=(reg[17]&128u)!=0;
                const bool win_y_hit=(line>=((reg[18]&31u)*8u))==bool(reg[18]&128u);
                const unsigned hs_a=hscroll[0], hs_b=hscroll[1];

                unsigned ca_key=~0u, cb_key=~0u;
                std::uint32_t ca_bits=0, cb_bits=0;
                Byte ca_pal=0, cb_pal=0;
                bool ca_prio=false, cb_prio=false;
                bool ca_hflip=false, cb_hflip=false;

                auto load_tile=[&](unsigned nametable_addr,unsigned ty,
                                   std::uint32_t& bits,Byte& pal,bool& prio,bool& hflip) {
                    const Word name=word(nametable_addr);
                    hflip=(name&0x0800u)!=0;
                    const unsigned yrow=(name&0x1000u) ? ((ty&7u)^7u) : (ty&7u);
                    const unsigned addr=(name&0x7ffu)*32u+yrow*4u;
                    bits=(std::uint32_t(ram[addr])<<24)|(std::uint32_t(ram[addr+1])<<16)|
                         (std::uint32_t(ram[addr+2])<<8)|ram[addr+3];
                    pal=static_cast<Byte>((name>>9)&48u);
                    prio=(name&0x8000u)!=0;
                };

                for(unsigned x=x_begin;x<x_end;++x) {
                    if(mask_left && x<8u) [[unlikely]] { dst[x]=bg; continue; }
                    const Pixel s=sprites[x];
                    if(s.ink && s.priority) { dst[x]=palette[s.ink]; continue; }

                    const bool in_win=win_y_hit || ((x>=sx)==win_x_ge);
                    const unsigned px_a=in_win ? x : (x-hs_a);
                    const unsigned tx_a=in_win ? (x>>3) : ((px_a>>3)&wmask);
                    const unsigned key_a=(tx_a<<1)|unsigned(in_win);
                    if(key_a!=ca_key) {
                        ca_key=key_a;
                        load_tile(in_win ? (win_row+2u*tx_a) : (row_a+2u*tx_a),
                                  in_win ? line : py_a, ca_bits, ca_pal, ca_prio, ca_hflip);
                    }
                    const unsigned shift_a=4u*(ca_hflip ? (px_a&7u) : (7u-(px_a&7u)));
                    const unsigned nib_a=(ca_bits>>shift_a)&15u;
                    const Byte a_ink=nib_a ? static_cast<Byte>(nib_a|ca_pal) : Byte{0};
                    if(a_ink && ca_prio) { dst[x]=palette[a_ink]; continue; }

                    const unsigned px_b=x-hs_b;
                    const unsigned tx_b=(px_b>>3)&wmask;
                    if(tx_b!=cb_key) {
                        cb_key=tx_b;
                        load_tile(row_b+2u*tx_b, py_b, cb_bits, cb_pal, cb_prio, cb_hflip);
                    }
                    const unsigned shift_b=4u*(cb_hflip ? (px_b&7u) : (7u-(px_b&7u)));
                    const unsigned nib_b=(cb_bits>>shift_b)&15u;
                    const Byte b_ink=nib_b ? static_cast<Byte>(nib_b|cb_pal) : Byte{0};

                    Byte top_ink=b_ink;
                    bool top_prio=cb_prio;
                    if(a_ink && (!b_ink || !cb_prio)) { top_ink=a_ink; top_prio=ca_prio; }
                    if(s.ink && (!top_ink || !top_prio)) { top_ink=s.ink; }
                    dst[x]=top_ink ? palette[top_ink] : bg;
                }
            }
            phase+=count;
            const unsigned end_pos=slot*8u+sub+count;
            slot=end_pos>>3;
            sub=end_pos&7u;
            next=later(next,Time(count)*4);
            return;
        }
        do {
            if((sub&3)==3) {
                if(has_changes) [[unlikely]] {
                    for(auto& ch:changes) if(ch.when<=phase) {
                        backdrop=ch.value;
                        ch.when=never;
                    }
                }
                if(active_line) {
                    const unsigned x=slot*2+(sub>>2)-25;
                    if(x<320) visible_impl<true>(x);
                }
            }
            next=later(next,4);
            ++phase;
            slot+=(++sub>>3);
            sub&=7;
        } while(next<=vstop && slot<164);
    }
#endif
    // On the ordinary (non-worker) scheduler a sound edge is at most
    // 15 half ticks away. Only one dot can fall in such an H40 slice.
    // Stay strictly inside the line. Even the last subphase of slot
    // 164 can reach the line counter at 165 in a four-phase slice.
    bool short_span(Time through) {
        // Both deadlines are absent only when all bits of each are set.
        // Read every pending flag before advancing the ordinary clock.
        if(through<next || through-next>=16 || next>=never-20 || !wide() ||
           (available & claim)!=never || (used | writing | reading | granted | fill |
                                          request | receiving | release | armed | half_read))
            return false;
        if(slot>=230 && slot<255) {
            // Uneven sync periods. Visit each phase in order. Even
            // four steps from slot 254 cannot wrap to the next line.
            do {
                if((sub&3)==3) dot();
                next=later(next,sync_period());
                ++phase;
                if(++sub==8) { sub=0; ++slot; }
            } while(next<=through);
            return true;
        }
        if(!((slot>=6 && slot<164) || (slot>=166 && slot<177))) return false;
        const unsigned count=1+unsigned(through-next)/4;
        const unsigned offset=3-(sub&3);
        const auto start=phase;
        if(offset<count) {
            // An unsupported plane must still fail at its exact dot.
            // Let step() reach that phase with the clock synchronized.
            const unsigned w=reg[16]&3, h=(reg[16]>>4)&3;
            if(w==2 || h==2 || w+h>3) return false;
            phase+=offset;
            dot();
        }
        slot+=(sub+count)/8;
        sub=(sub+count)%8;
        phase=start+count;
        next=later(next,4*count);
        return true;
    }
    // A compact table of the last 26 H40 slots. Nonuniform subperiods in slots
    // 230..246 use exactly the reference arithmetic, down to half ticks.
    static constexpr auto sync_times=[]{
        std::array<unsigned,26*8+1> a{};
        for(unsigned i=0;i<26*8;i++){
            const unsigned sl=230+i/8, sb=i%8;
            unsigned extra=sl>246?0:(sl==230||sl==246?6:((sl-230)%4==0?4:8));
            a[i+1]=a[i]+4+((sb+1)*extra/8)-(sb*extra/8);
        }
        return a;
    }();
    [[gnu::always_inline]] Time next_observable() const {
        if(!wide() || (available & claim)!=never ||
           (used | writing | reading | granted | fill | request | receiving | release | armed | half_read))
            return next;
        if((changes[0].when & changes[1].when & changes[2].when & changes[3].when)!=never) return next;
        const unsigned r16=reg[16], pw=r16&3u, ph=(r16>>4)&3u;
        if(pw==2u || ph==2u || pw+ph>3u) return next;
        unsigned distance;
        if(slot>=6 && slot<165) distance=165-slot;
        else if(slot>=166 && slot<178) distance=178-slot;
        else if(slot>=1 && slot<5) distance=5-slot;
        else if(slot>=179 && slot<=182) distance=184-slot;
        else if(slot==229) distance=1;
        else if(slot>=230 && slot<=255)
            return later(next,sync_times.back()-sync_times[8*(slot-230)+sub]);
        else return next;
        return later(next,4*(distance*8-sub));
    }
    void finish_span(Time);
    void skip_idle(Time through);
    void prepare_line(VideoHost&);
    void measure_sprites();
    void write_byte(unsigned addr,Byte data);
    Word word(unsigned addr) const { return (ram[addr&65535]<<8)|ram[(addr+1)&65535]; }

private:
    unsigned sync_period() const {
        if(slot>246) return 4;
        const unsigned extra=slot==230 || slot==246?6:(slot-230)%4==0?4:8;
        return 4+((sub+1)*extra/8)-(sub*extra/8);
    }
    void report(VideoHost& host,VideoEvent::Kind kind,unsigned addr=0,unsigned data=0) const {
        host.video_event({kind,phase,row,slot,addr,data});
    }
    void next_slot(VideoHost&);
    void transfer(VideoHost&);
    void push(Word data,Time eligible);
    void fetch(VideoHost&);
    void finish_word();
    void store(VideoHost&);
    void visible(unsigned x) { visible_impl<false>(x); }
    template<bool KnownWide>
    [[gnu::always_inline]] inline void visible_impl(unsigned x);
    void dot() {
        if((changes[0].when & changes[1].when & changes[2].when & changes[3].when)!=never) [[unlikely]]
            for(auto& ch:changes) if(ch.when<=phase) {
                backdrop=ch.value;
                ch.when=never;
            }
        const unsigned x=slot*2+sub/4-25;
        if(x<columns() && line<lines()) visible(x);
    }
    void paint(unsigned,unsigned,Time);
    inline Pixel plane(unsigned index,unsigned x,unsigned y) const;
    inline Pixel tile(Word name,unsigned x,unsigned y) const;
};

[[gnu::always_inline]] inline Video::Pixel Video::tile(Word name,unsigned x,unsigned y) const {
    if(name&0x0800) x^=7;
    if(name&0x1000) y^=7;
    const unsigned addr=(name&0x7ff)*32+(y&7)*4+(x&7)/2;
    const unsigned nibble=(ram[addr]>>((x&1)?0:4))&15;
    return {static_cast<Byte>(nibble?nibble|((name>>9)&48):0),bool(name&0x8000)};
}

template<bool KnownWide>
[[gnu::always_inline]] inline void Video::visible_impl(unsigned x) {
    auto& output=image[line*width+x];
    output=palette[backdrop];
    // A display change crosses the pixel pipeline. A missed tile fetch
    // stays blank even if output is enabled before the pixels arrive.
    if(phase>=blank_from || phase<enable+61 || (!KnownWide && !mode5()) || (x<8 && (reg[0]&32))) return;
    auto pair_start=phase-4*(x&15);
    if(pair_start+((x&8)?8:0)<enable+57) return;
    const unsigned r16=reg[16];
    const unsigned wc=r16&3, hc=(r16>>4)&3;
    if(wc==2 || hc==2 || wc+hc>3) [[unlikely]] throw std::logic_error("Unsupported plane size");
    const Pixel s=sprites[x];
    if(s.ink && s.priority) { output=palette[s.ink]; return; }
    const unsigned wshift=wc+5u-(wc==3u);
    const unsigned wmask=(1u<<wshift)-1u;
    const unsigned hmask=(1u<<(hc+5u-(hc==3u)))-1u;
    const bool is_wide=KnownWide || wide();
    const bool col_scroll=(reg[11]&4)!=0;
    auto sample_plane=[&](unsigned index) -> Pixel {
        if(!index) {
            const unsigned sx=(reg[17]&31u)*16, sy=(reg[18]&31u)*8;
            if(((x>=sx)==bool(reg[17]&128)) || ((line>=sy)==bool(reg[18]&128))) {
                const unsigned base=(reg[3]&(is_wide?0x3c:0x3e))*1024;
                const unsigned offset=((line>>3)<<(is_wide?6:5))+(x>>3);
                return tile(word(base+2*offset),x,line);
            }
        }
        const unsigned px=x-hscroll[index];
        unsigned pos=index;
        if(col_scroll) [[unlikely]] {
            const unsigned shift=hscroll[index]&15;
            pos=x<shift ? 40 : ((x-shift)>>4)*2+index;
        }
        const unsigned vertical=pos<40 ? scroll[pos] : (is_wide?(scroll[38]&scroll[39]):0);
        const unsigned py=line+vertical;
        const unsigned base=index ? (reg[4]&7)*8192 : (reg[2]&56)*1024;
        const unsigned offset=(((py>>3)&hmask)<<wshift)+((px>>3)&wmask);
        return tile(word(base+2*offset),px,py);
    };
    const Pixel a=sample_plane(0);
    if(a.ink && a.priority) { output=palette[a.ink]; return; }
    const Pixel b=sample_plane(1);
    Pixel top=b;
    if(a.ink && (!b.ink || !b.priority)) top=a;
    if(s.ink && (!top.ink || !top.priority)) top=s;
    if(top.ink) output=palette[top.ink];
}

[[gnu::always_inline]] inline void Video::next_slot(VideoHost& host) {
    if(slot==(mode5()?(wide()?165u:133u):248u)) [[unlikely]] {
        const unsigned last=mode5()?234:218;
        row=row==last?last+251:(row+1)&511;
        if(row==0) crossed_top=true;
        if(row==lines() && crossed_top) {
            ++frames;
            crossed_top=false;
            report(host,VideoEvent::Boundary);
        }
    }
    if(slot==0) [[unlikely]] {
        line=row;
        if(line<lines() && mode5()) prepare_line(host);
    }
}

// Full single-phase path and oracle for step_reference. The reference
// uses this path whenever a transfer or a timing edge can occur.
[[gnu::always_inline]] inline void Video::step(VideoHost& host) {
    const bool is_wide=wide();
    if(!sub) next_slot(host);
    else if((sub&3)==3) {
        if(sub==3) {
            if(slot==(mode5()?(is_wide?165u:133u):248u)) [[unlikely]] vblank=row>=lines() && row!=511;
            if(!slot && line==lines()) [[unlikely]] {
                irq=true;
                report(host,VideoEvent::Interrupt);
            }
            if(slot==5 && is_wide) [[unlikely]] hblank=false;
        } else {
            if(slot==(is_wide?178u:146u)) [[unlikely]] hblank=true;
            if(slot==4 && !is_wide) [[unlikely]] hblank=false;
        }
    }
    if((available & claim)!=never || (used | writing | reading | granted | fill)) [[unlikely]]
        transfer(host);
    if((sub&3)==3) dot();
    const bool end_wide=wide();
    const unsigned period=end_wide ? (slot>=230?sync_period():4) : 5;
    next=later(next,period);
    ++phase;
    if(++sub==8) {
        sub=0;
        if(end_wide && slot==182) slot=229;
        else if(!end_wide && slot==147) slot=233;
        else slot=(slot+1)&255;
    }
}
} // namespace psii
