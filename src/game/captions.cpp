// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/reading.h"
#include "console/machine.h"
#include <algorithm>
#include <stdexcept>

namespace psii::pt {
namespace {
std::string indexed(std::string_view family,unsigned n) {
    return std::string(family)+"."+std::to_string(1000+n).substr(1);
}
}

unsigned Captions::Cycle::elapsed(const Noun& noun,unsigned frame) {
    // A pause presents the same frame again. Skipped uploads at 2x and
    // 4x still advance in game time. Reopening a profile starts at the top.
    if(current!=&noun || frame-last>4) {
        current=&noun;
        start=frame;
    }
    last=frame;
    return frame-start;
}

Captions::Captions(const Cartridge& cart,const Book& b,const Lettering& font) {
    if(b.labels.empty()) return;
    diagrams(cart,b);
    for(unsigned i=1;i<panels.size();++i) {
        unsigned p=0x13768+(i-1)*8;
        unsigned xy=cart.word(p);
        panels[i]={i,(xy&126)*4,((xy>>7)&31)*8,cart.byte(p+6)+1u,
                   cart.byte(p+7)+1u,(xy>>13)&1};
    }
    // Match the glyphs the original panel actually presented. It can
    // retain an earlier page behind the active one or omit destinations.
    auto index=[&](Index& table,unsigned base,unsigned stride,unsigned length,unsigned n,bool tiles=false) {
        std::string key;
        for(unsigned j=0;j<length;++j) {
            unsigned c=cart.byte(base+stride*n+j);
            if(!tiles && c==196) break;
            key+=char(tiles?c:cart.byte(0x12bc9+2*c));
        }
        key.resize(length,char(0x26));
        if(!table.emplace(key,n).second) throw std::logic_error("Ambiguous original label");
    };
    auto prepare=[&](const Noun& noun,unsigned limit) {
        if(font.width(noun.list_name())>limit)
            throw std::runtime_error("Compact name exceeds its field");
    };
    for(unsigned n=1;n<b.items.size();++n) {
        index(items,0x12d68,16,10,n);
        prepare(b.items[n],80);
    }
    for(unsigned n=1;n<b.enemies.size();++n) prepare(b.enemies[n],80);
    for(unsigned n=1;n<=52;++n) index(techniques,0x13568,8,5,n);
    for(unsigned n=0;n<10;++n) {
        index(places,0x10fae,5,5,n);
        prepare(b.label(indexed("place",n)),40);
    }
    for(unsigned n=0;n<22;++n) prepare(b.label(indexed("music",n)),96);
    for(unsigned n=0;n<8;++n) {
        index(jobs,0x11456,8,8,n,true);
        prepare(b.label("job."+std::to_string(n)),80);
        profiles[n]=font.wrap(b.label("profile."+std::to_string(n)).name,176,5);
    }
}

struct Captions::Frame {
    Captions& owner;
    const ConsoleState& s;
    Pixels pixels;
    std::uint32_t ink,paper;
    const Lettering& font;
    const Book& book;
    Panel panel{};
    unsigned frames() const {return s.video.frames;}
    const Noun& label(std::string_view name) const {return book.label(name);}

    // Window positions are in screen tiles, while the two name tables
    // wrap at the scroll boundary. The enemy panels use the second plane.
    unsigned tile(unsigned col,unsigned row) const {
        const auto& v=s.video;
        auto plane=panel.plane;
        auto x=((panel.x-v.hscroll[plane])/8+col)&63;
        auto y=((panel.y+v.scroll[plane])/8+row)&31;
        auto address=(plane?0xe000:0xc000)+128*y+2*x;
        if((v.ram[address]&7)!=5) return 0x100;
        return v.ram[address+1];
    }
    unsigned match(const Index& table,unsigned col,unsigned row,unsigned length) const {
        std::string key;
        for(unsigned j=0;j<length;++j) key+=char(tile(col+j,row));
        auto it=table.find(key);
        return it==table.end()?~0u:it->second;
    }
    void clear(int x,int y,unsigned width,unsigned height=8) {
        for(unsigned i=0;i<height;++i) {
            if(unsigned(y+int(i))>=224) continue;
            auto first=pixels.begin()+320*(y+int(i))+x;
            std::fill_n(first,width,paper);
        }
    }
    // Replace one line inside the existing blue panel. When another
    // window covers the right side, show only complete words to its left.
    void field(unsigned col,unsigned row,unsigned cells,View value,View compact={}) {
        if(col+cells>panel.cols || row>=panel.rows || value.empty()) return;
        unsigned available=0;
        for(;available<cells;++available) {
            auto t=tile(col+available,row);
            if(t==0x100 || (t>=0xb8 && t<=0xbf)) break;
        }
        if(!available) return;
        unsigned w=8*available;
        int x=int(panel.x+8*col),y=int(panel.y+8*row);
        if(x+int(w)>320 || y>=224) return;
        clear(x,y,w);
        // The upper tile may be the border or another, closely spaced
        // label. It is never cleared as part of the lower tile.
        unsigned width=font.width(value);
        if(available<cells && width>w && !compact.empty()) {
            value=compact;
            width=font.width(value);
        }
        if(width>w+value.size()) {
            while(!value.empty() && width>w) {
                auto j=value.rfind(U' ');
                if(j==View::npos) return;
                value=value.substr(0,j);
                width=font.width(value);
            }
        }
        // A continuation label sits in the upper border itself. Leave
        // space for its acute accent. Other rows can use the blank strip
        // above them, except next to the two closely spaced gauges.
        int rise=row==0?5:row==1 || panel.number==7 || (panel.number>=92 && panel.number<=97)?7:8;
        font.print(pixels,x,y-rise,value,ink,w);
    }
    void fixed(unsigned col,unsigned row,unsigned cells,const Noun& v) {
        field(col,row,cells,(!v.compact.empty() && font.width(v.name)>8*cells)?v.compact:v.name,v.compact);
    }
    void profile() {
        const auto i=panel.number-43;
        auto& pages=owner.profiles[i];
        auto& text=label("profile."+std::to_string(i));
        auto elapsed=owner.cycles[i].elapsed(text,frames());
        auto duration=[](const auto& page) {return std::max(180u,(page.characters*60+15)/16+60);};
        unsigned cycle=0;
        for(auto& page:pages) cycle+=duration(page);
        elapsed%=cycle;
        for(auto& page:pages) {
            if(elapsed>=duration(page)) {elapsed-=duration(page);continue;}
            owner.shown_pages[i]=unsigned(&page-pages.data());
            clear(panel.x+8,panel.y+8,176,80);
            int y=int(panel.y)+8;
            for(auto& line:page.lines) {
                font.print(pixels,panel.x+8,y,line,ink);
                y+=16;
            }
            break;
        }
    }
    void list(bool item) {
        unsigned col=item?4:3,length=item?10:5;
        bool next=tile(col,0)==0x34;
        if(next) fixed(col,0,4,label("next"));
        for(unsigned y=2;y+1<panel.rows;y+=2) {
            auto id=match(item?owner.items:owner.techniques,col,y,length);
            if(id==~0u) continue;
            if(item) field(col,y,length,book.items[id].list_name());
            else field(col,y,length,book.techniques[id]);
        }
    }
    void show();
};

void Captions::Frame::show() {
    unsigned id=panel.number;
    auto caption=[&](unsigned key,unsigned col,unsigned row,unsigned cells) {
        auto& v=label("window."+std::to_string(key)+"."+std::to_string(row));
        fixed(col,row,cells,v);
    };
    auto status=[&](unsigned x,unsigned y) {
        // The skull, flask and sleep symbol are art. Keep them, plus
        // the numeric HP/TP values that the game updates separately.
        if(tile(x,y)==0x2e || tile(x,y)==0xa4) {
            field(x,y,2,label("health").name);
            field(x,y+1,2,label("points").name);
        } else if(tile(x,y)==0x6c) {
            clear(panel.x+8*x,panel.y+8*y,16);
            font.print(pixels,panel.x+8*x,panel.y+8*y-6,label("paralyzed").name,ink);
        }
    };
    auto item=[&](unsigned col,unsigned row) {
        auto index=match(owner.items,col,row,10);
        if(index!=~0u) field(col,row,10,book.items[index].list_name());
    };
    auto technique=[&](unsigned col,unsigned row) {
        auto index=match(owner.techniques,col,row,5);
        if(index!=~0u) field(col,row,5,book.techniques[index]);
    };
    auto enemy=[&](unsigned col,unsigned row,unsigned side) {
        // $10E5E and $10E64 use the two group numbers. Four species
        // share the same one-letter US name. Never key them by spelling.
        unsigned key=s.word(side?0xcb16:0xcb12);
        if(key && key<book.enemies.size() && tile(col,row)!=0x26)
            field(col,row,10,book.enemies[key].list_name());
    };
    switch(id) {
    case 1: case 5: case 9: case 10: case 31: case 32: case 34: case 41:
        for(unsigned row=1;row+1<panel.rows;row+=2)
            caption(id==31 || id==32?9:id,3,row,panel.cols-4);
        break;
    case 38: case 39: case 53: case 54: case 55: case 56: case 57:
        for(unsigned row=2;row+1<panel.rows;row+=2) caption(id,3,row,panel.cols-4);
        break;
    case 2: case 6: {
        const auto& title=label(id==2?"who":"target");
        // Centre the question in the lower border, leaving its corners.
        if(tile(2,10)==(id==2?0x3d:0x35)) {
            View word=title.name;
            if(font.width(word)>40) word=title.compact;
            auto w=std::max(32u,font.width(word));
            unsigned x=panel.x+(64-w)/2;
            clear(x,panel.y+80,w);
            font.print(pixels,x,panel.y+72,word,ink);
        }
        break;
    }
    case 3: case 4: case 26: case 27: case 103: list(true);break;
    case 18: case 19: case 102: list(false);break;
    case 7:
        for(unsigned i=0;i<4;++i) status(1+7*i,4);
        break;
    case 11: case 12: case 13: case 14: case 20:
        field(1,1,2,label("health").name);
        field(1,3,2,label("points").name);
        if(id!=20 && tile(1,5)==0x32) field(1,5,2,label("level").name);
        break;
    case 15: case 35: caption(15,1,1,3);break;
    case 21: case 24:
        for(unsigned row=id==21?1:2;row+1<panel.rows;row+=2) caption(id,1,row,7);
        break;
    case 22: case 25:
        for(unsigned i=0;i<5;++i) {
            unsigned y=2+2*i;
            caption(22,1,y,5);
            item(6,y);
        }
        break;
    case 23: case 90: {
        caption(23,1,2,2);
        caption(23,1,6,3);
        unsigned job=match(owner.jobs,2,4,8);
        if(job<8) field(1,4,10,label("job."+std::to_string(job)).list_name());
        break;
    }
    case 29: case 30:
        for(unsigned y=2;y<=16;y+=2) {
            technique(1,y);
            technique(7,y);
        }
        break;
    case 36: {
        // The alphabet and four editable cells remain on their exact
        // original grid. The cursor blinks by covering three tiles in
        // the picture without changing the underlying name table.
        if(ink==paper) break;
        const View words[]{label("advance").name,label("erase").name,label("accept").name};
        const auto y=panel.y+14*8;
        bool visible[3]{};
        unsigned width=16; // One empty tile between neighbouring words.
        for(unsigned i=0;i<3;++i) {
            const auto x=panel.x+8*(4+5*i);
            for(unsigned dy=0;dy<8 && !visible[i];++dy) {
                auto row=pixels.begin()+320*(y+dy)+x;
                visible[i]=std::find(row,row+24,ink)!=row+24;
            }
            clear(x,y,24);
            width+=font.width(words[i]);
        }
        unsigned x=panel.x+(panel.cols*8-width)/2;
        for(unsigned i=0;i<3;++i) {
            if(visible[i]) font.print(pixels,x,y-8,words[i],ink);
            x+=font.width(words[i])+8;
        }
        break;
    }
    case 37:
        for(unsigned y=1;y<9;y+=2) field(8,y,2,label("level").name);
        break;
    case 40:
        for(unsigned i=0;i<6;++i) item(3,2+2*i);
        break;
    case 43: case 44: case 45: case 46: case 47: case 48: case 49: case 50:
        profile();break;
    case 85: case 86:
        owner.diagram(pixels,id-85,panel.x+8,panel.y+8);
        break;
    case 92: case 93: case 94: case 95: status(1,1);break;
    case 96: case 97:
        caption(id,1,2,4);
        caption(id,1,4,4);
        break;
    case 100:
        enemy(3,2,0);
        enemy(3,4,1);
        break;
    case 104: item(1,2);break;
    case 105: technique(1,2);break;
    case 106: case 107: enemy(1,2,id-106);break;
    case 108: case 109:
        if(tile(1,2)==0x2e) fixed(1,2,4,label("heal"));
        if(tile(1,2)==0x4d) fixed(1,2,4,label("miss"));
        break;
    case 115:
        for(unsigned i=0;i<5;++i) {
            unsigned y=2*i+2;
            auto index=match(owner.places,3,y,5);
            if(index<10) field(3,y,5,label(indexed("place",index)).list_name());
        }
        break;
    case 116: {
        unsigned track=s.word(0xcb12)/2;
        if(track<22) field(1,2,12,label(indexed("music",track)).list_name());
        break;
    }
    }
}

void Captions::paint(const ConsoleState& s,Pixels pixels,std::uint32_t ink,std::uint32_t paper,
                     const Lettering& font,const Book& book) {
    Frame f{*this,s,pixels,ink,paper,font,book};
    auto depth=std::min(16u,unsigned(s.word(0xde04)));
    bool battle=s.byte(0xf600)==20;
    unsigned pending=s.word(0xde10);
    if(!battle && !depth && !pending) return;
    const bool nested=battle || depth>1 || (pending && depth);
    if(nested) original.assign(pixels.begin(),pixels.end());
    auto restore=[&](unsigned x,unsigned y,unsigned width,unsigned height) {
        if(!nested) return;
        for(unsigned i=0;i<height;++i) {
            auto pos=(y+i)*320+x;
            std::copy_n(original.begin()+pos,width,pixels.begin()+pos);
        }
    };
    // $937A draws from the centre out. While the sides are spreading
    // or closing, suppress the old letters inside the moving frame.
    std::array<bool,117> shown{};
    auto panel=[&](unsigned id,bool moving=false) {
        if(!id || id>=panels.size() || shown[id]) return;
        f.panel=panels[id];
        auto& p=f.panel;
        if(p.x+p.cols*8>320 || p.y+p.rows*8>224) return;
        if(f.tile(0,0)==0xb8 && f.tile(0,1)==0xbb) {
            shown[id]=true;
            // Redraw back to front. The cartridge image already has the
            // correct borders, icons, digits and background for this
            // level. Remove any lower lettering from this rectangle.
            restore(p.x,p.y,p.cols*8,p.rows*8);
            f.show();
        } else if(moving && (id<59 || (id>=90 && id<=109) || id>=115)) {
            for(unsigned x=1;x+1<p.cols;++x) {
                if(f.tile(x,0)!=0xb8 || f.tile(x,1)!=0xbb) continue;
                unsigned end=x+1;
                while(end<p.cols && f.tile(end,0)!=0xba) ++end;
                if(end<p.cols && f.tile(end,1)==0xbc) {
                    restore(p.x+x*8,p.y,(end-x+1)*8,p.rows*8);
                    f.clear(p.x+(x+1)*8,p.y+8,(end-x-1)*8,(p.rows-2)*8);
                }
                break;
            }
        }
    };
    if(battle) {
        // The permanent battle panels are drawn without retaining the
        // regular stack records. Numbers and command icons have no text.
        for(unsigned id:{92,93,94,95,106,107,108,109}) panel(id);
        f.panel=panels[96];
        if(f.tile(1,2)==0x2c) panel(96);
        else if(f.tile(1,2)==0x35) panel(97);
    }
    for(unsigned i=0;i<depth;++i) panel(s.word(0xdf0e +16*i)&255);
    if(depth<16 && pending) panel(s.word(0xdf0e +16*depth)&255,true);
}
} // namespace psii::pt
