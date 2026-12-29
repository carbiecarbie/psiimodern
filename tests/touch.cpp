// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/touch.h"
#include "check.h"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace {
using namespace psii::app;
constexpr unsigned Nothing=TouchLayout::Nothing,Pad=TouchLayout::Pad;

SDL_FPoint middle(const SDL_FRect& r) {return {r.x+r.w/2,r.y+r.h/2};}
float apart(const SDL_FRect& a,const SDL_FRect& b) {
    return std::hypot(std::max({a.x-b.x-b.w,b.x-a.x-a.w,0.f}),std::max({a.y-b.y-b.h,b.y-a.y-a.h,0.f}));
}
SDL_TouchFingerEvent touch(const TouchLayout& l,Uint32 type,SDL_FingerID id,double x,double y) {
    return {type,0,1,id,float(x/l.w),float(y/l.h),0,0,1,0};
}
// Phones, folding phones, tablets and windows that share the screen.
void layouts() {
    unsigned count=0;
    Menu options;
    options.page=Page::Categories;
    const Offers all[]{play_offers(Language::Portuguese,{true,true,true,true,1}),map_offers(Language::Portuguese),
                       bag_offers(Language::Portuguese),menu_offers(options)};
    std::vector<int> sides;
    for(int n=480;n<=3200;n+=85) sides.push_back(n);
    for(int w:sides) for(int h:sides) for(double limit:{12.,21.,99.}) for(auto& offers:all) {
        const auto l=touch_layout(w,h,limit,{},offers);
        const float u=float(l.unit);
        CHECK(l.unit<=std::max(1.,limit) && l.picture.w>0 && l.picture.h>0);
        const SDL_FRect picture{float(l.picture.x),float(l.picture.y),float(l.picture.w),float(l.picture.h)};
        std::vector<SDL_FRect> shown{l.pad};
        for(unsigned key=AKey;key<TouchCount;++key) if(l.offers[key].shown) shown.push_back(l.at[key]);
        for(auto& r:shown) {
            CHECK(r.x>=0 && r.y>=0 && r.x+r.w<=w+.5f && r.y+r.h<=h+.5f && apart(r,picture)>.5f*u);
            // About seven millimeters, the least that a thumb needs.
            CHECK(r.w>=7*u && r.h>=7*u);
        }
        CHECK(picture.x>=0 && picture.y>=0 && picture.x+picture.w<=w && picture.y+picture.h<=h);
        // The letters touch corner to corner and the pad has empty corners.
        for(std::size_t i=1;i<shown.size();++i) {
            const float arm=l.pad.w/3;
            CHECK(apart(shown[i],{l.pad.x+arm,l.pad.y,arm,l.pad.h})>u && apart(shown[i],{l.pad.x,l.pad.y+arm,l.pad.w,arm})>u);
            for(std::size_t j=i+1;j<shown.size();++j) {
                const auto a=middle(shown[i]),b=middle(shown[j]);
                CHECK(apart(shown[i],shown[j])>.9f*u ||
                      (shown[i].w==shown[i].h && shown[j].w==shown[j].h && std::hypot(a.x-b.x,a.y-b.y)>shown[i].w));
            }
        }
        for(unsigned key=AKey;key<TouchCount;++key) if(l.offers[key].shown) {
            const auto p=middle(l.at[key]);
            CHECK(l.hit(p.x,p.y)==key);
        }
        const auto p=middle(l.pad);
        CHECK(l.hit(p.x,p.y)==Pad && !l.direction(p.x,p.y));
        CHECK(l.direction(p.x,l.pad.y+u)==1 && l.direction(p.x,l.pad.y+l.pad.h-u)==2);
        CHECK(l.direction(l.pad.x+u,p.y)==4 && l.direction(l.pad.x+l.pad.w-u,p.y)==8);
        ++count;
    }
    // A usual phone gives the picture its whole height or width.
    const auto offers=all[0];
    auto flat=touch_layout(3120,1440,26.8,{},offers),tall=touch_layout(1440,3120,26.8,{},offers);
    CHECK(flat.picture.h>=1439 && std::abs(flat.picture.w-2057)<=2);
    CHECK(tall.picture.w==1440 && tall.picture.h==1008);
    // Start is in reach of the thumb that plays, level with C.
    for(auto* l:{&flat,&tall}) {
        const auto& start=l->at[StartKey],&c=l->at[CKey];
        CHECK(apart(start,c)<5*l->unit && start.x+start.w<c.x && start.y>=c.y-1 && start.y+start.h<=l->at[BKey].y);
    }
    // Half of a phone still has a picture worth looking at.
    CHECK(touch_layout(1440,1500,26.8,{},offers).picture.w>=1440*.59);
    // A camera pushes the picture down, and a column aside only when a
    // button would be behind it.
    const SDL_Rect above[]{{676,0,88,130}},corner[]{{0,676,110,88}},behind[]{{0,940,130,88}},right[]{{2990,900,130,88}};
    CHECK(touch_layout(1440,3120,26.8,above,offers).picture.y>=130);
    CHECK(touch_layout(3120,1440,26.8,corner,offers).pad.x==flat.pad.x);
    auto moved=touch_layout(3120,1440,26.8,behind,offers);
    CHECK(moved.pad.x>=130 && moved.at[CKey].x==flat.at[CKey].x && moved.picture.x>moved.pad.x+moved.pad.w);
    moved=touch_layout(3120,1440,26.8,right,offers);
    CHECK(moved.pad.x==flat.pad.x && moved.at[CKey].x+moved.at[CKey].w<=2990 && moved.picture.x+moved.picture.w<moved.at[AKey].x);
    std::cout<<count<<" touch layouts verified\n";
}

void hits() {
    auto offers=play_offers(Language::English,{false,true,true,false,2});
    CHECK(offers[SpeedKey].text=="2×" && offers[OptionsKey].off && !offers[MapKey].shown && offers[BagsKey].shown);
    CHECK(!play_offers(Language::English,{true,false,false,true,1})[BagsKey].shown && !offers[WindowsKey].shown);
    const auto l=touch_layout(3120,1440,99,{},offers);
    const double u=l.unit;
    const auto& c=l.at[CKey];
    // A little beside a letter still counts. Farther away does not.
    CHECK(l.hit(c.x+c.w/2,c.y-3*u)==CKey && l.hit(c.x+c.w/2,c.y-5*u)==Nothing);
    const auto start=middle(l.at[StartKey]);
    CHECK(l.hit(start.x,l.at[StartKey].y-1.5*u)==StartKey && l.hit(start.x,l.at[StartKey].y-1.7*u)==Nothing);
    // Two letters in reach: the nearer one.
    const auto b=middle(l.at[BKey]),a=middle(l.at[AKey]);
    CHECK(l.hit(b.x+.4*(a.x-b.x),b.y+.4*(a.y-b.y))==BKey && l.hit(b.x+.6*(a.x-b.x),b.y+.6*(a.y-b.y))==AKey);
    const auto off=middle(l.at[OptionsKey]),hidden=middle(l.at[MapKey]);
    CHECK(l.hit(off.x,off.y)==Nothing && l.hit(hidden.x,hidden.y)==Nothing);
    CHECK(l.hit(l.pad.x+l.pad.w+4*u,middle(l.pad).y)==Pad && l.hit(l.pad.x+l.pad.w+6*u,middle(l.pad).y)==Nothing);
    CHECK(l.hit(1560,720)==Nothing);

    Menu m;
    CHECK(menu_offers(m)[CKey].shown && menu_offers(m)[AKey].shown && !menu_offers(m)[BKey].shown);
    m.open(Page::Categories);
    CHECK(menu_offers(m)[BKey].text=="Back" && menu_offers(m)[CKey].text=="Open" && !menu_offers(m)[AKey].shown);
    m.phone=true;
    // The page of the gamepad comes and goes with it.
    for(unsigned i:{1,2,4,0}) {m.press(Key::Down);CHECK(m.category.selected()==i);}
    for(unsigned i:{4,2}) {m.press(Key::Up);CHECK(m.category.selected()==i);}
    m.plug(true);
    m.press(Key::Down);
    CHECK(m.category.selected()==3);
    m.plug(false);
    CHECK(m.category.selected()==4);
    m.plug(true);
    m.press(Key::Up);
    m.press(Key::Confirm);
    CHECK(m.page==Page::Controls && m.editing_pad && menu_offers(m)[CKey].text=="Open");
    m.press(Key::Right);
    CHECK(m.editing_pad);                    // the only device of a phone
    m.press(Key::Down);
    m.plug(false);
    CHECK(m.page==Page::Controls && menu_offers(m)[CKey].off);         // no gamepad to ask
    m.press(Key::Back);
    CHECK(m.page==Page::Categories && m.category.selected()==4);
    m.plug(true);
    m.press(Key::Up);m.press(Key::Confirm);m.press(Key::Down);
    CHECK(!menu_offers(m)[CKey].off);
    m.press(Key::Confirm);
    CHECK(m.capture_time>0 && menu_offers(m)[BKey].text=="Cancel" && !menu_offers(m)[CKey].shown);
    CHECK(menu_key(CKey)==Key::Confirm && menu_key(BKey)==Key::Back && menu_key(SystemBack)==Key::Back);
    CHECK(menu_key(AKey)==Key::Language && menu_key(LeftKey)==Key::Left && menu_key(StartKey)==Key::None && menu_key(Nothing)==Key::None);

    // The pages of a phone leave out the window and what it cannot draw yet.
    m={};
    m.phone=true;
    m.open(Page::Categories);
    m.press(Key::Down);m.press(Key::Confirm);
    CHECK(m.page==Page::Video);
    const auto size=m.preview_size;
    m.press(Key::Right);
    CHECK(!m.preview && m.preview_size!=size);
    m.press(Key::Down);m.press(Key::Right);
    CHECK(m.preview_tube==Tube::Off);
    m.press(Key::Down);m.press(Key::Left);
    CHECK(m.preview_volume==90);
    m.press(Key::Down);m.press(Key::Right);
    CHECK(m.preview_flashes);
    m.press(Key::Down);
    CHECK(!m.row.selected());
    // The 3D views are there, and only a phone lowers them by itself.
    for(bool phone:{true,false}) {
        m={};
        m.phone=phone;
        m.open(Page::Categories);
        m.press(Key::Down);m.press(Key::Down);m.press(Key::Confirm);
        CHECK(m.page==Page::Interface && !m.view_changes());
        for(bool Menu::* choice:{&Menu::preview_enhanced,&Menu::preview_battle,&Menu::preview_field,&Menu::preview_light}) {
            CHECK(!(m.*choice));
            m.press(Key::Right);
            CHECK(m.*choice && m.view_changes()==(choice!=&Menu::preview_enhanced));
            m.press(Key::Down);
        }
        CHECK(m.video_changes()==4 && (m.row.selected()==4)==phone);
        if(phone) {
            m.press(Key::Left);
            CHECK(!m.preview_adjust && m.adjust && m.video_changes()==5);
            m.press(Key::Down);
        }
        CHECK(!m.row.selected() && m.press(Key::Confirm)==Intent::ApplyVideo);
        m.applied_page();
        CHECK(m.battle_3d && m.field_3d && m.battle_light && m.adjust==!phone && !m.video_changes());
    }
}

void fingers() {
    const auto l=touch_layout(3120,1440,99,{},play_offers(Language::English,{true,true,true,true,1}));
    const auto pad=middle(l.pad),c=middle(l.at[CKey]),b=middle(l.at[BKey]);
    const double arm=l.pad.w/3;
    Fingers f;
    const auto send=[&](Uint32 type,SDL_FingerID id,double x,double y,std::uint64_t now=0) {return f.event(touch(l,type,id,x,y),l,now);};
    // Walk with one thumb and confirm with the other.
    CHECK(send(SDL_FINGERDOWN,1,pad.x+arm,pad.y)==RightKey && f.bits()==8 && f.bits()==8 && f.direction()==8);
    CHECK(send(SDL_FINGERDOWN,2,c.x,c.y)==CKey && f.bits()==(8|64) && f.held(CKey) && !f.held(BKey));
    CHECK(send(SDL_FINGERUP,2,c.x,c.y)==Nothing && f.bits()==8 && !f.held(CKey));
    // The thumb slides around the pad and off it.
    CHECK(send(SDL_FINGERMOTION,1,pad.x,pad.y+arm)==DownKey && f.bits()==2);
    CHECK(send(SDL_FINGERMOTION,1,pad.x+l.unit,pad.y+arm)==Nothing && f.bits()==2);
    CHECK(send(SDL_FINGERMOTION,1,pad.x,pad.y)==Nothing && !f.bits());
    CHECK(send(SDL_FINGERMOTION,1,pad.x+4*l.pad.w,pad.y)==RightKey && f.bits()==8);
    // A second finger on the pad waits for the first one to leave.
    CHECK(send(SDL_FINGERDOWN,3,pad.x,pad.y-arm)==Nothing && f.bits()==8);
    CHECK(send(SDL_FINGERUP,1,pad.x,pad.y)==Nothing && !f.bits());
    CHECK(send(SDL_FINGERMOTION,3,pad.x,pad.y-arm)==UpKey && f.bits()==1);
    send(SDL_FINGERUP,3,pad.x,pad.y);
    CHECK(!f.bits());
    // A tap between two frames counts for one of them.
    CHECK(send(SDL_FINGERDOWN,4,b.x,b.y)==BKey && send(SDL_FINGERUP,4,b.x,b.y)==Nothing);
    CHECK(f.bits()==32 && !f.bits());
    CHECK(send(SDL_FINGERDOWN,4,pad.x-arm,pad.y)==LeftKey && send(SDL_FINGERUP,4,pad.x,pad.y)==Nothing);
    CHECK(f.bits()==4 && !f.bits());
    // Sliding off a letter lets it go, and back presses it again.
    send(SDL_FINGERDOWN,5,b.x,b.y);
    CHECK(f.bits()==32);
    CHECK(send(SDL_FINGERMOTION,5,1560,720)==Nothing && !f.bits());
    CHECK(send(SDL_FINGERMOTION,5,c.x,c.y)==Nothing && !f.bits());
    CHECK(send(SDL_FINGERMOTION,5,b.x,b.y)==Nothing && f.bits()==32);
    // After a change of screen nothing counts until the finger lifts.
    send(SDL_FINGERDOWN,6,pad.x+arm,pad.y);
    f.drop();
    CHECK(!f.bits() && !f.direction() && !f.held(BKey));
    CHECK(send(SDL_FINGERMOTION,6,pad.x-arm,pad.y)==Nothing && send(SDL_FINGERMOTION,5,b.x,b.y)==Nothing && !f.bits());
    send(SDL_FINGERUP,5,0,0);send(SDL_FINGERUP,6,0,0);
    CHECK(send(SDL_FINGERDOWN,6,pad.x+arm,pad.y)==RightKey && f.bits()==8);
    send(SDL_FINGERUP,6,0,0);f.bits();
    // A finger that came down on nothing can move onto the pad, never onto a button.
    CHECK(send(SDL_FINGERDOWN,7,1560,720)==Nothing && send(SDL_FINGERMOTION,7,c.x,c.y)==Nothing && !f.bits());
    CHECK(send(SDL_FINGERMOTION,7,pad.x+arm,pad.y)==RightKey);
    // A lift that never arrived does not leave a direction behind.
    CHECK(send(SDL_FINGERDOWN,7,c.x,c.y)==CKey && f.direction()==0);
    send(SDL_FINGERUP,7,0,0);f.bits();
    CHECK(send(SDL_FINGERUP,99,0,0)==Nothing && send(SDL_FINGERMOTION,99,c.x,c.y)==Nothing && !f.bits());

    // In a menu a held direction repeats like a stick.
    CHECK(send(SDL_FINGERDOWN,8,pad.x,pad.y+arm,1000)==DownKey);
    CHECK(f.repeat(1001,false)==Key::None && f.repeat(1339,false)==Key::None && f.repeat(1340,false)==Key::Down);
    CHECK(f.repeat(1400,false)==Key::None && f.repeat(1445,false)==Key::Down);
    CHECK(send(SDL_FINGERMOTION,8,pad.x,pad.y-arm,1450)==UpKey && f.repeat(1500,false)==Key::None && f.repeat(1790,false)==Key::Up);
    // Another page waits for the thumb to lift or to turn.
    CHECK(f.repeat(1800,true)==Key::None && f.repeat(5000,false)==Key::None);
    CHECK(send(SDL_FINGERMOTION,8,pad.x+arm,pad.y,5001)==RightKey);
    send(SDL_FINGERUP,8,0,0,5002);
    CHECK(f.repeat(9000,false)==Key::None);
}
}
void touch_controls() {
    layouts();
    hits();
    fingers();
}
