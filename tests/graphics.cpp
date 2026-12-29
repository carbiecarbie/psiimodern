// SPDX-License-Identifier: GPL-3.0-or-later
// Checks of the real renderers. They need a graphics card, so CTest never
// runs them and never counts them as passed. Build graphics_checks by name.
// The linker sends the SDL calls below here first. The player has no hooks.
#include "app/display.h"
#include "app/playback.h"
#include "app/replay.h"
#include "app/preferences.h"
#include <SDL_opengl.h>
#include <SDL_opengl_glext.h>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace psii;
using namespace psii::app;
#define CHECK(x) do {if(!(x)) throw std::runtime_error(std::string(#x)+" at line "+std::to_string(__LINE__)+": "+SDL_GetError());} while(0)

namespace {
struct Shot {
    int w{},h{};
    std::vector<std::uint32_t> pixels;
    bool operator==(const Shot&) const=default;
    std::uint64_t digest() const {
        std::uint64_t n=0x9e3779b97f4a7c15u^(std::uint64_t(w)<<32|unsigned(h));
        for(auto p:pixels) {n=(n^p)*0xff51afd7ed558ccdu;n^=n>>32;}
        return n;
    }
};
// Faults and observations for the wrapped calls.
bool capture=true;
unsigned presents{};
Shot last;
std::function<void()> on_present,on_wait,before_present;
std::function<const char*(const char* hint,Uint32 flags)> refuse; // "" passes, other text is the error
std::string missing_function;
GLenum reset_code=GL_NO_ERROR;
bool faking{},has_reset_status{},substitute{};
bool no_samples{};                  // a phone without four samples of floating point color
int no_glow{};                      // one that refuses the format of the glow from this width
GLenum last_samples{};
PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC real_samples{};
PFNGLCHECKFRAMEBUFFERSTATUSPROC real_status{};
decltype(&::glTexImage2D) real_image{};
void APIENTRY few_samples(GLenum target,GLsizei count,GLenum format,GLsizei w,GLsizei h) {
    real_samples(target,count,format,w,h);
    last_samples=count && format==GL_RGBA16F;
}
void APIENTRY few_formats(GLenum target,GLint level,GLint inside,GLsizei w,GLsizei h,GLint border,GLenum format,GLenum type,const void* data) {
    real_image(target,level,inside,w,h,border,format,type,data);
    last_samples=inside==GL_R11F_G11F_B10F && w>=no_glow;
}
GLenum APIENTRY refusing_status(GLenum target) {
    return std::exchange(last_samples,0)?GL_FRAMEBUFFER_UNSUPPORTED:real_status(target);
}
std::vector<std::string> notices;
GLenum APIENTRY report_reset() {return reset_code;}
// A driver that keeps to the letter, as AMD's may on Windows. It never tells
// about resets, gives no more than the version named in the request, or 2.1
// always, and draws nothing without an array for the first attribute.
enum class Driver {Real,Silent,Exact,Old};
Driver driver_kind=Driver::Real;
bool named{};                       // the request for the current context named a version
unsigned undrawn{};
decltype(&::glGetIntegerv) real_integer{};
PFNGLGETVERTEXATTRIBIVPROC real_attribute{};
decltype(&::glDrawArrays) real_arrays{};
PFNGLDRAWARRAYSINSTANCEDPROC real_instances{};
void APIENTRY strict_integer(GLenum key,GLint* value) {
    real_integer(key,value);
    if(key==GL_RESET_NOTIFICATION_STRATEGY_ARB) *value=GL_NO_RESET_NOTIFICATION_ARB;
    if(driver_kind==Driver::Old || (driver_kind==Driver::Exact && named)) {
        if(key==GL_MAJOR_VERSION) *value=2;
        if(key==GL_MINOR_VERSION) *value=1;
    }
}
bool first_attribute() {
    GLint on{};
    real_attribute(0,GL_VERTEX_ATTRIB_ARRAY_ENABLED,&on);
    undrawn+=!on;
    return on;
}
void APIENTRY strict_arrays(GLenum mode,GLint first,GLsizei count) {
    if(first_attribute()) real_arrays(mode,first,count);
}
void APIENTRY strict_instances(GLenum mode,GLint first,GLsizei count,GLsizei copies) {
    if(first_attribute()) real_instances(mode,first,count,copies);
}
}

extern "C" {
void __real_SDL_RenderPresent(SDL_Renderer*);
void __wrap_SDL_RenderPresent(SDL_Renderer* r) {
    if(before_present) before_present();
    // Reading after presentation is undefined in SDL. Read just before.
    if(capture) {
        CHECK(!SDL_GetRendererOutputSize(r,&last.w,&last.h));
        last.pixels.resize(std::size_t(last.w)*last.h);
        CHECK(!SDL_RenderReadPixels(r,nullptr,SDL_PIXELFORMAT_ARGB8888,last.pixels.data(),last.w*4));
        // The unused byte differs between drivers and never reaches the eye.
        for(auto& p:last.pixels) p&=0xffffff;
    }
    __real_SDL_RenderPresent(r);
    ++presents;
    if(on_present) on_present();
}
SDL_Renderer* __real_SDL_CreateRenderer(SDL_Window*,int,Uint32);
SDL_Renderer* __wrap_SDL_CreateRenderer(SDL_Window* w,int index,Uint32 flags) {
    const char* hint=SDL_GetHint(SDL_HINT_RENDER_DRIVER);
    int flags_asked{};
    named=!SDL_GL_GetAttribute(SDL_GL_CONTEXT_FLAGS,&flags_asked) && flags_asked;
    if(refuse) if(auto why=refuse(hint?hint:"",flags);*why) {SDL_SetError("%s",why);return nullptr;}
    // SDL may satisfy the request with some other driver.
    if(substitute && hint) SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER,"direct3d11",SDL_HINT_OVERRIDE);
    return __real_SDL_CreateRenderer(w,index,flags);
}
void* __real_SDL_GL_GetProcAddress(const char*);
void* __wrap_SDL_GL_GetProcAddress(const char* name) {
    if(missing_function==name) return nullptr;
    void* found=__real_SDL_GL_GetProcAddress(name);
    // Only the fault checks replace the driver's answer, never its absence.
    if(faking && found && !std::strncmp(name,"glGetGraphicsResetStatus",24)) {
        has_reset_status=true;
        return reinterpret_cast<void*>(report_reset);
    }
    if(no_samples && found && !std::strcmp(name,"glRenderbufferStorageMultisample")) {
        real_samples=reinterpret_cast<decltype(real_samples)>(found);
        return reinterpret_cast<void*>(few_samples);
    }
    if(no_glow && found && !std::strcmp(name,"glTexImage2D")) {
        real_image=reinterpret_cast<decltype(real_image)>(found);
        return reinterpret_cast<void*>(few_formats);
    }
    if((no_samples || no_glow) && found && !std::strcmp(name,"glCheckFramebufferStatus")) {
        real_status=reinterpret_cast<decltype(real_status)>(found);
        return reinterpret_cast<void*>(refusing_status);
    }
    if(driver_kind!=Driver::Real && found) {
        const std::string_view wanted=name;
        auto replace=[&](auto& real,auto fake) {
            real=reinterpret_cast<std::remove_reference_t<decltype(real)>>(found);
            return reinterpret_cast<void*>(fake);
        };
        real_attribute=reinterpret_cast<PFNGLGETVERTEXATTRIBIVPROC>(__real_SDL_GL_GetProcAddress("glGetVertexAttribiv"));
        if(wanted=="glGetIntegerv") return replace(real_integer,strict_integer);
        if(wanted=="glDrawArrays") return replace(real_arrays,strict_arrays);
        if(wanted=="glDrawArraysInstanced") return replace(real_instances,strict_instances);
    }
    return found;
}
int __real_SDL_WaitEventTimeout(SDL_Event*,int);
int __wrap_SDL_WaitEventTimeout(SDL_Event* e,int ms) {
    const int found=__real_SDL_WaitEventTimeout(e,ms);
    if(on_wait) on_wait();
    return found;
}
int __wrap_SDL_ShowSimpleMessageBox(Uint32,const char*,const char* text,SDL_Window*) {
    notices.push_back(text);
    return 0;
}
}

namespace psii {
// Also compiles against a player without a second renderer, to record the
// pictures that this one has to match.
struct DeliveryProof {
    template<class D> static constexpr bool switches=requires(D& d) {d.rebuild(true);};
    static void prepare(Display& d,GameText* text,int n) {
        SDL_SetWindowSize(d.window,n*320,n*224);
        SDL_PumpEvents();
        if(!d.artwork) d.artwork=std::make_unique<Artwork>(d.renderer);
        d.text=text;
        d.speed=d.settings.speed;
    }
    // The renderer that really drew the last picture, after any recovery.
    template<class D> static void drew(D& d,std::string_view name,std::uint64_t passes,std::string_view usual) {
        CHECK(!d.quit && d.renderer);
        if constexpr(switches<D>) {
            CHECK(d.backend==(name=="standard"?decltype(d.backend)::Standard:decltype(d.backend)::Shaders));
            CHECK(d.shaded_frames==passes && !d.recoveries);
        }
        CHECK(driver(d)==(name=="standard"?usual:"opengl"));
    }
    static std::string driver(Display& d) {
        SDL_RendererInfo info{};
        CHECK(!SDL_GetRendererInfo(d.renderer,&info));
        return info.name;
    }
    template<class D> static void kind(D& d,std::string_view name) {
        if constexpr(switches<D>) {
            if(name!="standard" && d.backend!=decltype(d.backend)::Shaders) CHECK(d.rebuild(true));
            if(name=="standard" && d.backend!=decltype(d.backend)::Standard) CHECK(d.rebuild(false));
            d.resume(); // flush() does this before the next picture
            d.shaded=name=="shader";
        } else CHECK(name=="standard");
    }
    template<class D> static std::uint64_t shaded(D& d) {
        if constexpr(switches<D>) return d.shaded_frames;
        return 0;
    }
    // The badge and the notice normally follow the host clock.
    static void overlays(Display& d,unsigned frame) {
        const auto later=Display::Clock::now()+std::chrono::hours(1);
        constexpr unsigned speeds[]{1,2,4};
        d.test=false;
        d.show_speed=false;
        d.speed=speeds[frame/7%3];
        d.visible_until=frame%3?Display::Clock::time_point{}:later;
        d.window_notice=frame%5?Display::Clock::time_point{}:later;
        d.language=frame/50%2?Language::English:Language::Portuguese;
    }
    static void picture(Display& d,const Video& v) {d.upload(v);}
    // Where letters and shading are drawn over the game's own pixels.
    static std::vector<SDL_Rect> soft(Display& d,const ConsoleState& s,bool notice) {
        std::vector<SDL_Rect> out;
        int w{},h{};
        CHECK(!SDL_GetRendererOutputSize(d.renderer,&w,&h));
        const int n=std::max(1,std::min(w/320,h/224)),left=(w-320*n)/2,top=(h-224*n)/2;
        auto add=[&](double x,double y,double dx,double dy) {
            out.push_back({left+int((x-1)*n),top+int((y-1)*n),int((dx+2)*n),int((dy+2)*n)});
        };
        if(notice) add(4,4,101,18);
        if(d.settings.enhanced && d.text && s.video.display() && s.video.wide())
            for(auto& p:d.windows.compose(s,*d.text,-1,d.pixels)) switch(p.kind) {
                case WindowDraw::Panel: case WindowDraw::Shade: case WindowDraw::Dim:
                case WindowDraw::Highlight: case WindowDraw::Previous: add(p.x,p.y,p.w,p.h);break;
                default: break;
            }
        return out;
    }
    static bool panes(Display& d,const ConsoleState& s) {
        return d.settings.enhanced && d.text && !d.windows.compose(s,*d.text,-1,d.pixels).empty();
    }
    static void menu(Display& d,const Menu& m) {
        d.artwork->draw(d.renderer,m,m.paused?d.texture:nullptr);
        SDL_RenderPresent(d.renderer);
    }
    static void map(Display& d,const Menu& m,const Atlas& a,const ConsoleState& s) {
        d.artwork->map(d.renderer,m,a,s);
        SDL_RenderPresent(d.renderer);
    }
#ifndef PSII_GRAPHICS_BASE
    static void live(char**);
    static void faults(char**);
    static void desktop(char**);
    static void scenes(char**,bool field);
    static void looks(char**);
#endif
};
}
using Proof=DeliveryProof;

namespace {
// Picture size and tube for any mode, for example "fit monitor".
void dress([[maybe_unused]] Settings& s) {
#ifndef PSII_GRAPHICS_BASE
    const char* text=std::getenv("PSII_GRAPHICS_PICTURE");
    if(!text) return;
    std::istringstream words(text);
    for(std::string w;words>>w;) {
        if(w=="fit") s.size=PictureSize::Fit;
        else if(w=="tv") s.size=PictureSize::Television;
        else if(w=="monitor") s.tube=Tube::Monitor;
        else if(w=="television") s.tube=Tube::Television;
        else if(w=="quiet") s.volume=30;
        else CHECK(w=="exact");
    }
#endif
}
struct Player : Output {
    Replay tape;
    std::function<void(const Machine&,unsigned)> each;
    unsigned frames{};
    std::uint8_t frame(const Machine& m,unsigned) override {
        ++frames;
        if(each) each(m,frames);
        return tape.at(frames);
    }
    Options settings(Options) override {return tape.options_at(frames);}
};
struct Game {
    GameText text;
    Player player;
    std::unique_ptr<Machine> machine;
    Game(const char* rom,const char* tape,const char* save,const char* pack):text(Cartridge::load(rom)) {
        const auto edition=std::string_view(pack)=="-"?Edition::Original:Edition::NewPortuguese;
        const auto image=std::string_view(save)=="-"?blank_save():Replay::initial(save);
        player.tape=Replay::load(tape,image,text.cartridge().id());
        // A long campaign needs only its beginning.
        if(auto n=std::getenv("PSII_GRAPHICS_FRAMES")) player.tape.limit=std::min<unsigned>(player.tape.limit,std::stoi(n));
        if(edition!=Edition::Original) text.prepare(edition,pack);
        text.start(edition);
        start(player,image);
    }
    void start(Output& output,const Image& image) {
        machine=std::make_unique<Machine>(text.cartridge(),image,output);
        machine->options(player.tape.options_at(0));
        machine->buttons(player.tape.at(0));
    }
    void step() {
        if(text.translation()) text.before(*machine);
        machine->step();
    }
    void to(unsigned frame) {while(player.frames<frame) step();}
};

using Draw=std::function<void()>;
// The Display settings shrink the picture into a preview.
std::vector<SDL_Rect> preview(const Menu& m) {
    const double scale=std::min(last.w/796.,last.h/448.);
    if(!m.video() || !m.paused || scale*16*.6<9) return {};
    const double left=(last.w-796*scale)/2,top=(last.h-448*scale)/2;
    return {{int(left+258*scale),int(top+232*scale),int(106*scale)+2,int(74*scale)+2}};
}
void screens(Display& d,const std::function<void(const Draw&,const std::vector<SDL_Rect>&)>& keep) {
    for(auto language:{Language::Portuguese,Language::English}) for(bool paused:{false,true}) {
        for(auto page:{Page::Setup,Page::Rejected,Page::Start,Page::Categories,Page::Rules,
                       Page::Video,Page::Interface,Page::Text,Page::Controls,Page::Restore}) {
            Menu m;
            m.language=language;
            m.paused=paused;
            m.enhanced=paused;
            m.open(page);
            m.advance(1);
            for(int i=0;i<4;++i) {
                const auto draw=[&]{Proof::menu(d,m);};
                draw();
                keep(draw,preview(m));
                m.press(i==1?Key::Right:Key::Down);
                m.advance(1);
            }
        }
    }
    auto state=std::make_unique<ConsoleState>();
    Discoveries trip;
    for(unsigned i=0;i<20;++i) trip.trail.push_back({{37,8+i,10},i?Arrival::Walk:Arrival::Entry});
    for(unsigned i=1;i<8;++i) trip.trail.push_back({{37,27,10+i},Arrival::Walk});
    trip.marks={{37,15,10}};trip.hazards={{37,23,10}};trip.chests={{{37,18,9},2}};
    Atlas view(trip,{37,27,17},*state);
    FloorPlan room{40,30,Bytes(300)};
    for(unsigned x=0;x<20;++x) room.blocks[3*20+x]=1;
    room.contact[1]=15;
    view.survey(37,room);
    Menu m;
    for(auto mode:{Atlas::Overview,Atlas::History,Atlas::Return}) for(unsigned zoom:{1,2,4}) {
        view.mode=mode;
        view.zoom=zoom;
        view.cursor={37,18,13};
        const auto draw=[&]{Proof::map(d,m,view,*state);};
        draw();
        keep(draw,{});
    }
}

// Largest change of any color channel, and how many pixels changed.
std::pair<int,unsigned> distance(const Shot& a,const Shot& b,
                                 const std::function<void(int x,int y,int step)>& each={}) {
    CHECK(a.w==b.w && a.h==b.h);
    int most{};
    unsigned count{};
    for(std::size_t i=0;i<a.pixels.size();++i) if(a.pixels[i]!=b.pixels[i]) {
        ++count;
        int step{};
        for(int bit:{0,8,16})
            step=std::max(step,std::abs(int(a.pixels[i]>>bit&255)-int(b.pixels[i]>>bit&255)));
        most=std::max(most,step);
        if(each) each(i%a.w,i/a.w,step);
    }
    return {most,count};
}

// One line per finished picture, comparable between builds and renderers.
// "both" draws the listed pictures again after a change of renderer.
void record(char** a) {
    Game game(a[0],a[1],a[2],a[3]);
    const std::string kind=a[4],out=a[6];
    const int size=std::stoi(a[5]);
    CHECK(!std::filesystem::exists(out));
    std::ofstream list(out,std::ios::binary);
    Display d(true);
    Settings settings;
    settings.enhanced=true;
    if(game.text.translation()) settings.edition=Edition::NewPortuguese;
    dress(settings);
    d.configure(settings);
    Proof::prepare(d,&game.text,size);
    d.bind(*game.machine);
    const bool both=kind=="both";
    Proof::kind(d,both?"standard":kind);
    std::set<unsigned> windows;
    unsigned panels{},drawn{};
    std::set<unsigned> wanted;
    if(auto text=std::getenv("PSII_GRAPHICS_SHOTS")) {
        std::istringstream numbers(text);
        for(unsigned n;numbers>>n;) wanted.insert(n);
    }
    auto keep=[&] {
        list<<std::hex<<last.digest()<<std::dec<<' '<<last.w<<'x'<<last.h<<'\n';
        if(!wanted.contains(++drawn) || both) return;
        auto* s=SDL_CreateRGBSurfaceWithFormatFrom(last.pixels.data(),last.w,last.h,32,last.w*4,SDL_PIXELFORMAT_ARGB8888);
        CHECK(s && !SDL_SaveBMP(s,(out+"-"+std::to_string(drawn)+".bmp").c_str()));
        SDL_FreeSurface(s);
    };
    unsigned compared{},rounded{},shifted{};
    std::uint64_t passes{};
    // Card rounding may move smoothed letters and shading by two levels in
    // 255. In a menu, the shrunken preview may break nearest-pixel ties on a
    // few rows, and a bar's edge that falls between pixels may take the row
    // beside it. The game's own pixels may not change at all.
    const auto usual_driver=Proof::driver(d);
    auto again=[&](const std::function<void()>& draw,bool game_picture,const std::vector<SDL_Rect>& areas) {
        if(!both) return;
        auto inside=[&](int x,int y) {
            const SDL_Point p{x,y};
            return std::any_of(areas.begin(),areas.end(),[&](auto& r){return SDL_PointInRect(&p,&r);});
        };
        const auto usual=last;
        Proof::kind(d,"shader");
        draw();
        passes+=game_picture;
        Proof::drew(d,"shader",passes,usual_driver);
        std::set<int> edges,ties;
        const auto [most,count]=distance(usual,last,[&](int x,int y,int step) {
            const bool within=inside(x,y);
            if(game_picture && (step>2 || !within))
                throw std::runtime_error("Picture "+std::to_string(drawn)+" differs by "+
                    std::to_string(step)+" at "+std::to_string(x)+","+std::to_string(y));
            if(step>2) (within?ties:edges).insert(y);
        });
        CHECK(edges.size()<=2 && ties.size()<=4);
        ++compared;
        if(most>2) {
            ++shifted;
            std::cout<<"  picture "<<drawn<<": "<<count<<" pixels by up to "<<most<<'\n';
        } else rounded+=count!=0;
        Proof::kind(d,"standard");
        draw();
        Proof::drew(d,"standard",passes,usual_driver);
        CHECK(last==usual);
    };
    game.player.each=[&](const Machine& m,unsigned frame) {
        Proof::overlays(d,frame);
        Proof::picture(d,m.state().video);
        passes+=kind=="shader";
        Proof::drew(d,both?"standard":kind,passes,usual_driver);
        if(wanted.contains(frame)) again([&]{Proof::picture(d,m.state().video);},true,Proof::soft(d,m.state(),frame%5==0));
        if(Proof::panes(d,m.state())) {++panels;windows.insert(m.state().word(0xde54));}
        keep();
    };
    game.to(game.player.tape.limit);
    screens(d,[&](const Draw& draw,const std::vector<SDL_Rect>& areas) {
        keep();
        again(draw,false,areas);
        Proof::drew(d,both?"standard":kind,passes,usual_driver);
    });
    list.close();
    CHECK(list && last.w==size*320 && last.h==size*224);
    std::cout<<kind<<" on "<<Proof::driver(d)<<": "<<drawn<<" pictures, "<<panels<<" with panels, "
             <<windows.size()<<" window kinds:";
    for(auto n:windows) std::cout<<' '<<n;
    std::cout<<", "<<Proof::shaded(d)<<" through the shader pass\n";
    if(both) std::cout<<compared<<" pictures drawn by both renderers: "<<rounded<<" only round smoothed colors, "
                      <<shifted<<" menu pages have a shifted row\n";
}

}


#ifndef PSII_GRAPHICS_BASE
// Play against a real audio device, silenced after the queue. Change
// renderer at set moments and require every sample and picture.
void DeliveryProof::live(char** a) {
    Game game(a[0],a[1],a[2],a[3]);
    const unsigned rate=std::stoi(a[4]),limit=std::min(game.player.tape.limit,1600u*rate);
    capture=false;
    Display d(true);
    Settings settings;
    settings.enhanced=true;
    settings.speed=rate;
    d.configure(settings);
    prepare(d,&game.text,3);
    d.bind(*game.machine);
    Playback sound;
    struct Tee : Output {
        Game& game;Playback& sound;Display& d;unsigned limit,rate;
        std::vector<Stereo> pending;
        std::uint64_t samples{};
        std::vector<double> cost[2];
        std::vector<std::pair<unsigned,double>> slow;
        Tee(Game& g,Playback& p,Display& v,unsigned l,unsigned r):game(g),sound(p),d(v),limit(l),rate(r) {}
        void sample(Stereo s) override {if(!sound.active()) pending.push_back(s);}
        void discard() override {pending.clear();}
        Options settings(Options) override {return game.player.tape.options_at(game.player.frames);}
        std::uint8_t frame(const Machine& m,unsigned) override {
            const auto n=++game.player.frames;
            sound.frame(m.time(),pending);
            if(n==limit) sound.drain(pending);
            samples+=pending.size();
            const auto shown=d.presented,through=d.shaded_frames;
            const auto paced=d.paced;
            const auto start=Display::Clock::now();
            d.present(m.state().video,pending,sound.rate());
            const std::chrono::duration<double,std::milli> took=Display::Clock::now()-start-(d.paced-paced);
            if(d.presented!=shown) cost[d.shaded_frames!=through].push_back(took.count());
            if(took.count()>8) slow.emplace_back(n,took.count());
            pending.clear();
            sound.select(m.time(),rate);
            return game.player.tape.at(n);
        }
    } tee(game,sound,d,limit,rate);
    auto image=std::string_view(a[2])=="-"?blank_save():Replay::initial(a[2]);
    game.start(tee,image);
    d.bind(*game.machine);
    sound.select(0,rate);
    game.machine->pipeline(nullptr,d.sound_config());
    const auto start=Display::Clock::now();
    unsigned step{};
    std::uint64_t expected{};
    auto change=[&](const char* what,auto action) {
        const auto t=Display::Clock::now();
        action();
        const std::chrono::duration<double,std::milli> took=Display::Clock::now()-t;
        std::cout<<"  frame "<<game.player.frames<<": "<<what<<' '<<took.count()<<" ms\n";
        CHECK(d.held);
        d.resume();
    };
    while(game.player.frames<limit) {
        if(sound.requested!=1 || sound.active()) sound.before(*game.machine,tee.pending);
        game.step();
        const auto n=game.player.frames;
        if(step<7 && n>=(step+1)*limit/9) {
            const auto before=d.shaded_frames;
            switch(step++) {
                case 0: change("to OpenGL",[&]{CHECK(d.rebuild(true));});d.shaded=true;break;
                case 1: CHECK(before);d.shaded=false;expected=before;break;
                case 2: CHECK(before==expected);d.shaded=true;break;
                case 3: change("back",[&]{CHECK(d.rebuild(false));});break;
                case 4: change("to OpenGL",[&]{CHECK(d.rebuild(true));});break;
                case 5: change("lost context",[&]{SDL_SetError("test");CHECK(d.recover());});
                        CHECK(d.backend==Backend::Standard);break;
                case 6: change("to OpenGL",[&]{CHECK(d.rebuild(true));});break;
            }
        }
    }
    auto final=std::make_unique<Snapshot>();
    game.machine->checkpoint(*final);
    const auto seconds=std::chrono::duration<double>(Display::Clock::now()-start).count();
    CHECK(step==7 && d.holds==5);
    for(auto [n,ms]:tee.slow) std::cout<<"  slow picture "<<n<<": "<<ms<<" ms\n";
    // SDL's dummy device keeps poor time. Judge the pace on a real one only.
    if(std::string_view(SDL_GetCurrentAudioDriver())!="dummy") d.finish(game.player.frames,tee.samples,seconds,rate>1);
    d.end_play();
    for(int i=0;i<500 && d.consumed.load()!=d.written.load();++i) SDL_Delay(1);
    CHECK(d.consumed.load()==tee.samples && !d.underruns.load());
    CHECK(tee.samples==sound.expected_samples() || rate==1);
    std::cout<<tee.samples<<" samples, no gap, queue minimum "<<d.low_water<<'\n';
    for(int i=0;i<2;++i) {
        auto& c=tee.cost[i];
        CHECK(c.size()>50);
        std::sort(c.begin(),c.end());
        std::cout<<(i?"Shader pass ":"SDL copy ")<<c.size()<<" frames, p50 "<<c[c.size()/2]<<" p99 "
                 <<c[c.size()*99/100]<<" max "<<c.back()<<" ms on the player's thread\n";
    }
    // A change may show one skipped picture again outside present().
    CHECK(d.shaded_frames>=tee.cost[1].size() && d.shaded_frames<=tee.cost[1].size()+5);
}

namespace {
void push(Uint32 type) {
    SDL_Event e{};
    e.type=type;
    CHECK(SDL_PushEvent(&e)==1);
}
void push_key(SDL_Keycode sym) {
    SDL_Event e{};
    e.type=SDL_KEYDOWN;
    e.key.keysym.sym=sym;
    e.key.keysym.scancode=SDL_GetScancodeFromKey(sym);
    CHECK(SDL_PushEvent(&e)==1);
    e.type=SDL_KEYUP;
    CHECK(SDL_PushEvent(&e)==1);
}
}

void DeliveryProof::faults(char** a) {
    Game game(a[0],a[1],a[2],a[3]);
    const std::filesystem::path dir=a[4];
    CHECK(std::filesystem::create_directory(dir));
    faking=true;
    CHECK(!SDL_setenv("SDL_AUDIODRIVER","dummy",1));
    Display d(true);
    Settings settings;
    settings.enhanced=true;
    d.configure(settings);
    prepare(d,&game.text,3);
    game.to(game.player.tape.limit*2/3);
    game.machine->synchronize();
    const auto& state=game.machine->state();
    MapStore maps;
    maps.open(dir,blank_save(),false);
    d.bind(*game.machine,&maps);
    maps.enable(true);
    CHECK(maps.active());
    d.test=false;
    d.playing=true;
    d.show_speed=false;
    auto show=[&] {d.upload(state.video);return last;};
    Options options;
    auto pump=[&] {(void)d.poll(options,nullptr);};
    // Lost contents: only the recovery may bring the picture back.
    const std::vector<std::uint32_t> noise(320*224,0xff123456);
    auto spoil=[&] {CHECK(!SDL_UpdateTexture(d.texture,nullptr,noise.data(),320*4));};
    auto texture=[&] {
        std::vector<std::uint32_t> seen(320*224);
        const SDL_Rect all{0,0,320,224};
        CHECK(!SDL_RenderCopy(d.renderer,d.texture,nullptr,&all));
        CHECK(!SDL_RenderReadPixels(d.renderer,&all,SDL_PIXELFORMAT_ARGB8888,seen.data(),320*4));
        return std::equal(seen.begin(),seen.end(),d.pixels.begin(),
                          [](auto x,auto y) {return !((x^y)&0xffffff);});
    };
    unsigned done{};
    auto pass=[&](const char* name) {
        refuse={};missing_function.clear();reset_code=GL_NO_ERROR;substitute=false;on_present={};
        driver_kind=Driver::Real;undrawn=0;
        notices.clear();
        d.resume();
        d.quit=false;
        d.recoveries=0;
        d.shaded=false;
        if(!d.renderer || d.backend!=decltype(d.backend)::Standard) CHECK(d.rebuild(false));
        d.resume();
        // Rebuilding from nothing has no panels to keep.
        if(!d.artwork) d.artwork=std::make_unique<Artwork>(d.renderer);
        ++done;
        std::cout<<"  "<<name<<'\n';
    };
    CHECK(d.backend==Backend::Standard);
    const auto usual=driver(d);
    CHECK(usual!="opengl" && usual!="software");
    const auto expected=show();
    // OpenGL may round smoothed letters by one level. The usual renderer may not.
    auto right=[&] {
        show();
        return d.backend==Backend::Shaders?distance(last,expected).first<=1:last==expected;
    };
    CHECK(std::set<std::uint32_t>(expected.pixels.begin(),expected.pixels.end()).size()>8);

    for(bool gl:{false,true}) {
        if(gl) {CHECK(d.rebuild(true));d.shaded=true;CHECK(has_reset_status);d.resume();}
        const auto kind=d.backend;
        spoil();
        CHECK(!texture());
        push(SDL_RENDER_TARGETS_RESET);pump();
        CHECK(texture() && d.backend==kind && !d.held && right());
        push(SDL_RENDER_DEVICE_RESET);pump();
        CHECK(d.backend==Backend::Standard && driver(d)==usual && d.held && right());
        pass(gl?"reset events with OpenGL":"reset events with the usual renderer");
    }
    CHECK(d.rebuild(true));d.shaded=true;d.resume();
    CHECK(right());
    reset_code=GL_GUILTY_CONTEXT_RESET;
    CHECK(right() && d.backend==Backend::Standard && d.held);
    pass("context lost before the pass");
    CHECK(d.rebuild(true));d.resume();
    on_present=[&] {reset_code=GL_UNKNOWN_CONTEXT_RESET;on_present={};};
    show(); // ends with the plain picture that settles the new renderer
    CHECK(d.backend==Backend::Standard && d.held);
    CHECK(right());
    pass("context lost while presenting, pass off");
    for(auto name:{"glCreateShader","glBlitFramebuffer","glTexSubImage2D"}) {
        missing_function=name;
        CHECK(!d.rebuild(true) && d.backend==Backend::Standard && right());
    }
    pass("missing OpenGL function");
    {
        // A saved tube stays saved. Only what was just turned on goes back.
        missing_function="glCreateShader";
        notices.clear();
        Menu m;
        m.tube=Tube::Monitor;
        m.field_3d=true;
        m.open(Page::Categories);
        d.prepare_video(m);
        CHECK(m.preview_tube==Tube::Monitor && m.preview_field && notices.empty());
        m.preview_tube=Tube::Television;
        m.preview_battle=true;
        d.prepare_video(m);
        CHECK(m.preview_tube==Tube::Monitor && m.preview_field && !m.preview_battle && notices.size()==1 && right());
        pass("CRT chosen without OpenGL 3.3");
        auto dressed=settings;
        dressed.tube=Tube::Television;
        d.configure(dressed);
        d.resume();
        CHECK(d.backend==Backend::Shaders && show()!=expected);
        reset_code=GL_GUILTY_CONTEXT_RESET;
        CHECK(show()==expected && d.backend==Backend::Standard && d.held && d.settings.tube==Tube::Television);
        d.configure(settings);
        pass("context lost with the CRT on");
    }
    {
        auto tube=[&] {
            auto dressed=settings;
            dressed.tube=Tube::Television;
            d.configure(dressed);
            d.resume();
            CHECK(d.backend==Backend::Shaders);
            const auto seen=show();
            d.configure(settings);
            return seen;
        };
        const auto glass=tube();
        CHECK(glass!=expected);
        pass("CRT with this driver");
        for(auto kind:{Driver::Silent,Driver::Exact}) for(bool refused:{false,true}) {
            driver_kind=kind;
            if(refused) refuse=[](const char*,Uint32) {return named?"refused":"";};
            CHECK(d.choose_3d() && notices.empty() && d.backend==Backend::Shaders);
            CHECK(named==(kind==Driver::Silent && !refused));
            d.resume();
            d.shaded=true;
            const auto before=d.shaded_frames;
            CHECK(right() && d.shaded_frames==before+1);
            // An answer this driver never promised means nothing.
            reset_code=GL_GUILTY_CONTEXT_RESET;
            CHECK(right() && d.backend==Backend::Shaders);
            CHECK(tube()==glass && !undrawn);
            pass(kind==Driver::Silent?refused?"driver that refuses reset reports":"driver without reset reports":
                 refused?"exact driver that refuses reset reports":"driver that gives the exact version");
        }
        driver_kind=Driver::Old;
        CHECK(!d.choose_3d() && d.backend==Backend::Standard && right());
        CHECK(notices.size()==1 && notices[0].find("OpenGL 3.3 is not available. The driver offers 2.1")!=std::string::npos);
        pass("OpenGL 2.1 only");
    }
    refuse=[](const char* hint,Uint32) {return *hint?"refused":"";};
    CHECK(!d.rebuild(true) && d.backend==Backend::Standard && right());
    pass("no OpenGL renderer");
    substitute=true;
    CHECK(!d.rebuild(true) && d.backend==Backend::Standard && driver(d)==usual && right());
    pass("another driver in place of OpenGL");
    refuse=[](const char*,Uint32 flags) {return flags&SDL_RENDERER_SOFTWARE?"":"refused";};
    CHECK(!d.rebuild(true) && d.backend==Backend::Software && driver(d)=="software");
    CHECK(show().w==expected.w && last.h==expected.h && !d.quit);
    const auto plain=last;
    pass("only software left");
    for(int i=0;i<3;++i) {
        CHECK(d.backend==Backend::Standard);
        push(SDL_RENDER_DEVICE_RESET);pump();
        d.resume();
        show();
    }
    CHECK(d.backend==Backend::Software && last==plain && !d.quit);
    pass("three failures in a row");
    // The usual renderer starts but never draws, and software is refused.
    refuse=[](const char*,Uint32 flags) {return flags&SDL_RENDERER_SOFTWARE?"refused":"";};
    for(int i=0;i<3;++i) {push(SDL_RENDER_DEVICE_RESET);pump();}
    CHECK(d.quit && !d.renderer && !d.artwork && notices.size()==1 && d.held);
    show();
    pass("three failures without software");
    CHECK(!SDL_setenv("SDL_RENDER_DRIVER","direct3d11",1));
    d.teardown();
    CHECK(d.replace(Backend::Software,true) && driver(d)=="software");
    CHECK(!SDL_setenv("SDL_RENDER_DRIVER","",1));
    pass("software in spite of an environment choice");
    for(int i=0;i<5;++i) {
        push(SDL_RENDER_DEVICE_RESET);pump();
        CHECK(d.backend==Backend::Standard);
        d.resume();
        d.presented+=700;
    }
    pass("failures far apart");

    // Every host screen has its own event loop.
    struct Screen {const char* name;std::function<void()> open;bool still;SDL_Keycode leave;};
    const Screen loops[]{
        {"pause",[&]{d.pause(options);},false,SDLK_ESCAPE},
        {"bags",[&]{d.open_bags(*game.machine);},true,SDLK_ESCAPE},
        {"map",[&]{d.open_map(*game.machine);},true,SDLK_ESCAPE},
        {"launcher",[&]{(void)d.launch(dir);},false,SDLK_ESCAPE}};
    // Resizing loses the device after an event, not while presenting.
    enum Fault {Contents,Device,Context,Everything,Resizing};
    for(auto& screen:loops) for(auto fault:{Contents,Device,Context,Everything,Resizing}) {
        if(fault==Resizing && !screen.still) continue; // those drain every event first
        if(fault!=Everything) {CHECK(d.rebuild(true));d.resume();}
        show();
        d.focused=true;
        const auto start=presents;
        Shot before;
        unsigned after{};
        on_present=[&] {
            const auto n=presents-start;
            CHECK(n<400);
            if(n==5) {
                before=last;
                // Something else is already waiting in front.
                push(SDL_USEREVENT);
                if(fault==Contents) {spoil();push(SDL_RENDER_TARGETS_RESET);}
                if(fault==Device) push(SDL_RENDER_DEVICE_RESET);
                if(fault==Resizing) on_wait=[&] {on_wait={};push(SDL_USEREVENT);push(SDL_RENDER_DEVICE_RESET);};
                if(fault==Context) reset_code=GL_INNOCENT_CONTEXT_RESET;
                if(fault==Everything) {refuse=[](const char*,Uint32) {return "refused";};push(SDL_RENDER_DEVICE_RESET);}
            }
            // Nothing may be drawn with the lost device.
            if(fault==Resizing && n==6) CHECK(d.backend!=Backend::Shaders || !d.renderer || driver(d)!="opengl");
            // A new renderer first shows the plain picture that settles it.
            // The screen's very next one must be right.
            if(n>(fault==Contents?5u:6u)) {
                ++after;
                CHECK(d.backend==(fault==Contents?Backend::Shaders:Backend::Standard));
                CHECK(std::set<std::uint32_t>(last.pixels.begin(),last.pixels.end()).size()>8);
                if(screen.still) CHECK(distance(last,before).first<=1);
                d.focused=true;
                if(n==20 || n==60) push_key(screen.leave);
                if(n==100) d.quit=true;
            }
        };
        screen.open();
        on_present={};
        if(fault==Everything) {
            CHECK(d.quit && !d.renderer && notices.size()==1 && presents==start+5);
            d.upload(state.video);
            pump();
            // The ordinary exit still stores the preferences.
            d.settings.fullscreen=false;
            d.settings.reduce_flashes=true;
            d.display_changed=true;
            d.flush(dir,options,false);
            CHECK(read_settings(dir).reduce_flashes);
            std::filesystem::remove(dir/"options.txt");
            std::filesystem::remove(dir/"launcher.txt");
        } else CHECK(after && d.renderer && notices.empty());
        // The launcher reads this fixture's empty profile.
        d.configure(settings);
        const char* names[]{"contents","device","context","everything","device while resizing"};
        pass((std::string(screen.name)+", lost "+names[fault]).c_str());
        CHECK(right());
    }
    // The same failures while a 3D scene is on the screen. The first walk
    // or battle that follows in the recording will do.
    auto scenery=std::make_unique<FieldPicture>();
    for(const bool field:{true,false}) {
        const std::string name=field?"3D exploration":"3D battle";
        auto& wanted=field?d.settings.field_3d:d.settings.battle_3d;
        auto& count=field?d.field_frames:d.staged_frames;
        auto found=[&] {return field?FieldReader{}.read(state,*scenery):BattleReader::recognizes(state);};
        if(field) {
            // Stay close to the start, or the battle may already be over.
            if(!found()) {std::cout<<"  no walk in 3D at frame "<<game.player.frames<<'\n';continue;}
        } else while(!found() && game.player.frames<game.player.tape.limit) game.to(game.player.frames+1);
        std::cout<<"  frame "<<game.player.frames<<" of "<<game.player.tape.limit<<'\n';
        if(!found()) continue;
        // Every failure happens at the same place.
        auto place=std::make_unique<Snapshot>();
        const auto at=game.player.frames;
        game.machine->checkpoint(*place);
        auto play=[&](unsigned n) {
            for(;n;--n) {
                game.to(game.player.frames+1);
                game.machine->synchronize();
                d.present(state.video,{});
            }
        };
        auto original=[&] {
            const bool on=std::exchange(wanted,false);
            auto battle=std::move(d.battle);
            auto walk=std::move(d.field);
            show();
            d.battle=std::move(battle);
            d.field=std::move(walk);
            wanted=on;
            return last;
        };
        auto staged=[&] {
            const auto n=count;
            play(1);
            return d.backend==Backend::Shaders && count==n+1 && !d.held;
        };
        auto flat=[&] {
            const auto n=count;
            play(1);
            const auto seen=last;
            return d.backend==Backend::Standard && count==n && seen==original();
        };
        auto choose=[&](bool works) {
            game.machine->restore(*place);
            game.player.frames=at;
            wanted=d.choose_3d();
            CHECK(wanted==works && notices.size()==(works?0u:1u) && d.held);
            d.resume();
            play(50);
            CHECK(found() && (works?staged():flat()));
        };
        choose(true);
        spoil();
        push(SDL_RENDER_TARGETS_RESET);pump();
        CHECK(staged() && !d.recoveries);
        // A phone takes the drawing away with the app still open. The same
        // view comes back, however often that happens.
        d.phone=true;
        for(int i=0;i<4;++i) {
            push(SDL_RENDER_DEVICE_RESET);pump();
            CHECK(d.held && wanted && notices.empty());
            d.resume();
            play(50);
            CHECK(staged() && !d.recoveries);
        }
        d.phone=false;
        wanted=false;
        pass((name+", lost contents and a phone that comes back").c_str());
        for(auto lost:{Device,Context,Everything}) {
            choose(true);
            if(lost==Device) {push(SDL_RENDER_DEVICE_RESET);pump();}
            if(lost==Context) {reset_code=GL_GUILTY_CONTEXT_RESET;play(1);}
            if(lost==Everything) on_present=[&] {reset_code=GL_UNKNOWN_CONTEXT_RESET;on_present={};};
            if(lost==Everything) play(1);
            CHECK(d.held && d.backend==Backend::Standard && wanted);
            d.resume();
            play(50);
            CHECK(flat() && flat());
            reset_code=GL_NO_ERROR;
            choose(true);               // the shortcut tries again
            wanted=false;
            const char* names[]{"","device","context before the picture","context after the picture"};
            pass((name+", lost "+names[lost]).c_str());
        }
        // The same stretch from the start with both kinds of driver.
        auto fresh=[&](Driver kind) {
            CHECK(d.rebuild(false));
            d.battle.reset();
            d.field.reset();
            driver_kind=kind;
            choose(true);
            CHECK(named==(kind==Driver::Real) && !undrawn);
            return last;
        };
        const auto usual_scene=fresh(Driver::Real);
        CHECK(fresh(Driver::Real)==usual_scene && usual_scene!=original());
        CHECK(fresh(Driver::Exact)==usual_scene);
        wanted=false;
        pass((name+" with a driver that keeps to the letter").c_str());
        missing_function="glBlitFramebuffer";
        choose(false);
        pass((name+" chosen without OpenGL 3.3").c_str());
        missing_function="glBlitFramebuffer";
        auto stored=settings;
        (field?stored.field_3d:stored.battle_3d)=true;
        d.configure(stored);
        CHECK(wanted && notices.empty() && d.backend==Backend::Standard);
        d.resume();
        play(2);
        CHECK(flat());
        d.configure(settings);
        pass((name+" in the profile without OpenGL 3.3").c_str());
    }
    d.playing=false;
    std::cout<<done<<" failures handled\n";
}


// Play a battle or a walk the way the player does, with sound and shortcuts.
// The game must end in the same state with the same samples in every view.
void DeliveryProof::scenes(char** a,bool field) {
    CHECK(!SDL_setenv("SDL_AUDIODRIVER","dummy",1));
    // Windows slows a program without a window in front. The game has one.
    PROCESS_POWER_THROTTLING_STATE full{PROCESS_POWER_THROTTLING_CURRENT_VERSION,PROCESS_POWER_THROTTLING_EXECUTION_SPEED,0};
    CHECK(SetProcessInformation(GetCurrentProcess(),ProcessPowerThrottling,&full,sizeof full));
    CHECK(SetPriorityClass(GetCurrentProcess(),ABOVE_NORMAL_PRIORITY_CLASS));
    const std::filesystem::path dir=a[6];
    CHECK(std::filesystem::create_directory(dir));
    int w{},h{};
    CHECK(std::sscanf(a[4],"%dx%d",&w,&h)==2);
    const unsigned rate=std::stoi(a[5]);
    std::set<unsigned> wanted;
    if(auto text=std::getenv("PSII_GRAPHICS_SHOTS")) {
        std::istringstream numbers(text);
        for(unsigned n;numbers>>n;) wanted.insert(n);
    }
    struct Result {
        std::uint64_t samples{},sound{};
        Time time{};
        std::unique_ptr<Snapshot> state=std::make_unique<Snapshot>();
    } first;
    enum View {Flat,Staged,Light,Calm,Switched,Slow,Fixed};
    const char* names[]{"original","3D high","3D light","3D reduced flashes","switched","slowed down","slowed down, no adjustment"};
    // Play that starts long before its battle can hurry until it is near.
    unsigned from=0;
    if(auto n=std::getenv("PSII_GRAPHICS_FROM")) from=std::stoi(n);
    const char* only=std::getenv("PSII_GRAPHICS_VIEWS");
    for(auto view:{Flat,Staged,Light,Calm,Switched,Slow,Fixed}) for(bool enhanced:{false,true}) {
        if(only && !std::strchr(only,'0'+view)) continue;
        // A translation changes how long the opening takes. Pick it later,
        // as a player would, or the recorded buttons no longer fit.
        const bool late=from && std::string_view(a[3])!="-";
        Game game(a[0],a[1],a[2],late?"-":a[3]);
        if(late) game.text.prepare(Edition::NewPortuguese,a[3]);
        Display d(true);
        SDL_SetWindowSize(d.window,w,h);
        Settings settings;
        settings.enhanced=enhanced;
        settings.speed=rate;
        settings.gameplay=Options{};
        // GCC 16.2 loses the view here when one statement picks the field.
        const bool deep=view!=Flat && view!=Switched;
        if(field) settings.field_3d=deep;
        else settings.battle_3d=deep;
        settings.battle_light=view==Light;
        settings.reduce_flashes=view==Calm;
        dress(settings);
        d.test=false;
        // The buttons on the glass and the automatic adjustment of a phone.
        // Every picture of 3D then takes far too long for it.
        d.adjusts=view==Slow || view==Fixed;
        settings.adjust=view!=Fixed;
        if(std::getenv("PSII_GRAPHICS_PHONE")) {
            d.phone=d.touching=d.focused=d.screen_read=true;
            d.screen.dpi=400;
            d.screen_at=1u<<30;
        }
        d.configure(settings);
        if(!d.artwork) d.artwork=std::make_unique<Artwork>(d.renderer);
        d.text=&game.text;
        CHECK((settings.battle_3d || settings.field_3d)==deep);
        CHECK((d.backend==Backend::Shaders)==(settings.battle_3d || settings.field_3d || settings.tube!=Tube::Off));
        Playback sound;
        std::vector<double> cost,card;
        std::vector<std::pair<unsigned,double>> slow;
        PFNGLGENQUERIESPROC gen{};PFNGLBEGINQUERYPROC begin{};PFNGLENDQUERYPROC end{};
        PFNGLGETQUERYOBJECTUI64VPROC get{};
        std::vector<GLuint> queries;
        bool open{};
        auto measure=[&] {
            if(!d.shaders || open) return;
            if(!gen) {
                gen=reinterpret_cast<decltype(gen)>(SDL_GL_GetProcAddress("glGenQueries"));
                begin=reinterpret_cast<decltype(begin)>(SDL_GL_GetProcAddress("glBeginQuery"));
                end=reinterpret_cast<decltype(end)>(SDL_GL_GetProcAddress("glEndQuery"));
                get=reinterpret_cast<decltype(get)>(SDL_GL_GetProcAddress("glGetQueryObjectui64v"));
                CHECK(gen && begin && end && get);
            }
            GLuint id{};
            gen(1,&id);
            begin(GL_TIME_ELAPSED,id);
            queries.push_back(id);
            open=true;
        };
        unsigned drawn{},recognized{},toggles{};
        FieldReader field_reader;
        auto scenery=std::make_unique<FieldPicture>();
        struct Tee : Output {
            std::function<std::uint8_t(const Machine&)> each;
            std::vector<Stereo> pending;
            Playback* sound{};
            Options options;
            void sample(Stereo s) override {if(!sound->active()) pending.push_back(s);}
            void discard() override {pending.clear();}
            Options settings(Options) override {return options;}
            std::uint8_t frame(const Machine& m,unsigned) override {return each(m);}
        } tee;
        tee.sound=&sound;
        Result now;
        Options options=game.player.tape.options_at(0);
        const auto limit=game.player.tape.limit;
        tee.each=[&](const Machine& m) {
            const auto n=++game.player.frames;
            if(n<from) {tee.pending.clear();return game.player.tape.at(n);}
            sound.frame(m.time(),tee.pending);
            if(n==limit) sound.drain(tee.pending);
            now.samples+=tee.pending.size();
            for(auto s:tee.pending)
                now.sound=(now.sound^(std::uint64_t(std::uint16_t(s.left))<<16|std::uint16_t(s.right)))*0xff51afd7ed558ccdu+n;
            const bool fighting=field?field_reader.read(m.state(),*scenery):BattleReader::recognizes(m.state());
            recognized+=fighting;
            auto& count=field?d.field_frames:d.staged_frames;
            const auto staged=count;
            const auto shown=d.presented;
            const auto paced=d.paced;
            capture=wanted.contains(n);
            measure();
            const bool late_picture=(view==Slow || view==Fixed) && d.level(field?app::View::Field:app::View::Battle)!=Level::Flat;
            before_present=[&] {if(late_picture) SDL_Delay(30);if(open) {SDL_RenderFlush(d.renderer);end(GL_TIME_ELAPSED);open=false;}};
            const auto start=Display::Clock::now();
            d.present(m.state().video,tee.pending,sound.rate());
            const std::chrono::duration<double,std::milli> took=Display::Clock::now()-start-(d.paced-paced);
            before_present={};
            if(open) {end(GL_TIME_ELAPSED);open=false;}
            const bool scene=count!=staged;
            if(!queries.empty() && !scene && !(view==Flat && fighting)) queries.pop_back();
            drawn+=scene;
            if(scene || (view==Flat && fighting && d.presented!=shown)) cost.push_back(took.count());
            if(took.count()>12) slow.emplace_back(n,took.count());
            if(capture && d.presented!=shown) {
                auto* s=SDL_CreateRGBSurfaceWithFormatFrom(last.pixels.data(),last.w,last.h,32,last.w*4,SDL_PIXELFORMAT_ARGB8888);
                CHECK(s && !SDL_SaveBMP(s,(dir/(std::to_string(int(view))+(enhanced?"e-":"o-")+std::to_string(n)+".bmp")).string().c_str()));
                SDL_FreeSurface(s);
            }
            capture=false;
            // Every 100 frames, some of them in the middle of the blend.
            const unsigned at=n+(n/500)*13;
            if(view==Switched && (at%100==0 || at%700==130)) {
                push_key(SDLK_b);
                ++toggles;
            }
            if(view==Switched && at%900==450) push_key(SDLK_v);
            (void)d.poll(options,&m);
            tee.pending.clear();
            sound.select(m.time(),rate);
            tee.options=game.player.tape.options_at(n);
            tee.options.reduce_flashes=settings.reduce_flashes;
            return game.player.tape.at(n);
        };
        game.start(tee,std::string_view(a[2])=="-"?blank_save():Replay::initial(a[2]));
        d.bind(*game.machine);
        if(!from) sound.select(0,rate);
        game.machine->pipeline(nullptr,d.sound_config());
        while(game.player.frames<limit) {
            if(late && game.player.frames>=from && !game.text.translation()) game.text.switch_field(*game.machine,Edition::NewPortuguese);
            if(game.player.frames>=from && (sound.requested!=1 || sound.active())) sound.before(*game.machine,tee.pending);
            game.step();
            if(d.needs_flush()) d.flush(dir,options,false);
        }
        game.machine->checkpoint(*now.state);
        now.time=game.machine->time();
        d.end_play();
        CHECK(!d.quit && d.recoveries==0 && (view==Flat)==(drawn==0));
        if(view==Slow) {
            // It ended with the original picture, drawn by the same renderer.
            const auto kind=field?app::View::Field:app::View::Battle;
            CHECK(!(field?d.field && d.field->staged:d.battle && d.battle->staged));
            CHECK(d.level(kind)==Level::Flat && d.backend==Backend::Shaders && !d.holds);
            CHECK(field?d.settings.field_3d:d.settings.battle_3d);
            CHECK(d.adjuster.limit(field?app::View::Battle:app::View::Field,rate)==Level::High);
        }
        if(view==Fixed) CHECK(d.level(field?app::View::Field:app::View::Battle)==Level::High);
        if(no_samples || no_glow) CHECK(!d.shaders || !d.shaders->fine() || !drawn || view==Light);
        const bool same=now.samples==first.samples && now.sound==first.sound &&
                        now.state->state.ram==first.state->state.ram && now.state->state.image==first.state->state.image &&
                        now.state->state.video.ram==first.state->state.video.ram && now.time==first.time;
        // Compare this line between runs with other picture settings.
        const auto& after=now.state->state;
        std::cout<<"  result "<<sha256(after.ram).substr(0,16)<<' '<<sha256(after.image).substr(0,16)<<' '
                 <<sha256(after.video.ram).substr(0,16)<<' '<<now.samples<<' '<<std::hex<<now.sound<<std::dec<<' '<<now.time<<'\n';
        if(!first.samples) first=std::move(now);
        else if(view!=Calm) CHECK(same); // the game itself draws that choice
        std::vector<double> gpu;
        for(auto id:queries) {GLuint64 ns{};get(id,GL_QUERY_RESULT,&ns);gpu.push_back(ns/1e6);}
        std::cout<<names[view]<<(enhanced?", Enhanced":"")<<": "<<recognized<<(field?" exploration frames, ":" battle frames, ")<<drawn<<" drawn in 3D, "
                 <<toggles<<" switches, "<<d.holds<<" holds, gaps "<<d.underruns.load()<<", queue minimum "<<d.low_water<<'\n';
        auto report=[](const char* what,std::vector<double>& c) {
            if(c.size()<50) return;
            std::sort(c.begin(),c.end());
            std::cout<<"  "<<what<<" p50 "<<c[c.size()/2]<<" p99 "<<c[c.size()*99/100]<<" max "<<c.back()<<" ms\n";
        };
        report("player's thread",cost);
        report("graphics card",gpu);
        for(auto [n,ms]:slow) std::cout<<"  slow picture "<<n<<": "<<ms<<" ms\n";
        std::cout<<std::flush;
    }
}

// Draw chosen moments in every size and tube, flat and in 3D. The tube may
// neither darken the picture nor flicker when it moves.
void DeliveryProof::looks(char** a) {
    CHECK(!SDL_setenv("SDL_AUDIODRIVER","dummy",1));
    Game game(a[0],a[1],a[2],a[3]);
    const std::filesystem::path dir=a[5];
    CHECK(std::filesystem::create_directory(dir));
    int w{},h{};
    CHECK(std::sscanf(a[4],"%dx%d",&w,&h)==2);
    std::vector<unsigned> frames;
    std::istringstream numbers(std::getenv("PSII_GRAPHICS_SHOTS")?std::getenv("PSII_GRAPHICS_SHOTS"):"1200 3000");
    for(unsigned n;numbers>>n;) frames.push_back(n);
    Display d(true);
    SDL_SetWindowSize(d.window,w,h);
    d.artwork=std::make_unique<Artwork>(d.renderer);
    d.text=&game.text;
    CHECK(d.rebuild(true));
    d.resume();
    d.show_speed=false;
    d.bind(*game.machine);
    auto glGenQueries=reinterpret_cast<PFNGLGENQUERIESPROC>(SDL_GL_GetProcAddress("glGenQueries"));
    auto glBeginQuery=reinterpret_cast<PFNGLBEGINQUERYPROC>(SDL_GL_GetProcAddress("glBeginQuery"));
    auto glEndQuery=reinterpret_cast<PFNGLENDQUERYPROC>(SDL_GL_GetProcAddress("glEndQuery"));
    auto glGetQueryObjectui64v=reinterpret_cast<PFNGLGETQUERYOBJECTUI64VPROC>(SDL_GL_GetProcAddress("glGetQueryObjectui64v"));
    CHECK(glGenQueries && glBeginQuery && glEndQuery && glGetQueryObjectui64v);
    GLuint query{};
    glGenQueries(1,&query);
    std::array<double,256> linear{};
    for(int i=0;i<256;++i) linear[i]=std::pow(i/255.,2.2);
    auto light=[&] {
        std::array<double,3> sum{};
        for(auto p:last.pixels) for(int c=0;c<3;++c) sum[c]+=linear[p>>(16-8*c)&255];
        return sum;
    };
    const char* sizes[]{"exact","fit","tv"};
    const char* tubes[]{"off","monitor","television"};
    double worst=1,dark3d=1;
    for(auto frame:frames) {
        game.to(frame);
        game.machine->synchronize();
        const auto& s=game.machine->state();
        for(bool deep:{false,true}) {
            Settings look;
            look.battle_3d=look.field_3d=deep;
            look.enhanced=std::getenv("PSII_GRAPHICS_ENHANCED")!=nullptr;
            bool shown=!deep;
            for(int size=0;size<3;++size) {
                std::array<double,3> plain{};
                for(int tube=0;tube<3;++tube) {
                    look.size=PictureSize(size);
                    look.tube=Tube(tube);
                    d.configure(look);
                    if(deep) {
                        // Arrive at the full effect, then hold the scene still.
                        const auto before=d.staged_frames+d.field_frames;
                        if(!d.battle) for(int i=0;i<60;++i) d.present(s.video,{});
                        else d.upload(s.video);
                        shown=d.staged_frames+d.field_frames!=before;
                        if(!shown) break;
                    } else {d.battle.reset();d.field.reset();}
                    std::vector<double> cost;
                    for(int i=0;i<24;++i) {
                        SDL_RenderFlush(d.renderer);
                        glBeginQuery(GL_TIME_ELAPSED,query);
                        // Reading the picture back costs far more than drawing it.
                        before_present=[&] {SDL_RenderFlush(d.renderer);glEndQuery(GL_TIME_ELAPSED);};
                        capture=i==23;
                        const auto* panes=deep?nullptr:look.enhanced?&d.windows.compose(s,game.text,-1,d.pixels):nullptr;
                        if(deep || i==0) d.upload(s.video);
                        else {CHECK(d.draw(s.video,true,panes));d.show();}
                        before_present={};
                        GLuint64 ns{};
                        glGetQueryObjectui64v(query,GL_QUERY_RESULT,&ns);
                        if(i>3) cost.push_back(ns/1e6);
                    }
                    std::sort(cost.begin(),cost.end());
                    const auto now=light();
                    if(!tube) plain=now;
                    std::cout<<frame<<(deep?" 3D ":" flat ")<<sizes[size]<<' '<<tubes[tube]<<": card "<<cost[cost.size()/2]<<" ms, light";
                    for(int c=0;c<3;++c) {
                        const double kept=plain[c]>last.pixels.size()*1e-3?now[c]/plain[c]:1;
                        std::cout<<' '<<kept;
                        (deep?dark3d:worst)=std::min(deep?dark3d:worst,kept);
                    }
                    std::cout<<'\n';
                    auto* shot=SDL_CreateRGBSurfaceWithFormatFrom(last.pixels.data(),last.w,last.h,32,last.w*4,SDL_PIXELFORMAT_ARGB8888);
                    const auto name=std::to_string(frame)+(deep?"-3d-":"-flat-")+sizes[size]+"-"+tubes[tube]+".bmp";
                    CHECK(shot && !SDL_SaveBMP(shot,(dir/name).string().c_str()));
                    SDL_FreeSurface(shot);
                }
                if(!shown) break;
                if(deep || size==0) continue;
                // Scroll the picture around itself. Its light has to stay.
                capture=true;
                for(int tube=0;tube<3;++tube) {
                    const auto kept=d.pixels;
                    double low=1e30,high=0;
                    for(int step=0;step<6;++step) {
                        for(int y=0;y<224;++y) for(int x=0;x<320;++x) d.pixels[320*y+x]=kept[320*((y+step)%224)+(x+step)%320];
                        d.settings.tube=Tube(tube);
                        CHECK(d.draw(s.video,true,nullptr));
                        d.show();
                        const auto sum=light();
                        low=std::min(low,sum[0]+sum[1]+sum[2]);high=std::max(high,sum[0]+sum[1]+sum[2]);
                    }
                    d.pixels=kept;
                    std::cout<<frame<<' '<<sizes[size]<<' '<<tubes[tube]<<" while scrolling: light varies "<<(high?high/low-1:0)*100<<"%\n";
                    if(high) CHECK(high/low<1.02);
                }
            }
        }
    }
    CHECK(!d.recoveries);
    std::cout<<"least light kept: flat "<<worst<<", 3D "<<dark3d<<'\n';
}

// The only part that shows a window, for a few seconds.
void DeliveryProof::desktop(char** a) {
    Game game(a[0],a[1],a[2],a[3]);
    game.to(game.player.tape.limit*2/3);
    game.machine->synchronize();
    CHECK(!SDL_setenv("SDL_AUDIODRIVER","dummy",1));
    Display d(false);
    Settings settings;
    settings.enhanced=true;
    d.configure(settings);
    d.text=&game.text;
    d.bind(*game.machine);
    d.show_speed=false;
    // One window pixel is one screen pixel on every monitor, and the first
    // window shows whole game pixels. Moving it keeps both true.
    for(int i=0;i<SDL_GetNumVideoDisplays();++i) {
        SDL_Rect area{};
        float dpi{};
        CHECK(!SDL_GetDisplayUsableBounds(i,&area) && !SDL_GetDisplayDPI(i,&dpi,nullptr,nullptr));
        if(i) SDL_SetWindowPosition(d.window,area.x+40,area.y+60);
        for(int n=0;n<40;++n) {SDL_PumpEvents();SDL_Delay(5);}
        int w{},h{},wide{},high{};
        SDL_GetWindowSize(d.window,&w,&h);
        CHECK(!SDL_GetRendererOutputSize(d.renderer,&wide,&high));
        std::cout<<"  monitor "<<i<<": "<<area.w<<'x'<<area.h<<" at "<<dpi<<" dpi, window "<<w<<'x'<<h
                 <<" drawn "<<wide<<'x'<<high<<" on monitor "<<SDL_GetWindowDisplayIndex(d.window)<<std::endl;
        CHECK(w==wide && h==high);
        if(!i) CHECK(w%320==0 && h==w/320*224 && w<=area.w && h<=area.h);
    }
    SDL_SetWindowSize(d.window,1000,700);
    SDL_SetWindowPosition(d.window,140,120);
    d.title({});
    struct Place {
        int x{},y{},w{},h{},least_w{},least_h{};
        bool full{},focus{},resizable{},shown{};
        std::string title;
        bool operator==(const Place&) const=default;
    };
    Options options;
    auto place=[&] {
        for(int i=0;i<20;++i) {(void)d.poll(options,nullptr);SDL_Delay(5);}
        Place p;
        SDL_GetWindowPosition(d.window,&p.x,&p.y);
        SDL_GetWindowSize(d.window,&p.w,&p.h);
        SDL_GetWindowMinimumSize(d.window,&p.least_w,&p.least_h);
        const auto flags=SDL_GetWindowFlags(d.window);
        p.full=flags&SDL_WINDOW_FULLSCREEN;
        p.focus=flags&SDL_WINDOW_INPUT_FOCUS;
        p.resizable=flags&SDL_WINDOW_RESIZABLE;
        p.shown=flags&SDL_WINDOW_SHOWN;
        p.title=SDL_GetWindowTitle(d.window);
        return p;
    };
    // Windows gives a program started in the background no focus of its own.
    SDL_SetHint(SDL_HINT_FORCE_RAISEWINDOW,"1");
    SDL_RaiseWindow(d.window);
    SDL_ResetHint(SDL_HINT_FORCE_RAISEWINDOW);
    // It can still refuse. Say so, and check everything else.
    const bool focus=place().focus;
    if(!focus) std::cout<<"  Windows refused the focus, so it was not checked"<<std::endl;
    const auto* window=d.window;
    const auto id=SDL_GetWindowID(d.window);
    auto differ=[](const char* what,const Place& was,const Place& now) {
        std::cout<<"  "<<what<<": "<<now.x<<','<<now.y<<' '<<now.w<<'x'<<now.h<<" full "<<now.full
                 <<" focus "<<now.focus<<(was==now?"":", changed")<<std::endl;
        return was!=now;
    };
    bool bad{};
    for(bool full:{false,true,false}) {
        CHECK(d.fullscreen(full));
        d.upload(game.machine->state().video);
        const auto picture=last;
        const auto was=place();
        differ("start",was,was);
        for(bool gl:{true,false,true,false}) {
            CHECK(d.rebuild(gl));
            d.resume();
            d.shaded=gl;
            d.upload(game.machine->state().video);
            CHECK(distance(last,picture).first<=int(gl) && d.window==window && SDL_GetWindowID(d.window)==id);
            bad|=differ(gl?"OpenGL":"usual",was,place());
            CHECK(!focus || d.focused);
        }
        // Full screen stays a window. A size other than the monitor's keeps
        // the driver from taking the screen, and the picture ignores it.
        SDL_Rect screen{};
        CHECK(!SDL_GetDisplayBounds(SDL_GetWindowDisplayIndex(d.window),&screen));
        const auto fit=d.viewport(PictureSize::Fit);
        CHECK(fit && (was.w!=screen.w || was.h!=screen.h));
        if(full) CHECK(was.x==screen.x && was.y==screen.y && was.w+was.h==screen.w+screen.h+1 &&
                       (fit->w==screen.w || fit->h==screen.h) && fit->w<=screen.w && fit->h<=screen.h);
        // Change display mode while OpenGL is in use, there and back.
        CHECK(d.rebuild(true));d.resume();
        CHECK(d.fullscreen(!full));place();
        d.upload(game.machine->state().video);
        CHECK(d.fullscreen(full));
        const auto now=place();
        d.upload(game.machine->state().video);
        CHECK(distance(last,picture).first<=1);
        bad|=differ("display mode and back",was,now);
        CHECK(d.rebuild(false));d.resume();
    }
    CHECK(!bad);
}
#endif

int main(int argc,char** argv) try {
    const std::string_view mode=argc>1?argv[1]:"";
#ifndef PSII_GRAPHICS_BASE
    if(const char* limit=std::getenv("PSII_GRAPHICS_ES")) {
        mobile=true;
        scene_limit=std::stoi(limit);
        no_samples=std::getenv("PSII_GRAPHICS_NO_SAMPLES")!=nullptr;
        if(const char* width=std::getenv("PSII_GRAPHICS_NO_GLOW")) no_glow=std::stoi(width);
    }
#endif
    if(mode=="record" && argc==9) record(argv+2);
#ifndef PSII_GRAPHICS_BASE
    else if(mode=="live" && argc==7) Proof::live(argv+2);
    else if(mode=="faults" && argc==7) Proof::faults(argv+2);
    else if(mode=="looks" && argc==8) Proof::looks(argv+2);
    else if(mode=="desktop" && argc==6) Proof::desktop(argv+2);
    else if((mode=="battle" || mode=="explore") && argc==9) Proof::scenes(argv+2,mode=="explore");
#endif
    else {
        std::cerr<<"Usage: graphics_checks MODE CARTRIDGE RECORDING SAVE|- TEXTPACK|- ...\n"
                   "  record ... standard|opengl|shader|both SIZE OUTPUT   one digest per picture\n"
                   "  live ... 1|2|4                                  renderer changes with sound\n"
                   "  faults ... NEW-FOLDER                           lost devices and contexts\n"
                   "  battle ... WxH 1|2|4 NEW-FOLDER                 the 3D view, its cost and effects\n"
                   "  explore ... WxH 1|2|4 NEW-FOLDER                the same for exploration\n"
                   "  looks ... WxH NEW-FOLDER                        every size and tube, light and cost\n"
                   "  desktop ...                                     shows a window for seconds\n"
                   "PSII_GRAPHICS_FRAMES limits the recording. PSII_GRAPHICS_SHOTS lists pictures to save.\n"
                   "PSII_GRAPHICS_PICTURE sets the size and the tube, as in \"fit monitor\". \"quiet\" lowers the volume.\n"
                   "battle and explore hurry to PSII_GRAPHICS_FROM. PSII_GRAPHICS_VIEWS picks the views, 0 to 6.\n"
                   "PSII_GRAPHICS_ES draws them with OpenGL ES 3, as a phone does. Its value limits the height of a scene, 0 for no limit.\n"
                   "PSII_GRAPHICS_NO_SAMPLES takes away what High needs there, as PSII_GRAPHICS_NO_GLOW\n"
                   "does for surfaces at least that wide. PSII_GRAPHICS_PHONE shows the buttons of a phone.\n";
        return 2;
    }
    std::cout<<"PASS "<<mode<<std::endl;
    return 0;
} catch(const std::exception& e) {std::cerr<<"FAIL "<<e.what()<<std::endl;return 1;}
