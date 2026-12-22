// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/battle_scene.h"
#include "app/scenery.h"
#include <algorithm>

namespace psii::app {
namespace {
using scenery::color;
// Tile numbers tell the layers apart. Enemies use the first 512, the party
// and its blows the next 768, then come the font and frames, then the grid.
constexpr unsigned enemy_tiles=0x200,window_tiles=0x500,grid_tiles=1900;
constexpr unsigned party=0x400,enemies=0x800,effects=0xc00;

struct View {
    const std::uint8_t* at;
    unsigned byte(unsigned a) const {return at[a];}
    unsigned word(unsigned a) const {return at[a]*256u+at[a+1];}
    unsigned pointer(unsigned a) const {return (at[a+1]<<16)|word(a+2);}
};
std::uint64_t mix(std::uint64_t n,std::uint64_t v) {
    n=(n^v)*0xff51afd7ed558ccdu;
    return n^(n>>32);
}
unsigned nibble(const std::uint8_t* tiles,unsigned name,unsigned x,unsigned y) {
    if(name&2048) x^=7;
    if(name&4096) y^=7;
    return (tiles[(name&2047)*32+4*y+x/2]>>(x&1?0:4))&15;
}
// Draw one tile wherever nothing was drawn yet. The first piece is on top.
void stamp(Cutout& c,const std::uint8_t* tiles,unsigned name,int x0,int y0) {
    const unsigned bank=(name>>9)&48;
    for(int y=0;y<8;++y) for(int x=0;x<8;++x) {
        auto& at=c.ink[(y0+y)*c.w+x0+x];
        if(at) continue;
        if(const auto ink=nibble(tiles,name,x,y)) at=ink|bank;
    }
}
unsigned plane(const Video& v,unsigned k,unsigned col,unsigned row) {
    return v.word((k?(v.reg[4]&7)*8192u:(v.reg[2]&56)*1024u)+2*(row*64+col));
}
} // namespace

bool BattleReader::recognizes(const ConsoleState& s) {
    const auto& v=s.video;
    if(!v.display() || !v.wide() || !v.mode5() || (v.reg[16]&0x33)!=1 || (v.reg[11]&4) ||
       v.scroll[0] || v.scroll[1] || v.hscroll[0] || v.hscroll[1]) return false;
    if(!s.word(0xcb00) || s.word(0xcb00)>0x103) return false;
    unsigned grid=0;
    for(unsigned row=14;row<21;++row) for(unsigned col=0;col<40;++col)
        grid+=(plane(v,1,col,row)&2047)>=grid_tiles;
    return grid>=180;
}

void BattleReader::observe(const ConsoleState& s) {
    kept[1]=kept[0];
    std::copy_n(s.ram.begin()+first,bytes,kept[0].begin());
    count=std::min(count+1,2u);
}

Picture BattleReader::keep(Cutout&& c,const Video& v) {
    auto shape=mix((std::uint64_t(c.w)<<32)|unsigned(c.h),0x9e3779b97f4a7c15u);
    std::uint64_t word{},used{};
    for(std::size_t i=0;i<c.ink.size();++i) {
        used|=1ull<<c.ink[i];
        word=(word<<8)|c.ink[i];
        if((i&7)==7) shape=mix(shape,word);
    }
    c.shape=mix(shape,word);
    c.look=c.shape;
    for(unsigned k=1;k<64;++k) if(used>>k&1) c.look=mix(c.look,v.palette[k]);
    for(auto it=cache.begin();it!=cache.end();++it) if((*it)->look==c.look) {
        std::rotate(cache.begin(),it,it+1);
        return cache.front();
    }
    c.color.assign(c.ink.size(),0);
    c.left=c.w;
    float sum[3]{},weight=0;
    for(int y=0;y<c.h;++y) for(int x=0;x<c.w;++x) {
        const auto ink=c.ink[y*c.w+x];
        if(!ink) continue;
        const auto rgb=c.color[y*c.w+x]=color(v.palette[ink]);
        c.left=std::min(c.left,x);c.right=std::max(c.right,x+1);
        if(!c.area) {c.top=y;c.crown=x;}
        c.bottom=y+1;
        ++c.area;
        // Bright pixels say more about the light a blow gives off.
        const float part[]{float(rgb>>16&255),float(rgb>>8&255),float(rgb&255)};
        const float w=std::max({part[0],part[1],part[2]})+1;
        c.peak=std::max(c.peak,(w-1)/255);
        for(int i=0;i<3;++i) sum[i]+=part[i]*w;
        weight+=w*255;
    }
    if(!c.area) c.left=0;
    else for(int i=0;i<3;++i) c.tint[i]=sum[i]/weight;
    if(cache.size()>=96) cache.pop_back();
    cache.insert(cache.begin(),std::make_shared<const Cutout>(std::move(c)));
    return cache.front();
}

template<class Source>
bool BattleReader::read(const ConsoleState& s,const Source& cart,BattlePicture& out) {
    out.figures.clear();
    if(!recognizes(s)) {revealing=true;return false;}
    if(count<2) return false;
    const auto& v=s.video;
    const View r{kept[1].data()};
    out.formation=s.word(0xcb00);
    out.backdrop=color(v.palette[v.backdrop]);

    // Enemies appear one mask at a time. The complete tiles wait at the
    // start of work memory for as long as that takes. Use them only while
    // everything on screen agrees with them.
    const std::uint8_t* tiles=v.ram.data();
    out.revealed=1;
    if(revealing) {
        unsigned seen=0,all=0;
        bool agree=true;
        for(unsigned i=0;i<enemy_tiles*32 && agree;++i) {
            const auto a=v.ram[i],b=s.ram[i];
            for(auto m:{15,240}) {
                all+=(b&m)!=0;
                seen+=(a&m)!=0;
                agree&=!(a&m) || (a&m)==(b&m);
            }
        }
        if(agree && seen<all) {tiles=s.ram.data();out.revealed=float(seen)/all;}
        else revealing=false;
    }
    for(unsigned at=0;at<bytes;at+=64) {
        const unsigned type=r.word(at);
        if(!type || (type>=4 && type<=6)) continue; // cursors stay in the interface
        if(type>19) return false;                   // still a walking figure
        const unsigned base=r.pointer(at+4),frame=base+2*r.word(at+36);
        if(!base || frame>=0xbffff) continue;
        const unsigned p=base+cart.word(frame);
        if(p>=0xbfff0) continue;
        const unsigned flags=r.byte(at+2),marks=r.byte(at+3),tile=r.word(at+8);
        Figure f;
        const bool main=!(at&64);
        f.kind=main && at>=party && at<enemies?Figure::Member:
               main && at>=enemies && at<effects?Figure::Enemy:Figure::Effect;
        f.place=f.kind==Figure::Member?(at-party)/128:f.kind==Figure::Enemy?(at-enemies)/128:0;
        f.slot=at/64;
        f.type=type;
        f.state=r.word(at+34);
        f.target=r.word(at+44);
        f.depth=flags&0x7c;
        f.shown=!(flags&2);
        f.acting=marks&1;
        f.marked=marks&128;
        f.hit=r.word(at+48)<=48?r.word(at+48):0;
        const int x=int(r.word(at+32))-128,y=int(r.word(at+30))-128;
        Cutout c;
        const unsigned n=cart.byte(p);
        if(n && n<128) {
            if(p+1+5*n>0xc0000) return false;
            struct Piece {int x,y;unsigned w,h,name;};
            std::vector<Piece> pieces;
            int l=4096,t=4096,e=-4096,b=-4096;
            for(unsigned q=p+1;q<p+1+5*n;q+=5) {
                const unsigned size=cart.byte(q+1);
                const Piece one{x+std::int8_t(cart.byte(q+4)),y+std::int8_t(cart.byte(q)),
                                (size>>2&3)+1,(size&3)+1,(cart.word(q+2)+tile)&0xffffu};
                l=std::min(l,one.x);e=std::max(e,one.x+int(8*one.w));
                t=std::min(t,one.y);b=std::max(b,one.y+int(8*one.h));
                pieces.push_back(one);
            }
            f.x=l;f.y=t;c.w=e-l;c.h=b-t;
            c.ink.assign(std::size_t(c.w)*c.h,0);
            for(const auto& q:pieces) for(unsigned i=0;i<q.w;++i) for(unsigned j=0;j<q.h;++j) {
                const unsigned u=q.name&2048?q.w-1-i:i,w=q.name&4096?q.h-1-j:j;
                stamp(c,v.ram.data(),(q.name&0xf800)|((q.name+u*q.h+w)&2047),
                      q.x-l+int(8*i),q.y-t+int(8*j));
            }
        } else {
            const unsigned w=cart.byte(p+4)+1,h=cart.byte(p+5)+1;
            if(w>64 || h>32 || p+6+2*w*h>0xc0000) return false;
            f.x=((x+std::int16_t(cart.word(p)))>>3)*8;
            f.y=((y+std::int16_t(cart.word(p+2)))>>3)*8;
            c.w=8*w;c.h=8*h;
            c.ink.assign(std::size_t(c.w)*c.h,0);
            for(unsigned j=0;j<h;++j) for(unsigned i=0;i<w;++i)
                if(const unsigned name=cart.word(p+6+2*(j*w+i)))
                    stamp(c,tiles,(name+tile)&0xffff,8*i,8*j);
        }
        f.picture=keep(std::move(c),v);
        out.figures.push_back(std::move(f));
    }
    // The hardware puts the first entry on top, so the list ends in front.
    std::ranges::stable_sort(out.figures,[](const Figure& a,const Figure& b) {
        if((a.kind==Figure::Enemy)!=(b.kind==Figure::Enemy)) return a.kind==Figure::Enemy;
        return a.depth!=b.depth?a.depth>b.depth:a.slot>b.slot;
    });

    out.interface.fill(0);
    out.ground.fill(0);
    for(unsigned k:{1u,0u}) for(unsigned row=0;row<28;++row) for(unsigned col=0;col<40;++col) {
        const unsigned name=plane(v,k,col,row),number=name&2047,bank=(name>>9)&48;
        const bool window=number>=window_tiles && number<grid_tiles;
        if(!number || (!k && !window)) continue;
        auto& to=window?out.interface:out.ground;
        for(unsigned y=0;y<8;++y) for(unsigned x=0;x<8;++x)
            if(const auto ink=nibble(v.ram.data(),name,x,y))
                to[320*(8*row+y)+8*col+x]=color(v.palette[ink|bank]);
    }
    // Sprites made of interface tiles: the blinking cursors.
    std::vector<bool> drawn(320*224);
    for(unsigned i=0,link=0;i<80;++i) {
        const unsigned a=v.table()+8*link,name=v.word(a+4);
        const int x=int(v.word(a+6)&511)-128,y=int(v.word(a)&1023)-128;
        const unsigned w=(v.ram[a+2]>>2&3)+1,h=(v.ram[a+2]&3)+1;
        if((name&2047)>=window_tiles) for(unsigned px=0;px<8*w;++px) for(unsigned py=0;py<8*h;++py) {
            const int sx=x+int(px),sy=y+int(py);
            if(sx<0 || sy<0 || sx>=320 || sy>=224 || drawn[320*sy+sx]) continue;
            const unsigned u=name&2048?w-1-px/8:px/8,t=name&4096?h-1-py/8:py/8;
            const auto ink=nibble(v.ram.data(),(name&0xf800)|((name+u*h+t)&2047),px&7,py&7);
            if(!ink) continue;
            drawn[320*sy+sx]=true;
            out.interface[320*sy+sx]=color(v.palette[ink|((name>>9)&48)]);
        }
        link=v.ram[a+3]&127;
        if(!link) break;
    }
    out.grid=0;
    for(unsigned i=320*124;i<320*150 && !out.grid;++i) out.grid=out.ground[i];
    return true;
}
template bool BattleReader::read(const ConsoleState&,const Cartridge&,BattlePicture&);

void flatten(const BattlePicture& p,std::span<std::uint32_t,320*224> to,bool interface) {
    for(unsigned i=0;i<to.size();++i) to[i]=p.ground[i]?p.ground[i]:p.backdrop;
    for(const auto& f:p.figures) {
        if(!f.shown) continue;
        const auto& c=*f.picture;
        for(int y=std::max(0,-f.y);y<c.h && f.y+y<224;++y)
            for(int x=std::max(0,-f.x);x<c.w && f.x+x<320;++x)
                if(const auto rgb=c.color[y*c.w+x]) to[320*(f.y+y)+f.x+x]=rgb;
    }
    if(interface) for(unsigned i=0;i<to.size();++i) if(p.interface[i]) to[i]=p.interface[i];
}
} // namespace psii::app
