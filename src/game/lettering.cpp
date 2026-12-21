// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/lettering.h"
#include <algorithm>
#include <bit>
#include <stdexcept>

namespace psii::pt {
void Lettering::Glyph::trim() {
    unsigned columns=0;
    for(auto v:mask) columns|=v;
    if(!columns) {advance=4;return;}
    auto offset=std::countr_zero(columns);
    for(auto& v:mask) v>>=offset;
    advance=std::bit_width(columns>>offset)+1;
}

Pattern unpack_pattern(const Cartridge& cart,unsigned& at) {
    Pattern pairs{};
    unsigned covered=0;
    for(unsigned n=cart.byte(at++);n;--n) {
        auto pair=cart.byte(at++);
        auto bits=cart.pointer(at);
        at+=4;
        for(unsigned j=0;j<32;++j)
            if(bits&(1u<<(31-j))) pairs[j]=pair;
        covered|=bits;
    }
    for(unsigned j=0;j<32;++j)
        if(!(covered&(1u<<(31-j)))) pairs[j]=cart.byte(at++);
    return pairs;
}

Lettering::Lettering(const Cartridge& cart) {
    unsigned at=0x29eb8;
    std::vector<Glyph> font;
    while(cart.byte(at)<128 && font.size()<192) {
        const auto pairs=unpack_pattern(cart,at);
        Glyph g;
        for(unsigned j=0;j<32;++j) {
            for(unsigned i=0;i<2;++i)
                if(((pairs[j]>>(4-4*i))&15)!=11)
                    g.mask[8+j/4]|=1u<<((j%4)*2+i);
        }
        g.trim();
        font.push_back(g);
    }
    constexpr View plain=U" 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz,.;\"?!'-…";
    for(unsigned i=0;i<plain.size();++i)
        letters[plain[i]]=font.at(cart.byte(0x12bc9+2*i));
    letters[U'\u00a0']=letters.at(U' ');
    letters[U':']=font.at(cart.byte(0x12bc9+2*119));
    letters[U'/']=font.at(0x64);
    letters[U'’']=letters.at(U'\'');
    letters[U'‘']=letters.at(U'\'');
    auto special=[&](char32_t c,unsigned top,std::initializer_list<unsigned> rows) {
        auto& g=letters[c];
        g={};
        for(auto row:rows) g.mask.at(top++)=row;
        g.trim();
    };
    special(U'…',14,{21});
    special(U'“',7,{54,27,27});
    special(U'”',7,{27,27,54});
    special(U'—',11,{255});
    special(U'–',11,{63});
    special(U'(',8,{4,2,1,1,1,2,4});
    special(U')',8,{1,2,4,4,4,2,1});
    special(U'+',9,{4,4,31,4,4});
    special(U'%',8,{19,11,4,26,25});
    auto accent=[&](View accented,View roots,char mark) {
        for(size_t i=0;i<roots.size();++i) {
            Glyph g=letters.at(roots[i]);
            if(roots[i]==U'i') g.mask[6]=g.mask[7]=0;
            unsigned top=0;
            while(top<16 && !g.mask[top]) ++top;
            if(top==16) throw std::logic_error("Missing base letter");
            for(auto& row:g.mask) row<<=2;
            unsigned x=(g.advance-2)/2+2;
            if(mark=='c') {
                // Keep the entire C on the common baseline. The mark
                // sits in the two rows reserved below every letter.
                g.mask[14]=1u<<(x+1);
                g.mask[15]=3u<<(x-1);
            } else {
                auto& a=g.mask[top-3];
                auto& b=g.mask[top-2];
                switch(mark) {
                case '/': a=1u<<(x+1);b=1u<<x;break;
                case '\\': a=1u<<(x-1);b=1u<<x;break;
                case '^': a=1u<<x;b=5u<<(x-1);break;
                case '~': a=18u<<(x-2);b=13u<<(x-2);break;
                case ':': a=5u<<(x-1);break;
                }
            }
            g.trim();
            letters[accented[i]]=g;
        }
    };
    // Latin ink occupies the lower half of the tile pair. Move the
    // whole alphabet together so a descender fits even on the last row.
    for(auto& [c,g]:letters) {
        std::move(g.mask.begin()+2,g.mask.end(),g.mask.begin());
        g.mask[14]=g.mask[15]=0;
    }
    accent(U"áéíóúÁÉÍÓÚ",U"aeiouAEIOU",'/');
    accent(U"àÀ",U"aA",'\\');
    accent(U"âêôÂÊÔ",U"aeoAEO",'^');
    accent(U"ãõÃÕ",U"aoAO",'~');
    accent(U"çÇ",U"cC",'c');
    accent(U"üÜ",U"uU",':');
}

unsigned Lettering::width(View line) const {
    unsigned w=0;
    for(auto c:line) w+=letters.at(c).advance;
    return w;
}

void Lettering::print(Pixels pixels,int x,int y,View line,std::uint32_t ink,unsigned limit) const {
    // Tight labels may use the empty column after a glyph. Never
    // crop ink or scale the player's letters to fit a short field.
    unsigned w=limit?width(line):0;
    unsigned remove=w>limit?w-limit:0;
    if(remove>line.size()) throw std::logic_error("Label exceeds its field");
    unsigned spacing=0;
    for(auto c:line) {
        auto& g=letters.at(c);
        for(int row=0;row<16;++row) {
            if(unsigned(y+row)>=224) continue;
            for(auto bits=g.mask[row];bits;bits&=bits-1) {
                int px=x+std::countr_zero(bits);
                if(unsigned(px)<320) pixels[320*(y+row)+px]=ink;
            }
        }
        x+=int(g.advance);
        spacing+=remove;
        if(spacing>=line.size()) {--x;spacing-=unsigned(line.size());}
    }
}

std::vector<Page> Lettering::wrap(View text,unsigned limit,unsigned rows) const {
    if(!rows || limit<8) throw std::invalid_argument("Empty text rectangle");
    std::vector<Text> lines;
    std::vector<size_t> paragraphs,breaks;
    Text line;
    unsigned used=0;
    auto finish=[&] {
        if(line.empty()) return;
        lines.push_back(std::move(line));
        line.clear();
        used=0;
    };
    for(size_t i=0;i<text.size();) {
        if(text[i]==U'\n') {
            finish();
            if(i && text[i-1]==U'\n') paragraphs.push_back(lines.size());
            else breaks.push_back(lines.size());
            ++i;
            continue;
        }
        if(text[i]==U' ') {++i;continue;}
        auto next=text.find_first_of(U" \n",i);
        auto word=text.substr(i,next-i);
        unsigned w=width(word);
        if(w>limit) throw std::invalid_argument("Unbreakable word exceeds text rectangle");
        if(used && used+4+w>limit) finish();
        if(used) {line+=U' ';used+=4;}
        line+=word;
        used+=w;
        i+=word.size();
    }
    finish();
    if(lines.empty()) throw std::invalid_argument("Empty message");
    // Use spare rows on the last page to avoid stranding a single
    // line. Prefer a paragraph break if the page count stays the same.
    std::vector<Page> pages;
    for(size_t i=0;i<lines.size();) {
        size_t last=std::min(i+rows,lines.size());
        if(last<lines.size()) {
            size_t spare=(rows-(lines.size()-i)%rows)%rows;
            size_t earliest=std::max(i+std::min(rows,2u),last-spare);
            auto split=std::upper_bound(paragraphs.begin(),paragraphs.end(),last);
            if(split!=paragraphs.begin() && split[-1]>=earliest) last=split[-1];
            else if(lines.size()-last==1 && last>earliest) --last;
        }
        auto& page=pages.emplace_back();
        for(;i<last;++i) {
            if(!page.lines.empty() && std::binary_search(breaks.begin(),breaks.end(),i))
                page.breaks.push_back(unsigned(page.lines.size()));
            page.characters+=unsigned(lines[i].size());
            page.lines.push_back(std::move(lines[i]));
        }
    }
    return pages;
}
} // namespace psii::pt
