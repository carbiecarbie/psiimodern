// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/reading.h"
#include <algorithm>
#include <stdexcept>

namespace psii::pt {
// The two illustrated panels have their own five-pixel lettering. Read
// strokes from the player's two pictures, outside the console's video
// memory. The year numbers, plots, orbits and moving marker stay native.
void Captions::diagrams(const Cartridge& cart,const Book& book) {
    auto unpack=[&](unsigned i) {
        unsigned at=cart.pointer(0x84a4+4*i)&0xffffff;
        std::vector<Pattern> tiles;
        while(cart.byte(at)<128) tiles.push_back(unpack_pattern(cart,at));
        unsigned map=cart.pointer(0x13768+(84+i)*8+2)+10;
        Inset source{};
        for(unsigned y=0;y<80;++y) for(unsigned x=0;x<80;++x) {
            auto index=cart.byte(map+(y/8)*10+x/8)-cart.byte(map);
            auto pair=tiles.at(index)[(y%8)*4+(x%8)/2];
            source[80*y+x]=(pair>>(x%2?0:4))&15;
        }
        return source;
    };
    auto graph=unpack(0),radar=unpack(1);
    struct Tiny {unsigned width{};std::array<unsigned,5> rows{};};
    std::map<char32_t,Tiny> alphabet;
    auto read=[&](char32_t c,const Inset& source,unsigned x,unsigned y,unsigned w) {
        auto& g=alphabet[c];
        g.width=w;
        for(unsigned j=0;j<5;++j) for(unsigned k=0;k<w;++k) {
            auto ink=source[(y+j)*80+x+k];
            if(ink==1 || ink==9 || ink==10 || ink==14) g.rows[j]|=1u<<k;
        }
    };
    read(U'E',graph,48,30,3);
    read(U'N',graph,52,30,4);
    read(U'R',graph,61,30,4);
    read(U'G',graph,66,30,4);
    read(U'T',graph,10,36,3);
    read(U'M',graph,18,36,4);
    read(U'P',graph,23,36,4);
    read(U'A',graph,62,48,3);
    read(U'I',graph,66,48,1);
    read(U'D',radar,52,9,4);
    read(U'Z',radar,61,9,3);
    read(U'O',radar,65,9,4);
    read(U'S',radar,75,9,3);
    read(U'L',radar,70,9,2);
    // Complete the missing letters from the horizontal and vertical
    // strokes above. The two accents are placed over the base glyph.
    auto& e=alphabet.at(U'E');
    auto& a=alphabet.at(U'A');
    alphabet[U'C']=e;
    alphabet[U'C'].rows[2]=e.rows[1];
    alphabet[U'H']={3,{a.rows[1],a.rows[1],a.rows[3],a.rows[1],a.rows[1]}};
    alphabet[U'U']={3,{a.rows[1],a.rows[1],a.rows[1],a.rows[1],a.rows[3]}};
    alphabet[U'V']=alphabet.at(U'U');
    alphabet[U'V'].rows[4]=a.rows[0];
    alphabet[U'.']={1,{0,0,0,0,1}};
    auto erase=[&](unsigned i,unsigned x,unsigned y,unsigned width,unsigned height) {
        for(unsigned j=y;j<y+height;++j) for(unsigned k=x;k<x+width;++k) {
            auto old=(i?radar:graph)[80*j+k];
            if(old==2 || old==3 || old==4) continue;
            bool grid=i?(k%16==15 || j%16==15):(k%6==0 || j%6==0);
            legends[i][80*j+k]=grid?2:1;
        }
    };
    erase(0,10,36,17,5);
    erase(0,48,30,26,5);
    erase(0,57,48,15,5);
    erase(1,9,17,28,5);
    erase(1,52,9,26,5);
    erase(1,2,41,28,6);
    erase(1,33,51,22,5);
    auto write=[&](unsigned i,unsigned code,unsigned x,unsigned y,unsigned color) {
        auto& word=book.label("diagram."+std::to_string(code));
        auto& text=code==0?word.compact:word.name;
        auto mark=[&](unsigned col,unsigned row) {
            if(col>=80 || row>=80) throw std::runtime_error("Diagram label overflow");
            bool grid=col%6==0 || row%6==0;
            legends[i][80*row+col]=(!i && color==4 && grid)?5:color;
        };
        for(auto c:text) {
            if(c>=U'a' && c<=U'z') c-=U'a'-U'A';
            if(c==U'Á' || c==U'Ó') {
                mark(x+2,y-2);
                mark(x+1,y-1);
                c=c==U'Á'?U'A':U'O';
            }
            auto& g=alphabet.at(c);
            for(unsigned j=0;j<5;++j) for(unsigned k=0;k<g.width;++k)
                if(g.rows[j]&(1u<<k)) mark(x+k,y+j);
            x+=g.width+1;
        }
    };
    write(0,0,10,36,4);
    write(0,1,48,30,3);
    write(0,2,55,48,4);
    write(1,3,9,17,3);
    write(1,4,51,9,3);
    write(1,5,3,41,4);
    write(1,6,33,51,3);
}

void Captions::diagram(Pixels pixels,unsigned index,unsigned x,unsigned y) const {
    // Sample the displayed swatches, including palette changes and
    // fades. The second pair of plots becomes visible only after the
    // librarian explains what to compare.
    auto dot=[&](unsigned col,unsigned row)->std::uint32_t& {
        return pixels[320*(y+row)+x+col];
    };
    std::array<std::uint32_t,6> colors{0,dot(1,1),index?dot(15,1):dot(6,1),
        index?dot(52,9):dot(48,30),index?dot(2,41):dot(11,37),dot(10,36)};
    auto& caption=legends[index];
    for(unsigned row=0;row<80;++row) for(unsigned col=0;col<80;++col)
        if(auto pen=caption[80*row+col]) dot(col,row)=colors[pen];
}
} // namespace psii::pt
