// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/touch.h"
#include <algorithm>
#include <cmath>

namespace psii::app {
namespace {
struct Labels {
    Offers all;
    Language language;
    explicit Labels(Language l):language(l) {}
    void show(unsigned key,std::string text,bool off=false) {all[key]={true,off,std::move(text)};}
    void show(unsigned key,const char* pt,const char* en,bool off=false) {
        show(key,std::string(language==Language::Portuguese?pt:en),off);
    }
};
double outside(const SDL_FRect& r,double x,double y) {
    return std::hypot(std::max({r.x-x,0.,x-r.x-r.w}),std::max({r.y-y,0.,y-r.y-r.h}));
}
}
Key menu_key(unsigned touch) {
    switch(touch) {
        case UpKey: return Key::Up;
        case DownKey: return Key::Down;
        case LeftKey: return Key::Left;
        case RightKey: return Key::Right;
        case AKey: return Key::Language;
        case BKey: case SystemBack: return Key::Back;
        case CKey: return Key::Confirm;
    }
    return Key::None;
}

Offers play_offers(Language language,const Playing& now) {
    Labels l(language);
    for(auto key:{AKey,BKey,CKey}) l.show(key,"");
    l.show(StartKey,"Start");
    l.show(OptionsKey,"Opções","Options",!now.options);
    l.show(SpeedKey,std::to_string(now.speed)+"×");
    if(now.bags) l.show(BagsKey,"Bolsas","Bags");
    if(now.map) l.show(MapKey,"Mapa","Map");
    return l.all;
}
Offers map_offers(Language language) {
    Labels l(language);
    l.show(AKey,"Histórico","History");
    l.show(BKey,"Fechar","Close");
    l.show(CKey,"Marcar","Mark");
    l.show(StartKey,"Volta","Route");
    l.show(FloorDownKey,"Andar -","Floor -");
    l.show(FloorUpKey,"Andar +","Floor +");
    l.show(ZoomKey,"Zoom");
    return l.all;
}
Offers bag_offers(Language language) {
    Labels l(language);
    l.show(BKey,"Fechar","Close");
    return l.all;
}
Offers menu_offers(const Menu& m) {
    Labels l(m.language);
    const auto apply=[&] {l.show(CKey,"Aplicar","Apply");};
    const auto select=[&] {l.show(CKey,"Escolher","Select");};
    if(m.page==Page::Start || m.page==Page::Setup || m.page==Page::Rejected) {
        l.show(AKey,"Idioma","Language");
        if(m.page!=Page::Start) l.show(CKey,"Escolher","Choose");
        else switch(m.start.action()) {
            case StartAction::Play: l.show(CKey,"Jogar","Play");break;
            case StartAction::SelectRom: l.show(CKey,"ROM");break;
            case StartAction::Options: l.show(CKey,"Opções","Options");break;
            case StartAction::Quit: l.show(CKey,"Sair","Quit");break;
        }
        // Nothing to go back to. Leaving is a choice of the menu.
        if(m.page==Page::Rejected && !m.cartridge.path.empty()) l.show(BKey,"Voltar","Back");
        return l.all;
    }
    if(m.page==Page::Controls && (m.capture_time || m.conflict)) {
        l.show(BKey,"Cancelar","Cancel");
        if(m.conflict) select();
        return l.all;
    }
    l.show(BKey,"Voltar","Back");
    if(m.page==Page::Categories) l.show(CKey,"Abrir","Open");
    else if(m.page==Page::Restore || (m.page==Page::Rules && m.row.selected()==5)) select();
    else if(m.page==Page::Controls) {
        const auto row=m.action(m.row.selected());
        if(row==Menu::Movement) m.expanded?l.show(CKey,"Recolher","Collapse"):l.show(CKey,"Abrir","Open");
        else if(row==Menu::RestoreDevice) l.show(CKey,"Restaurar","Restore");
        else if(row==Menu::ApplyDevice) apply();
        else l.show(CKey,"Alterar","Change",m.editing_pad && !m.connected);
    } else apply();
    return l.all;
}

TouchLayout touch_layout(int width,int height,double limit,std::span<const SDL_Rect> holes,Offers offers) {
    TouchLayout l;
    l.w=width;
    l.h=height;
    l.offers=std::move(offers);
    double u=std::min(std::min(width,height)/70.,limit);
    // Smaller buttons in an almost square window leave the picture six tenths
    // of the width, when a fifth less is enough for that.
    if(5*width<6*height) u=std::max(.8*u,std::min(u,(height-.42*width)/50.5));
    l.unit=u=std::max(1.,u);
    const double w=width/u,h=height/u;
    const auto put=[&](unsigned key,double x,double y,double dx,double dy) {
        l.at[key]={float(x*u),float(y*u),float(dx*u),float(dy*u)};
    };
    const auto letter=[&](unsigned key,double x,double y,double d) {put(key,x-d/2,y-d/2,d,d);};
    const auto place=[&](double x,double y,double dx,double dy) {
        const int left=int(std::lround(x*u)),top=int(std::lround(y*u));
        l.picture={left,top,std::max(1,int(std::lround((x+dx)*u))-left),std::max(1,int(std::lround((y+dy)*u))-top)};
    };
    constexpr double m=1.2,cw=23.4,rh=7.6,half=(cw-m)/2,r1=2.4,r2=r1+rh+1.4;
    // Two arrangements. The one with the larger picture wins, also in a
    // window that is almost square.
    double top=3;
    for(auto& hole:holes) if(hole.y<height/4) top=std::max(top,(hole.y+hole.h)/u+1);
    constexpr double need=2.5+8+37;
    const double under=std::clamp(h-top-need,1.,w*.7)/.7;
    if(under>=std::min(h/.7,w-2*(cw+2*m))) {
        // The picture above, below a camera, and the buttons under it.
        const double gw=under,gh=gw*.7;
        place((w-gw)/2,top,gw,gh);
        const double y=top+gh+2.5,gap=1.5,four=(w-5-3*gap)/4,three=(w-5-2*gap)/3;
        unsigned i=0;
        for(auto key:{OptionsKey,SpeedKey,BagsKey,MapKey}) put(key,2.5+i++*(four+gap),y,four,8);
        i=0;
        for(auto key:{FloorDownKey,FloorUpKey,ZoomKey}) put(key,2.5+i++*(three+gap),y,three,8);
        const double below=y+8,cy=below+(h-below)*.47;
        l.pad={float(3*u),float((cy-15.3)*u),float(30.6*u),float(30.6*u)};
        letter(CKey,w-9,cy-9.6,12);
        letter(BKey,w-18.6,cy,12);
        letter(AKey,w-28.2,cy+9.6,12);
        // Beside C and above the others, as on the console's own pad.
        put(StartKey,w-34.4,cy-15.6,15.4,7.2);
        return l;
    }
    // A column on each side, never far from the edge of the phone.
    const auto arrange=[&](double left,double right) {
        const double x0=m+left,x1=w-m-cw-right;
        const double room=x1-x0-cw-2*m,gw=std::max(1.,std::min(h/.7,room)),gh=gw*.7;
        // Centered in the window, or between the columns when there is no space.
        const double gx=std::clamp((w-gw)/2,x0+cw+m,std::max(x0+cw+m,x1-m-gw));
        place(gx,(h-gh)/2,gw,gh);
        put(OptionsKey,x0,r1,half,rh);
        put(SpeedKey,x0+half+m,r1,half,rh);
        put(FloorDownKey,x0,r1,half,rh);
        put(FloorUpKey,x0+half+m,r1,half,rh);
        put(ZoomKey,x0,r2,cw,rh);
        put(BagsKey,x1,r1,half,rh);
        put(MapKey,x1+half+m,r1,half,rh);
        l.pad={float(x0*u),float((h-23-cw/2)*u),float(cw*u),float(cw*u)};
        const double cy=h-18.4;
        letter(CKey,x1+cw-5.1,cy-9.5,10.2);
        letter(BKey,x1+cw/2,cy,10.2);
        letter(AKey,x1+5.1,cy+9.5,10.2);
        put(StartKey,x1,cy-14.6,11,7.2);
    };
    arrange(0,0);
    // Make way only for a hole that falls on a control. The camera of most
    // phones lands in the empty corner between the arms of the pad. A slight
    // touch does not count, because Android describes holes with some room.
    const auto covered=[&](const SDL_Rect& hole) {
        const auto meets=[&](const SDL_FRect& r) {
            return hole.x+u<r.x+r.w && hole.x+hole.w-u>r.x && hole.y+u<r.y+r.h && hole.y+hole.h-u>r.y;
        };
        const float a=l.pad.w/3;
        if(meets({l.pad.x+a,l.pad.y,a,l.pad.h}) || meets({l.pad.x,l.pad.y+a,l.pad.w,a})) return true;
        for(unsigned key=AKey;key<TouchCount;++key) if(l.at[key].w>0 && meets(l.at[key])) return true;
        return false;
    };
    double left=0,right=0;
    for(auto& hole:holes) if(covered(hole)) {
        if(hole.x+hole.w/2<width/2) left=std::max(left,(hole.x+hole.w)/u);
        else right=std::max(right,(width-hole.x)/u);
    }
    if(left>0 || right>0) arrange(left,right);
    return l;
}
unsigned TouchLayout::hit(double x,double y) const {
    unsigned best=Nothing;
    double far=1e9;
    for(unsigned key=AKey;key<TouchCount;++key) {
        if(!offers[key].shown || offers[key].off) continue;
        const double d=outside(at[key],x,y);
        if(d<(key<=CKey?4:1.6)*unit && d<far) {far=d;best=key;}
    }
    const double d=outside(pad,x,y);
    return d<5*unit && d<far?Pad:best;
}
unsigned TouchLayout::direction(double x,double y) const {
    const double dx=x-pad.x-pad.w/2,dy=y-pad.y-pad.h/2;
    if(std::max(std::abs(dx),std::abs(dy))<pad.w/9) return 0;
    if(std::abs(dx)>std::abs(dy)) return dx<0?4:8;
    return dy<0?1:2;
}

Key Fingers::push(std::uint64_t now,bool suppress) {
    return thumb.sample((direction_==8)*32767-(direction_==4)*32767,(direction_==2)*32767-(direction_==1)*32767,now,suppress);
}
unsigned Fingers::event(const SDL_TouchFingerEvent& e,const TouchLayout& layout,std::uint64_t now) {
    const double x=e.x*layout.w,y=e.y*layout.h;
    auto finger=std::find_if(down.begin(),down.end(),[&](auto& f) {return f.id==e.fingerId;});
    const auto lift=[&] {
        if(finger->role==Role::Pad) {direction_=0;push(now);}
        down.erase(finger);
    };
    if(e.type==SDL_FINGERUP) {
        if(finger!=down.end()) lift();
        return TouchLayout::Nothing;
    }
    if(e.type==SDL_FINGERDOWN) {
        // A lift can get lost while another program covers this one.
        if(finger!=down.end()) lift();
        down.push_back({e.fingerId});
        finger=std::prev(down.end());
    } else if(finger==down.end()) return TouchLayout::Nothing;
    if(finger->role==Role::Lost) return TouchLayout::Nothing;
    if(finger->role==Role::Button) {
        finger->on=layout.hit(x,y)==finger->button;
        return TouchLayout::Nothing;
    }
    if(finger->role==Role::Idle) {
        const auto at=layout.hit(x,y);
        if(at==TouchLayout::Pad) {
            // One thumb steers. Another one takes over when it leaves.
            if(std::any_of(down.begin(),down.end(),[](auto& f) {return f.role==Role::Pad;})) return TouchLayout::Nothing;
            finger->role=Role::Pad;
        } else {
            if(at==TouchLayout::Nothing || e.type!=SDL_FINGERDOWN) return TouchLayout::Nothing;
            *finger={e.fingerId,Role::Button,at,true};
            if(at<8) tapped|=1u<<at;
            return at;
        }
    }
    // A thumb that slides off the pad keeps its direction.
    const auto next=layout.direction(x,y);
    if(next==direction_) return TouchLayout::Nothing;
    direction_=next;
    if(next) tapped=(tapped&~15u)|next;
    thumb={};
    const auto key=push(now);
    return key==Key::None?TouchLayout::Nothing:unsigned(key)-unsigned(Key::Up);
}
Key Fingers::repeat(std::uint64_t now,bool suppress) {return push(now,suppress);}
unsigned Fingers::bits() {
    unsigned result=(direction_?direction_:tapped&15)|(tapped&~15u);
    for(auto& f:down) if(f.role==Role::Button && f.on && f.button<8) result|=1u<<f.button;
    tapped=0;
    return result;
}
bool Fingers::held(unsigned button) const {
    return std::any_of(down.begin(),down.end(),[&](auto& f) {return f.role==Role::Button && f.on && f.button==button;});
}
void Fingers::drop() {
    for(auto& f:down) f.role=Role::Lost;
    direction_=tapped=0;
    thumb={};
}
} // namespace psii::app
