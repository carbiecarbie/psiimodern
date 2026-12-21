// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/reading.h"
#include "console/machine.h"
#include <algorithm>
#include <stdexcept>

namespace psii::pt {
namespace {
Text digits(unsigned number) {
    auto value=std::to_string(number);
    return {value.begin(),value.end()};
}
Text with_article(const Noun& noun,bool initial) {
    if(noun.article.empty()) return noun.name;
    Text prefix=noun.article;
    if(initial) prefix.front()-=U'a'-U'A';
    return prefix+U" "+noun.name;
}
Text member(const ConsoleState& s,unsigned id) {
    if(id>=8) throw std::logic_error("Invalid party name index");
    Text name;
    for(unsigned j=0;j<4;++j) {
        unsigned c=s.byte(0xc660+4*id+j);
        // The Advance key can leave a space inside a four-cell name.
        // Keep all cells together when wrapping the surrounding sentence.
        if(c==196) break;
        if(!c) name+=U'\u00a0';
        else if(c>=11 && c<=36) name+=char32_t(U'A'+c-11);
        else if(c<=10) name+=char32_t(U'0'+c-1);
        else if(c>=37 && c<=62) name+=char32_t(U'a'+c-37);
    }
    return name;
}
void put(ConsoleState& s,unsigned pos,unsigned v) {
    s.ram[pos]=std::uint8_t(v>>8);
    s.ram[pos+1]=std::uint8_t(v);
}
bool ending(unsigned key) {return key>=0x182a && key<=0x1830;}
bool prologue(unsigned key) {return key>=0x1401 && key<=0x1406;}
}

// $F406 advances the field and battle lists separately. Count actual
// names at $112E6/$112F6 so a technique usable in both still counts once.
void Book::lessons(const Cartridge& cart) {
    for(unsigned id=0;id<8;++id) {
        unsigned levels=cart.pointer(0x1619e +4*id);
        unsigned field=cart.pointer(0x112e8)+id*32;
        unsigned battle=cart.pointer(0x112f8)+id*32;
        for(unsigned level=1;level<=50;++level) {
            unsigned gain=cart.byte(levels+14*(level-1)+13);
            unsigned a=gain&15,b=gain>>4;
            learns_pair[id][level]=a>1 || b>1 || (a && b && cart.byte(field)!=cart.byte(battle));
            field+=a;
            battle+=b;
        }
    }
}

Text Book::format(unsigned key,const ConsoleState& s) const {
    View input=messages.at(key);
    if(key==0x1217) {
        unsigned id=s.word(0xde60);
        if(id<8) {
            unsigned level=s.word(0xc00a+64*id);
            if(level<=50 && learns_pair[id][level]) input=label("learned").name;
        }
    }
    Text result;
    unsigned party=0;
    while(!input.empty()) {
        auto open=input.find(U'{');
        result+=input.substr(0,open);
        if(open==View::npos) break;
        auto close=input.find(U'}',open+1);
        if(close==View::npos) throw std::invalid_argument("Unclosed substitution");
        View tag=input.substr(open+1,close-open-1);
        input.remove_prefix(close+1);
        if(tag==U"NAME") {
            unsigned id=s.word(0xde60);
            if(id>=8) {
                do {
                    if(party>=4) throw std::logic_error("Missing party name");
                    id=s.word(0xc608+2*party++);
                } while(!id);
            }
            result+=member(s,id);
        } else if(tag==U"HERO") result+=member(s,0);
        else if(tag==U"NAME2") result+=member(s,s.word(0xde62));
        else if(tag==U"TECH") result+=techniques[s.byte(0xde66)&63];
        else if(tag==U"number" || tag==U"money" || tag==U"count") {
            auto n=s.longword(0xde6a);
            result+=digits(n);
            if(tag!=U"number") {
                const char* unit=tag==U"money"?(n==1?"money.one":"money.many"):
                                                (n==1?"count.one":"count.many");
                result+=U" "+label(unit).name;
            }
        } else if(tag==U"o:ITEM" || tag==U"O:ITEM")
            result+=with_article(items[s.byte(0xde68)&127],tag[0]==U'O');
        else if(tag==U"o:ENEMY" || tag==U"O:ENEMY")
            result+=with_article(enemies.at(s.word(0xde64)),tag[0]==U'O');
        else throw std::invalid_argument("Unknown substitution");
    }
    return result;
}

bool Reading::turn(unsigned ticks,bool pressed,bool timed) {
    const auto count=pages.at(page).characters;
    // A press that finishes the reveal cannot turn the page too, even
    // on the exact tick that would have shown its last letter.
    bool full=complete();
    unsigned reveal=(count*26*60+999)/1000;
    unsigned dwell=std::max(150u,(count*60+15)/16);
    elapsed=std::min(elapsed+ticks,reveal+dwell);
    if(pressed && !full) elapsed=reveal;
    visible=std::min(count,elapsed*1000/(26*60));
    if((pressed && full) || (timed && elapsed>=reveal+dwell)) {
        if(page+1==pages.size()) return true;
        ++page;
        elapsed=visible=0;
    }
    return false;
}

Reader::Reader(const Cartridge& cart,Book data):font(cart),book(std::move(data)),captions(cart,book,font) {
    book.lessons(cart);
    for(unsigned bank=0;bank<26;++bank) {
        unsigned start=cart.pointer(0x18be2+4*bank),at=start;
        for(unsigned n=1;n<=cart.byte(start);++n) {
            at+=cart.byte(start+n-1);
            unsigned id=(bank<<8)|n;
            if(!book.messages.contains(id)) throw std::invalid_argument("Missing text record");
            // The forced last tower request crosses the next directory in
            // the original. Give its bounded reading an independent end.
            if(id==0x0d05) endings[id]=196;
            else {
                unsigned stop=at;
                while(cart.byte(stop)<196) ++stop;
                endings[id]=cart.byte(stop);
            }
        }
    }
    if(book.messages.size()!=endings.size()) throw std::invalid_argument("Unexpected text record");
}

// The guest needs only a wait marker. Its reader still removes the
// actual request and initializes the window. Even the longest speech
// takes at most a leading break and one stop byte in the work area.
void Reader::prepare(Bytes& view) const {
    for(unsigned bank=0;bank<26;++bank) {
        unsigned start=0;
        for(unsigned i=0;i<4;++i) start=(start<<8)|view.at(0x18be2+4*bank+i);
        unsigned at=start;
        for(unsigned i=0;i<view.at(start);++i) {
            at+=view.at(start+i);
            view.at(at)=196;
        }
    }
}

void Reader::clear() {
    key=panel=level=origin=0;
    reading={};
    released=false;
}

void Reader::begin(ConsoleState& s) {
    mode=s.byte(0xf600);
    origin=s.word(0xcd18);
    unsigned width=192,rows=2;
    level=panel=0;
    if(ending(key)) {
        width=128;rows=7;
    } else if(key==0x1218) {
        width=160;rows=3;
    } else {
        for(unsigned i=std::min(16u,unsigned(s.word(0xde04)));i;--i) {
            unsigned p=0xdf00+(i-1)*16;
            unsigned id=s.word(p+14)&255;
            if(id!=8 && id!=28 && id!=33 && id!=101) continue;
            panel=id;level=i;
            width=8*(s.word(p+10)-1);
            rows=(s.word(p+12)-1)/2;
            // The answer panel at column 31 overlaps the last tile
            // of a wide prompt. The dream shares its stop mark but
            // never asks a question.
            if((id==28 || id==8) && endings.at(key)==197 && key!=0x1501 && key!=0x000c)
                width=std::min(width,184u);
            break;
        }
    }
    reading={font.wrap(book.format(key,s),width,rows)};
    last_frame=s.video.frames;
    released=false;
    s.ram[0xcd40]=s.ram[0xcd41]=195;
}

void Reader::control(ConsoleState& s) {
    if(!key || released || reading.pages.empty()) return;
    auto marker=endings.at(key);
    unsigned ticks=s.video.frames-last_frame;
    if(!ticks) return;
    last_frame=s.video.frames;
    bool pressed=(s.byte(0xf603)&0x70)!=0;
    // A timed battle notice can grow beyond the original single line.
    // Extra pages must not turn an automatic fight into a manual one.
    bool timed=prologue(key) || ending(key) || marker>=198;
    bool done=reading.turn(ticks,pressed,timed);
    bool final=reading.page+1==reading.pages.size();
    // C5 passes control to the next panel once the prompt is visible.
    // The first dream panel is manual even though its US marker is C5.
    bool prompt=marker==197 && key!=0x1501 && !ending(key);
    bool automatic=marker>=198 && !prologue(key);
    if(final && reading.complete() && (prompt || automatic) && !pressed) done=true;
    // The original panel code consumes one C3 per fresh press. Reset its
    // cursor before each check, leaving a second marker for the video pass.
    put(s,0xcd14,0xcd40);
    s.ram[0xcd40]=done?marker:195;
    if(done) {
        if(prologue(key)) {
            // The six original views have an additional fixed wait after
            // the text closes. The page dwell has already supplied it.
            put(s,0xcd22,0);
            put(s,0xf61a,1);
        }
        released=true;
    }
}

void Reader::before(unsigned pc,ConsoleState& s) {
    switch(pc) {
    case 0x206: captions.reset();clear();break;
    case 0x799a: clear();break;
    case 0x94f4:
        // The top record is being removed. A later window at the same
        // location must not inherit this prompt (including the title loop).
        if(level && s.word(0xde04)==level) clear();
        break;
    case 0x110fc:
        clear();
        key=s.word(0xcd00);
        if(!(key&255)) key=0;
        break;
    case 0x1126a: if(key) begin(s);break;
    case 0xfb56: control(s);break;
    case 0x7994:
        // Leave the ending's own minimum hold intact. Keep an unfinished
        // page on screen if it would outlast that hold.
        if(ending(key) && !released && s.word(0xf61a)==1) put(s,0xf61a,2);
        break;
    }
}

bool Reader::visible(const ConsoleState& s) const {
    if(!key || reading.pages.empty() || mode!=s.byte(0xf600)) return false;
    return !level || (s.word(0xde04)>=level && s.byte(0xdf0f+16*(level-1))==panel);
}

void Reader::paint(const ConsoleState& s,Pixels pixels,std::uint32_t ink,std::uint32_t paper) {
    if(!s.video.display()) return;
    if(!book.labels.empty()) captions.paint(s,pixels,ink,paper,font,book);
    if(!visible(s)) return;
    int x=((origin&126)*4+s.video.hscroll[0])&511;
    int y=(((origin>>7)&31)*8-s.video.scroll[0])&255;
    unsigned left=reading.visible;
    for(auto& line:reading.pages[reading.page].lines) {
        if(!left) break;
        auto n=std::min(left,unsigned(line.size()));
        font.print(pixels,x,y,View(line).substr(0,n),ink);
        left-=n;
        y+=16;
    }
}
} // namespace psii::pt
