// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/window_frame.h"

namespace psii::app {

GameWindows::Role GameWindows::role(unsigned id) {
    using enum Role;
    switch(id) {
    case 1: case 9: case 10: case 31: case 32: case 34: case 38: case 39:
    case 41: case 53: case 54: case 55: case 56: case 57: return Choices;
    case 2: case 17: case 42: case 51: case 58: case 91: return People;
    case 3: case 4: case 26: case 27: case 103: return Bag;
    case 5: return Actions;
    case 6: return Target;
    case 7: case 20: return Vitals;
    case 8: case 28: case 33: case 101: return Message;
    case 11: case 12: case 13: case 14: return Condition;
    case 15: case 35: return Money;
    case 16: case 52: return Order;
    case 18: case 19: case 102: return Techniques;
    case 21: case 24: return Attributes;
    case 22: case 25: return Gear;
    case 23: case 90: return Identity;
    case 29: case 30: return Learned;
    case 36: return Name;
    case 37: return Slots;
    case 40: return Shop;
    case 115: return Destination;
    case 116: return Track;
    default:
        if(id>=43 && id<=50) return Profile;
        if((id>=59 && id<=89) || (id>=110 && id<=114)) return Art;
        if(id>=92 && id<=109) return Battle;
        return None;
    }
}

void GameWindows::prepare(const GameText& game) {
    if(edition==game.edition()) return;
    const auto& cart=game.cartridge();
    for(unsigned id=1;id<panels.size();++id) {
        unsigned p=0x13768+(id-1)*8;
        int xy=cart.word(p);
        panels[id]={id,unsigned(xy>>13)&1,{(xy&126)*4,((xy>>7)&31)*8,
                    (cart.byte(p+6)+1)*8,(cart.byte(p+7)+1)*8}};
    }
    letters.fill(' ');
    constexpr std::string_view alphabet=" 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz,.;\"?!'-";
    for(unsigned i=0;i<alphabet.size();++i) letters[cart.byte(0x12bc9+i*2)]=alphabet[i];
    for(unsigned i=0;i<10;++i) letters[0x76+i]=letters[0x97+i]=char('0'+i);
    letters[0x63]='.';
    letters[0x64]='/';
    letters[0x80]=':';
    // Match the names actually printed by the game, including the second
    // page of a list. Never infer identity from the highlighted row alone.
    auto index=[&](Table& table,unsigned base,unsigned count,unsigned stride,unsigned length,bool raw=false) {
        table.assign(count,{});
        for(unsigned i=0;i<count;++i) {
            for(unsigned j=0;j<length;++j) {
                unsigned n=cart.byte(base+i*stride+j);
                if(!raw && n==196) break;
                table[i]+=char(raw?n:cart.byte(0x12bc9+2*n));
            }
            table[i].resize(length,char(0x26));
        }
    };
    index(items,0x12d68,128,16,10);
    index(techniques,0x13568,53,8,5);
    index(places,0x10fae,10,5,5);
    index(jobs,0x11456,8,8,8,true);
    edition=game.edition();
}

auto GameWindows::Frame::latin(pt::View value) -> Str {
    // The app atlas covers Latin-1. Keep the number of revealed characters
    // in the game's alphabet, then expand punctuation for display only.
    Str out;
    for(auto c:value) {
        if(c==U'…') out+="...";
        else if(c==U'’' || c==U'‘') out+='\'';
        else if(c==U'“' || c==U'”') out+='"';
        else if(c==U'—' || c==U'–') out+='-';
        else if(c==160) out+=' ';
        else if(c>=32 && c<127) out+=char(c);
        else if(c>=161 && c<=255) {out+=char(192+(c>>6));out+=char(128+(c&63));}
        else out+='?';
    }
    return out;
}

int GameWindows::Frame::level(unsigned id) const {
    for(int i=int(depth)-1;i>=0;--i) if(stack(i)==id) return i;
    return -1;
}

unsigned GameWindows::Frame::cursor(unsigned id) const {
    // Each level keeps its cursor object while a child owns the controls.
    // $DE50 is shared and can still hold the previous row during an opening.
    const int i=level(id);
    if(i>=0 && i<8 && s.word(0xe000+64*i)) return s.byte(0xe032+64*i);
    return id==active?s.byte(0xde50):~0u;
}

bool GameWindows::Frame::current(unsigned id) const {
    return id==active && s.word(0xde56)==2 && !s.word(0xde10);
}

unsigned GameWindows::Frame::tile(unsigned id,int col,int row) const {
    auto& p=panel(id);
    const auto& v=s.video;
    if(col<0 || row<0 || col*8>=p.box.w || row*8>=p.box.h) return 256;
    // A later panel can cover the price or part of a prompt. Its first
    // saved copy ($9468) still holds the earlier visible name-table entry.
    const int z=level(id);
    if(z>=0) for(unsigned i=z+1;i<depth;++i) {
        auto cover=stack(i);
        if(!cover || cover>=ui.panels.size()) continue;
        const Panel& q=panel(cover);
        if(q.plane!=p.plane) continue;
        int dx=p.box.x+8*col-q.box.x,dy=p.box.y+8*row-q.box.y;
        if(dx<0 || dx>=q.box.w || dy<0 || dy>=q.box.h) continue;
        unsigned record=0xdf00+i*16;
        if(s.word(record+10)+1!=q.box.w/8 || s.word(record+12)+1!=q.box.h/8) continue;
        unsigned addr=s.word(record+4)+2*((dy/8)*(q.box.w/8)+dx/8);
        if(addr>=0x8000) continue;
        unsigned tile=s.word(addr)&0x7ff;
        return tile>>8==5?tile&255:256;
    }
    unsigned x=((p.box.x-v.hscroll[p.plane])/8+col)&63;
    unsigned y=((p.box.y+v.scroll[p.plane])/8+row)&31;
    unsigned a=(p.plane?0xe000:0xc000)+128*y+2*x;
    return (v.ram[a]&7)==5?v.ram[a+1]:256;
}
bool GameWindows::Frame::visible(unsigned id) const {
    return id && id<ui.panels.size() && tile(id,0,0)==0xb8 && tile(id,0,1)==0xbb;
}

auto GameWindows::Frame::cells(unsigned id,int col,int row,int count) const -> Str {
    Str out;
    for(int i=0;i<count;++i) {
        auto c=tile(id,col+i,row);
        if(c>=0xb8) break;
        out+=ui.letters[c];
    }
    out.resize(out.find_last_not_of(' ')+1);
    return out;
}
auto GameWindows::Frame::label(View key,Str fallback) const -> Str {
    if(book) {
        auto it=book->labels.find(key);
        if(it!=book->labels.end()) return latin(it->second.name);
    }
    if(portuguese && !book) {
        if(key=="health") return "PE";
        if(key=="points") return "PT";
        if(key=="level") return "NV";
    }
    return fallback;
}
auto GameWindows::Frame::caption(unsigned id,int row) const -> Str {
    unsigned key=id==31 || id==32?9:id;
    auto val=cells(id,3,row,panel(id).box.w/8-4);
    return label("window."+num(key)+"."+num(row),val);
}
unsigned GameWindows::Frame::match(const Table& table,unsigned id,int col,int row,unsigned length) const {
    Str value;
    for(unsigned i=0;i<length;++i) {
        auto c=tile(id,col+i,row);
        if(c>=0xb8) return ~0u;
        value+=char(c);
    }
    auto it=std::find(table.begin(),table.end(),value);
    return it==table.end()?~0u:unsigned(it-table.begin());
}

auto GameWindows::Frame::item(unsigned key) const -> Str {
    if(!key || key>=ui.items.size()) return {};
    if(book && !book->items[key].name.empty()) return latin(book->items[key].name);
    Str out;
    for(unsigned char c:ui.items[key]) out+=ui.letters[c];
    out.resize(out.find_last_not_of(' ')+1);
    return out;
}
auto GameWindows::Frame::technique(unsigned key) const -> Str {
    if(!key || key>=ui.techniques.size()) return {};
    if(book && !book->techniques[key].empty()) return latin(book->techniques[key]);
    Str out;
    for(unsigned char c:ui.techniques[key]) out+=ui.letters[c];
    out.resize(out.find_last_not_of(' ')+1);
    return out;
}
auto GameWindows::Frame::person(unsigned id) const -> Str {
    Str name;
    if(id<8) for(unsigned j=0;j<4;++j) {
        unsigned c=s.byte(0xc660+4*id+j);
        if(c==196) break;
        name+=ui.letters[cart.byte(0x12bc9+2*c)];
    }
    name.resize(name.find_last_not_of(' ')+1);
    return name;
}

void GameWindows::Frame::text(View v,double x,double y,double width,double size,unsigned c,unsigned align) {
    if(v.empty() || width<=0) return;
    ui.list.push_back({D::Text,x,y,width,size,c,Str(v),align});
}
void GameWindows::Frame::window(Box b,View title,View right) {
    draw(D::Panel,b.x,b.y,b.w,b.h);
    if(title.empty() && right.empty()) return;
    draw(D::Jewel,b.x+6,b.y+8,0,0);
    const int room=right.empty()?0:std::min(b.w*2/5,int(right.size()*6+4));
    text(title,b.x+11,b.y+8,b.w-16-room,11);
    text(right,b.x+b.w-5,b.y+8,room,10,cyan,2);
    draw(D::Line,b.x+5,b.y+15,b.w-10,0,0x517ca8);
}
void GameWindows::Frame::row(Box b,View title,View right,bool selected,bool live) {
    if(selected) draw(live?D::Highlight:D::Previous,b.x,b.y,b.w,b.h);
    int room=right.empty()?0:std::min(b.w/2,int(right.size()*5+4));
    unsigned front=selected?(live?ink:cyan):white;
    text(title,b.x+4,b.y+b.h*.5,b.w-8-room,std::min(12.,b.h*.91),front);
    text(right,b.x+b.w-4,b.y+b.h*.5,room,10,selected && live?ink:cyan,2);
}
double GameWindows::Damage::update(unsigned now,unsigned value,unsigned maximum) {
    // Presentations are spaced one, two or four game frames apart. Count
    // distinct pictures, so fast play keeps a readable quarter-second
    // fall. A new hit continues from the current length without a jump.
    constexpr unsigned duration=15;
    if(!maximum || limit!=maximum || value>hp || now-frame>4) {
        remaining=0;
        shown=value;
    } else if(value<hp) {
        start=shown;
        remaining=duration;
    } else if(remaining && now!=frame) {
        double t=double(--remaining)/duration;
        shown=value+(start-value)*t*t;
    }
    frame=now;
    hp=value;
    limit=maximum;
    return shown;
}

void GameWindows::Frame::gauge(Box b,double value,unsigned limit) {
    draw(D::Backing,b.x,b.y,b.w,b.h,0x304872);
    if(limit && value) draw(D::Gauge,b.x,b.y,b.w*std::min(value,double(limit))/limit,b.h,cyan);
}

bool GameWindows::can_inspect(const ConsoleState& s) {
    if(s.byte(0xf600)!=12 || !s.video.display() || s.word(0xf63a) || s.word(0xde10) ||
       s.word(0xcd10) || s.word(0xde56)!=2 || !s.word(0xde04) || s.byte(0xdf0f)!=1) return false;
    const auto id=s.word(0xde54);
    return (id && id<=30 && role(id)!=Role::Message) || id==58;
}

void GameWindows::over_scene(const WindowList& list,WindowList& result,
                             std::span<std::uint32_t,320*224> interface) {
    result.clear();
    for(auto& d:list) {
        const bool cover=d.kind==WindowDraw::Backing && d.color==Frame::navy;
        if(cover || d.kind==WindowDraw::Panel)
            for(int y=std::max(0,int(d.y));y<std::min(224.,d.y+d.h);++y)
                for(int x=std::max(0,int(d.x));x<std::min(320.,d.x+d.w);++x) interface[320*y+x]=0;
        if(cover) {
            // It also hid a window waiting behind it. One that sticks out stays.
            std::erase_if(result,[&](const WindowDraw& p) {
                const bool panel=p.kind==WindowDraw::Panel;
                return p.x>=d.x && p.y>=d.y && p.x+(panel?p.w:0)<=d.x+d.w && p.y+(panel?p.h:0)<=d.y+d.h;
            });
            continue;
        }
        if(d.kind!=WindowDraw::Dim) {result.push_back(d);continue;}
        // Fade the windows, not the strip of scenery between them.
        for(std::size_t i=0,n=result.size();i<n;++i) {
            const auto p=result[i];
            if(p.kind==WindowDraw::Panel && p.y<d.y+d.h && p.y+p.h>d.y)
                result.push_back({WindowDraw::Dim,p.x,p.y,p.w,p.h,d.color,{}});
        }
    }
}

const WindowList& GameWindows::compose(const ConsoleState& s,const GameText& game,int bags,
                                        std::span<std::uint32_t> pixels) {
    list.clear();
    if(!s.video.display() || !s.video.wide() || s.byte(0xf600)!=20) damage={};
    if(!s.video.display() || !s.video.wide()) return list;
    prepare(game);
    auto reader=game.translation();
    Frame frame{*this,s,game.cartridge(),reader,reader?&reader->vocabulary():nullptr,
                game.edition()!=Edition::Original,std::min(16u,unsigned(s.word(0xde04))),s.word(0xde54)};
    bool restored=false;
    if(bags<0) {
        if(frame.depth && frame.stack(0)==1 && frame.visible(1)) {
            if(!pixels.empty() && !frame.restore_field(pixels)) return list;
            restored=true;
        } else frame.transition();
    }
    frame.run(bags);
    if(!restored) frame.clear_corners(pixels);
    return list;
}

} // namespace psii::app
