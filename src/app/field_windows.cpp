// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/window_frame.h"
#include "app/scenery.h"
#include <bitset>

namespace psii::app {

namespace {
// One line of the scene from a copy with the windows taken out.
template<class Wanted> void redraw(Video& v,int y,std::span<std::uint32_t> pixels,Wanted wanted) {
    scenery::Preview host;
    v.line=y;
    v.prepare_line(host);
    for(int x=0;x<320;++x) {
        if(!wanted(x) || scenery::window(v,x,y)) continue;
        auto a=scenery::layer(v,0,x,y),b=scenery::layer(v,1,x,y);
        auto sp=v.sprites[x];
        auto top=a.ink && (a.priority || !b.ink || !b.priority)?a:b;
        if(sp.ink && (sp.priority || !top.ink || !top.priority)) top=sp;
        pixels[320*y+x]=scenery::color(v.palette[top.ink?top.ink:v.backdrop]);
    }
}
}

// Each field window saves the displaced plane A cells ($9468). Unwind
// the stack on a private copy, newest first, including the moving strip.
// Recompose only those cells so the gaps between the new panes show
// the actual scenery and sprites, even when switching styles in a menu.
bool GameWindows::Frame::restore_field(std::span<std::uint32_t> pixels) const {
    const auto& src=s.video;
    if(pixels.size()!=320*224 || (src.reg[16]&0x33)!=1 || (src.reg[11]&7) ||
       (src.reg[2]&0x38)!=0x30 || ((src.hscroll[0]|src.scroll[0])&7)) return false;
    auto v=std::make_unique<Video>(src);
    std::array<std::bitset<40>,28> cells{};
    bool moving=depth<16 && s.word(0xde10) && s.word(0xde40);
    for(int i=int(depth)+moving-1;i>=0;--i) {
        auto id=stack(i);
        if(!id || id>=ui.panels.size() || panel(id).plane) return false;
        const auto b=panel(id).box;
        const auto record=0xdf00+16*i;
        int w=b.w/8,h=b.h/8;
        unsigned saved=s.word(record+4);
        if(b.x+b.w>320 || b.y+b.h>224 || s.word(record+10)+1!=w ||
           s.word(record+12)+1!=h || saved+2*w*h>0x8000) return false;
        for(int y=b.y/8;y<(b.y+b.h)/8;++y) for(int x=b.x/8;x<(b.x+b.w)/8;++x) {
            int col=(x-src.hscroll[0]/8)&63,row=(y+src.scroll[0]/8)&31;
            auto pos=0xc000+128*row+2*col;
            v->ram[pos]=s.byte(saved++);
            v->ram[pos+1]=s.byte(saved++);
            cells[y].set(x);
        }
    }
    // The native pointing hand is a sprite, independent of the frame.
    for(unsigned i=0;i<80;++i)
        if((v->word(v->table()+8*i+4)&2047)==0x5b6)
            v->sprite_cache[4*i]=v->sprite_cache[4*i+1]=0;
    for(int y=0;y<224;++y) if(cells[y/8].any())
        redraw(*v,y,pixels,[&](int x) {return cells[y/8][x/8];});
    return true;
}

// Where a cut corner lies over one of the original windows, show the scene
// behind that window. The original keeps the part it covered.
void GameWindows::Frame::clear_corners(std::span<std::uint32_t> pixels) const {
    if(pixels.size()!=320*224) return;
    const auto& src=s.video;
    std::array<std::bitset<320>,224> corners{};
    std::unique_ptr<Video> v;
    auto place=[&](unsigned k,int x,int y) {
        return (k?0xe000u:0xc000u)+128*(((y+src.scroll[k])>>3)&31)+2*(((x-src.hscroll[k])>>3)&63);
    };
    auto clear=[&](int x,int y) {
        if(x<0 || y<0 || x>=320 || y>=224) return;
        for(unsigned k:{0u,1u}) {
            const auto pos=place(k,x,y);
            if((src.ram[pos]&7)!=5) continue;
            if(!v) v=std::make_unique<Video>(src);
            corners[y].set(x);
            unsigned name=0;
            for(int i=std::min(16,int(depth))-1;i>=0;--i) {
                const auto id=stack(i);
                if(!id || id>=ui.panels.size() || panel(id).plane!=k) continue;
                const auto b=panel(id).box;
                const unsigned record=0xdf00+16*i,w=b.w/8,h=b.h/8;
                if(x<b.x || y<b.y || x>=b.x+b.w || y>=b.y+b.h || s.word(record+10)+1!=w || s.word(record+12)+1!=h) continue;
                const unsigned saved=s.word(record+4)+2*(unsigned(y-b.y)/8*w+unsigned(x-b.x)/8);
                if(saved<0x8000) name=s.word(saved);
            }
            // A part that belongs to another window has no scene of its own.
            if((name&0x700)==0x500) name=0;
            v->ram[pos]=name>>8;
            v->ram[pos+1]=name;
        }
    };
    for(auto& d:ui.list) if(d.kind==D::Panel)
        for(int j=0;j<panel_cut;++j) for(int i=0;i+j<panel_cut;++i)
            for(int x:{int(d.x)+i,int(d.x+d.w)-1-i}) for(int y:{int(d.y)+j,int(d.y+d.h)-1-j}) clear(x,y);
    if(!v) return;
    for(unsigned i=0;i<80;++i)
        if((v->word(v->table()+8*i+4)&0x700)==0x500)
            v->sprite_cache[4*i]=v->sprite_cache[4*i+1]=0;
    for(int y=0;y<224;++y) if(corners[y].any())
        redraw(*v,y,pixels,[&](int x) {return corners[y][x];});
}

void GameWindows::Frame::people(unsigned id,Box b,View title,bool bags) {
    window(b,title);
    int count=(panel(id).box.h/8-2)/2;
    const int first=title.empty()?3:17;
    int step=std::min(18,(b.h-first-3)/count);
    for(int i=0;i<count;++i) {
        auto name=cells(id,3,2+2*i,4);
        if(name.empty()) continue;
        auto who=member(i);
        auto detail=bags?capacity(who):Str{};
        if(id==6 && !bags && who<8) detail=condition(who);
        row({b.x+3,b.y+first+i*step,b.w-6,step},name,detail,cursor(id)==unsigned(i),current(id));
    }
}

void GameWindows::Frame::bag(unsigned id,Box b) {
    unsigned owner=s.word(0xde60);
    const bool next=paged(id);
    const int count=(panel(id).box.h/8-2)/2;
    const bool gear=id==26 || id==27;
    auto title=gear?person(owner):t("ITENS","ITEMS");
    const bool deposited=s.byte(0xf600)==16 && level(56)>=0 && cursor(56)==1;
    if(deposited) title=t("DEPÓSITO","STORAGE");
    window(b,title,deposited?num(s.byte(0xc627))+" / 16":owner<8?capacity(owner):"");
    // The paging choice is in a border row. Its cursor can be above the
    // first item. The individual entries continue to occupy distinct rows.
    const int step=(b.h-20)/(count+int(next));
    int y=b.y+17;
    if(next) {
        row({b.x+3,y,b.w-6,step},label("next",t("Próxima","Next")),"",cursor(id)==0,current(id));
        y+=step;
    }
    for(int i=0;i<count;++i,y+=step) {
        int r=2+2*i;
        unsigned key=match(ui.items,id,4,r,10);
        auto name=item(key);
        if(name.empty()) name=cells(id,4,r,10);
        if(name.empty()) continue;
        auto equipped=tile(id,1,r)==0xa3?t("Equipado","Equipped"):"";
        row({b.x+3,y,b.w-6,step},name,equipped,entry(id)==i,current(id));
    }
}

void GameWindows::Frame::overview(unsigned page) {
    bool more=false;
    const bool pair=members()<=2;
    const unsigned rows=pair?16:8;
    for(unsigned i=0;i<members();++i) more|=occupied(member(i))>rows;
    if(!more) page=0;
    backdrop({3,2,314,220});
    window({4,3,312,19},t("PERTENCES","PARTY BAGS"),more?
           (page?"<  2 / 2":"1 / 2  >"):t("Somente consulta","View only"));
    for(unsigned i=0;i<members();++i) {
        Box b{4+int(i%2)*157,24+int(i/2)*99,members()==1?312:155,pair?196:97};
        auto who=member(i);
        if(who>=8) {window(b);continue;}
        window(b,person(who),capacity(who));
        unsigned count=occupied(who);
        for(unsigned n=page*rows;n<std::min(count,(page+1)*rows);++n) {
            unsigned code=s.byte(0xc028+64*who+n);
            text(item(code&127),b.x+6,b.y+22+(n%rows)*(pair?11:10),b.w-12,pair?11:10,code&128?cyan:white);
        }
        if(!count) text(t("Bolsa vazia","Empty bag"),b.x+6,b.y+25,b.w-12,10,ice);
    }
}

void GameWindows::Frame::status() {
    if(level(16)>=0) {
        window({103,6,93,133},t("FORMAÇÃO","ORDER"));
        for(int j=0;j<4;++j)
            row({107,27+23*j,85,20},num(j+1),cells(16,2,2+2*j,5),false,false);
        if(level(17)>=0) people(17,{199,50,99,93},t("ESCOLHA","CHOOSE"));
        window({5,143,310,74},t("POSIÇÃO NO GRUPO","PARTY POSITION"));
        text(t("Em ataques comuns, quem está nas duas primeiras posições",
               "Normal attacks are three times as likely to target each of"),12,170,294,11);
        text(t("tem o triplo da chance de ser escolhido como alvo.",
               "the first two positions as each of the last two."),12,186,294,11);
        text(t("Técnicas inimigas seguem outras regras.","Enemy techniques use different rules."),12,202,294,10,cyan);
        return;
    }
    for(unsigned i=0;i<members();++i) {
        if(level(11+i)<0) continue;
        int x=95+int(i%2)*110,y=73+int(i/2)*72;
        auto who=member(i);
        if(who>=8) continue;
        unsigned base=0xc000+64*who;
        window({x,y,108,70},person(who),label("level",t("NV","LV"))+" "+num(s.word(base+10)));
        const auto state=condition(who);
        for(unsigned j=0;j<2;++j) {
            auto value=s.word(base+2+j*4),limit=s.word(base+4+j*4);
            int cy=y+25+j*21;
            text(j?label("points","TP"):label("health","HP"),x+6,cy,22,11,ice);
            text(num(value)+" / "+num(limit),x+101,cy,72,11,white,2);
            if(!j) gauge({x+6,cy+8,96,2},value,limit);
        }
        text(state,x+6,y+60,96,10,pink);
    }
    if(level(15)>=0) {
        window({6,144,88,34});
        text(label("window.15.1","Mesetas"),11,153,76,11,ice);
        text(num(s.longword(0xc620)),87,166,77,12,cyan,2);
    }
}

auto GameWindows::Frame::condition(unsigned who) const -> Str {
    unsigned base=0xc000+64*who;
    auto flags=s.word(base);
    if(!s.word(base+2)) return t("Caído","Down");
    if(flags&0x4000) return t("Sono","Sleep");
    if(flags&0x8000) return t("Veneno","Poison");
    if(flags&7) return t("Paralisia","Stunned");
    if(flags&16) return t("Confusão","Confused");
    if(flags&0x400) return t("Silêncio","Sealed");
    return {};
}

void GameWindows::Frame::attributes(unsigned id,Box b) {
    window(b,t("ATRIBUTOS","STATS"));
    int count=id==21?7:3;
    int step=(b.h-19)/count;
    for(int i=0;i<count;++i) {
        int y=(id==21?1:2)+i*2;
        auto name=label("window."+num(id)+"."+num(y),cells(id,1,y,7));
        row({b.x+3,b.y+16+i*step,b.w-6,step},name,cells(id,8,y,4),false,false);
    }
}

void GameWindows::Frame::information() {
    const bool equip=level(25)>=0 || level(24)>=0 || level(26)>=0 || level(27)>=0;
    unsigned who=s.word(0xde60);
    if(who>=8) return;
    auto base=0xc000+64*who;
    // Keep the statistics and inventory in separate columns. The lists
    // of learned techniques use a second, full-width view.
    window({level(29)>=0?5:85,4,level(29)>=0?150:94,68},person(who),label("level",t("NV","LV"))+" "+num(s.word(base+10)));
    auto job=match(ui.jobs,23,2,4,8);
    int infoX=level(29)>=0?11:91,infoWidth=level(29)>=0?138:82;
    text(label("job."+num(job),cells(23,1,4,10)),infoX,32,infoWidth,11,cyan);
    text(label("xp","EXP")+" "+cells(23,4,6,7),infoX,53,infoWidth);
    if(equip) {
        unsigned id=level(27)>=0?27:26;
        if(level(id)>=0) bag(id,{181,4,134,149});
        // The message replaces the two lower panes as a unit. In the
        // cartridge picture the new gear can precede the new numbers.
        if(level(8)>=0) return;
        if(level(24)>=0) attributes(24,{181,154,134,65});
    } else {
        if(level(20)>=0) {
            int left=level(29)>=0?161:193;
            window({left,5,315-left,level(29)>=0?67:57});
            for(int j=0;j<2;++j) {
                auto n=s.word(base+2+4*j),max=s.word(base+4+4*j);
                row({left+3,10+24*j,309-left,18},j?label("points","TP"):label("health","HP"),num(n)+" / "+num(max),false,false);
                if(!j) gauge({left+8,29,299-left,2},n,max);
            }
        }
        if(level(21)>=0 && level(29)<0) attributes(21,{182,77,133,142});
    }
    const unsigned gear=equip?25:22;
    if(level(gear)>=0 && level(29)<0) {
        window({7,119,172,100},t("EQUIPAMENTO","EQUIPMENT"));
        for(int i=0;i<5;++i) {
            int y=2+i*2;
            const auto key=match(ui.items,gear,6,y,10);
            text(label("window.22."+num(y),cells(gear,1,y,5)),12,144+16*i,60,10,ice);
            text(item(key),173,144+16*i,96,11,white,2);
        }
    }
    if(level(29)>=0) {
        for(unsigned id:{29,30}) {
            if(level(id)<0) continue;
            int x=id==29?5:161;
            window({x,75,154,144},id==29?t("CAMPO","FIELD"):t("COMBATE","BATTLE"),label("points","TP"));
            for(int j=0;j<16;++j) {
                int col=1+(j%2)*6,r=2+(j/2)*2;
                auto key=match(ui.techniques,id,col,r,5);
                text(technique(key),x+7+(j%2)*72,100+(j/2)*15,44);
                if(key && key<ui.techniques.size())
                    text(num(cart.byte(0x1356d+key*8)),x+72+(j%2)*72,100+(j/2)*15,19,10,cyan,2);
            }
        }
    }
}

void GameWindows::Frame::vitals() {
    window({9,160,302,58});
    const int stride=296/members(),width=stride-8;
    for(unsigned i=0;i<members();++i) {
        auto who=member(i);
        if(who>=8) continue;
        int x=14+stride*i,base=0xc000+64*who;
        const auto state=condition(who);
        text(person(who),x,170,state.empty()?width:width/2-2,11,cyan);
        text(state,x+width,170,width/2,10,pink,2);
        text(label("health","HP")+" "+num(s.word(base+2))+"/"+num(s.word(base+4)),x,184,width);
        gauge({x,192,width,2},s.word(base+2),s.word(base+4));
        text(label("points","TP")+" "+num(s.word(base+6))+"/"+num(s.word(base+8)),x,204,width);
    }
}

void GameWindows::Frame::field() {
    if(level(29)>=0) {
        information();
        return;
    }
    window({3,3,80,101},t("GRUPO","PARTY"));
    const Str titles[]{t("Itens","Items"),t("Estado","Status"),t("Técnicas","Techniques"),
                       t("Atributos","Statistics"),t("Equipar","Equip")};
    for(unsigned i=0;i<5;++i)
        row({6,21+int(i)*16,74,16},label("window.1."+num(1+i*2),titles[i]),"",cursor(1)==i,current(1));
    if(level(10)>=0) {
        choices(10,{4,105,89,38});
        status();
    }
    if(level(23)<0 && (level(2)>=0 || level(58)>=0)) {
        unsigned id=level(2)>=0?2:58;
        people(id,{3,105,83,level(7)>=0?54:66},id==2 && level(7)<0?t("BOLSA","BAG"):t("QUEM?","WHO?"));
    }
    if(level(23)>=0) information();
    if(level(3)>=0 || level(4)>=0) {
        unsigned id=level(4)>=0?4:3;
        bag(id,{87,3,146,161});
        if(level(5)>=0) choices(5,{235,4,82,63});
        if(level(6)>=0) people(6,{235,69,82,96},label("target",t("ALVO","TARGET")),true);
        auto owner=s.word(0xde60);
        if(owner<8) {
            unsigned key=match(ui.items,id,4,2+2*entry(id),10);
            if(key<128 && level(8)<0) {
                auto name=item(key);
                if(!name.empty()) {
                    window({5,174,310,44},name,person(owner));
                    if(level(6)>=0 && s.word(0xde88)==1) {
                        auto to=member(cursor(6));
                        int space=16-occupied(to);
                        Str detail=space?num(space)+(space==1?t(" espaço livre"," space free"):t(" espaços livres"," spaces free")):
                                         t("Bolsa cheia","Bag full");
                        text(person(to)+"   "+detail,12,203,292,11,space?white:pink);
                    } else {
                        text(tile(id,1,2+2*entry(id))==0xa3?
                             t("Equipado","Equipped"):t("Na bolsa","In bag"),12,203,290,11,ice);
                    }
                }
            }
        }
    }
    if(level(7)>=0 && level(8)<0) vitals();
    if(level(18)>=0 || level(19)>=0) {
        auto id=level(19)>=0?19:18;
        techniques(id,{87,3,126,156});
        unsigned key=match(ui.techniques,id,3,2+2*entry(id),5);
        if(key<ui.techniques.size()) details(key,false,{215,4,101,64});
        if(level(6)>=0) people(6,{215,70,101,89},t("ALVO","TARGET"));
    }
    // Prompts and confirmation boxes always sit above the underlying
    // field panels, even when the owner has already cleared its input.
    for(unsigned i=0;i<depth;++i) {
        unsigned id=stack(i);
        if(id==57) choices(id,{85,73,94,44});
        if(id==8 || id==28 || id==9 || id==31 || id==32) towns(id);
    }
}

} // namespace psii::app
