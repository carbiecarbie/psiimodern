// SPDX-License-Identifier: GPL-3.0-or-later
// The scene and the direction of 3D battles, with figures made up here.
// Nothing comes from a cartridge and nothing is drawn by a graphics card.
#include "app/battle_scene.cpp"
#include "app/battle_stage.h"
#include "check.h"
#include <cmath>
#include <iostream>
#include <memory>
#include <random>

using namespace psii;
using namespace psii::app;

namespace {
struct Shapes {
    std::vector<std::uint8_t> data=std::vector<std::uint8_t>(0xc0000);
    unsigned byte(unsigned a) const {return data.at(a);}
    std::uint16_t word(unsigned a) const {return std::uint16_t(byte(a)<<8|byte(a+1));}
    void word(unsigned a,unsigned v) {data.at(a)=v>>8;data.at(a+1)=v;}
};
constexpr unsigned foe_art=0x1000,hero_art=0x2000,plane_a=0xc000,plane_b=0xe000;

struct Bench {
    std::unique_ptr<ConsoleState> state=std::make_unique<ConsoleState>();
    Shapes art;
    void ram(unsigned a,unsigned v) {state->ram[a]=v>>8;state->ram[a+1]=v;}
    void video(unsigned a,unsigned v) {state->video.ram[a]=v>>8;state->video.ram[a+1]=v;}
    void tile(unsigned number,unsigned ink) {
        for(unsigned i=0;i<32;++i) state->video.ram[32*number+i]=ink*17;
    }
    static unsigned record(Figure::Kind kind,unsigned place) {
        return 0xe000+(kind==Figure::Member?0x400:kind==Figure::Enemy?0x800:0xc00)+128*place;
    }
    void figure(Figure::Kind kind,unsigned place,unsigned type,unsigned base,int x,int y) {
        const auto a=record(kind,place);
        ram(a,type);
        ram(a+4,base>>16);ram(a+6,base);
        ram(a+30,y+128);ram(a+32,x+128);
        ram(a+48,65535);
    }
    Bench() {
        auto& v=state->video;
        v.reg[1]=64|4;v.reg[12]=0x81;v.reg[16]=1;
        v.reg[2]=plane_a>>10;v.reg[4]=plane_b>>13;v.reg[5]=0x78;
        for(unsigned i=0;i<64;++i) v.palette[i]=(i&15)?((i*2)&14)<<8|(i&7)<<1:0;
        for(unsigned i=1;i<32;++i) v.palette[i]|=0x0e0;
        // Sixteen tiles of enemy, a floor, a window and a party member.
        for(unsigned i=0;i<16;++i) tile(0x20+i,1+i%15);
        for(unsigned i=0;i<4;++i) tile(0x210+i,5+i);
        tile(1900,3);
        tile(0x505,9);
        for(unsigned row=14;row<27;++row) for(unsigned col=0;col<40;++col)
            video(plane_b+2*(64*row+col),1900);
        for(unsigned col=2;col<9;++col) video(plane_a+2*(64*24+col),0x8505);
        ram(0xcb00,1);
        // Four by four tiles with their middle on the record's position.
        art.word(foe_art,2);
        art.word(foe_art+2,std::uint16_t(-16));art.word(foe_art+4,std::uint16_t(-32));
        art.data[foe_art+6]=3;art.data[foe_art+7]=3;
        for(unsigned i=0;i<16;++i) art.word(foe_art+8+2*i,0x20+i);
        // One piece of two by two tiles.
        art.word(hero_art,2);
        art.data[hero_art+2]=1;
        art.data[hero_art+3]=std::uint8_t(-8);
        art.data[hero_art+4]=5;
        art.word(hero_art+5,0x210);
        art.data[hero_art+7]=std::uint8_t(-8);
        figure(Figure::Enemy,0,15,foe_art,160,110);
        figure(Figure::Member,1,10,hero_art,100,146);
    }
};

void reading() {
    Bench b;
    auto& s=*b.state;
    BattleReader reader;
    BattlePicture p;
    CHECK(BattleReader::recognizes(s));
    CHECK(!reader.read(s,b.art,p));
    reader.observe(s);
    CHECK(!reader.read(s,b.art,p));     // one frame behind the screen
    reader.observe(s);
    const auto before=s;
    CHECK(reader.read(s,b.art,p) && s==before);
    CHECK(p.formation==1 && p.revealed==1 && p.figures.size()==2 && p.grid);
    const auto& foe=p.figures[0];
    const auto& hero=p.figures[1];
    CHECK(foe.kind==Figure::Enemy && foe.place==0 && foe.type==15 && foe.shown && !foe.hit);
    CHECK(foe.x==144 && foe.y==72 && foe.picture->w==32 && foe.picture->h==32);
    CHECK(hero.kind==Figure::Member && hero.place==1 && hero.x==92 && hero.y==138);
    CHECK(hero.picture->w==16 && hero.picture->h==16 && hero.picture->area==256);
    // The planes come apart: windows above, floor below.
    CHECK(p.interface[320*192+16] && !p.interface[320*192+8] && !p.interface[320*120]);
    CHECK(p.ground[320*120]);
    std::array<std::uint32_t,320*224> whole{};
    flatten(p,whole);
    CHECK(whole[0]==p.backdrop && whole[320*72+144]==foe.picture->color[0]);
    CHECK(whole[320*192+16]==p.interface[320*192+16] && whole[320*138+92]==hero.picture->color[0]);

    // The same picture is kept, a changed color is a new look only.
    const auto first=foe.picture;
    CHECK(reader.read(s,b.art,p) && p.figures[0].picture==first);
    s.video.palette[1]^=0x0e;
    CHECK(reader.read(s,b.art,p) && p.figures[0].picture!=first);
    CHECK(p.figures[0].picture->shape==first->shape && p.figures[0].picture->look!=first->look);

    // While a blow makes it blink, the figure is still there to be drawn.
    const auto at=Bench::record(Figure::Enemy,0);
    s.ram[at+2]=2;b.ram(at+48,40);
    reader.observe(s);
    CHECK(reader.read(s,b.art,p) && p.figures[0].shown && !p.figures[0].hit);
    reader.observe(s);
    CHECK(reader.read(s,b.art,p) && !p.figures[0].shown && p.figures[0].hit==40 && p.figures[0].picture->area);
    s.ram[at+2]=0;b.ram(at+48,65535);

    // An enemy that is still appearing is read whole.
    reader.reset();
    reader.observe(s);reader.observe(s);
    std::copy_n(s.video.ram.begin(),0x200*32,s.ram.begin());
    std::fill_n(s.video.ram.begin()+0x28*32,8*32,0);
    CHECK(reader.read(s,b.art,p) && p.revealed>.4f && p.revealed<.6f);
    CHECK(p.figures[0].picture->area==1024);
    std::copy_n(s.ram.begin(),0x200*32,s.video.ram.begin());
    CHECK(reader.read(s,b.art,p) && p.revealed==1);

    // Anything unfamiliar stays with the original picture.
    auto refused=[&](auto change) {
        Bench other;
        change(other,*other.state);
        return !BattleReader::recognizes(*other.state);
    };
    CHECK(refused([](auto&,auto& q){q.video.reg[1]&=~64;}));
    CHECK(refused([](auto&,auto& q){q.video.reg[12]=0;}));
    CHECK(refused([](auto&,auto& q){q.video.reg[16]=0;}));
    CHECK(refused([](auto&,auto& q){q.video.scroll[1]=1;}));
    CHECK(refused([](auto&,auto& q){q.video.hscroll[0]=8;}));
    CHECK(refused([](auto& o,auto&){o.ram(0xcb00,0);}));
    CHECK(refused([](auto& o,auto&){o.ram(0xcb00,0x104);}));
    CHECK(refused([](auto&,auto& q){std::fill_n(q.video.ram.begin()+plane_b,4096,0);}));
    b.figure(Figure::Member,2,20,hero_art,100,146);
    reader.observe(s);reader.observe(s);
    CHECK(BattleReader::recognizes(s) && !reader.read(s,b.art,p));
    std::cout<<"Scene parts, kept pictures, blinking, arrival and refusals verified\n";
}

Picture block(int w,int h,std::uint32_t color=0xff40a0e0u) {
    auto c=std::make_shared<Cutout>();
    c->w=c->right=w;c->h=c->bottom=h;
    c->area=w*h;
    c->ink.assign(w*h,1);
    c->color.assign(w*h,color);
    c->shape=c->look=w*1000+h;
    c->tint={.25f,.63f,.88f};
    c->peak=.88f;
    return c;
}
Figure member(unsigned place) {
    Figure f;
    f.kind=Figure::Member;f.place=place;f.slot=16+2*place;f.type=10;f.state=1;f.shown=true;
    f.x=60+50*int(place);f.y=120;
    f.picture=block(32,40);
    return f;
}
Figure enemy(unsigned place,int x,int w,int h,int bottom) {
    Figure f;
    f.kind=Figure::Enemy;f.place=place;f.slot=32+2*place;f.type=15;f.state=1;f.shown=true;
    f.x=x;f.y=bottom-h;
    f.picture=block(w,h);
    return f;
}
std::unique_ptr<BattlePicture> field(std::vector<Figure> figures) {
    auto p=std::make_unique<BattlePicture>();
    p->formation=1;
    p->figures=std::move(figures);
    p->backdrop=0xff000031u;
    p->grid=0xff0000aeu;
    return p;
}
bool sane(const Stage& s) {
    auto good=[](float v,float most) {return std::isfinite(v) && std::abs(v)<=most;};
    const auto& c=s.camera;
    if(!good(c.x,1.8f) || !good(c.y,1.6f) || c.y<.2f || !good(c.z,1.5f) || !good(c.look,3) || !good(c.shift,70)) return false;
    for(const auto& l:s.lights) if(!good(l.power,4) || !good(l.at.x,60) || !good(l.at.z,60)) return false;
    for(const auto& q:s.sprites) if(!q.picture || !good(q.z,20) || q.z<.5f || !good(q.alpha,1) || !good(q.flashing,1)) return false;
    return good(s.white,1) && good(s.red,1) && good(s.level,1) && s.sparks.size()<=8 && s.bursts.size()<=6;
}
float reach(const Stage::Camera& a,const Stage::Camera& b) {
    return std::abs(a.x-b.x)+std::abs(a.y-b.y)+std::abs(a.z-b.z)+std::abs(a.look-b.look)+std::abs(a.shift-b.shift)/60;
}

void directing() {
    // Arrive, then rest. Nothing moves behind a menu.
    auto p=field({enemy(0,80,48,64,118),enemy(1,180,48,64,118),member(0),member(1)});
    Director d;
    p->revealed=0;
    d.update(*p,1,1/60.f,false);
    const auto start=d.stage().camera;
    CHECK(d.stage().sprites.size()==4 && d.stage().sprites.front().built==0);
    p->revealed=1;
    for(int i=0;i<240;++i) CHECK(sane(d.update(*p,1,1/60.f,false)));
    CHECK(d.stage().sprites.front().built==1);
    const auto rest=d.stage().camera;
    CHECK(reach(start,rest)>.5f);
    for(int i=0;i<60;++i) d.update(*p,1,1/60.f,false);
    CHECK(reach(rest,d.stage().camera)<.01f);
    // Far figures come first.
    for(std::size_t i=1;i<d.stage().sprites.size();++i) CHECK(d.stage().sprites[i-1].z>=d.stage().sprites[i].z);

    // A member acts, the camera leaves its place, the enemy is hit and dies.
    auto act=[&](unsigned rate,bool calm) {
        Director q=d;
        auto scene=field({enemy(0,80,48,64,118),enemy(1,180,48,64,118),member(0),member(1)});
        scene->figures[2].acting=true;scene->figures[2].state=2;scene->figures[2].target=8;
        float travel=0,jolt=0,red=0;
        unsigned waves=0,bursts=0;
        const auto quiet=q.stage().waves;
        for(unsigned i=0;i<120;i+=rate) {
            scene->figures[0].hit=i>=40 && i<88?88-i:0;
            if(i>=88 && scene->figures.front().kind==Figure::Enemy && scene->figures.size()==4) scene->figures.erase(scene->figures.begin());
            const auto& s=q.update(*scene,rate,1/60.f,calm);
            CHECK(sane(s));
            travel=std::max(travel,reach(s.camera,rest));
            jolt=std::max(jolt,std::abs(s.jolt.x)+std::abs(s.jolt.y));
            red=std::max(red,s.red);
            bursts=std::max(bursts,unsigned(s.bursts.size()));
        }
        for(unsigned i=0;i<quiet.size();++i) waves+=q.stage().waves[i].age<2;
        CHECK(bursts==1 && waves>=2);
        return std::array{travel,jolt,red};
    };
    const auto normal=act(1,false),fast=act(4,false),calm=act(1,true);
    CHECK(normal[0]>.4f && normal[1]>0 && fast[0]<normal[0]*.6f);
    CHECK(calm[0]==normal[0] && calm[1]==0);
    CHECK(act(1,false)==normal);        // the same pictures, the same scene

    // Whoever is struck stays in the picture: one at the edge, then all four.
    for(unsigned crowd:{1u,4u}) for(unsigned foe:{0u,3u}) for(bool other:{false,true}) {
        Director q=d;
        auto scene=field({enemy(0,20,48,64,118),enemy(1,90,48,64,118),enemy(2,180,48,64,118),enemy(3,250,48,64,118)});
        for(unsigned i=0;i<crowd;++i) scene->figures.push_back(member(crowd==1?foe:i));
        if(other) {
            // The camera changes sides with every turn.
            scene->figures[1].acting=true;scene->figures[1].state=2;
            for(int i=0;i<30;++i) q.update(*scene,1,1/60.f,false);
            scene->figures[1].acting=false;
        }
        scene->figures[foe].acting=true;scene->figures[foe].state=2;
        for(int i=0;i<150;++i) {
            for(unsigned m=0;m<crowd;++m) scene->figures[4+m].hit=i<30?0:180-i;
            const auto& s=q.update(*scene,1,1/60.f,false);
            const auto& c=s.camera;
            const float angle=std::atan2(c.look-c.x,space::focal/82-c.z)*.86f;
            for(const auto& f:scene->figures) if(f.kind==Figure::Member) {
                const float z=1.47f,dx=space::x(f.x+f.picture->w*.5f,z)-c.x,dz=z-c.z;
                const float across=(dx*std::cos(angle)-dz*std::sin(angle))/(dz*std::cos(angle)+dx*std::sin(angle));
                CHECK(std::abs(across)*space::focal<160);
            }
        }
    }

    // An enemy strikes a member: a red wave, but no red screen when calm.
    for(bool quiet:{false,true}) {
        Director q=d;
        auto scene=field({enemy(0,80,48,64,118),member(0)});
        scene->figures[0].acting=true;scene->figures[0].state=2;
        scene->figures[1].hit=48;
        const auto& s=q.update(*scene,1,1/60.f,quiet);
        CHECK(quiet?s.red==0 && s.jolt.x==0 && s.jolt.y==0:s.red>.9f);
        // The pale flash that opens a battle is held back as well.
        scene->backdrop=0xffffffffu;
        CHECK(q.update(*scene,1,1/60.f,quiet).white<(quiet?.4f:1.1f));
    }

    // Any size, place and moment keeps the camera and the lights in bounds.
    std::mt19937 dice(23);
    auto roll=[&](int a,int b) {return a+int(dice()%unsigned(b-a+1));};
    for(int round=0;round<400;++round) {
        Director q;
        std::vector<Figure> group;
        const int foes=roll(1,5),party=roll(1,4);
        for(int i=0;i<foes;++i) {
            const int w=8*roll(1,40),h=8*roll(1,19);
            group.push_back(enemy(i,roll(-40,300),w,h,roll(h/2,150)));
        }
        for(int i=0;i<party;++i) group.push_back(member(i));
        auto scene=field(group);
        for(int i=0;i<150;++i) {
            scene->revealed=std::min(1.f,i/30.f);
            if(i%10==0) for(auto& f:scene->figures) {
                f.acting=roll(0,3)==0;
                f.state=roll(1,3);
                f.target=roll(0,15);
                f.hit=roll(0,4)?0:roll(1,48);
                f.shown=roll(0,3);
            }
            CHECK(sane(q.update(*scene,roll(1,4),1/60.f,round&1)));
        }
    }
    const auto demo=rehearsal();
    CHECK(sane(demo) && demo.sprites.size()>=3 && !demo.bursts.empty() && !demo.sparks.empty() &&
          !demo.glows.empty() && demo.scenery);
    std::cout<<"Arrival, rest, actions, defeat, calm view and 60,000 random pictures verified\n";
}
} // namespace

int main() try {
    reading();
    directing();
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
