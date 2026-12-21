// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/window_frame.h"

namespace psii::app {

void GameWindows::Frame::techniques(unsigned id,Box b) {
    const bool next=paged(id);
    window(b,t("TÉCNICAS","TECHNIQUES"),label("points","TP"));
    int count=(panel(id).box.h/8-2)/2;
    int step=(b.h-20)/(count+int(next)),y=b.y+17;
    if(next) {
        row({b.x+3,y,b.w-6,step},label("next",t("Próxima","Next")),"",cursor(id)==0,current(id));
        y+=step;
    }
    for(int i=0;i<count;++i,y+=step) {
        unsigned key=match(ui.techniques,id,3,2+2*i,5);
        Str name=technique(key),cost;
        if(name.empty()) name=cells(id,3,2+2*i,5);
        else cost=num(cart.byte(0x1356d+8*key));
        if(!name.empty()) row({b.x+3,y,b.w-6,step},name,cost,entry(id)==i,current(id));
    }
}

void GameWindows::Frame::details(unsigned key,bool combat,Box b) {
    if(!key || key>=ui.techniques.size()) return;
    const auto who=s.word(0xde60);
    const auto cost=cart.byte(0x1356d+8*key);
    const auto points=who<8?s.word(0xc006+64*who):0;
    const auto unit=label("points","TP");
    window(b,technique(key),num(cost)+" "+unit);
    // Describe the path the cartridge will try, never a guaranteed hit
    // or exact amount. Individual resistances and status still apply.
    auto target=t("Um inimigo","One enemy");
    auto effect=t("Causa dano","Damage");
    const auto party=t("Grupo","Party"),ally=t("Um aliado","One ally");
    const auto self=t("Usuário","Caster"),all=t("Todos os inimigos","All enemies");
    if((key>=4 && key<=6) || key==15 || key==27) target=t("Grupo inimigo","Enemy group");
    if((key>=7 && key<=9) || (key>=21 && key<=23) || key==25 || key==52) target=all;
    switch(key) {
    case 13: target=self; effect=t("Eleva atributos","Boost stats");break;
    case 14: effect=t("Drena vida","Drain life");break;
    case 17: case 28: effect=t("Pode silenciar","May silence");break;
    case 29: case 32: effect=t("Pode confundir","May confuse");break;
    case 30: case 33: effect=t("Pode paralisar","May paralyze");break;
    case 31: target=party;effect=t("Tenta fugir","Try to escape");break;
    case 34: case 35: target=key==34?ally:party;effect=t("Eleva defesa","Raise defense");break;
    case 36: target=party;effect=t("Protege o grupo","Shield party");break;
    case 37: case 38: target=key==37?ally:party;effect=t("Eleva agilidade","Raise agility");break;
    case 39: case 40: case 41: case 42: case 43: case 44:
        target=key<=41?ally:party;effect=t("Recupera vida","Heal");break;
    case 45: case 46:
        target=key==45?ally:party;effect=t("Cura com sacrifício","Sacrifice to heal");break;
    case 47: target=ally;effect=t("Cura veneno","Cure poison");break;
    case 48: target=t("Aliado caído","Fallen ally");effect=t("Revive","Revive");break;
    case 49: target=party;effect=t("Volta à cidade","Return to town");break;
    case 50: target=party;effect=t("Sai da masmorra","Leave dungeon");break;
    case 51: target=party;effect=t("Toca música","Play music");break;
    case 52: effect=t("Dano e perda de vida","Damage at HP cost");break;
    }
    // $1F9A keeps the two type bits. $27AA checks them against
    // the living enemy's class and refuses the highest power in a
    // no-escape fight. Show possible groups, never predict a hit roll.
    const auto flags=cart.byte(0x1356e +8*key);
    bool allowed=true;
    if(combat && (flags&0x80)) {
        unsigned groups=0;
        for(unsigned i=0;i<5;++i) {
            const unsigned record=0xc200+64*i;
            const auto group=s.word(0xe836+128*i);
            if(s.word(record+2) && group<2 && (s.byte(record+1)&flags&0x60)) groups|=1u<<group;
        }
        if(!s.word(0xcb18) && (cart.byte(0x1356f+8*key)==255 || key==31 ||
           key==17 || key==28 || key==29 || key==30 || key==32 || key==33)) groups=0;
        allowed=groups!=0;
        if(!allowed) target=key==31?t("Sem fuga","Cannot escape"):t("Sem alvo válido","No valid target");
        else if(s.word(0xcb02) && key!=31)
            target+=groups==3?((flags&4)?"   A + B":"   A / B"):groups==1?"   A":"   B";
    }
    const int x=b.x+5,w=b.w-10;
    text(effect,x,b.y+24,w,11,white);
    text(target,x,b.y+37,w,10,allowed?ice:pink);
    if(!combat && s.word(0xde5a)>=3) return;
    bool enough=points>=cost;
    text(enough?person(who)+"   "+num(points)+" > "+num(points-cost)+" "+unit:
         unit+t(" insuficientes"," too low"),x,b.y+51,w,10,enough?cyan:pink);
}

void GameWindows::Frame::fighter(unsigned slot,Box b) {
    unsigned who=member(slot);
    if(who>=8) return;
    const unsigned base=0xc000+64*who;
    const unsigned order=0xcc10+16*who;
    const auto hp=s.word(base+2),max=s.word(base+4),tp=s.word(base+6);
    const auto command=s.word(order)&3;
    const auto value=s.word(order+2),target=s.word(order+4);
    Str action;
    switch(command) {
    case 0: action=t("Atacar","Attack");break;
    case 1: action=technique(value&63);break;
    case 2: action=item(value&127);break;
    case 3: action=t("Defender","Defend");break;
    }
    unsigned flagsTarget=command==1 && value && value<53?cart.byte(0x1356e +8*value):0;
    if(!command || ((flagsTarget&0x80) && (flagsTarget&3))) {
        if(s.word(0xcb02)) action+=target?" · B":" · A";
    } else if((command==1 || command==2) && target<8) {
        if((command==1 && (value==34 || value==37 || (value>=39 && value<=41) ||
           value==45 || value==47 || value==48)) ||
           (command==2 && ((value>=17 && value<=20) || value==22)))
            action+=" · "+person(target);
    }
    const auto state=condition(who);
    // Type 5 is the separate horizontal party selector, including the
    // target selection that follows a healing technique.
    bool choosing=false;
    for(unsigned i=0;i<5;++i) {
        unsigned a=0xe000+64*i;
        if(s.word(a)!=5 || (s.byte(a+2)&0x80)) continue;
        unsigned index=s.byte(a+50)+(members()<=2);
        if(index<4) choosing=cart.byte(0xec58+index)/2==slot;
    }
    window(b);
    int x=b.x+4,y=b.y,w=b.w-8;
    if(choosing) draw(D::Highlight,b.x+2,y+2,b.w-4,12);
    text(person(who),x,y+8,state.empty()?w:w*.46,11,choosing?ink:white);
    text(state,x+w,y+8,w*.52,9,choosing?ink:pink,2);
    text(label("health","HP"),x,y+20,17,10,ice);
    text(num(hp),x+w,y+20,w-18,11,hp*4<=max?pink:cyan,2);
    gauge({x,y+26,w,2},ui.damage[who].update(s.video.frames,hp,max),max);
    text(label("points","TP"),x,y+34,17,10,ice);
    text(num(tp),x+w,y+34,w-18,11,cyan,2);
    text(action,x,y+45,w,10,white);
}

void GameWindows::Frame::combat() {
    const bool ready=visible(96);
    if(!ready) ui.damage={};
    if(visible(106) || visible(107)) {
        backdrop({0,0,320,41});
        window({3,2,192,37});
        for(unsigned j:{0u,1u}) {
            unsigned id=106+j;
            auto enemy=cells(id,1,2,10);
            if(!visible(id) || enemy.empty()) continue;
            unsigned species=s.word(0xcb12+4*j);
            if(book && species && species<book->enemies.size())
                enemy=latin(book->enemies[species].name);
            auto count=s.word(0xcb10+4*j);
            int y=12+16*j;
            text(j?"B":"A",9,y,10,11,ice);
            text(enemy,22,y,100,11);
            if(count<5) text("× "+num(count+1),143,y,22,10,cyan,2);
            auto v=cells(id+2,1,2,4);
            if(!v.empty() && visible(id+2)) {
                if(tile(id+2,1,2)==0x4d) v=label("miss",v);
                if(tile(id+2,1,2)==0x2e) v=label("heal",v);
                text(v,189,y,44,11,cyan,2);
            }
        }
    }
    if(ready) {
        backdrop({0,168,320,56});
        // The first pair occupies the middle two positions. The two
        // later members stand outside them, independently of party order.
        for(unsigned j=0;j<members();++j) {
            constexpr int x[]{81,160,2,239};
            fighter(j,{x[j],170,78,52});
        }
        const unsigned menu=tile(96,1,2)==0x35?97:96;
        window({197,2,120,37});
        const Str names[]{t("Lutar","Fight"),t("Estratégia","Strategy"),t("Ordens","Orders"),t("Recuar","Retreat")};
        for(unsigned i:{0u,1u}) {
            auto name=label("window."+num(menu)+"."+num(2+2*i),names[2*(menu-96)+i]);
            row({200,5+int(i)*16,114,15},name,"",s.byte(0xde50)==i && current(menu),true);
        }
    }
    if(level(101)>=0 && visible(101)) {
        // A refusal can interrupt a selected command, a technique or
        // an item. Cover that whole row until the message goes away.
        int top=level(102)>=0 || level(103)>=0 || level(100)>=0?120:128;
        message(101,{3,top,314,168-top});
        return;
    }
    for(unsigned i=0;i<depth;++i) {
        auto id=stack(i);
        if(id>=ui.panels.size() || !visible(id)) continue;
        auto b=panel(id).box;
        switch(id) {
        case 98:
            if(level(102)>=0 || (level(99)>=0 && level(103)<0)) {backdrop(b);break;}
            if(level(103)>=0) {
                window({139,136,67,32});
                text(cells(id,1,2,4),172,152,54,12,cyan,1);
                break;
            }
            window(b);
            text(cells(id,1,2,4),b.x+24,b.y+16,39,12,cyan,1);
            break;
        case 99: {
            if(level(102)>=0 || level(103)>=0) break;
            const Str commands[]{t("Atacar","Attack"),t("Técnicas","Techniques"),t("Itens","Items"),t("Defender","Defend")};
            // The game moves horizontally across all four commands.
            // Leave the right side free for the group selector.
            if(level(100)>=0) {
                backdrop({32,128,104,40});
                window({4,128,178,40},cells(98,1,2,4));
                auto choice=cursor(id);
                if(choice<4) row({7,146,172,18},commands[choice],"",true,false);
            } else {
                window({4,127,312,41},cells(98,1,2,4));
                for(int j=0;j<4;++j)
                    row({7+77*j,144,75,20},commands[j],"",cursor(id)==unsigned(j),current(id));
            }
            break;
        }
        case 100:
            window(b);
            for(unsigned j:{0u,1u}) {
                auto key=s.word(0xcb12+4*j);
                auto name=book && key<book->enemies.size()?latin(book->enemies[key].name):cells(100,3,2+2*j,10);
                if(!name.empty()) row({b.x+3,b.y+5+int(j)*20,b.w-6,18},name,j?"B":"A",cursor(id)==j,current(id));
            }
            break;
        case 102: {
            techniques(id,{23,86,114,82});
            auto key=match(ui.techniques,id,3,2+2*entry(id),5);
            if(key<ui.techniques.size()) details(key,true,{141,103,118,64});
            break;
        }
        case 103: bag(id,{3,86,134,82});break;
        case 104: case 105: {
            auto val=id==104?item(match(ui.items,id,1,2,10)):technique(match(ui.techniques,id,1,2,5));
            window(b);
            text(val.empty()?cells(id,1,2,b.w/8-2):val,b.x+b.w/2,b.y+16,b.w-8,12,white,1);
            break;
        }
        default: if(id<92) towns(id);break;
        }
    }
}

} // namespace psii::app
