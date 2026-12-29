// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/display.h"
#include "app/field_scene.h"
#include "app/scenery.h"
#include "check.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <set>

namespace psii::app {
namespace {
void push(SDL_Keycode sym,bool repeat=false) {
    SDL_Event e{};
    e.type=SDL_KEYDOWN;
    e.key.keysym.sym=sym;
    e.key.keysym.scancode=SDL_GetScancodeFromKey(sym);
    e.key.repeat=repeat;
    CHECK(SDL_PushEvent(&e)==1);
    e.type=SDL_KEYUP;
    CHECK(SDL_PushEvent(&e)==1);
}
unsigned count(const WindowList& list,WindowDraw::Kind kind) {
    return unsigned(std::count_if(list.begin(),list.end(),[&](auto& d){return d.kind==kind;}));
}
void bounds(const WindowList& list) {
    for(const auto& d:list) {
        CHECK(d.x>=0 && d.y>=0 && d.w>=0 && d.h>=0);
        if(d.kind==WindowDraw::Text) {
            CHECK(d.align<=2 && d.x-d.align*d.w/2>=0 && d.x+(2-d.align)*d.w/2<=320);
            CHECK(d.y-d.h/2>=0 && d.y+d.h/2<=224);
        } else CHECK(d.x+d.w<=320 && d.y+d.h<=224);
    }
}

// A child can hide just a strip of a larger native panel. Check the
// edges, even if no text overlaps. Faint shading is not an opaque cover.
void covered(const WindowList& list,const Cartridge& cart,unsigned id) {
    const auto p=0x13768+8*(id-1);
    const auto v=cart.word(p);
    const int x=4*(v&126),y=8*((v>>7)&31);
    const int w=8*(cart.byte(p+6)+1),h=8*(cart.byte(p+7)+1);
    auto check=[&](int a,int b) {
        CHECK(std::any_of(list.begin(),list.end(),[&](auto& r){
            return (r.kind==WindowDraw::Backing || r.kind==WindowDraw::Panel) &&
                   a>=r.x && a<r.x+r.w && b>=r.y && b<r.y+r.h;
        }));
    };
    for(int i=x;i<x+w;++i) {check(i,y);check(i,y+h-1);}
    for(int j=y;j<y+h;++j) {check(x,j);check(x+w-1,j);}
}

void message_layout() {
    constexpr GameWindows::Box box{56,168,208,48};
    pt::Page page{{U"A\u00a0B passou",U"por aqui…"},19};
    auto layout=[&](unsigned n) {
        WindowList lines;
        GameWindows::dialogue(lines,box,page,n);
        bounds(lines);
        return lines;
    };
    auto full=layout(page.characters);
    CHECK(full.size()==1 && full[0].value=="A B passou por aqui...");
    CHECK(full[0].y==192 && full[0].x+full[0].w/2==160);
    CHECK(full[0].w==window_width(full[0].value,full[0].h));
    CHECK(layout(0).empty() && layout(10)[0].value=="A B passou");
    CHECK(layout(11)[0].value=="A B passou p");
    for(unsigned n=1;n<page.characters;++n) {
        const auto prefix=layout(n);
        CHECK(prefix.size()==1 && full[0].value.starts_with(prefix[0].value));
        CHECK(prefix[0].x==full[0].x && prefix[0].y==full[0].y && prefix[0].h==full[0].h);
    }
    page.breaks={1};
    auto split=layout(page.characters);
    CHECK(split.size()==2 && split[0].value=="A B passou" && split[1].value=="por aqui...");
    CHECK(split[0].y+split[1].y==384 && layout(1)[0].y==split[0].y);
    for(auto& line:split) CHECK(line.x+line.w/2==160);
    page={{U"Uma ponte atravessa o caminho",U"da aldeia."},39};
    split=layout(page.characters);
    CHECK(split.size()==2 && split[0].value!="Uma ponte atravessa o caminho");
    CHECK(split[0].value+" "+split[1].value=="Uma ponte atravessa o caminho da aldeia.");
    page={{U"O tratamento vai custar 60",U"mesetas. Podemos prosseguir?"},54};
    split=layout(page.characters);
    CHECK(split.size()==2 && split.back().value.starts_with("60 mesetas"));
}

void damage_bars(const ConsoleState& start,const GameText& text) {
    auto copy=std::make_unique<ConsoleState>(start);
    auto& s=*copy;
    auto base=0xc000+64*s.word(0xc608);
    auto put=[&](unsigned a,unsigned v){s.ram[a]=v>>8;s.ram[a+1]=v;};
    for(unsigned speed:{1,2,4}) {
        GameWindows windows;
        put(base+4,100);
        auto width=[&](int value,unsigned frames) {
            s.video.frames+=frames;
            put(base+2,value);
            auto& list=windows.compose(s,text);
            bool number=false;
            double found=0;
            for(auto& d:list) {
                if(d.kind==WindowDraw::Text && d.x==155 && d.y==190)
                    number=d.value==std::to_string(value);
                if(d.kind==WindowDraw::Gauge && d.x==85 && d.y==196) found=d.w;
            }
            CHECK(number);
            return found;
        };
        CHECK(width(100,speed)==70 && width(50,speed)==70);
        double prior=70;
        for(int i=1;i<=15;++i) {
            auto w=width(50,speed);
            CHECK(w<prior && w>=35 && width(50,0)==w);
            prior=w;
        }
        CHECK(prior==35);
        CHECK(width(90,speed)==63 && width(60,speed)==63);
        auto mid=width(60,speed);
        CHECK(mid<63 && mid>42 && width(0,speed)==mid);
        for(unsigned i=0;i<15;++i) width(0,speed);
        CHECK(width(0,0)==0 && width(80,speed)==56);
        CHECK(width(20,20)==14);
        put(base+4,50);
        CHECK(width(10,speed)==14);
    }
}

void restored_field(const ConsoleState& s,const GameText& text) {
    auto before=std::make_unique<ConsoleState>(s);
    auto pixels=std::make_unique<std::array<std::uint32_t,320*224>>();
    GameWindows ui;
    const auto& plan=ui.compose(s,text,-1,*pixels);
    CHECK(count(plan,WindowDraw::Shade)==1 && count(plan,WindowDraw::Backing)==0);
    // The native character picker ends at x=96. Its exposed right
    // strip must be scenery, with no opaque cover or leftover frame.
    std::set<std::uint32_t> colors;
    for(int y=72;y<160;++y) for(int x=86;x<96;++x) colors.insert((*pixels)[320*y+x]);
    CHECK(!colors.contains(0) && colors.size()>1);
    CHECK((*pixels)[0]==0 && s==*before);
}

// The cut corners of a conversation show the street behind it. The 3D view
// takes the original window out of the scene in its own way.
void street_corners(const Snapshot& start,const GameText& game) {
    auto entry=std::make_unique<Snapshot>(start);
    auto put=[&](unsigned a,unsigned v){entry->state.ram[a]=v>>8;entry->state.ram[a+1]=v;};
    put(0xde10,8);put(0xcd00,0x1602);put(0xde60,0);put(0xde62,1);
    struct Quiet:Output {
        unsigned n{};
        std::uint8_t frame(const Machine&,unsigned) override {++n;return 0;}
    } wait;
    auto m=std::make_unique<Machine>(game.cartridge(),blank_save(),wait);
    m->pipeline(nullptr,WorkerConfig{.synchronous=true});
    m->restore(*entry);
    FieldReader reader;
    auto field=std::make_unique<FieldPicture>();
    auto shown=std::make_unique<std::array<std::uint32_t,320*224>>(),street=std::make_unique<std::array<std::uint32_t,320*224>>();
    unsigned open{},replaced{};
    GameWindows ui;
    while(wait.n<60) {
        const auto n=wait.n;
        while(wait.n==n) m->step();
        m->synchronize();
        const auto& s=m->state();
        CHECK(reader.read(s,*field));
        flatten(*field,*street,false);
        for(int y=0;y<224;++y) for(int x=0;x<320;++x) (*shown)[320*y+x]=scenery::color(s.video.image[320*y+x]);
        const auto original=std::make_unique<std::array<std::uint32_t,320*224>>(*shown);
        const auto& list=ui.compose(s,game,-1,*shown);
        const auto panel=std::find_if(list.begin(),list.end(),[](auto& d){return d.kind==WindowDraw::Panel;});
        if(panel==list.end() || !s.word(0xde04) || s.word(0xde10)) continue;
        ++open;
        std::set<int> corners;
        for(int j=0;j<panel_cut;++j) for(int i=0;i+j<panel_cut;++i)
            for(int x:{int(panel->x)+i,int(panel->x+panel->w)-1-i})
                for(int y:{int(panel->y)+j,int(panel->y+panel->h)-1-j}) corners.insert(320*y+x);
        for(int i=0;i<320*224;++i) {
            if(corners.contains(i)) {CHECK((*shown)[i]==(*street)[i]);replaced+=(*shown)[i]!=(*original)[i];}
            else CHECK((*shown)[i]==(*original)[i]);
        }
    }
    CHECK(open>10 && replaced>10*open);
}

void town_windows(const Snapshot& start,const GameText& game,unsigned room) {
    auto entry=std::make_unique<Snapshot>(start);
    auto& s=entry->state;
    auto put=[&](unsigned a,unsigned v){s.ram[a]=v>>8;s.ram[a+1]=v;};
    s.ram[0xf600]=16;
    put(0xf760,room);put(0xf762,1);put(0xf764,room==4?30:0);
    put(0xde58,0);put(0xde5a,0);put(0xde70,0);
    put(0xc002,7);put(0xc042,2);put(0xc622,4520);
    struct Visit:Output {
        unsigned n{},last{},ready{};
        bool clinic{};
        std::uint8_t frame(const Machine& m,unsigned) override {
            const auto& s=m.state();
            ++n;
            unsigned id=s.word(0xde54);
            if(!s.word(0xde10) && s.word(0xde56)==2) {
                auto count=s.word(0xde04);
                if(clinic && count && s.byte(0xdf0f+16*(count-1))==7) {++ready;return 0;}
                if(!clinic && id==31 && count==4 && s.byte(0xdf2f)==38) {++ready;return 0;}
            }
            if(n-last<18) return 0;
            if(s.word(0xcd10)) {last=n;return 64;}
            if(!id || s.word(0xde56)!=2 || s.word(0xde10)) return 0;
            last=n;
            return id==53 && s.byte(0xde50)==0?2:64;
        }
    } visit;
    visit.clinic=room==4;
    auto m=std::make_unique<Machine>(game.cartridge(),blank_save(),visit);
    m->pipeline(nullptr,WorkerConfig{.synchronous=true});
    m->restore(*entry);
    while(visit.ready<4 && visit.n<950) m->step();
    m->synchronize();
    CHECK(visit.ready==4);
    GameWindows ui;
    const auto& list=ui.compose(m->state(),game);
    bounds(list);
    if(visit.clinic) {
        CHECK(count(list,WindowDraw::Gauge)==2 && m->state().longword(0xc620)==4460);
        covered(list,game.cartridge(),7);
        covered(list,game.cartridge(),33);
    } else {
        CHECK(count(list,WindowDraw::Highlight)==1);
        covered(list,game.cartridge(),28);
        covered(list,game.cartridge(),31);
    }
}

// Let the normal shop build its stacks and apply the area surcharge.
// The later buyer panel covers the price in the cartridge picture.
void shop_windows(const Snapshot& start,const GameText& game) {
    auto setup=std::make_unique<Snapshot>(start);
    auto& mem=setup->state.ram;
    auto word=[&](unsigned a,unsigned v){mem[a]=v>>8;mem[a+1]=v;};
    mem[0xf600]=16;
    word(0xf760,6);word(0xf762,1);word(0xf764,5);word(0xf766,1);
    word(0xde58,0);word(0xde5a,0);word(0xde70,0);
    word(0xc658,1);word(0xc622,4520);mem[0xc020]=41;
    struct Buyer:Output {
        unsigned n{},pressed{},ready{};
        std::uint8_t frame(const Machine& m,unsigned) override {
            ++n;
            const auto& s=m.state();
            if(s.word(0xcd10)) return n%15==0?64:0;
            if(s.word(0xde56)==2 && !s.word(0xde10)) {
                if(s.word(0xde54)==40 && ++pressed==12) return 64;
                if(s.word(0xde54)==91) ++ready;
            }
            return 0;
        }
    } input;
    auto m=std::make_unique<Machine>(game.cartridge(),blank_save(),input);
    m->pipeline(nullptr,WorkerConfig{.synchronous=true});
    m->restore(*setup);
    while(input.ready<5 && input.n<450) m->step();
    m->synchronize();
    const auto& s=m->state();
    CHECK(input.ready==5 && s.word(0xde54)==91);
    auto key=s.byte(0xde68);
    CHECK(key && key<=125);
    GameWindows ui;
    const auto& list=ui.compose(s,game);
    bounds(list);
    auto has=[&](const std::string& value) {
        return std::any_of(list.begin(),list.end(),[&](auto& d){return d.value==value;});
    };
    CHECK(has("240") && has("4520") && has("17 > 18"));
    CHECK(count(list,WindowDraw::Highlight)==1 && count(list,WindowDraw::Previous)==1);
    CHECK(s.longword(0xc620)==4520 && s.byte(0xc027)==3);
}
}

// Over a 3D battle the plain strips behind the windows go away.
void scene_windows() {
    using D=WindowDraw;
    const unsigned navy=0x03132b;
    const WindowList list{
        {D::Panel,200,40,60,20},{D::Text,205,50,50,8,0,"behind"},  // about to be covered
        {D::Panel,20,60,60,40},{D::Text,24,90,50,8,0,"below"},     // sticks out
        {D::Backing,0,0,320,72,navy},
        {D::Panel,4,4,100,30},{D::Text,8,14,80,8,0,"front"},
        {D::Backing,0,100,40,4,0x304872},                          // part of a drawing
        {D::Dim,0,0,320,72,0x112233}};
    WindowList result;
    auto interface=std::make_unique<std::array<std::uint32_t,320*224>>();
    interface->fill(0xffabcdefu);
    GameWindows::over_scene(list,result,*interface);
    std::string words;
    unsigned panels{},dims{},backings{};
    for(auto& d:result) {
        words+=d.value;
        panels+=d.kind==D::Panel;
        backings+=d.kind==D::Backing;
        if(d.kind!=D::Dim) continue;
        ++dims;
        CHECK((d.x==20 && d.y==60 && d.w==60 && d.h==40) || (d.x==4 && d.y==4 && d.w==100 && d.h==30));
    }
    CHECK(words=="belowfront" && panels==2 && backings==1 && dims==2);
    auto at=[&](int x,int y) {return (*interface)[320*y+x];};
    CHECK(!at(0,0) && !at(319,71) && !at(20,99) && at(19,99) && at(80,99) && at(0,100) && at(319,72));
}

void window_profiles(const std::filesystem::path& root) {
    scene_windows();
    message_layout();
    const auto dir=root/"windows";
    std::filesystem::create_directory(dir);
    for(unsigned i=1;i<=116;++i) CHECK(GameWindows::role(i)!=GameWindows::Role::None);
    CHECK(GameWindows::role(0)==GameWindows::Role::None && GameWindows::role(117)==GameWindows::Role::None);
    // Both new defaults are already assigned. The added keys must be
    // distinct, with the original eleven controls unchanged.
    auto path=dir/"launcher.txt";
    for(int v:{1,2,3,4}) {
        auto file=std::ofstream(path,std::ios::binary);
        file<<"psiimodern-launcher 1\nen\nwindow\n\ncontrols "<<v<<"\n";
        for(bool pad:{false,true}) {
            auto m=Bindings{}.device(pad);
            m[0]=m[WindowsKey];
            m[1]=m[BagsKey];
            file<<(pad?"pad":"keys");
            for(int i=0;i<std::min(11,v+8);++i) file<<" "<<m[i];
            file<<"\n";
        }
        file.close();
        auto old=read_settings(dir);
        CHECK(!old.enhanced);
        for(bool pad:{false,true}) {
            auto& m=old.bindings.device(pad);
            auto defaults=Bindings{}.device(pad);
            CHECK(m[0]==defaults[WindowsKey] && m[1]==defaults[BagsKey]);
            for(int i=2;i<=MapKey;++i) CHECK(m[i]==defaults[i]);
        }
        old.enhanced=true;
        CHECK(write_settings(dir,old) && read_settings(dir)==old);
    }
    for(auto suffix:{""," 25 25"," 25 99999"," 25 29 extra"," 25 29\nkeys 4"}) {
        std::ofstream(path,std::ios::binary)<<"psiimodern-launcher 1\nen\nwindow\n\nenhanced\ncontrols 5\n"
            <<"keys 4 5 6 7 8 9 10 11 12 43 16"<<suffix<<"\npad 9 10 7 8 0 1 2 3 6 4 14 13 12\n";
        auto s=read_settings(dir);
        CHECK(s.enhanced && s.bindings.keyboard==Bindings{}.keyboard && s.bindings.controller[WindowsKey]==13);
    }
    // Profiles from before 3D battles keep all 13 of their own controls,
    // even one that already uses B or the left stick's button.
    for(bool taken:{false,true}) {
        std::ofstream(path,std::ios::binary)<<"psiimodern-launcher 1\nen\nwindow\n\nenhanced\ncontrols 5\n"
            <<(taken?"keys 82 81 80 79 4 22 7 40 58 43 5 25 12\npad 11 12 13 14 2 0 7 6 4 10 9 3 8\n"
                    :"keys 82 81 80 79 4 22 7 40 58 43 10 25 12\npad 11 12 13 14 1 0 2 6 4 10 9 3 8\n");
        auto old=read_settings(dir);
        CHECK(old.enhanced && !old.battle_3d && !old.battle_light);
        CHECK(old.bindings.keyboard[MapKey]==(taken?5:10) && old.bindings.controller[6]==(taken?7:2));
        CHECK(old.bindings.keyboard[ViewKey]==(taken?int(SDL_SCANCODE_Z):int(SDL_SCANCODE_B)));
        CHECK(old.bindings.controller[ViewKey]==(taken?1:7));
        CHECK(write_settings(dir,old) && read_settings(dir)==old);
    }
    // Only what differs from the defaults is stored.
    auto stored=[&] {
        std::ifstream in(path,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in),{});
    };
    for(bool on:{false,true}) for(bool light:{false,true}) for(bool walk:{false,true}) {
        Settings s;
        s.field_3d=walk;
        s.battle_3d=on;
        s.battle_light=light;
        CHECK(write_settings(dir,s) && read_settings(dir)==s);
        CHECK((stored().find("battle-3d\n")!=std::string::npos)==on);
        CHECK((stored().find("battle-light\n")!=std::string::npos)==light);
        CHECK((stored().find("field-3d\n")!=std::string::npos)==walk);
        CHECK(stored().find("controls")==std::string::npos);
    }
    for(bool on:{false,true}) {
        Settings s;
        CHECK(s.adjust);
        s.field_3d=true;
        s.adjust=on;
        s.volume=50;
        CHECK(write_settings(dir,s) && read_settings(dir)==s);
        CHECK((stored().find("adjust off\n")==std::string::npos)==on);
    }
    for(auto size:{PictureSize::Exact,PictureSize::Fit,PictureSize::Television})
        for(auto tube:{Tube::Off,Tube::Monitor,Tube::Television}) for(unsigned volume=0;volume<=100;volume+=10) {
            Settings s;
            s.size=size;
            s.tube=tube;
            s.volume=volume;
            s.gameplay=Options{};
            CHECK(write_settings(dir,s) && read_settings(dir)==s);
            CHECK((stored().find("size ")!=std::string::npos)==(size!=PictureSize::Exact));
            CHECK((stored().find("crt ")!=std::string::npos)==(tube!=Tube::Off));
            CHECK((stored().find("volume ")!=std::string::npos)==(volume!=100));
        }
    for(unsigned volume:{5u,101u,110u}) {
        Settings s;
        s.volume=volume;
        CHECK(!write_settings(dir,s));
    }
    // A damaged value falls back to the defaults, like any other entry.
    for(auto line:{"size wide","crt","volume 55","volume -10","volume 100"}) {
        std::ofstream(path,std::ios::binary)<<"psiimodern-launcher 3\none\nen\nwindow\n\n"<<line<<"\ngameplay 1 normal 1 1\n";
        CHECK(read_settings(dir)==Settings{});
    }
    for(int w:{320,960,1280,1920,2560,3440,3840,900,1001}) for(int h:{224,600,900,1080,1440,2160,1401}) {
        const auto exact=picture_area(w,h,PictureSize::Exact),fit=picture_area(w,h,PictureSize::Fit),tv=picture_area(w,h,PictureSize::Television);
        CHECK(exact.w%320==0 && exact.w/320==exact.h/224 && (exact.w+320>w || exact.h+224>h));
        for(auto& r:{fit,tv}) {
            CHECK(r.w<=w && r.h<=h && (r.w==w || r.h==h) && std::abs(w-2*r.x-r.w)<2 && std::abs(h-2*r.y-r.h)<2);
            const double pixel=r.w/320./(r.h/224.);
            CHECK(std::abs(pixel-(&r==&fit?1:32/35.))<.01 || &r!=&fit);
        }
        CHECK(std::abs(tv.w*224./(tv.h*320.)-32/35.)<.01);
    }
    Menu menu;
    menu.open(Page::Categories);
    menu.press(Key::Down);menu.press(Key::Down);menu.press(Key::Confirm);
    CHECK(menu.page==Page::Interface);
    menu.press(Key::Up);menu.press(Key::Right);
    CHECK(menu.preview_light && !menu.battle_light && !menu.preview_battle);
    menu.press(Key::Up);menu.press(Key::Right);
    CHECK(menu.preview_field && !menu.field_3d && !menu.preview_battle);
    menu.press(Key::Up);menu.press(Key::Left);
    CHECK(menu.preview_battle && !menu.battle_3d && !menu.preview_enhanced);
    CHECK(menu.press(Key::Confirm)==Intent::ApplyVideo);
    menu.applied_page();
    CHECK(menu.battle_3d && menu.field_3d && menu.battle_light && !menu.enhanced);
    menu.open(Page::Rules);
    menu.press(Key::Up);menu.press(Key::Confirm);menu.press(Key::Right);menu.press(Key::Confirm);
    CHECK(menu.page==Page::Rules && menu.press(Key::Confirm)==Intent::ApplyRules);
    menu.applied_page();
    CHECK(menu.battle_3d && menu.field_3d && menu.battle_light); // original rules, same views
    menu={};
    menu.open(Page::Categories);
    menu.press(Key::Down);menu.press(Key::Down);menu.press(Key::Confirm);
    for(int i=0;i<4;++i) menu.press(Key::Up);
    menu.press(Key::Right);
    CHECK(menu.preview_enhanced && !menu.enhanced && !menu.preview_flashes && !menu.preview);
    menu.press(Key::Back);
    CHECK(!menu.preview_enhanced);
    menu.press(Key::Confirm);
    for(int i=0;i<4;++i) menu.press(Key::Up);
    menu.press(Key::Left);
    CHECK(menu.press(Key::Confirm)==Intent::ApplyVideo);
    menu.applied_page();
    CHECK(menu.enhanced && !menu.fullscreen && !menu.reduce_flashes);
    // Picture and sound. Leaving discards, applying keeps the other page.
    menu.press(Key::Up);menu.press(Key::Confirm);
    CHECK(menu.page==Page::Video && menu.preview_volume==100);
    menu.press(Key::Down);menu.press(Key::Left);
    CHECK(menu.preview_size==PictureSize::Television && menu.size==PictureSize::Exact);
    menu.press(Key::Down);menu.press(Key::Right);
    CHECK(menu.preview_tube==Tube::Monitor && menu.video_changes()==2);
    menu.press(Key::Down);menu.press(Key::Right);
    CHECK(menu.preview_volume==100);
    for(int i=0;i<12;++i) menu.press(Key::Left);
    CHECK(menu.preview_volume==0 && menu.video_changes()==3);
    menu.press(Key::Back);
    CHECK(menu.preview_volume==100 && menu.preview_tube==Tube::Off && menu.preview_size==PictureSize::Exact);
    menu.press(Key::Confirm);
    for(int i=0;i<3;++i) menu.press(Key::Down);
    for(int i=0;i<5;++i) menu.press(Key::Left);
    CHECK(menu.press(Key::Confirm)==Intent::ApplyVideo);
    menu.applied_page();
    CHECK(menu.volume==50 && menu.enhanced && menu.tube==Tube::Off);
    menu.press(Key::Down);menu.press(Key::Down);menu.press(Key::Confirm);
    CHECK(menu.page==Page::Controls);
    for(int i=0;i<5;++i) menu.press(Key::Up);
    CHECK(menu.action(menu.row.selected())==WindowsKey);
    menu.press(Key::Confirm);
    menu.capture(SDL_SCANCODE_I);
    CHECK(menu.conflict==BagsKey);
    menu.press(Key::Right);menu.press(Key::Confirm);
    CHECK(menu.edited.keyboard[WindowsKey]==SDL_SCANCODE_I && menu.edited.keyboard[BagsKey]==SDL_SCANCODE_V);
    for(int i=0;i<3;++i) menu.press(Key::Down);
    menu.press(Key::Confirm);
    CHECK(menu.edited==Bindings{});
    std::cout<<"Enhanced controls, drafts, legacy conflicts and window families passed\n";
}

// Start from the actual field/battle replay. Supplying a duplicate item
// makes accidental selection by name distinguishable from selection by row.
void window_path(Machine& source,GameText& text,Display& display,const Settings& previous,
                 const std::filesystem::path& dir,bool battle) {
    auto entry=std::make_unique<Snapshot>();
    source.checkpoint(*entry);
    if(!battle) {
        shop_windows(*entry,text);
        street_corners(*entry,text);
        town_windows(*entry,text,4);
        town_windows(*entry,text,8);
        auto& mem=entry->state.ram;
        mem[0xc027]=12;
        std::fill_n(mem.begin()+0xc02b,9,17);
        mem[0xc02e]=20;
    }
    struct Input:Output {
        unsigned n{};
        bool battle{};
        std::vector<Stereo> samples;
        void sample(Stereo v) override {samples.push_back(v);}
        std::uint8_t frame(const Machine&,unsigned) override {
            ++n;
            if(battle) return n==6?2:n==15?64:n==35?32:0;
            switch(n) {
            case 1: case 24: case 34: case 70: case 86: return 64;
            case 49: case 54: case 59: case 64: case 79: case 94: return 2;
            case 106: case 118: return 32;
            default: return 0;
            }
        }
    };
    const auto work=dir/(battle?"fight-windows":"field-windows");
    std::filesystem::create_directory(work);
    std::vector<std::unique_ptr<Snapshot>> baseline;
    std::vector<Stereo> sound;
    GameWindows windows;
    for(int switches:{0,1,2}) {
        Input input;
        input.battle=battle;
        auto game=std::make_unique<Machine>(text.cartridge(),blank_save(),input);
        game->pipeline(nullptr,WorkerConfig{.synchronous=true});
        game->restore(*entry);
        Settings config=previous;
        config.enhanced=false;
        config.bindings={};
        display.configure(config);
        display.bind(*game);
        Options selected{};
        unsigned stage=0;
        for(unsigned n: battle?std::vector<unsigned>{4,10,25,45}:std::vector<unsigned>{16,22,31,48,68,82,101,114,130}) {
            while(input.n<n) game->step();
            game->synchronize();
            const auto& s=game->state();
            const auto at=game->time();
            const auto& plan=windows.compose(s,text);
            CHECK(!plan.empty());
            bounds(plan);
            if(battle) {
                CHECK(count(plan,WindowDraw::Gauge)==2);
                if(n==4 || n==10) CHECK(s.word(0xde54)==96 && s.byte(0xde50)==unsigned(n==10));
                if(n==4) {
                    damage_bars(s,text);
                    // After the mode changes, battle windows stay on
                    // both video planes for the last part of the fade.
                    auto leaving=std::make_unique<ConsoleState>(s);
                    leaving->ram[0xf600]=12;
                    leaving->video.palette[1]=0x666;
                    const auto& fading=windows.compose(*leaving,text);
                    CHECK(count(fading,WindowDraw::Gauge)==2 && count(fading,WindowDraw::Dim)==2);
                }
            } else {
                CHECK(count(plan,WindowDraw::Highlight)==unsigned(n!=16));
                if(n==16) CHECK(s.word(0xde10)==0x0101 && s.word(0xde56)==1);
                if(n==22) CHECK(s.word(0xde54)==1 && s.word(0xde56)==2);
                if(n==31) {
                    CHECK(s.word(0xde54)==2);
                    restored_field(s,text);
                }
                if(n==68 || n==130) {
                    CHECK(s.word(0xde54)==3 && s.byte(0xde50)==5);
                    // The selected duplicate is the fifth item. The
                    // page command adds one row above the eight items.
                    auto focus=std::find_if(plan.begin(),plan.end(),[](auto& d){return d.kind==WindowDraw::Highlight;});
                    CHECK(focus!=plan.end() && focus->y==20+5*focus->h);
                }
                if(n==101) CHECK(s.word(0xde54)==6 && s.word(0xde84)==4 && s.byte(0xde50)==1);
                if(n==114) CHECK(s.word(0xde54)==5 && s.byte(0xde50)==1);
                CHECK(s.byte(0xc027)==12 && s.byte(0xc02c)==17 && s.byte(0xc02e)==20);
            }
            if(switches) {
                for(int i=0;i<switches;++i) {
                    const bool was=display.enhanced();
                    push(SDLK_v);
                    push(SDLK_v,true);
                    CHECK(!display.poll(selected,game.get()) && display.enhanced()!=was);
                    display.present(s.video,{});
                }
                if(!battle && n==101) {
                    if(!display.enhanced()) {push(SDLK_v);CHECK(!display.poll(selected,game.get()));}
                    CHECK(GameWindows::can_inspect(s));
                    push(SDLK_i);push(SDLK_DOWN);push(SDLK_UP);push(SDLK_ESCAPE);
                    CHECK(!display.poll(selected,game.get()) && display.enhanced());
                    push(SDLK_i);push(SDLK_DOWN);push(SDLK_UP);push(SDLK_v);
                    CHECK(!display.poll(selected,game.get()) && !display.enhanced());
                    CHECK(display.needs_flush());
                    display.flush(work,selected,false);
                }
            }
            CHECK(game->time()==at && selected==Options{});
            auto point=std::make_unique<Snapshot>();
            game->checkpoint(*point);
            if(!switches) baseline.push_back(std::move(point));
            else {
                auto& reference=*baseline.at(stage);
                CHECK(point->state==reference.state && point->cpu==reference.cpu && point->progress==reference.progress);
            }
            ++stage;
        }
        if(!switches) sound=input.samples;
        else CHECK(!sound.empty() && input.samples==sound);
        display.bind(source);
        display.configure(previous);
    }
    std::cout<<(battle?"Battle":"Inventory")<<" windows preserved the complete machine and sound\n";
}

} // namespace psii::app
