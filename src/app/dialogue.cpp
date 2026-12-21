// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/window_frame.h"
#include <limits>

namespace psii::app {
namespace {
struct Line {
    std::string shown;
    double width{}; // full advance in the 40-pixel lettering atlas
};

void center(WindowList& out,GameWindows::Box box,std::span<const Line> lines) {
    if(lines.empty()) return;
    const double step=std::min(18.,(box.h-6.)/lines.size());
    double size=std::min(15.,step*.91);
    for(auto& line:lines)
        if(line.width) size=std::min(size,(box.w-14.)*40/line.width);
    double y=box.y+(box.h-(lines.size()-1)*step)/2;
    for(auto& line:lines) {
        // Position the complete line even while only a prefix is visible.
        // Centering the prefix would move earlier letters on every tick.
        double w=line.width*size/40;
        if(!line.shown.empty())
            out.push_back({WindowDraw::Text,box.x+(box.w-w)/2,y,w,size,0xf2f7ff,line.shown});
        y+=step;
    }
}

struct Word {
    pt::View text;
    unsigned offset;
    double width;
    bool hard;
};

// Choose the most even lines that fit at the intended type size. Keep
// punctuation with its words, favor natural sentence boundaries and never
// cross an authored break. No word or reveal time moves to another page.
std::vector<unsigned> breaks(std::span<const Word> words,unsigned rows,double room) {
    struct Cut {
        double cost=std::numeric_limits<double>::infinity();
        unsigned start{};
        double longest{};
    };
    const unsigned n=unsigned(words.size());
    std::vector<std::vector<Cut>> best(rows+1,std::vector<Cut>(n+1));
    best[0][0].cost=0;
    const auto space=window_width(" ",40);
    for(unsigned r=1;r<=rows;++r) {
        for(unsigned j=r;j<=n;++j) {
            double span=0;
            for(unsigned k=j;k>=r;--k) {
                auto& word=words[k-1];
                span+=word.width+(j==k?0:space);
                auto& previous=best[r-1][k-1];
                double w=span*15/40;
                double excess=std::max(0.,w-room);
                double cost=previous.cost+w*w+25*excess*excess;
                if(k>1) {
                    auto last=words[k-2].text.back();
                    if(pt::View(U".!?…").find(last)!=pt::View::npos) cost-=800;
                    // Keep quantities with their units when they fit.
                    if(last>=U'0' && last<=U'9') cost+=2400;
                }
                if(cost<best[r][j].cost) best[r][j]={cost,k-1,std::max(w,previous.longest)};
                if(word.hard) break;
            }
        }
        if(best[r][n].longest<=room && best[r][n].cost<std::numeric_limits<double>::infinity()) {
            rows=r;
            break;
        }
    }
    std::vector<unsigned> starts(rows+1);
    starts[rows]=n;
    for(unsigned r=rows;r;--r) starts[r-1]=best[r][starts[r]].start;
    return starts;
}
}

void GameWindows::dialogue(WindowList& out,Box box,const pt::Page& page,unsigned visible) {
    if(!visible) return;
    std::vector<Word> words;
    unsigned offset=0;
    for(unsigned i=0;i<page.lines.size();++i) {
        pt::View line=page.lines[i];
        bool hard=std::binary_search(page.breaks.begin(),page.breaks.end(),i);
        for(size_t j=0;j<line.size();) {
            if(line[j]==U' ') {++j;continue;}
            auto word=line.substr(j,line.find(U' ',j)-j);
            words.push_back({word,offset+unsigned(j),window_width(Frame::latin(word),40),hard});
            hard=false;
            j+=word.size();
        }
        // Original soft breaks have no reveal tick. Preserve offsets even
        // when the new layout needs to insert or suppress a space.
        offset+=unsigned(line.size());
    }
    if(words.empty()) return;
    auto cuts=breaks(words,unsigned(std::min(page.lines.size(),words.size())),box.w-14);
    std::vector<Line> lines(cuts.size()-1);
    for(unsigned i=0;i<lines.size();++i) {
        auto& line=lines[i];
        for(unsigned k=cuts[i];k<cuts[i+1];++k) {
            auto& word=words[k];
            line.width+=word.width+(k==cuts[i]?0:window_width(" ",40));
            if(visible<=word.offset) continue;
            if(!line.shown.empty()) line.shown+=' ';
            line.shown+=Frame::latin(word.text.substr(0,visible-word.offset));
        }
    }
    center(out,box,lines);
}

void GameWindows::Frame::native_lines(Box b,std::span<const Str> lines,bool printed) {
    // The cartridge scrolls rows independently. Keep exactly the glyphs
    // already visible in VRAM, including previously scrolled lines.
    auto capacity=lines.size();
    while(!lines.empty() && lines.back().empty()) lines=lines.first(lines.size()-1);
    while(!lines.empty() && lines.front().empty()) lines=lines.subspan(1);
    if(lines.empty()) return;
    std::vector<Line> shown;
    for(auto& line:lines) shown.push_back({line,window_width(line,40)});
    // Use the prepared work area only to measure a matching unfinished
    // line. A later request can already own it while the old one is up.
    unsigned next=s.word(0xcd14);
    if(printed && s.word(0xcd10) && next>0xcd40 && next<0xd000) {
        unsigned at=next;
        while(at>0xcd40 && s.byte(at-1)==0xc1) --at;
        // Immediately after a scroll the old second row is still on
        // screen, one tick before the next line gets its first glyph.
        if(at>0xcd40 && at<next && s.byte(at-1)==0xc3) --at;
        while(at>0xcd40 && next-at<40 && s.byte(at-1)<128) --at;
        auto read=[&] {
            Str full;
            while(at<0xd000 && full.size()<40 && s.byte(at)<128)
                full+=ui.letters[cart.byte(0x12bc9+2*s.byte(at++))];
            full.resize(full.find_last_not_of(' ')+1);
            return full;
        };
        auto full=read();
        if(full.starts_with(lines.back())) {
            shown.back().width=window_width(full,40);
            if(at<next && s.byte(at)==0xc3) ++at;
            // A pair of C1 codes starts a row. Reserve it from the
            // first glyph, stopping at the page marker or the box edge.
            while(shown.size()<capacity && at+1<0xd000 && s.word(at)==0xc1c1) {
                at+=2;
                auto more=read();
                if(more.empty()) break;
                shown.push_back({{},window_width(more,40)});
            }
        }
    }
    center(ui.list,b,shown);
}
} // namespace psii::app
