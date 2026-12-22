// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/field_scene.h"
#include "app/scenery.h"
#include <algorithm>
#include <cstring>

namespace psii::app {
namespace {
using scenery::color;
constexpr int columns=FieldPicture::width/8,rows=FieldPicture::height/8;
constexpr unsigned window_tiles=0x500,scenery_tiles=0x300;

// Which points of a block belong to the ground around the thing. Ground is
// at least two points wide everywhere. Smaller groups of the same color
// inside the thing are its own, such as snow on a peak.
std::array<bool,1024> around(const std::array<std::uint8_t,1024>& ink,unsigned own) {
    std::array<bool,1024> ground{},seen{};
    std::vector<std::vector<int>> groups; // squares of two by two points, by their first
    std::size_t largest=0;
    auto bare=[&](int n) {return !(own>>(ink[n]&15)&1);};
    auto open=[&](int n) {
        return n%32<31 && n<992 && !seen[n] && bare(n) && bare(n+1) && bare(n+32) && bare(n+33);
    };
    for(int first=0;first<1024;++first) {
        if(!open(first)) continue;
        auto& group=groups.emplace_back(1,first);
        seen[first]=true;
        for(std::size_t i=0;i<group.size();++i) {
            const int n=group[i];
            for(const auto& [near_,inside]:{std::pair{n-1,n%32>0},{n+1,n%32<31},{n-32,n>=32},{n+32,n<992}})
                if(inside && open(near_)) {seen[near_]=true;group.push_back(near_);}
        }
        largest=std::max(largest,group.size());
    }
    for(const auto& group:groups) {
        if(group.size()<20 || 4*group.size()<=largest) continue;
        for(int n:group) for(int step:{0,1,32,33}) ground[n+step]=true;
    }
    return ground;
}
// What each drawn square is. The cartridge says what is solid and what
// covers the party, never how tall something is. These are our own numbers,
// chosen by looking at every square of the maps that use this set.
enum Kind:std::uint8_t { Flat,Wall,Face,Machine,Low,Pipe,Pool };
struct Range {std::uint16_t last;Kind kind;};
constexpr int heights[]{0,24,24,9,6,11,0};
constexpr int thickness[]{0,8,8,8,4,6,0};
// Pipe dungeons and plain interiors. Each line runs up to its number.
constexpr Range pipe_squares[]{
    {0x000,Flat},{0x004,Wall},{0x00d,Face},{0x00e,Wall},{0x014,Face},{0x015,Wall},{0x019,Face},
    {0x02d,Wall},{0x02f,Flat},{0x031,Face},{0x033,Flat},{0x034,Wall},{0x03d,Face},{0x04b,Flat},
    {0x052,Wall},{0x061,Flat},{0x0ba,Machine},{0x0bb,Wall},{0x0d6,Flat},{0x0db,Face},{0x0dc,Flat},
    {0x11d,Machine},{0x121,Flat},{0x13d,Machine},{0x152,Pipe},{0x15a,Low},{0x169,Machine},
    {0x16d,Wall},{0x176,Face},{0x179,Wall},{0x185,Face},{0x197,Wall},{0x19c,Face},{0x1ba,Flat},
    {0x1cb,Machine},{0x21c,Pool},{0x228,Flat},{0x22a,Wall},{0x22d,Flat},{0x232,Wall},{0x233,Face},{0x7ff,Flat}};
constexpr Range haze_squares[]{
    {0x023,Flat},{0x027,Wall},{0x033,Face},{0x034,Wall},{0x037,Face},{0x045,Wall},{0x0ca,Flat},
    {0x0cd,Wall},{0x0d9,Face},{0x7ff,Flat}};

// Things made of whole blocks of four by four squares.
enum Form:std::uint8_t {
    Stand,      // a fixed place to stand on, at the lower edge of the block
    Mass,       // stands where its column of blocks ends
    Cliff,      // the visible side of rock, as tall as it was drawn
    Rock        // the rock above a cliff, level with its edge
};
struct Thing {
    std::uint8_t first,last;
    Form form;
    std::uint8_t foot;          // points between places to stand, 64 for the block below
    std::uint8_t rise,rows,deep;// height, the rows drawn for it, and thickness
    int plain=-1;               // the block of bare ground drawn around it
    int inset=0;                // a border that also belongs to the ground
    unsigned own=0;             // its own colors, when the ground around it is not that plain
};
constexpr Thing town_things[]{
    {0x01,0x02,Stand,64,27,27,7},{0x03,0x06,Stand,32,27,27,7},{0x07,0x08,Stand,64,27,27,7},
    {0x09,0x0a,Stand,32,27,27,7},{0x0b,0x0c,Stand,64,27,27,7},{0x0d,0x11,Stand,32,27,27,7},
    {0x12,0x13,Stand,64,27,27,7},{0x14,0x15,Stand,32,27,27,7},{0x16,0x16,Stand,64,64,64,0},
    {0x17,0x17,Stand,32,64,64,0},{0x18,0x19,Stand,64,64,64,0},{0x1a,0x1b,Stand,32,64,64,0},
    {0x1c,0x1d,Stand,32,27,27,7},{0x1e,0x1f,Stand,64,35,35,7},{0x20,0x21,Stand,32,35,35,7},
    {0x22,0x24,Stand,32,32,32,0},{0x25,0x25,Stand,32,22,22,6},{0x26,0x26,Stand,64,54,54,4},
    {0x27,0x27,Stand,32,54,54,4},{0x28,0x29,Stand,64,54,54,4},{0x2a,0x2b,Stand,32,54,54,4},
    {0x2c,0x51,Mass,0,8,8,4},{0x7e,0x85,Stand,16,16,16,0,0x52}};
constexpr Thing haze_things[]{
    {0x10,0x10,Stand,32,32,32,0,0x01},{0x11,0x12,Stand,32,32,32,0,0x0a},{0x15,0x15,Stand,32,28,28,0,0x01,3},
    {0x17,0x18,Stand,16,16,16,0,0x0a},{0x19,0x19,Stand,32,32,32,0,0x0a},{0x1a,0x1b,Stand,16,16,16,0,0x0a},
    {0x1c,0x1c,Stand,32,32,32,0,0x0a}};
constexpr Thing cave_things[]{
    {0x19,0x19,Stand,32,32,32,0,0x02},{0x33,0x41,Cliff,0,32,0,0},{0x44,0x44,Rock,0,32,0,0},{0x49,0x4f,Rock,0,32,0,0}};
constexpr Thing raised_things[]{
    {0x22,0x22,Stand,32,18,32,0,0x10},{0x27,0x41,Mass,0,10,12,0,0x00,0,0xf004},
    {0x42,0x45,Mass,0,20,32,0,0x00,0,0x01e0},{0x46,0x5f,Mass,0,20,32,0,0x00,0,0xffff},
    {0x61,0x61,Stand,32,20,32,0,0x00,0,0xf802},{0x62,0x62,Stand,32,20,32,0,0x00,0,0x03e2},
    {0x64,0x64,Stand,32,18,32,0,0x00}};
constexpr Thing world_things[]{
    {0x01,0x01,Stand,32,26,32,0},{0x02,0x02,Mass,0,14,16,4},{0x05,0x08,Stand,32,26,32,0},
    {0x39,0x3e,Mass,0,14,16,4},{0x4c,0x4f,Mass,0,28,48,0},{0x50,0x53,Mass,0,12,12,0},
    {0x54,0x54,Stand,32,26,32,0},{0x65,0x6e,Mass,0,14,20,0},{0x70,0x70,Mass,0,12,12,0},
    {0x82,0x86,Mass,0,28,48,0}};

struct Set {
    unsigned first,last;            // areas
    FieldPicture::Scale scale;
    std::span<const Range> squares;
    std::span<const Thing> things;
    // The plain floor, repeated every four squares. It fills what a wall hid.
    std::array<std::uint16_t,4> floor{};
};
constexpr std::array<std::uint16_t,4> pipe_floor{0x32,0x33,0x2e,0x2f},haze_floor{3,4,3,4};
constexpr Set sets[]{
    {0,0,FieldPicture::World,{},world_things},
    {1,3,FieldPicture::Raised,{},raised_things},
    {4,12,FieldPicture::Town,{},town_things},
    {13,15,FieldPicture::Indoors,pipe_squares,{},pipe_floor},
    {16,17,FieldPicture::Indoors,haze_squares,haze_things,haze_floor},
    {18,22,FieldPicture::Cave,{},cave_things},
    {23,66,FieldPicture::Indoors,pipe_squares,{},pipe_floor},
    {67,100,FieldPicture::Indoors,haze_squares,haze_things,haze_floor}};
const Set* set_of(unsigned area) {
    for(const auto& s:sets) if(area>=s.first && area<=s.last) return &s;
    return nullptr;
}
std::uint64_t mix(std::uint64_t n,std::uint64_t v) {
    n=(n^v)*0xff51afd7ed558ccdu;
    return n^(n>>32);
}
std::uint64_t digest(std::uint64_t n,const void* from,std::size_t bytes) {
    const auto* p=static_cast<const std::uint8_t*>(from);
    for(;bytes>=8;p+=8,bytes-=8) {
        std::uint64_t v;
        std::memcpy(&v,p,8);
        n=mix(n,v);
    }
    return n;
}
// One square in palette entries. Zero is transparent.
void decode(const Video& v,unsigned name,std::uint8_t* to,int pitch,std::uint8_t raised) {
    const auto* tile=v.ram.data()+(name&2047)*32;
    const unsigned bank=(name>>9)&48,fx=name&2048?7:0,fy=name&4096?7:0;
    for(unsigned y=0;y<8;++y) for(unsigned x=0;x<8;++x) {
        const unsigned px=x^fx,py=y^fy;
        const unsigned ink=(tile[4*py+px/2]>>(px&1?0:4))&15;
        to[pitch*y+x]=std::uint8_t(ink?ink|bank|(name&32768?raised:0):0);
    }
}
unsigned cell(const Video& v,unsigned k,unsigned col,unsigned row) {
    return v.word((k?(v.reg[4]&7)*8192u:(v.reg[2]&56)*1024u)+2*((row&31)*64+(col&63)));
}

// Turn squares into plates. Within one column, the rows closest to where
// something stands are its front. Everything farther back is its top.
struct Builder {
    FieldPicture& out;
    const Set& set;
    const std::vector<std::uint16_t>& names;
    const std::vector<std::uint8_t>& blocks;
    int top;                            // rows of the map above the region
    struct Cell {
        int id{},foot{},rise{},rows{},deep{}; // no id lies on the ground
        const Thing* thing{};
    };
    std::vector<Cell> cells=std::vector<Cell>(columns*rows);
    std::vector<Kind> kind=std::vector<Kind>(columns*rows);

    void plate(int x,int y,int z,std::array<int,3> a,std::array<int,3> b,int u,int v,
               std::array<int,2> du,std::array<int,2> dv,Plate::Side side,int shade,int twist=0) {
        auto s=[](int n) {return std::int16_t(n);};
        auto t=[](int n) {return std::int8_t(n);};
        out.plates.push_back({s(x),s(y),s(z),s(u),s(v),{t(a[0]),t(a[1]),t(a[2])},{t(b[0]),t(b[1]),t(b[2])},
                              {t(du[0]),t(du[1])},{t(dv[0]),t(dv[1])},side,std::uint8_t(shade),t(twist)});
    }
    void identify() {
        for(int i=0;i<columns*rows;++i) {
            if(!names[i]) continue;
            for(const auto& t:set.things) if(blocks[i]>=t.first && blocks[i]<=t.last) {
                cells[i]={256+t.form*256+t.rise,0,t.rise,t.rows,t.deep,&t};
                break;
            }
            if(cells[i].thing) continue;
            for(const auto& r:set.squares) if((names[i]&2047)<=r.last) {kind[i]=r.kind;break;}
            const auto k=kind[i];
            if(k && k!=Pool) cells[i]={k==Face?Wall:k,0,heights[k],heights[k],thickness[k],nullptr};
        }
    }
    // Where each square stands. The lower edge of its column, in general.
    void bases() {
        for(int c=0;c<columns;++c) for(int r=rows;r-->0;) {
            const auto first=cells[r*columns+c];
            if(!first.id) continue;
            if(first.thing && first.thing->form==Stand) {
                const int step=first.thing->foot,above=8*((top+r)&3);
                cells[r*columns+c].foot=8*r-above+(above/step+1)*step;
                continue;
            }
            const int end=r+1;
            while(r>0 && cells[(r-1)*columns+c].id==first.id) --r;
            // What leaves the region goes on. Its foot is somewhere below.
            const int foot=first.thing && first.thing->form!=Cliff && end==rows?8*end+128:8*end;
            for(int q=r;q<end;++q) {
                auto& at=cells[q*columns+c];
                at.foot=foot;
                if(!first.thing) continue;
                if(first.thing->form==Cliff) {
                    // Every one is two blocks tall, even where the region
                    // ends. In the open the ledges above it are low.
                    at.rows=end<rows?8*(end-r):std::max(64,8*(end-r));
                    at.foot=8*r+at.rows;
                    if(out.scale==FieldPicture::Cave && out.area==18) at.rise=16;
                }
            }
            if(first.thing) continue;
            // A face of three squares under its rim stands on its own,
            // even where another wall continues below it.
            for(int q=r;q<end;++q) {
                if(kind[q*columns+c]!=Face) continue;
                int e=q;
                while(e<end && kind[e*columns+c]==Face) ++e;
                if(e-q==3) for(int i=q;i<e;++i) cells[i*columns+c].foot=e*8;
                q=e;
            }
        }
    }
    // How high a square is where one of its rows was drawn.
    static int height(const Cell& at,int row) {
        return at.id?std::clamp((at.foot-row)*at.rise/std::max(1,at.rows),0,at.rise):0;
    }
    void sides(int c,int r,int y0,int y1,bool front) {
        const auto& at=cells[r*columns+c];
        for(int step:{-1,1}) {
            const int n=c+step;
            if(n<0 || n>=columns) continue;
            const auto& other=cells[r*columns+n];
            if(front && at.thing && at.thing->form==Cliff) {
                // Two walls of rock that end in different places meet here.
                const int near_=height(at,y1),far_=height(at,y0),low=height(other,y1),back=height(other,y0);
                if(near_<low || far_<=back) continue;
                plate(8*c+(step>0?8:0),y1+near_,near_,{0,y0-y1+far_-near_,far_-near_},{0,low-near_,low-near_},
                      8*c+(step>0?7:0),y1,{0,y0-y1},{0,0},step<0?Plate::West:Plate::East,160,back-far_-low+near_);
                continue;
            }
            const bool seen=!other.id || other.rise<at.rise || (!front && other.foot-y0<=other.rows);
            if(!seen) continue;
            const int x=8*c+(step>0?8:0),u=8*c+(step>0?7:0),size=y1-y0,h=at.rise;
            const auto side=step<0?Plate::West:Plate::East;
            if(!front) plate(x,y0+h,h,{0,size,0},{0,0,-h},u,y0,{0,size},{0,0},side,150);
            else if(at.deep) plate(x,at.foot,at.foot-y1,{0,-at.deep,0},{0,0,size},u,y1,{0,0},{0,-size},side,160);
        }
    }
    // Mountains and forests are one surface. Their outline is irregular, so
    // each column ends somewhere else and would have heights of its own. The
    // squares around a corner share the height there and leave no gap. What
    // has a thickness is a box with straight sides.
    bool joined(int c,int r) const {
        if(c<0 || c>=columns || r<0 || r>=rows) return false;
        const auto* thing=cells[r*columns+c].thing;
        return thing && thing->form==Mass && !thing->deep;
    }
    // The height of the squares of one row at a corner, for the row above it
    // or below it. Both rows count when one of the columns goes on through it.
    int corner(int c,int r,bool below) const {
        bool through=false;
        for(int i:{c-1,c}) through|=joined(i,r-1) && joined(i,r) && cells[(r-1)*columns+i].foot==cells[r*columns+i].foot;
        int sum=0,n=0;
        for(int j:{r-1,r}) for(int i:{c-1,c}) {
            if(!joined(i,j) || (!through && (j==r)!=below)) continue;
            const auto& at=cells[j*columns+i];
            sum+=std::min(at.rise,(at.foot-8*r)*at.rise/at.rows);
            ++n;
        }
        return (sum+n/2)/n;
    }
    void build() {
        identify();
        bases();
        out.plates.clear();
        for(int r=0;r<rows;++r) for(int c=0;c<columns;++c) {
            const auto& at=cells[r*columns+c];
            if(!at.id) continue;
            const int h=at.rise,x=8*c,y=8*r;
            if(joined(c,r)) {
                const int low=corner(c,r+1,false),east=corner(c+1,r+1,false)-low,north=corner(c,r,true)-low;
                plate(x,y+8+low,low,{8,east,east},{0,north-8,north},x,y+8,{8,0},{0,-8},Plate::Slope,255,
                      corner(c+1,r,true)-low-east-north);
                continue;
            }
            // The split between front and top can fall inside a square.
            const int split=std::clamp(at.foot-at.rows,y,y+8);
            if(split>y) {
                plate(x,y+h,h,{8,0,0},{0,split-y,0},x,y,{8,0},{0,split-y},Plate::Top,255);
                sides(c,r,y,split,false);
            }
            if(split<y+8) {
                // A slope covers more rows than its height.
                auto up=[&](int row) {return (at.foot-row)*h/at.rows;};
                const int low=up(y+8),high=up(split);
                plate(x,y+8+low,low,{8,0,0},{0,high-low-(y+8-split),high-low},x,y+8,{8,0},{0,split-y-8},Plate::Front,255);
                sides(c,r,split,y+8,true);
            }
        }
    }
};
} // namespace

bool FieldReader::prepared(unsigned area) {return set_of(area);}

bool FieldReader::read(const ConsoleState& s,FieldPicture& out) {
    const auto& v=s.video;
    if(s.byte(0xf600)!=12 || !v.display() || !v.wide() || !v.mode5() || (v.reg[16]&0x33)!=1 ||
       (v.reg[11]&7)) return false;
    const unsigned area=s.word(0xc640);
    const int map_h=s.word(0xf720)/32,map_w=s.word(0xf722)/32;
    const auto* set=set_of(area);
    if(!set || !map_h || !map_w || map_h*map_w>0x1800) return false;
    // The party walks on one plane. Its map is the one the game consults.
    const unsigned walk=s.word(0xf732);
    if(walk!=0x9000 && walk!=0xa800) return false;
    const unsigned near_=walk==0x9000?1:0; // the video plane that shows it
    auto steps=[](int n,int size) {return ((n%size)+size)%size;};
    // The camera in memory can be a step ahead. The video registers say
    // where the picture is, except for whole turns of the plane.
    auto place=[&](int wanted,int shown,int turn) {return wanted+steps(shown-wanted+turn/2,turn)-turn/2;};
    const int x=place(s.word(0xf71e),-int(v.hscroll[near_]),512);
    const int y=place(s.word(0xf71c),v.scroll[near_],256);
    const int left=(x-FieldPicture::margin-steps(x-FieldPicture::margin,32))/8;
    const int top=(y-FieldPicture::above-steps(y-FieldPicture::above,32))/8;
    auto square_of=[&](unsigned block,int c,int r) {return s.word(0x6800+32*block+2*(4*(r&3)+(c&3)));};
    different=0;
    // One plane of the map, corrected by what is on the screen now.
    auto squares=[&](unsigned from,unsigned plane,std::vector<std::uint8_t>* blocks) {
        std::vector<std::uint16_t> names(columns*rows);
        for(int r=0;r<rows;++r) for(int c=0;c<columns;++c) {
            const int col=left+c,row=top+r;
            // The world goes around. What leaves one side enters the other.
            const unsigned block=s.byte(from+steps(row,4*map_h)/4*map_w+steps(col,4*map_w)/4);
            unsigned name=square_of(block,col,row);
            if(blocks) (*blocks)[r*columns+c]=std::uint8_t(block);
            if(8*col+8>x && 8*col<x+320 && 8*row+8>y && 8*row<y+224) {
                const unsigned shown=cell(v,plane,steps(col,64),steps(row,32));
                const bool window=(shown&2047)>=window_tiles;
                if(!window && shown!=name) {++different;name=shown;}
            }
            names[r*columns+c]=std::uint16_t(name);
        }
        return names;
    };
    std::vector<std::uint8_t> blocks(columns*rows);
    const auto names=squares(walk,near_,&blocks);
    // Towns and the world keep the ground on the other plane.
    const bool standing=!near_ && (set->scale==FieldPicture::Town || set->scale==FieldPicture::World);
    std::vector<std::uint16_t> below;
    if(standing) below=squares(0x9000,1,nullptr);
    // While an area loads, the map and the picture disagree everywhere.
    if(different>40) return false;

    out.area=area;
    out.scale=set->scale;
    out.lamps=set->floor==pipe_floor;
    out.x=x-8*left;
    out.y=y-8*top;
    for(unsigned i=0;i<64;++i) out.palette[i]=color(v.palette[i]);
    out.backdrop=color(v.palette[v.backdrop&63]);

    auto shape=digest(area,names.data(),names.size()*2);
    shape=digest(shape,blocks.data(),blocks.size());
    shape=digest(shape,below.data(),below.size()*2);
    shape=digest(shape,v.ram.data(),scenery_tiles*32);
    if(shape!=out.shape || out.drawn.empty()) {
        out.shape=shape;
        out.drawn.assign(std::size_t(FieldPicture::width)*FieldPicture::height,0);
        for(int r=0;r<rows;++r) for(int c=0;c<columns;++c)
            decode(v,names[r*columns+c],&out.drawn[8*(r*FieldPicture::width+c)],FieldPicture::width,FieldPicture::high);
        Builder made{out,*set,names,blocks,top};
        made.build();
        out.ground=out.raised=out.drawn;
        // Nothing hidden is in the cartridge. Continue the plain floor
        // under what stands close to it and leave the rest empty.
        unsigned style=~0u;
        std::vector<bool> near_floor(columns*rows);
        for(int r=0;r<rows;++r) for(int c=0;c<columns;++c) {
            const unsigned name=names[r*columns+c];
            if(!name || made.cells[r*columns+c].id || !set->floor[0]) continue;
            if(style==~0u && (name&2047)==set->floor[(left+c)&3]) style=name&0xf800;
            for(int j=std::max(0,r-3);j<=std::min(rows-1,r+4);++j)
                for(int i=std::max(0,c-2);i<=std::min(columns-1,c+3);++i) near_floor[j*columns+i]=true;
        }
        out.liquid=false;
        std::uint8_t plain[64],under[64];
        std::array<std::vector<bool>,256> bare; // the ground in each block that has its own colors
        auto bare_of=[&](unsigned block,unsigned own) -> const std::vector<bool>& {
            if(bare[block].empty()) {
                std::array<std::uint8_t,1024> ink{};
                for(int r=0;r<4;++r) for(int c=0;c<4;++c) decode(v,square_of(block,c,r),&ink[8*(32*r+c)],32,0);
                const auto found=around(ink,own);
                bare[block].assign(found.begin(),found.end());
            }
            return bare[block];
        };
        for(int r=0;r<rows;++r) for(int c=0;c<columns;++c) {
            const int at=r*columns+c,start=8*(r*FieldPicture::width+c);
            auto* to=&out.ground[start];
            auto* up=&out.raised[start];
            const auto* seen=&out.drawn[start];
            const auto& what=made.cells[at];
            auto each=[&](auto paint) {
                for(int j=0;j<8;++j) for(int i=0;i<8;++i) paint(FieldPicture::width*j+i,8*j+i);
            };
            if(standing) decode(v,below[at],under,8,0);
            if(!what.id) {
                each([&](int n,int m) {
                    to[n]&=63;
                    if(standing && !to[n]) to[n]=under[m];
                    if(made.kind[at]==Pool && to[n]>=61) {to[n]=FieldPicture::hole;out.liquid=true;}
                });
            } else if(what.thing && what.thing->plain>=0) {
                // It was drawn on bare ground. Whatever still equals that
                // ground stays there, and the ground continues below the rest.
                decode(v,square_of(what.thing->plain,left+c,top+r),plain,8,0);
                std::array<std::array<int,16>,16> pairs{};
                each([&](int n,int m) {++pairs[plain[m]&15][seen[n]&15];});
                const bool same=(plain[0]&48)==(seen[0]&48);
                each([&](int n,int m) {
                    // Another palette can hold the same colors in another order.
                    const auto& p=pairs[plain[m]&15];
                    const int wanted=same?plain[m]&15:int(std::max_element(p.begin(),p.end())-p.begin());
                    const int px=8*((left+c)&3)+(m&7),py=8*((top+r)&3)+(m>>3),edge=what.thing->inset;
                    const bool border=px<edge || py<edge || px>=32-edge || py>=32-edge;
                    const bool ground=what.thing->own?bare_of(blocks[at],what.thing->own)[32*py+px]:
                                      (seen[n]&15)==wanted;
                    if(border || ground) {to[n]=seen[n]&63;up[n]=0;}
                    else to[n]=plain[m];
                });
            } else if(standing) each([&](int n,int m) {to[n]=under[m];});
            else if(set->floor[0]) {
                const bool fill=near_floor[at] && style!=~0u;
                decode(v,fill?style|set->floor[(left+c)&3]:0u,to,FieldPicture::width,0);
                // The artists left some points empty. They stay empty.
                each([&](int n,int) {if(!seen[n]) to[n]=0;});
            } else each([&](int n,int) {to[n]&=63;});
        }
    }

    // The other plane: overhead pipes, or a distant picture below the floor.
    const unsigned far_=1-near_;
    if(second_area!=area) {second_area=area;second.fill(0);}
    out.kind=standing?FieldPicture::Ground:!near_?FieldPicture::Under:
             set->floor!=pipe_floor?FieldPicture::Haze:
             area>=23 && area<=63?FieldPicture::Pipes:FieldPicture::None;
    out.interface.fill(0);
    for(unsigned r=0;r<32;++r) for(unsigned c=0;c<64;++c) {
        const unsigned name=cell(v,far_,c,r);
        // What a window covers is still there behind it.
        if((name&2047)<window_tiles) second[64*r+c]=std::uint16_t(name);
    }
    out.cover_x=steps(-int(v.hscroll[far_]),512);
    out.cover_y=steps(v.scroll[far_],256);
    auto cover=digest(area,second.data(),sizeof(second));
    cover=digest(cover,v.ram.data(),scenery_tiles*32);
    if(cover!=out.cover_shape) {
        out.cover_shape=cover;
        for(unsigned r=0;r<32;++r) for(unsigned c=0;c<64;++c)
            decode(v,second[64*r+c],&out.cover[8*(512*r+c)],512,FieldPicture::high);
    }
    // The game's windows are always on the front plane.
    const int wx=steps(-int(v.hscroll[0]),512),wy=steps(v.scroll[0],256);
    std::uint8_t square[64];
    for(int r=0;r<=28;++r) for(int c=0;c<=40;++c) {
        const unsigned name=cell(v,0,wx/8+c,wy/8+r);
        if((name&2047)<window_tiles) continue;
        decode(v,name,square,8,0);
        for(int j=0;j<8;++j) for(int i=0;i<8;++i) {
            const int px=8*c+i-(wx&7),py=8*r+j-(wy&7);
            if(px<0 || py<0 || px>=320 || py>=224 || !square[8*j+i]) continue;
            out.interface[320*py+px]=color(v.palette[square[8*j+i]]);
        }
    }

    // Sprites. One figure can use several, listed one after the other.
    out.figures.clear();
    std::vector<bool> taken(320*224);
    unsigned last_name=~0u;
    for(unsigned i=0,link=0;i<80;++i) {
        const unsigned a=(v.table()+8*link)&0xfff8,name=v.word(a+4),number=name&2047;
        const int sx=int(v.word(a+6)&511)-128,sy=int(v.word(a)&511)-128;
        const int w=(v.ram[a+2]>>2&3)+1,h=(v.ram[a+2]&3)+1;
        link=v.ram[a+3]&127;
        if(sx>-8*w && sx<320 && sy>-8*h && sy<224) {
            Standing f{sx,sy,8*w,8*h,std::vector<std::uint8_t>(64*w*h),false,bool(name&32768)};
            for(int c=0;c<w;++c) for(int r=0;r<h;++r) {
                const int u=name&2048?w-1-c:c,t=name&4096?h-1-r:r;
                decode(v,(name&0xf800)|((number+u*h+t)&2047),&f.ink[8*(r*8*w+c)],8*w,0);
            }
            if(number>=window_tiles) {
                for(int j=0;j<f.h;++j) for(int q=0;q<f.w;++q) {
                    const int px=sx+q,py=sy+j;
                    const auto ink=f.ink[j*f.w+q];
                    if(!ink || px<0 || py<0 || px>=320 || py>=224 || taken[320*py+px]) continue;
                    taken[320*py+px]=true;
                    out.interface[320*py+px]=color(v.palette[ink]);
                }
            } else {
                // The four in the party come first and are never joined.
                const bool party=number>=0x300 && number<0x320;
                f.leader=number>=0x300 && number<0x308;
                auto* p=out.figures.empty()?nullptr:&out.figures.back();
                if(p && !party && number==last_name && p->high==f.high && p->x==f.x && p->w==f.w &&
                   (p->y+p->h==f.y || f.y+f.h==p->y)) {
                    const bool below=p->y+p->h==f.y;
                    p->ink.insert(below?p->ink.end():p->ink.begin(),f.ink.begin(),f.ink.end());
                    p->y=std::min(p->y,f.y);
                    p->h+=f.h;
                } else out.figures.push_back(std::move(f));
                last_name=party?~0u:number+w*h;
            }
        }
        if(!link) break;
    }
    return true;
}

void flatten(const FieldPicture& p,std::span<std::uint32_t,320*224> to,bool interface) {
    std::vector<std::uint8_t> figures(320*224);
    for(auto f=p.figures.rbegin();f!=p.figures.rend();++f)
        for(int y=std::max(0,-f->y);y<f->h && f->y+y<224;++y)
            for(int x=std::max(0,-f->x);x<f->w && f->x+x<320;++x)
                if(const auto ink=f->ink[y*f->w+x])
                    figures[320*(f->y+y)+f->x+x]=ink|(f->high?FieldPicture::high:0);
    for(int y=0;y<224;++y) for(int x=0;x<320;++x) {
        const auto walk=p.drawn[(p.y+y)*FieldPicture::width+p.x+x];
        const auto other=p.cover[((p.cover_y+y)&255)*512+((p.cover_x+x)&511)];
        const bool under=p.kind>=FieldPicture::Under;
        const std::uint8_t back=under?other:walk,front=under?walk:other,figure=figures[320*y+x];
        std::uint8_t ink{};
        // First everything without priority, then everything with it.
        for(const int raised:{0,int(FieldPicture::high)}) for(const auto one:{back,front,figure})
            if((one&63) && (one&FieldPicture::high)==raised) ink=one;
        const auto pane=interface?p.interface[320*y+x]:0;
        to[320*y+x]=pane?pane:ink?p.palette[ink&63]:p.backdrop;
    }
}

FieldPicture field_rehearsal() {
    FieldPicture p;
    p.x=p.y=FieldPicture::margin;
    p.shape=p.cover_shape=1;
    p.drawn.assign(std::size_t(FieldPicture::width)*FieldPicture::height,1);
    p.ground=p.raised=p.drawn;
    p.cover.fill(1);
    p.kind=FieldPicture::Pipes;
    p.palette.fill(0xff808080u);
    p.liquid=p.lamps=true;
    p.plates.push_back({200,200,24,200,176,{8,0,0},{0,8,0},{8,0},{0,8},Plate::Top,255});
    p.figures.push_back({100,100,8,8,std::vector<std::uint8_t>(64,1),true,false});
    return p;
}
} // namespace psii::app
