// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/window_frame.h"

namespace psii::app {

void GameWindows::Frame::choices(unsigned id,Box b,View title,bool enabled) {
    window(b,title);
    const int first=id==38 || id==39 || (id>=53 && id<=57)?2:1;
    int count=(panel(id).box.h/8-first)/2;
    int top=title.empty()?3:17;
    int step=(b.h-top-3)/count;
    for(int i=0;i<count;++i) {
        auto word=caption(id,first+2*i);
        if(!book) {
            if(id==5) {
                const Str verbs[]{t("Usar","Use"),t("Entregar","Give"),t("Descartar","Discard")};
                word=verbs[i];
            }
            if(id==10) word=i?t("Formação","Order"):t("Estado","Status");
        }
        row({b.x+3,b.y+top+i*step,b.w-6,step},word,"",enabled && cursor(id)==unsigned(i),current(id));
    }
}

void GameWindows::Frame::message(unsigned id,Box b) {
    window(b);
    if(reader) {
        // Draw exactly the part the existing reader revealed. Advancing
        // a page, including an automatic one, belongs to the reader.
        if(reader->window()!=id) return;
        const auto& r=reader->progress();
        // The mode changes before the last battle frame disappears.
        // Keep that exact page through the fade, only while its own
        // window is still present. Never advance the reader here.
        const bool fading=id==101 && level(101)>=0 && visible(96) && visible(106);
        if((!reader->visible(s) && !fading) || r.page>=r.pages.size()) return;
        dialogue(ui.list,b,r.pages[r.page],r.visible);
    } else {
        std::vector<Str> lines;
        for(int j=0;j<(panel(id).box.h/8-2)/2;++j)
            lines.push_back(cells(id,1,2+2*j,panel(id).box.w/8-2));
        native_lines(b,lines);
    }
}

void GameWindows::Frame::name_grid() {
    // $15D6 selects a cell in rows of 17, with intervening blank cells.
    // A separate object positions the next of the four editable letters.
    if(level(37)>=0) backdrop(panel(37).box,0);
    window({108,4,176,143},t("NOME","NAME"));
    int key=s.byte(0xde51);
    int write=-1;
    // The insertion cursor may be allocated separately from the grid.
    for(unsigned i=0;i<8;++i)
        if(s.word(0xe000+64*i)==3) write=(int(s.word(0xe00a+64*i))-304)/8;
    for(int i=0;i<4;++i) {
        int x=154+i*22;
        draw(i==write?D::Highlight:D::Previous,x,23,20,18);
        text(cells(36,8+i,2,1),x+10,32,15,14,i==write?ink:white,1);
    }
    for(int j=0;j<3;++j) for(int i=0;i<9;++i) {
        int x=115+i*18,y=49+j*23;
        bool chosen=key==j*17+i*2;
        if(chosen) draw(D::Highlight,x,y,17,18);
        text(cells(36,2+2*i,5+3*j,1),x+8,y+9,15,13,chosen?ink:white,1);
    }
    const Str actions[]{label("advance",t("Avançar","Advance")),label("erase",t("Apagar","Erase")),
                        label("accept",t("Fim","End"))};
    for(int i=0;i<3;++i)
        row({114+i*55,119,54,20},actions[i],"",key==51+6*i,true);
}
void GameWindows::Frame::slots() {
    window({222,131,95,89},t("PARTIDAS","SAVES"));
    for(int j=0;j<4;++j) {
        auto name=cells(37,4,2+2*j,4);
        auto lv=cells(37,8,2+2*j,2);
        bool used=!name.empty() || (!lv.empty() && lv!=" 0" && lv!="0");
        auto desc=num(j+1)+"   "+(used?name:t("Vazio","Empty"));
        row({225,149+17*j,89,17},desc,used?label("level","LV")+" "+lv:"",
            cursor(37)==unsigned(j),current(37));
    }
}
void GameWindows::Frame::profile(unsigned id) {
    auto b=panel(id).box;
    window(b);
    auto page=reader?reader->profile(id-43):nullptr;
    if(page) dialogue(ui.list,b,*page,page->characters);
    else {
        std::array<Str,5> lines;
        for(int i=0;i<5;++i) lines[i]=cells(id,1,2+i*2,22);
        native_lines(b,lines,false);
    }
}

void GameWindows::Frame::comparison(unsigned key,unsigned who,Box b) {
    if(who>=8 || !key || key>=128) return;
    const auto at=0x12d68+16*key;
    unsigned kind=cart.byte(at+12)&7;
    if(kind<1 || kind>5) return;
    window(b,person(who),capacity(who));
    const int x=b.x+5,w=b.w-10,y=b.y+24;
    if(occupied(who)==16) {
        text(t("Bolsa cheia","Bag full"),x,y,w,11,pink);
        return;
    }
    if(!(cart.byte(at+13)&(1u<<who))) {
        text(t("Pode carregar","Can carry"),x,y,w);
        text(t("Não pode equipar","Cannot equip"),x,y+15,w,10,pink);
        return;
    }
    // $AD4C and $ADBE accumulate the bonuses on the five equipped
    // pieces. Compare the actual change, including boots and both hands.
    const unsigned base=0xc000+64*who;
    auto bonus=[&](unsigned item,unsigned field) {
        if(!item) return 0;
        if(field==20) return item>=63 && item<=70?int(cart.byte(0xae1c+item-63)):0;
        return int(cart.byte(0x12d68+16*item+(field==28?14:15)));
    };
    auto value=[&](int line,Str name,unsigned offset,unsigned slot,bool both=false) {
        int before=s.word(base+offset);
        unsigned old=s.byte(base+32+slot)&127;
        int change=bonus(key,offset)-bonus(old,offset);
        // A two-handed weapon occupies *both* hand entries. Both are
        // counted on the five passes at $AD66, even for identical IDs.
        if(both) change+=bonus(key,offset)-bonus(s.byte(base+34)&127,offset);
        else if(kind==2 && old && (cart.byte(0x12d74+16*old)&7)==3)
            change-=bonus(s.byte(base+35-slot)&127,offset);
        text(name,x,y+line*13,w/2,10,ice);
        text(num(before)+" > "+num((before+change)&65535),x+w,y+line*13,w/2,10,
             change<0?pink:cyan,2);
    };
    if(kind==2) {
        for(unsigned i:{0u,1u}) {
            auto side=i?t("E","L"):t("D","R");
            value(i*2,side+" "+t("ATQ","ATK"),28,1+i);
            value(i*2+1,side+" DEF",30,1+i);
        }
    } else {
        unsigned slot=kind==3?1:kind-1;
        value(0,t("Ataque","Attack"),28,slot,kind==3);
        value(1,t("Defesa","Defense"),30,slot,kind==3);
        value(2,t("Agilidade","Agility"),20,slot);
    }
}

void GameWindows::Frame::store(unsigned id) {
    const bool goods=id==40;
    const int count=goods?6:5;
    Box b=goods?Box{106,6,120,151}:panel(id).box;
    window(b,goods?t("LOJA","SHOP"):t("DESTINO","TRAVEL"),goods?t("Preço","Price"):"");
    for(int i=0;i<count;++i) {
        int y=2+i*2;
        auto key=match(goods?ui.items:ui.places,id,3,y,goods?10:5);
        auto name=cells(id,3,y,goods?10:5);
        if(goods && key<128) name=item(key);
        if(!goods && key<10) name=label("place.00"+num(key),name);
        if(name.empty()) continue;
        int stride=goods?21:15;
        auto price=goods?cells(40,13,y,6):"";
        if(!price.empty()) price.erase(0,price.find_first_not_of(' '));
        row({b.x+3,b.y+17+i*stride,b.w-6,stride},name,price,
            cursor(id)==unsigned(i),current(id));
    }
}

void GameWindows::Frame::counter() {
    // Keep the price column clear even while the buyer and confirmation
    // windows cover it in the cartridge picture. The amount comes from
    // the displayed offer, including the area's pricing rule.
    const bool goods=level(40)>=0,bagOpen=level(3)>=0 || level(4)>=0;
    const bool buyer=level(91)>=0;
    const bool question=level(31)>=0;
    for(unsigned i=0;i<depth;++i) {
        unsigned id=stack(i);
        if(id && id<ui.panels.size() && role(id)!=Role::Art) backdrop(panel(id).box,0);
    }
    for(unsigned i=0;i<depth;++i) {
        auto id=stack(i);
        if(role(id)==Role::Art && visible(id)) towns(id);
    }
    if(level(35)>=0) {
        window({6,115,97,42},label("window.15.1","Mesetas"));
        text(num(s.longword(0xc620)),96,143,82,13,cyan,2);
    }
    if(goods) {
        store(40);
        auto idx=cursor(40);
        unsigned key=idx<6?match(ui.items,40,3,2+2*idx,10):0;
        if(buyer) {
            people(91,{228,6,89,78},t("PARA QUEM?","WHO?"),true);
            auto who=member(cursor(91));
            if(key && key<128) comparison(key,who,{228,86,89,72});
        } else if(key && key<128) {
            window({228,6,89,151},t("GRUPO","PARTY"));
            auto flags=cart.byte(0x12d75+16*key);
            auto kind=cart.byte(0x12d74+16*key)&7;
            for(unsigned i=0;i<members();++i) {
                auto who=member(i);
                if(who>=8) continue;
                auto info=occupied(who)==16?t("Bolsa cheia","Bag full"):
                         kind && kind<=5?(flags&(1u<<who)?t("Pode equipar","Can equip"):t("Só carrega","Carry only")):
                         num(16-occupied(who))+t(" livres"," free");
                text(person(who),234,33+31*i,74,11);
                text(info,234,46+31*i,74,10,cyan);
            }
        }
    } else {
        if(level(56)>=0) choices(56,{6,115,97,42});
        if(level(34)>=0 && !buyer && !bagOpen && !question) choices(34,{224,159,92,57});
        if(bagOpen) bag(level(4)>=0?4:3,{106,6,120,151});
        if(buyer) people(91,{228,6,89,99},label("who",t("Quem?","Who?")),true);
    }
    if(level(33)>=0) message(33,{6,160,216,57});
    if(question) choices(31,{224,160,92,57});
}

void GameWindows::Frame::home() {
    // The character list covers part of the original portrait. At home
    // the game can also leave the introduction behind a profile. Only
    // show complete panes, keeping every live choice and prompt.
    const bool selecting=level(42)>=0,rebuilding=level(52)>=0;
    const bool answer=level(32)>=0;
    bool profileOpen=false;
    unsigned portrait=0;
    for(unsigned i=0;i<depth;++i) {
        unsigned id=stack(i);
        if(!id || id>=ui.panels.size()) continue;
        backdrop(panel(id).box,0);
        if(role(id)==Role::Profile) profileOpen=true;
        if(role(id)==Role::Art) portrait=id;
    }
    if(portrait && level(51)<0 && visible(portrait)) towns(portrait);
    choices(41,{105,14,110,58});
    if(!profileOpen) message(28,{6,137,answer?231:308,80});
    if(selecting) people(42,{218,7,96,127},t("PERSONAGEM","CHARACTER"));
    if(rebuilding) {
        window({105,73,110,62});
        for(int j=0;j<4;++j)
            row({109,76+14*j,102,14},num(j+1),cells(52,1,2+2*j,4),false,false);
        if(level(51)>=0) people(51,{218,7,96,127},t("CONVIDAR","INVITE"));
    }
    if(answer) choices(32,{239,137,75,51});
    for(unsigned i=0;i<depth;++i) {
        auto id=stack(i);
        if(id==90 || id==21 || role(id)==Role::Profile) towns(id);
    }
}

void GameWindows::Frame::towns(unsigned id) {
    auto b=panel(id).box;
    switch(role(id)) {
    case Role::Message:
        if(id==8 && stack(0)==1) b={6,174,308,46};
        if(id==33 && level(37)>=0) b={14,158,209,60};
        // At the clinic the vitals replace the lower part of the
        // service desk. Keep the last prompt between it and the portrait.
        if(id==33 && level(7)>=0) b={6,114,216,43};
        if(id==28 && level(31)>=0) {
            // The native answer only covers part of the prompt edge.
            backdrop(b,s.byte(0xf600)==16?0:navy);
            b={8,135,237,82};
        }
        if(id==28 && level(36)>=0) b={6,149,308,70};
        message(id,b);
        break;
    case Role::Choices:
        if(id==55 && level(36)>=0) {backdrop(b,0);break;}
        choices(id,b);
        break;
    case Role::Actions: choices(id,b);break;
    case Role::People: case Role::Target:
        people(id,b,{});
        break;
    case Role::Vitals: if(id==7) vitals();break;
    case Role::Attributes: attributes(id,b);break;
    case Role::Shop: case Role::Destination: store(id);break;
    case Role::Name: name_grid();break;
    case Role::Slots: if(level(36)<0) slots();break;
    case Role::Profile: profile(id);break;
    case Role::Money:
        window(b);
        row({b.x+2,b.y+3,b.w-4,b.h-6},label("window.15.1","Mesetas"),cells(id,4,1,8),false,false);
        break;
    case Role::Identity: {
        window(b);
        auto job=match(ui.jobs,id,2,4,8);
        row({b.x+3,b.y+6,b.w-6,16},cells(id,6,2,5),label("level","LV")+cells(id,3,2,3),false,false);
        text(label("job."+num(job),cells(id,1,4,10)),b.x+5,b.y+31,b.w-10);
        row({b.x+3,b.y+39,b.w-6,16},label("xp","EXP"),cells(id,4,6,7),false,false);
        break;
    }
    case Role::Bag: bag(id,b);break;
    case Role::Order:
        window(b);
        for(int j=0;j<4;++j) text(cells(id,1,2+2*j,b.w/8-2),b.x+4,b.y+19+16*j,b.w-8);
        break;
    case Role::Track: {
        auto n=s.word(0xcb12)/2;
        auto title=label("music."+num(1000+n).substr(1),cells(id,1,2,12));
        window(b);
        text(title,b.x+6,b.y+16,b.w-12,12);
        break;
    }
    case Role::Art:
        // Portraits, diagrams and other pictures retain their pixels.
        window(b);
        draw(D::Picture,b.x+8,b.y+8,b.w-16,b.h-16);
        break;
    default: break;
    }
}

void GameWindows::Frame::scene_text(bool ending) {
    unsigned xy=s.word(0xcd18);
    int x=(xy&126)*4,y=((xy>>7)&31)*8;
    if(!xy || s.video.scroll[0] || s.video.hscroll[0]) return;
    int cols=ending?(x==96?20:18):24;
    int rows=ending && x!=96?7:3;
    if(x<6 || y<4 || x+cols*8>320 || y+rows*16>224) return;
    Box b{x-6,y-3,std::min(320-x+6,cols*8+12),rows*16+8};
    if(reader) {
        if(!reader->visible(s) || reader->window() || !reader->progress().visible) return;
        // Defeat and the following logo share mode zero. The center of
        // the text plane is blank until the game reuses it for artwork.
        if(!ending && (s.video.ram[0xc6a0] || s.video.ram[0xc6a1])) return;
        message(0,b);
        return;
    }
    std::array<Str,7> lines;
    bool found=false;
    for(int j=0;j<rows;++j) {
        int at=0xc000+128*(y/8+2*j+1)+x/4;
        for(int k=0;k<cols;++k,at+=2) {
            if(s.video.ram[at]!=0x85) break;
            lines[j]+=ui.letters[s.video.ram[at+1]];
        }
        found|=!lines[j].empty();
    }
    if(!found) return;
    window(b);
    native_lines(b,lines);
}

// $937A draws and restores the frame one strip at a time. Match its
// moving sides rather than flashing a sliver of the native menu between
// host panels. This also covers the last work record during a close.
void GameWindows::Frame::transition() {
    if(!s.word(0xde10) || !s.word(0xde40) || depth>=16) return;
    auto id=stack(depth);
    if(!id || id>=ui.panels.size() || role(id)==Role::Art) return;
    const auto b=panel(id).box;
    for(int col=0;col<b.w/8;++col) {
        if(tile(id,col,0)!=0xb8 || tile(id,col,1)!=0xbb) continue;
        int end=col;
        for(int j=col+1;j<b.w/8;++j)
            if(tile(id,j,0)==0xba && tile(id,j,1)==0xbc) {end=j;break;}
        window({b.x+8*col,b.y,8*(end-col+1),b.h});
        break;
    }
}

void GameWindows::Frame::run(int bags) {
    if(bags>=0) {overview(bags!=0);return;}
    // The defeat caption and the ending are printed on the scenery
    // without allocating a window record.
    if(!depth && s.byte(0xf600)==8) {scene_text(true);return;}
    if(!depth && s.byte(0xf600)==0 && s.word(0xcd18)==cart.word(0x8852)) {
        scene_text(false);
        return;
    }
    // The mode can advance a frame before the battle picture fades.
    // Its two permanent frames are on different planes and do not have
    // stack entries. Keep their presentation through the last picture.
    if(s.byte(0xf600)==20 || (visible(96) && visible(106))) {
        combat();
        if(s.byte(0xf600)!=20) {
            auto inkLevel=s.video.palette[1];
            unsigned light=(inkLevel&14)+((inkLevel>>4)&14)+((inkLevel>>8)&14);
            if(light<42) {
                auto fade=255-light*255/42;
                draw(D::Dim,0,0,320,41,fade);
                draw(D::Dim,0,level(101)>=0?128:168,320,level(101)>=0?96:56,fade);
            }
        }
        return;
    }
    if(s.byte(0xf600)==12 && s.word(0xf63a)) {
        window({115,94,90,36});
        text(t("PAUSA","PAUSED"),160,112,77,14,cyan,1);
    }
    if(s.byte(0xf600)==16 && level(41)>=0) {home();return;}
    if(s.byte(0xf600)==16 && (level(40)>=0 || level(56)>=0 || level(34)>=0)) {
        counter();
        return;
    }
    if(depth && stack(0)==1 && visible(1)) {
        draw(D::Shade,0,0,320,224);
        field();
        return;
    }
    // Clear the old footprints first. For instance the native message
    // edge can extend above the relocated prompt during name entry.
    if(s.byte(0xf600)==16 && level(36)>=0 && level(28)>=0) backdrop(panel(28).box,0);
    for(unsigned i=0;i<depth;++i) {
        auto id=stack(i);
        if(visible(id)) towns(id);
    }
}
} // namespace psii::app
