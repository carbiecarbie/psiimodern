// SPDX-License-Identifier: GPL-3.0-or-later
// The scene of exploration in 3D, on a map made up here. Nothing comes
// from a cartridge and nothing is drawn by a graphics card.
#include "app/field_scene.h"
#include "app/scenery.h"
#include "check.h"
#include <algorithm>
#include <iostream>
#include <map>
#include <memory>
#include <random>
#include <tuple>

using namespace psii;
using namespace psii::app;

namespace {
constexpr int side=16;                  // blocks each way
constexpr unsigned plane_a=0xc000,plane_b=0xe000,table=0xb800;
enum Block { Floor,Wall,Machine,Pool,Blocks };

struct Bench {
    std::unique_ptr<ConsoleState> state=std::make_unique<ConsoleState>();
    unsigned walk=0x9000;
    bool ground=false;                  // the other plane shows its own map, as in towns
    int x=96,y=64;
    void ram(unsigned a,unsigned v) {state->ram[a]=std::uint8_t(v>>8);state->ram[a+1]=std::uint8_t(v);}
    void video(unsigned a,unsigned v) {state->video.ram[a]=std::uint8_t(v>>8);state->video.ram[a+1]=std::uint8_t(v);}
    static unsigned at(unsigned plane,int col,int row) {return plane+2*((row&31)*64+(col&63));}
    unsigned name(unsigned map,int col,int row) const {
        const unsigned block=state->byte(map+row/4%side*side+col/4%side);
        return state->word(0x6800+32*block+2*(4*(row&3)+(col&3)));
    }
    void camera(int nx,int ny) {
        x=nx;y=ny;
        ram(0xf71e,x);ram(0xf71c,y);
        const unsigned k=walk==0x9000?1:0;
        state->video.hscroll[k]=std::uint16_t(-x&1023);
        state->video.scroll[k]=std::uint16_t(y&1023);
        for(int r=y/8;r<=(y+224)/8;++r) for(int c=x/8;c<=(x+320)/8;++c) {
            video(at(k?plane_b:plane_a,c,r),name(walk,c,r));
            if(ground) video(at(plane_b,c,r),name(0x9000,c,r));
        }
        if(ground) {state->video.hscroll[1]=state->video.hscroll[0];state->video.scroll[1]=state->video.scroll[0];}
    }
    void sprite(unsigned n,int sx,int sy,unsigned w,unsigned h,unsigned number,unsigned next) {
        const auto a=table+8*n;
        video(a,sy+128);video(a+4,number);video(a+6,sx+128);
        state->video.ram[a+2]=std::uint8_t((w-1)<<2|(h-1));
        state->video.ram[a+3]=std::uint8_t(next);
    }
    explicit Bench(unsigned area=48,unsigned plane=0x9000):walk(plane) {
        auto& s=*state;
        auto& v=s.video;
        s.ram[0xf600]=12;
        v.reg[1]=64|4;v.reg[12]=0x81;v.reg[16]=1;
        v.reg[2]=plane_a>>10;v.reg[4]=plane_b>>13;v.reg[5]=table>>9;
        for(unsigned i=0;i<64;++i) v.palette[i]=std::uint16_t((i%8)<<1|(i/8)<<5);
        // Noise, with a few empty points as in real art.
        std::mt19937 random(24);
        for(unsigned i=32;i<v.ram.size()/2;++i) v.ram[i]=std::uint8_t(random());
        std::fill_n(v.ram.begin()+0x500*32,32*32,0x99); // windows are solid
        std::fill(v.ram.begin()+plane_a,v.ram.end(),0);
        std::fill_n(v.ram.begin()+table,640,0);
        for(int r=0;r<4;++r) for(int c=0;c<4;++c) {
            const unsigned names[Blocks]{(unsigned[]){0x32,0x33,0x2e,0x2f}[c],r?0x5u:0x8001u,0x2070,0x61d0};
            for(unsigned b=0;b<Blocks;++b) ram(0x6800+32*b+2*(4*r+c),names[b]);
        }
        for(int r=0;r<side;++r) for(int c=0;c<side;++c)
            s.ram[walk+side*r+c]=std::uint8_t(r==4 && c<8?Wall:r==6 && c==9?Machine:r==7 && c>5 && c<8?Pool:Floor);
        ram(0xc640,area);ram(0xf732,walk);
        ram(0xf720,32*side);ram(0xf722,32*side);
        if(walk==0x9000) for(int i=0;i<64;++i) {video(at(plane_a,i,6),0x8145);video(at(plane_a,20,i),0x8145);}
        camera(x,y);
    }
    // A block of its own made of one kind of square.
    void block(unsigned b,unsigned number) {for(int i=0;i<16;++i) ram(0x6800+32*b+2*i,number);}
    void put(unsigned map,int c,int r,unsigned b) {state->ram[map+side*r+c]=std::uint8_t(b);}
    // The console's rules for two planes, point by point.
    std::array<std::uint32_t,320*224> screen() const {
        const auto& v=state->video;
        std::array<std::uint32_t,320*224> to{};
        for(int j=0;j<224;++j) for(int i=0;i<320;++i) {
            const auto a=scenery::layer(v,0,i,j),b=scenery::layer(v,1,i,j);
            const auto ink=a.ink && (a.priority || !b.ink || !b.priority)?a.ink:b.ink;
            to[320*j+i]=scenery::color(v.palette[ink?ink:v.backdrop&63]);
        }
        return to;
    }
};

bool whole(const Bench& b,const FieldPicture& p) {
    std::array<std::uint32_t,320*224> made{};
    flatten(p,made);
    return made==b.screen();
}

// Seen without depth, every plate covers exactly its own part of the map.
void fits(const FieldPicture& p) {
    std::vector<int> covered(p.drawn.size());
    for(const auto& q:p.plates) {
        if(q.side==Plate::West || q.side==Plate::East) continue;
        CHECK(q.side==Plate::Front || q.side==Plate::Top || q.side==Plate::Slope);
        // Height moves a point up the picture by the same amount.
        auto same=[&](int fx,int fy,int fz,int u,int v) {return fx==u && fy-fz==v;};
        CHECK(same(q.x,q.y,q.z,q.u,q.v));
        CHECK(same(q.a[0],q.a[1],q.a[2],q.du[0],q.du[1]) && same(q.b[0],q.b[1],q.b[2],q.dv[0],q.dv[1]));
        const int v0=std::min(q.v,std::int16_t(q.v+q.dv[1])),v1=std::max(q.v,std::int16_t(q.v+q.dv[1]));
        for(int v=v0;v<v1;++v) for(int u=q.u;u<q.u+q.du[0];++u) ++covered[v*FieldPicture::width+u];
    }
    CHECK(std::all_of(covered.begin(),covered.end(),[](int n){return n==0 || n==1;}));
    CHECK(std::count(covered.begin(),covered.end(),1)>5000);
    // What no plate covers is on the ground, with the same drawing.
    for(std::size_t i=0;i<covered.size();++i)
        if(!(p.drawn[i]&63)) continue;
        // A thing cut out of the ground around it leaves that ground behind.
        else if(covered[i] && p.raised[i]) CHECK(p.raised[i]==p.drawn[i]);
        else if(p.ground[i]!=FieldPicture::hole) CHECK(p.ground[i]==(p.drawn[i]&63));
}

void reading() {
    Bench b;
    auto& s=*b.state;
    FieldReader reader;
    FieldPicture p;
    const auto before=s;
    CHECK(reader.read(s,p) && s==before);
    CHECK(p.area==48 && p.kind==FieldPicture::Pipes && !reader.differences() && p.liquid);
    CHECK(whole(b,p));
    fits(p);

    // Another step inside the same blocks keeps the geometry.
    const auto shape=p.shape;
    b.camera(97,65);
    CHECK(reader.read(s,p) && p.shape==shape && whole(b,p));
    // Memory may already hold the next step of the camera.
    b.ram(0xf71e,98);b.ram(0xf71c,66);
    CHECK(reader.read(s,p) && p.shape==shape && whole(b,p));
    for(int i=0;i<40;++i) {
        b.camera(3*i,2*i+1);
        CHECK(reader.read(s,p) && whole(b,p));
    }
    fits(p);

    // Colors change without new geometry, and new drawings change it.
    b.camera(96,64);
    CHECK(reader.read(s,p));
    const auto still=p.shape;
    s.video.palette[33]^=0x0e;
    CHECK(reader.read(s,p) && p.shape==still && whole(b,p));
    s.video.ram[0x1d0*32]^=0x11;
    CHECK(reader.read(s,p) && p.shape!=still && whole(b,p));

    // A window comes apart and the pipes behind it are not forgotten.
    const auto cover=p.cover_shape;
    CHECK(std::all_of(p.interface.begin(),p.interface.end(),[](auto n){return !n;}));
    for(int r=4;r<9;++r) for(int c=2;c<12;++c) b.video(Bench::at(plane_a,c,r),0x8505);
    CHECK(reader.read(s,p) && p.cover_shape==cover && whole(b,p));
    CHECK(std::count_if(p.interface.begin(),p.interface.end(),[](auto n){return n!=0;})>2000);
}

// The other places. Each stands a few things of its set on plain ground.
void places() {
    struct Place {unsigned area,walk;FieldPicture::Scale scale;FieldPicture::Cover kind;unsigned things[3];};
    for(const auto& q:{Place{0,0xa800,FieldPicture::World,FieldPicture::Ground,{0x01,0x39,0x4c}},
                       Place{3,0x9000,FieldPicture::Raised,FieldPicture::Haze,{0x22,0x27,0x46}},
                       Place{5,0xa800,FieldPicture::Town,FieldPicture::Ground,{0x03,0x2c,0x7e}},
                       Place{16,0x9000,FieldPicture::Indoors,FieldPicture::Haze,{0x10,0x15,0x17}},
                       Place{18,0x9000,FieldPicture::Cave,FieldPicture::Haze,{0x19,0x33,0x33}},
                       Place{20,0x9000,FieldPicture::Cave,FieldPicture::Haze,{0x44,0x33,0x33}},
                       Place{99,0xa800,FieldPicture::Indoors,FieldPicture::Under,{0x10,0x11,0x1c}}}) {
        CHECK(FieldReader::prepared(q.area));
        Bench b(q.area,q.walk);
        b.ground=q.kind==FieldPicture::Ground;
        // Flat in every set. Things are half their own drawing and half ground.
        for(unsigned n=0;n<256;++n) b.block(n,1);
        for(unsigned n:q.things) for(int i=0;i<16;++i) b.ram(0x6800+32*n+2*i,i%4<2?1:0x8002+i%2);
        for(int r=0;r<side;++r) for(int c=0;c<side;++c) {
            b.put(0x9000,c,r,0x60);
            b.put(q.walk,c,r,(c+r)%3==0?q.things[r%3]:0x60);
        }
        if(b.ground) b.block(0x60,0x2004);
        b.camera(96,64);
        FieldReader reader;
        FieldPicture p;
        const auto before=*b.state;
        CHECK(reader.read(*b.state,p) && *b.state==before && !reader.differences());
        CHECK(p.scale==q.scale && p.kind==q.kind && !p.lamps);
        CHECK(whole(b,p));
        fits(p);
        // The far side of the map follows its last row and column.
        for(const auto& [x,y]:{std::pair{0,0},{97,65},{500,40},{40,500},{470,460}}) {
            b.camera(x,y);
            CHECK(reader.read(*b.state,p) && !reader.differences() && whole(b,p));
            fits(p);
        }
    }
    CHECK(!FieldReader::prepared(101));
}

// Mountains and forests end at a different place in every column. The squares
// of one hill meet at the same height, or the ground shows between them.
void hills() {
    for(const auto& [area,walk,peak]:{std::tuple{0u,0xa800u,0x4cu},{3u,0x9000u,0x46u}}) {
        Bench b(area,walk);
        b.ground=area==0;
        for(unsigned n=0;n<256;++n) b.block(n,1);
        b.block(peak,0x8002);
        for(int r=0;r<side;++r) for(int c=0;c<side;++c) {
            b.put(0x9000,c,r,0x60);
            b.put(walk,c,r,r%8>1 && r%8<3+c%4?peak:0x60);
        }
        if(b.ground) b.block(0x60,0x2004);
        b.camera(96,64);
        FieldReader reader;
        FieldPicture p;
        CHECK(reader.read(*b.state,p) && whole(b,p));
        fits(p);
        std::map<std::pair<int,int>,const Plate*> slopes;
        for(const auto& q:p.plates) if(q.side==Plate::Slope) slopes[{q.u,q.v}]=&q;
        CHECK(slopes.size()==p.plates.size());
        int uneven=0;
        for(const auto& [at,q]:slopes) {
            const auto next=slopes.find({at.first+8,at.second});
            if(next==slopes.end()) continue;
            const auto& o=*next->second;
            CHECK(q->z+q->a[2]==o.z && q->z+q->a[2]+q->b[2]+q->twist==o.z+o.b[2]);
            uneven+=q->a[2]!=0;
        }
        CHECK(slopes.size()>500 && uneven>20);
    }
}

void figures() {
    Bench b;
    auto& s=*b.state;
    FieldReader reader;
    FieldPicture p;
    b.sprite(0,100,100,2,4,0x300,1);
    b.sprite(1,84,100,2,4,0x308,2);
    b.sprite(2,40,60,2,2,0x380,3);      // one figure in two pieces
    b.sprite(3,40,76,2,2,0x384,4);
    b.sprite(4,200,20,1,1,0x510,0);     // a cursor
    CHECK(reader.read(s,p) && p.figures.size()==3);
    CHECK(p.figures[0].leader && p.figures[0].x==100 && p.figures[0].h==32);
    CHECK(!p.figures[1].leader && p.figures[2].h==32 && p.figures[2].y==60);
    CHECK(p.figures[2].ink.size()==16*32);
    CHECK(std::any_of(p.interface.begin(),p.interface.end(),[](auto n){return n!=0;}));
}

void refusing() {
    auto read=[](auto change,unsigned area=48,unsigned walk=0x9000) {
        Bench b(area,walk);
        change(b,*b.state);
        FieldReader reader;
        FieldPicture p;
        return reader.read(*b.state,p);
    };
    auto nothing=[](auto&,auto&){};
    CHECK(read(nothing) && read(nothing,14) && read(nothing,66,0xa800));
    CHECK(!read(nothing,101));                      // no such place
    CHECK(!read([](auto&,auto& s){s.ram[0xf600]=8;}));
    CHECK(!read([](auto&,auto& s){s.video.reg[1]&=~64;}));
    CHECK(!read([](auto&,auto& s){s.video.reg[12]=0;}));
    CHECK(!read([](auto&,auto& s){s.video.reg[16]=0;}));
    CHECK(!read([](auto&,auto& s){s.video.reg[11]=2;}));
    CHECK(!read([](auto& b,auto&){b.ram(0xf722,0);}));
    CHECK(!read([](auto& b,auto&){b.ram(0xf732,0);}));
    // A map that is still loading.
    CHECK(!read([](auto&,auto& s){std::fill_n(s.ram.begin()+0x9000,side*side,std::uint8_t(Machine));}));
    // Below the floor there is a picture instead of pipes.
    Bench b(66,0xa800);
    FieldReader reader;
    FieldPicture p;
    CHECK(reader.read(*b.state,p) && p.kind==FieldPicture::Under && whole(b,p));
}
} // namespace

int main() try {
    reading();
    places();
    hills();
    figures();
    refusing();
    const auto p=field_rehearsal();
    CHECK(p.plates.size()==1 && p.figures.size()==1 && p.drawn.size()==p.ground.size());
    std::cout<<"PASS exploration in 3D\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
