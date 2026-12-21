// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/dungeon.h"
#include "app/r4.h"
#include <algorithm>
#include <queue>
#include <tuple>
#include <cmath>

namespace psii::app {
namespace {
template<class List,class T> bool contains(const List& list,const T& x) {
    return std::find(list.begin(),list.end(),x)!=list.end();
}
unsigned distance(Square a,Square b) {
    return unsigned(std::abs(int(a.x)-int(b.x))+std::abs(int(a.y)-int(b.y)));
}
struct Sprite {int x,y,w,h;unsigned pattern;};
template<class F> void sprites(const Video& v,F visit) {
    for(unsigned n=0,id=0;n<80 && id<80;++n) {
        auto* p=&v.sprite_cache[id*4];
        auto at=v.table()+id*8;
        auto word=[&](unsigned a){return 256u*v.ram[a]+v.ram[a+1];};
        visit(Sprite{int(word(at+6)&511)-128,((p[0]&1)<<8)+p[1]-128,
                     8*(1+((p[2]>>2)&3)),8*(1+(p[2]&3)),word(at+4)&2047});
        id=p[3]&127;
        if(!id) break;
    }
}
bool party(Sprite s) {return s.pattern>=0x300 && s.pattern<0x320;}

// Read only a stable, wide field. Scroll entries and pattern names belong
// to a private copy at presentation time. Reject unsupported arrangements.
Video::Pixel layer(const Video& v,unsigned k,unsigned x,unsigned y) {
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
bool window(const Video& v,unsigned x,unsigned y) {
    return ((x>=(v.reg[17]&31u)*16)==bool(v.reg[17]&128)) ||
           ((y>=(v.reg[18]&31u)*8)==bool(v.reg[18]&128));
}
bool visible(const Video& original,int x,int y) {
    if(x<0 || y<0 || x>=320 || y>=224 || !original.wide() || (original.reg[11]&4)) return false;
    bool seen=false;
    std::vector<Sprite> earlier;
    sprites(original,[&](Sprite p){
        auto overlaps=[&](int px,int py) {
            return std::any_of(earlier.begin(),earlier.end(),[&](Sprite q) {
                return px>=q.x && px<q.x+q.w && py>=q.y && py<q.y+q.h;
            });
        };
        // Chests are positioned by their bottom center. The anchor itself
        // is one row below the last sprite pixel.
        if(seen || party(p) || x!=p.x+p.w/2 || y!=p.y+p.h) {earlier.push_back(p);return;}
        auto v=std::make_unique<Video>(original);
        Preview host;
        for(int j=std::max(0,p.y);j<std::min(224,p.y+p.h);++j) {
            v->line=j;v->prepare_line(host);
            for(int i=std::max(0,p.x);i<std::min(320,p.x+p.w);++i) {
                auto s=v->sprites[i],a=layer(*v,0,i,j),b=layer(*v,1,i,j);
                if(!s.ink || overlaps(i,j) || window(*v,i,j) || v->palette[s.ink]!=v->image[j*320+i]) continue;
                if(s.priority || (!(a.priority&&a.ink) && !(b.priority&&b.ink))) {seen=true;return;}
            }
        }
    });
    return seen;
}
}

bool dungeon(unsigned area) {
    // The two US area tables have outdoor maps and towns first,
    // interiors from 13 through 100, then presentation resources.
    return area>=13 && area<=100;
}
Square leader(const ConsoleState& s) {
    return {s.word(0xc640),unsigned(s.word(0xe40a))/16,unsigned(s.word(0xe40e))/16};
}

void Trail::instruction(unsigned pc) {
    if(pc==0x7110) harm=true;
    if(pc==0x6fea || pc==0x700e) drop=true;
    if(pc==0x6fc2 || pc==0x70c8 || pc==0x70f0 || drop) transition=true;
}
void Trail::sample(const Machine& machine,Discoveries& book) {
    const auto& s=machine.state();
    auto at=leader(s);
    if(harm && dungeon(at.area) && !book.trail.empty()) {
        // The damage wait may run before the next ordinary display wait.
        if(!contains(book.hazards,at) && book.hazards.size()<65536 &&
           (book.trail.back().at==at || (s.word(0xe428)==0 && !s.word(0xf734)))) {
            if(book.trail.back().at!=at) {
                auto last=book.trail.back().at;
                if(book.trail.size()>=262144) return;
                book.trail.push_back({at,last.area==at.area && distance(last,at)==1?Arrival::Walk:Arrival::Break});
            }
            book.hazards.push_back(at);
        }
        harm=false;
    }
    if(!free_exploration(machine)) return;
    if(!dungeon(at.area)) {
        *this={};visited_outside=true;
        return;
    }
    if(s.word(0xe428) || (s.word(0xe40a)&15)!=8 || (s.word(0xe40e)&15)!=8) return;
    if(arriving || book.trail.empty() || book.trail.back().at!=at) {
        Arrival via=visited_outside?Arrival::Entry:Arrival::Break;
        if(!arriving && !book.trail.empty()) {
            auto before=book.trail.back().at;
            if(transition) via=drop?Arrival::Drop:Arrival::Passage;
            else if(before.area==at.area && distance(before,at)==1) via=Arrival::Walk;
        }
        if(book.trail.size()>=262144) return;
        book.trail.push_back({at,via});
    }
    arriving=visited_outside=drop=transition=harm=false;
    for(unsigned p=0xe800;p<0xf000;p+=64) {
        unsigned code=s.word(p+46);
        if(!s.word(p) || code<=0x200 || code>0x25d || (s.byte(p+2)&2)) continue;
        SeenChest c{{at.area,unsigned(s.word(p+10))/16,unsigned(s.word(p+14))/16},code-0x200};
        if(!contains(book.chests,c) && book.chests.size()<1024 &&
           visible(s.video,int(s.word(p+32))-128,int(s.word(p+30))-128))
            book.chests.push_back(c);
    }
}

FloorPlan FloorPlan::read(const Cartridge& cart,unsigned area) {
    FloorPlan plan;
    if(!dungeon(area)) return plan;
    // Follow the walking plane chosen by $9064. Rebuild only its block
    // numbers, so previously visited floors work after a cold load too.
    const unsigned row=0x27c0a+20*area;
    plan.width=(cart.byte(row+1)&15)*16;
    plan.height=(cart.byte(row+1)>>4)*16;
    auto table=cart.pointer(row+10)&0xffffff;
    for(unsigned i=0;i<plan.contact.size();++i) plan.contact[i]=cart.byte(table+i);
    unsigned src=cart.pointer(row+(cart.byte(row+10)&112?2:6))&0xffffff;
    plan.blocks.resize(plan.width*plan.height/4);
    // $5F04 covers runs of 32 positions with masks, then supplies literals
    // for any remaining positions. Limit output to the playable rectangle.
    for(unsigned start=0;start<plan.blocks.size();start+=32) {
        unsigned count=cart.byte(src++);
        if(count>=128) return {};
        std::uint32_t used=0;
        for(unsigned i=0;i<count;++i) {
            auto value=cart.byte(src++);
            auto mask=cart.pointer(src);
            src+=4;
            used|=mask;
            for(unsigned j=0;j<32;++j)
                if(mask&(0x80000000u>>j)) plan.blocks[start+j]=value;
        }
        for(unsigned j=0;j<32;++j)
            if(!(used&(0x80000000u>>j))) plan.blocks[start+j]=cart.byte(src++);
    }
    return plan;
}

FloorPlan::Terrain FloorPlan::terrain(int x,int y) const {
    if(x<0 || y<0 || unsigned(x)>=width || unsigned(y)>=height) return Wall;
    const unsigned mask=contact[blocks[(y/2)*(width/2)+x/2]];
    // $6D9C checks the corresponding high bit for exits. These end the
    // view without implying a solid wall or revealing the destination.
    unsigned bits=mask>>((y&1)*2+(x&1));
    if(!(bits&1)) return Open;
    return bits&16?Exit:Wall;
}

void Atlas::survey(unsigned area,const FloorPlan& plan) {
    if(plan.blocks.empty()) return;
    auto opaque=[&](int x,int y){return plan.terrain(x,y)!=FloorPlan::Open;};
    auto wall=[&](int x,int y){return plan.terrain(x,y)==FloorPlan::Wall;};
    // Trace from center to center. At an exact corner require both side
    // squares to be open so a diagonal cannot peek through a barrier.
    auto clear=[&](int x,int y,int dx,int dy) {
        int sx=dx<0?-1:1,sy=dy<0?-1:1;
        int nx=std::abs(dx),ny=std::abs(dy);
        for(int i=0,j=0;i<nx || j<ny;) {
            int cross=(2*i+1)*ny-(2*j+1)*nx;
            if(!cross && (opaque(x+sx,y) || opaque(x,y+sy))) return false;
            if(cross<=0) {x+=sx;++i;}
            if(cross>=0) {y+=sy;++j;}
            if(opaque(x,y)) return false;
        }
        return true;
    };
    for(auto it=ground.lower_bound({area,0,0});it!=ground.end() && it->area==area;++it) {
        if(it->x>=plan.width || it->y>=plan.height) continue;
        for(int dy=-3;dy<=3;++dy) for(int dx=-3;dx<=3;++dx) {
            if(!clear(it->x,it->y,dx,dy)) continue;
            int x=int(it->x)+dx,y=int(it->y)+dy;
            visible[{area,unsigned(x),unsigned(y)}]=
                North*wall(x,y-1) | South*wall(x,y+1) |
                West*wall(x-1,y) | East*wall(x+1,y);
        }
    }
}

Atlas::Atlas(Discoveries& b,Square now,const ConsoleState& s,const Cartridge* cart):book(b),here(now),cursor(now) {
    std::set<Square> blocked;
    for(unsigned p=0xe800;p<0xf000;p+=64) {
        if(!s.word(p) || !s.word(p+44) || (s.byte(p+2)&2)) continue;
        blocked.insert({now.area,unsigned(s.word(p+10))/16,unsigned(s.word(p+14))/16});
    }
    Square last{};
    std::map<unsigned,std::set<unsigned>> connected;
    std::optional<Square> target;
    for(auto [at,via]:b.trail) {
        ground.insert(at);
        if(via==Arrival::Entry) target=at;
        if(via==Arrival::Break) target.reset();
        if(via==Arrival::Walk) {
            if(last.area==at.area && distance(last,at)==1) {
                edges[last].insert(at);
                edges[at].insert(last);
            }
        } else if(via==Arrival::Passage || via==Arrival::Drop) {
            auto pair=std::pair{last,at};
            auto& set=via==Arrival::Drop?falls:links;
            if(!contains(set,pair)) set.push_back(pair);
            connected[last.area].insert(at.area);
            connected[at.area].insert(last.area);
            edges[last].insert(at);
        }
        last=at;
    }
    // A falling square forces the transition. It cannot also be used
    // as an ordinary junction. Only a separately observed passage returns.
    for(auto [a,z]:falls) edges[a]={z};
    for(auto& [from,next]:edges)
        std::erase_if(next,[&](Square to){return blocked.contains(to) && to!=here;});
    floors.push_back(now.area);
    for(size_t i=0;i<floors.size();++i)
        for(unsigned a:connected[floors[i]]) if(!contains(floors,a)) floors.push_back(a);
    std::sort(floors.begin(),floors.end());
    for(auto at:ground) visible.emplace(at,0);
    if(cart) for(auto area:floors) {
        auto plan=FloorPlan::read(*cart,area);
        // Prefer live terrain when on this floor. Moving actors are never
        // walls and remain separate in the route's blocker check.
        unsigned base=s.word(0xf732);
        if(area==s.word(0xc640) && (base==0x9000 || base==0xa800) &&
           plan.width*16==s.word(0xf722) && plan.height*16==s.word(0xf720))
            for(unsigned i=0;i<plan.blocks.size();++i) plan.blocks[i]=s.byte(base+i);
        survey(area,plan);
    }
    harm.insert(b.hazards.begin(),b.hazards.end());
    if(target && contains(floors,target->area)) {entrance=target;route=directions(*target);}
}
void Atlas::change_floor(int delta) {
    auto i=std::find(floors.begin(),floors.end(),cursor.area)-floors.begin();
    unsigned floor=floors[(i+int(floors.size())+delta)%floors.size()];
    if(floor==here.area) {cursor=here;return;}
    for(auto& step:route.steps) if(step.area==floor) {cursor=step;return;}
    for(auto& v:book.trail) if(v.at.area==floor) {cursor=v.at;return;}
}
void Atlas::mark() {
    if(!ground.contains(cursor)) return;
    if(!std::erase(book.marks,cursor) && book.marks.size()<65536) book.marks.push_back(cursor);
}
Directions Atlas::directions(Square goal) const {
    using Cost=std::pair<unsigned,unsigned>;
    using Node=std::pair<Cost,Square>;
    std::priority_queue<Node,std::vector<Node>,std::greater<Node>> pending;
    std::map<Square,Cost> best;
    std::map<Square,Square> parent;
    pending.push({best[here],here});
    while(!pending.empty()) {
        auto [cost,at]=pending.top();pending.pop();
        if(best.at(at)!=cost) continue;
        if(at==goal) {
            Directions result{{at},cost.first};
            while(at!=here) {at=parent.at(at);result.steps.push_back(at);}
            std::reverse(result.steps.begin(),result.steps.end());
            return result;
        }
        auto found=edges.find(at);
        if(found==edges.end()) continue;
        for(auto to:found->second) {
            Cost next{cost.first+harm.contains(to),cost.second+1};
            if(best.contains(to) && best.at(to)<=next) continue;
            best[to]=next;parent[to]=at;pending.push({next,to});
        }
    }
    return {};
}

// Rebuild just the rows occupied by the party on a private video copy.
// No writes to the VDP, collision flags, game palette or recorded picture.
bool reveal(const ConsoleState& state,std::span<std::uint32_t> pixels) {
    const auto& original=state.video;
    if(!dungeon(state.word(0xc640)) || !original.wide() || !original.display() ||
       (original.reg[11]&4) || pixels.size()!=320*224) return false;
    std::vector<Sprite> group;
    sprites(original,[&](Sprite p){if(party(p)) group.push_back(p);});
    if(group.empty()) return false;
    auto v=std::make_unique<Video>(original);
    Preview host;
    bool changed=false;
    for(int y=0;y<224;++y) {
        int left=320,right=0;
        for(auto p:group) if(y>=p.y && y<p.y+p.h) {
            left=std::min(left,p.x);right=std::max(right,p.x+p.w);
        }
        if(left>=right) continue;
        v->line=y;v->prepare_line(host);
        std::array<int,320> coverage{};
        for(int x=std::max(0,left);x<std::min(320,right);++x) {
            if(window(*v,x,y) || !v->sprites[x].ink || v->sprites[x].priority) continue;
            auto a=layer(*v,0,x,y);
            if(!a.ink || !a.priority || v->palette[a.ink]!=original.image[320*y+x]) continue;
            for(auto p:group) if(x>=p.x && x<p.x+p.w && y>=p.y && y<p.y+p.h) {
                for(int i=std::max(0,x-15);i<std::min(320,x+16);++i)
                    coverage[i]=std::max(coverage[i],std::min(12,16-std::abs(x-i)));
            }
        }
        for(int x=0;x<320;++x) if(coverage[x] && !window(*v,x,y)) {
            auto a=layer(*v,0,x,y),b=layer(*v,1,x,y),sp=v->sprites[x];
            int index=y*320+x;
            if(!a.ink || !a.priority || (sp.ink && sp.priority) ||
               v->palette[a.ink]!=original.image[index]) continue;
            unsigned back=sp.ink && !(b.ink && b.priority)?sp.ink:b.ink;
            if(!back) continue;
            unsigned raw=v->palette[back],old=pixels[index],color=0xff000000;
            constexpr unsigned levels[]{0,49,87,119,146,174,206,255};
            for(unsigned c=0;c<3;++c) {
                unsigned shift=16-8*c,under=levels[(raw>>(1+4*c))&7],k=coverage[x];
                color|=((((old>>shift)&255)*(16-k)+under*k)/16)<<shift;
            }
            changed|=old!=color;
            pixels[index]=color;
        }
    }
    return changed;
}
} // namespace psii::app
