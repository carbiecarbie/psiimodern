// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/windows.h"
#include "console/machine.h"
#include <algorithm>

namespace psii::app {

struct GameWindows::Frame {
    GameWindows& ui;
    const ConsoleState& s;
    const Cartridge& cart;
    const pt::Reader* reader;
    const pt::Book* book;
    bool portuguese;
    unsigned depth,active;
    static constexpr unsigned ice=0xbddaff,white=0xf2f7ff,cyan=0x8effee,
                              ink=0x031b35,pink=0xff99b5,navy=0x03132b;
    using Str=std::string;
    using View=std::string_view;
    using D=WindowDraw;
    static Str num(unsigned n) {return std::to_string(n);}
    Str t(View pt,View en) const {return Str(portuguese?pt:en);}
    static Str latin(pt::View value);
    const Panel& panel(unsigned id) const {return ui.panels[id];}
    unsigned stack(unsigned level) const {return s.byte(0xdf0f+16*level);}
    int level(unsigned id) const;
    unsigned cursor(unsigned id) const;
    bool current(unsigned id) const;
    bool paged(unsigned id) const {
        // The cursor sockets stay in place across all three text editions.
        const int col=role(id)==Role::Bag?2:1;
        return tile(id,col,0)==0xb4 && tile(id,col+1,0)==0xb5;
    }
    int entry(unsigned id) const {
        return int(cursor(id))-int(paged(id));
    }
    unsigned tile(unsigned id,int col,int row) const;
    bool visible(unsigned id) const;
    Str cells(unsigned id,int col,int row,int count) const;
    Str label(View key,Str fallback) const;
    Str caption(unsigned id,int row) const;
    unsigned match(const Table&,unsigned id,int col,int row,unsigned length) const;
    Str item(unsigned key) const;
    Str technique(unsigned key) const;
    Str person(unsigned member) const;
    unsigned members() const {return std::min(4u,s.word(0xc600)+1u);}
    unsigned member(unsigned slot) const {return slot<members()?s.word(0xc608+slot*2):8;}
    unsigned occupied(unsigned id) const {return id<8?std::min(16u,unsigned(s.byte(0xc027+64*id))):0;}
    Str capacity(unsigned id) const {return num(occupied(id))+" / 16";}
    void draw(D::Kind k,double x,double y,double w,double h,unsigned c=0) {
        ui.list.push_back({k,x,y,w,h,c,{}});
    }
    void backdrop(Box b,unsigned c=navy) {draw(D::Backing,b.x,b.y,b.w,b.h,c);}
    void window(Box b,View title={},View right={});
    void text(View v,double x,double y,double width,double size=11,unsigned c=white,unsigned align=0);
    void row(Box b,View title,View right,bool selected,bool live);
    void gauge(Box b,double value,unsigned limit);
    void native_lines(Box b,std::span<const Str> lines,bool printed=true);
    void message(unsigned id,Box b);
    void choices(unsigned id,Box b,View title={},bool enabled=true);
    void people(unsigned id,Box b,View title,bool bags=false);
    bool restore_field(std::span<std::uint32_t> pixels) const;
    void clear_corners(std::span<std::uint32_t> pixels) const;
    void field();
    void bag(unsigned id,Box b);
    void overview(unsigned page);
    void status();
    void vitals();
    void information();
    Str condition(unsigned who) const;
    void attributes(unsigned id,Box b);
    void home();
    void techniques(unsigned id,Box b);
    void details(unsigned key,bool combat,Box b);
    void towns(unsigned id);
    void store(unsigned id);
    void counter();
    void comparison(unsigned key,unsigned recipient,Box b);
    void name_grid();
    void slots();
    void profile(unsigned id);
    void combat();
    void fighter(unsigned slot,Box b);
    void scene_text(bool ending);
    void transition();
    void run(int bags);
};

} // namespace psii::app
