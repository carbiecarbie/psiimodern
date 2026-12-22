// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/display.h"
#include "app/scenery.h"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <string>

namespace psii {
namespace {
// Windows charges thread CPU in coarse increments. Compare a window
// of frames, never use it as a deadline or a verdict about contention.
std::uint64_t producer_cpu() {
    FILETIME created,exited,kernel,user;
    if(!GetThreadTimes(GetCurrentThread(),&created,&exited,&kernel,&user)) return 0;
    auto ticks=[](FILETIME t){return (std::uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
    return ticks(kernel)+ticks(user);
}
void check(bool good) {
    if(!good) throw std::runtime_error(std::string("SDL failure: ")+SDL_GetError());
}
using app::scenery::color;
}

void Display::open_controller() {
    if(controller && !SDL_GameControllerGetAttached(controller)) {
        SDL_GameControllerClose(controller);
        controller=nullptr;
    }
    if(!controller) {
        for(int i=0;i<SDL_NumJoysticks() && !controller;++i)
            if(SDL_IsGameController(i)) controller=SDL_GameControllerOpen(i);
    }
}

Display::Display(bool measure):test(measure) {
    SDL_SetMainReady();
    try {
        // Use the same timer setup for pacing in play and device checks.
        check(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER)==0);
        window=SDL_CreateWindow("PSIIModern",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,
                                test?320:960,test?224:672,test?SDL_WINDOW_HIDDEN:SDL_WINDOW_RESIZABLE);
        check(window);
        // The UI works in output pixels. Only the game image is integer scaled.
        SDL_SetWindowMinimumSize(window,320,224);
        if(!build(app::Backend::Standard,!test)) check(build(app::Backend::Software,!test));
        if(!test) open_controller();
        SDL_AudioSpec spec{},got{};
        spec.freq=Mixer::rate;spec.format=AUDIO_S16SYS;spec.channels=2;
        spec.samples=512;spec.userdata=this;spec.callback=callback;
        audio=SDL_OpenAudioDevice(nullptr,0,&spec,&got,0);
        check(audio!=0);
        device_frames=got.samples;
        if(got.freq!=spec.freq || got.channels!=2 || got.format!=spec.format || got.samples>2048)
            throw std::runtime_error("Unsupported audio format");
        SDL_RendererInfo info{};
        SDL_GetRendererInfo(renderer,&info);
        std::cout<<"SDL "<<SDL_GetCurrentVideoDriver()<<"/"<<info.name<<" audio "
                 <<SDL_GetCurrentAudioDriver()<<" "<<got.freq<<" Hz, "<<got.samples<<" samples"<<std::endl;
    } catch(...) {close();throw;}
}
void Display::close() {
    if(audio) {
        SDL_CloseAudioDevice(audio);
        if(underruns.load() || (test && playing)) report_delivery();
    }
    if(controller) SDL_GameControllerClose(controller);
    teardown();
    if(window) SDL_DestroyWindow(window);
    SDL_Quit();
}

// Everything that belongs to one renderer, together or not at all.
bool Display::build(app::Backend kind,bool art) {
    renderer=app::create_renderer(window,kind);
    try {
        check(renderer);
        texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,320,224);
        check(texture);
        SDL_SetTextureScaleMode(texture,SDL_ScaleModeNearest);
        // Pause, map and bags draw the last picture again without the game.
        check(SDL_UpdateTexture(texture,nullptr,pixels.data(),320*4)==0);
        if(art) artwork=std::make_unique<app::Artwork>(renderer);
        if(kind==app::Backend::Shaders) {
            shaders=std::make_unique<app::ShaderPass>(renderer);
            layer=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,320,224);
            check(layer && !SDL_SetTextureBlendMode(layer,SDL_BLENDMODE_BLEND));
            SDL_SetTextureScaleMode(layer,SDL_ScaleModeNearest);
        }
    } catch(const std::exception& e) {
        const std::string reason=e.what();
        teardown();
        SDL_SetError("%s",reason.c_str());
        std::cerr<<"Cannot prepare the "<<(kind==app::Backend::Shaders?"shader":
                    kind==app::Backend::Standard?"standard":"software")<<" renderer: "<<reason<<'\n';
        return false;
    }
    // The map relies on the blend mode left by the last screen or panel.
    SDL_SetRenderDrawBlendMode(renderer,blend);
    // Resets reported by the previous renderer no longer concern anyone.
    SDL_FlushEvents(SDL_RENDER_TARGETS_RESET,SDL_RENDER_DEVICE_RESET);
    backend=kind;
    return true;
}
// The first picture of a new renderer can take 100 ms, longer than the
// sound queue lasts. Show the last one again before play continues, and
// send it through the pass so its shaders are ready too.
bool Display::replace(app::Backend kind,bool art) {
    if(!build(kind,art)) return false;
    const auto dest=viewport();
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    if(dest && !SDL_RenderClear(renderer) && (!shaders || (shaders->draw(pixels,*dest) &&
           shaders->draw(app::rehearsal(),*dest,1,!settings.battle_light) &&
           shaders->draw(app::field_rehearsal(),*dest,1,!settings.battle_light) && !SDL_RenderClear(renderer))) &&
       !SDL_RenderCopy(renderer,texture,nullptr,&*dest) && !SDL_RenderFlush(renderer)) {
        SDL_RenderPresent(renderer);
        if(!shaders) return true;
        // OpenGL can leave work for the picture after that. Reading a pixel
        // back waits for it here, where a delay is harmless. Direct3D 9 has
        // no such delay, and SDL cannot read from it after a lost device.
        std::uint32_t pixel;
        const SDL_Rect corner{0,0,1,1};
        if(!shaders->lost() && !SDL_RenderClear(renderer) &&
           !SDL_RenderReadPixels(renderer,&corner,SDL_PIXELFORMAT_ARGB8888,&pixel,4)) return true;
    }
    std::cerr<<"Cannot draw with the new renderer: "<<SDL_GetError()<<'\n';
    teardown();
    return false;
}
// Destroying the renderer also frees its textures. Let their owners go
// first, while the drawing context is still valid.
void Display::teardown() {
    shaders.reset();
    artwork.reset();
    for(auto* t:{&texture,&layer}) {
        if(*t) SDL_DestroyTexture(*t);
        *t=nullptr;
    }
    if(renderer) {
        SDL_GetRenderDrawBlendMode(renderer,&blend);
        SDL_DestroyRenderer(renderer);
    }
    renderer=nullptr;
}
// Changing renderer can take longer than the sound queue lasts, so play
// waits. flush() resumes it, as after a change of display mode. True only
// when the requested kind is ready.
bool Display::rebuild(bool with_shaders) {
    const bool art=artwork!=nullptr;
    const bool active=SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS;
    if(running) stop_audio();
    teardown();
    skip_upload=0;
    const bool ready=with_shaders && replace(app::Backend::Shaders,art);
    if(!ready && !replace(app::Backend::Standard,art) && !replace(app::Backend::Software,art))
        return no_display();
    if(active) SDL_RaiseWindow(window);
    if(skipped && running) upload(running->live_video(),false);
    return ready==with_shaders;
}
// Nothing can draw. Leave through the ordinary exit, which stores the
// settings. The cartridge save is already on disk.
bool Display::no_display() {
    teardown();
    error("Não foi possível recuperar a imagem. O jogo será fechado. Seu último save está guardado.",
          "Cannot recover the display. The game will close. Your last save is safe.");
    quit=true;
    return false;
}
// Step down after a drawing failure. The usual renderer gets two chances
// to come back. If it fails again soon, SDL's software drawing takes over.
bool Display::recover() {
    // A terminal or a message box can block for longer than the queue lasts.
    if(running) stop_audio();
    std::cerr<<"Display failure: "<<SDL_GetError()<<'\n';
    if(backend==app::Backend::Software) return no_display();
    if(presented-recovered_at>600) recoveries=0;
    recovered_at=presented;
    if(++recoveries<3) {rebuild(false);return renderer!=nullptr;}
    const bool art=artwork!=nullptr;
    teardown();
    skip_upload=0;
    return replace(app::Backend::Software,art) || no_display();
}
void Display::show() {
    SDL_RenderPresent(renderer);
    ++presented;
    // Present reports nothing. Ask the driver itself.
    if(shaders && shaders->lost()) {
        SDL_SetError("Graphics driver reset");
        recover();
    }
    drawable();
}
// After a lost device SDL's textures are empty shells, and Direct3D 11
// crashes on them. Presenting or resizing the window can lose it. Every
// screen asks here before it draws, whatever else waits in the queue.
bool Display::drawable() {
    SDL_Event e;
    while(renderer && SDL_PeepEvents(&e,1,SDL_GETEVENT,SDL_RENDER_TARGETS_RESET,SDL_RENDER_DEVICE_RESET)>0)
        renderer_event(e);
    return renderer!=nullptr;
}
bool Display::renderer_event(const SDL_Event& e) {
    if(e.type!=SDL_RENDER_DEVICE_RESET && e.type!=SDL_RENDER_TARGETS_RESET) return false;
    if(!renderer) return true;
    if(e.type==SDL_RENDER_DEVICE_RESET) {
        SDL_SetError("Graphics device reset");
        recover();
    } else if(SDL_UpdateTexture(texture,nullptr,pixels.data(),320*4)) {
        // The textures survive this one. Send the picture again in case its
        // contents did not, for the screens that reuse it.
        recover();
    }
    return true;
}
Display::~Display() {close();}

void SDLCALL Display::callback(void* ctx,Uint8* data,int bytes) {
    static_assert(sizeof(Stereo)==4);
    auto& d=*static_cast<Display*>(ctx);
    const bool draining=d.ending.load();
    const auto now=Clock::now();
    auto at=d.consumed.load(std::memory_order_relaxed);
    auto available=d.written.load(std::memory_order_acquire)-at;
    const std::uint64_t needed=bytes/sizeof(Stereo);
    const auto n=std::min(available,needed);
    if(d.test && n) {
        d.last_audio=now;
        if(!at) d.first_audio=d.last_audio;
    }
    if(!draining) {
        const auto interval=d.previous_callback==Clock::time_point{} ?
            Clock::duration::min() : now-d.previous_callback;
        d.previous_callback=now;
        d.longest_interval=std::max(d.longest_interval,interval);
        d.low_water=std::min(d.low_water,available);
        if(n<needed) {
            const auto index=d.underruns.load(std::memory_order_relaxed);
            if(index<d.shortages.size()) d.shortages[index]={available,needed,interval};
            d.missing+=needed-n;
            ++d.underruns;
        }
    }
    auto first=at%d.ring.size();
    auto part=std::min<std::uint64_t>(n,d.ring.size()-first);
    std::memcpy(data,d.ring.data()+first,part*sizeof(Stereo));
    std::memcpy(data+part*sizeof(Stereo),d.ring.data(),(n-part)*sizeof(Stereo));
    if(n<needed) std::memset(data+n*sizeof(Stereo),0,bytes-n*sizeof(Stereo));
    // Muting is confined to the last host boundary of a benchmark. It
    // does not change the emulated samples or any system volume setting.
    if(d.test) std::memset(data,0,bytes);
    d.consumed.store(at+n,std::memory_order_release);
}
void Display::observe_delivery(unsigned rate,Clock::time_point now) {
    const auto count=underruns.load();
    const Mark mark{now,paced,producer_cpu(),sound_ns};
    const auto frames=std::min<std::uint64_t>(since_hold,recent.size());
    const auto& start=frames ? recent[(since_hold-frames)%recent.size()] : mark;
    ++produced;
    while(reported<count && reported<activity.size()) {
        activity[reported++]={produced,rate,unsigned(frames),now-start.wall,paced-start.waiting,
                              start.cpu && mark.cpu>=start.cpu ? mark.cpu-start.cpu : 0,
                              sound_ns-start.sound_ns};
    }
    recent[since_hold++%recent.size()]=mark;
    if(test && count) {
        SDL_PauseAudioDevice(audio,1);
        throw std::runtime_error("SDL audio underrun");
    }
}

// Never write to a potentially blocked terminal on the delivery path.
void Display::report_delivery() const {
    auto ms=[](Clock::duration d){return std::chrono::duration<double,std::milli>(d).count();};
    const auto count=underruns.load();
    auto& log=count ? std::cerr : std::cout;
    log<<"Audio queue minimum "<<low_water<<" samples, longest callback interval "
       <<ms(longest_interval)<<" ms, missing "<<missing<<" samples\n";
    log<<"Sound worker synchronization "<<sound_ns/1e6<<" ms\n";
    if(count) std::cerr<<"Audio underruns: "<<count<<'\n';
    for(std::size_t i=0;i<count && i<shortages.size();++i) {
        const auto& gap=shortages[i];
        const auto& work=activity[i];
        std::cerr<<"Audio gap "<<i+1<<": "<<gap.available<<'/'<<gap.requested<<" samples";
        if(gap.interval==Clock::duration::min()) std::cerr<<", first active callback";
        else std::cerr<<", callback interval "<<ms(gap.interval)<<" ms";
        if(work.frame)
            std::cerr<<", observed at frame "<<work.frame<<" ("<<work.rate<<"x), last "
                     <<work.frames<<" frames: "<<ms(work.elapsed)<<" ms elapsed, "
                     <<ms(work.waiting)<<" ms pacing, "<<work.cpu/10000.<<" ms producer CPU, "
                     <<work.sound_ns/1e6<<" ms sound synchronization";
        else std::cerr<<", no following enqueue";
        std::cerr<<'\n';
    }
}

void Display::enqueue(std::span<const Stereo> samples,unsigned rate) {
    const auto at=written.load(std::memory_order_relaxed);
    if(at+samples.size()-consumed.load()>ring.size())
        throw std::runtime_error("Audio ring full");
    for(std::size_t i=0;i<samples.size();i++) ring[(at+i)%ring.size()]=samples[i];
    written.store(at+samples.size(),std::memory_order_release);
    if(!playing && at+samples.size()>=3072) {
        SDL_PauseAudioDevice(audio,0);
        playing=true;
    }
    auto before=Clock::now();
    while(playing && written.load()-consumed.load()>3072) {
        if(Clock::now()-before>std::chrono::seconds(2))
            throw std::runtime_error("Audio device stalled");
        SDL_Delay(1);
    }
    const auto after=Clock::now();
    paced+=after-before;
    observe_delivery(rate,after);
}

void Display::present(const Video& v,std::span<const Stereo> samples,unsigned rate) {
    enqueue(samples,rate);
    if(maps && running)
        if(auto* book=maps->active()) trail.sample(*running,*book);
    if(settings.battle_3d && shaders && running && text && !battle) battle=std::make_unique<Battle>();
    if(battle) {
        // Every frame, even one that will not be drawn. A blow is short.
        battle->reader.observe(running->state());
        ++battle->frames;
        battle->rate=rate;
    }
    if(settings.field_3d && shaders && running && text && !field) field=std::make_unique<Field>();
    if(field) {
        ++field->frames;
        field->rate=rate;
    }
    if(skip_upload && rate>1) { --skip_upload;skipped=true;return; }
    skip_upload=rate-1;
    upload(v);
}
void Display::upload(const Video& v,bool settled) {
    if(!drawable()) return;
    skipped=false;
    for(unsigned y=0;y<224;y++) for(unsigned x=0;x<320;x++) {
        const unsigned src=x*v.columns()/320;
        pixels[320*y+x]=y<v.lines()?color(v.image[320*y+src]):0xff000000u;
    }
    // The defeat caption has no backing window. Draw its new rendition
    // once, directly from the reader, so it can clear with the scenery.
    const bool enhanced=settled && running && text && artwork && settings.enhanced &&
                        v.display() && v.wide();
    if(text && running && text->translation() && !(enhanced && !running->state().byte(0xf600)))
        text->paint(*running,pixels,color(v.palette[1]),color(v.palette[11]));
    const auto* panes=enhanced?&windows.compose(running->state(),*text,-1,pixels):nullptr;
    // In a pause the state may be halfway through a change. Keep the last scene.
    const bool translated=text && text->translation() && !enhanced;
    if(battle && settled) stage_battle(panes,translated);
    if(field && settled) stage_field(panes,translated);
    while(!draw(v,settled,panes)) if(!recover()) return;
    show();
}
// Take the finished frame apart and direct it. Whatever the reader does not
// recognize stays with the original picture.
void Display::stage_battle(const app::WindowList* panes,bool translated) {
    auto& b=*battle;
    const auto& s=running->state();
    const bool wanted=settings.battle_3d && shaders;
    const auto frames=std::max(1u,std::exchange(b.frames,0u));
    b.staged=false;
    if(!b.reader.read(s,text->cartridge(),b.picture)) {
        b.director.reset();
        // A battle that starts later opens in the chosen view. Only a
        // change of mind during one turns the picture into the other.
        if(!app::BattleReader::recognizes(s)) {
            b.depth=wanted;
            if(!wanted) battle.reset();
        }
        return;
    }
    const float seconds=float(frames)/(60*b.rate);
    b.depth=std::clamp(b.depth+(wanted?seconds:-seconds)/.7f,0.f,1.f);
    if(b.depth==0) {
        b.director.reset();
        if(!wanted) battle.reset();
        return;
    }
    b.director.update(b.picture,frames,seconds,settings.reduce_flashes);
    if(translated)
        text->paint(*running,b.picture.interface,color(s.video.palette[1]),color(s.video.palette[11]));
    b.windowed=panes;
    if(panes) app::GameWindows::over_scene(*panes,b.panes,b.picture.interface);
    b.staged=true;
}
bool Display::draw_battle(const SDL_Rect& dest) {
    auto& b=*battle;
    const float k=b.depth*b.depth*(3-2*b.depth);
    auto rest=[&](float end) {const float t=std::min(1.f,k/end);return Uint8(255*(1-t*t*(3-2*t))+.5f);};
    if(!shaders->draw(b.director.stage(),dest,k,!settings.battle_light)) return false;
    ++staged_frames;
    // Start from the original picture and its black borders.
    if(const auto a=rest(.12f)) {
        SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaMod(texture,a);
        const bool copied=!SDL_RenderCopy(renderer,texture,nullptr,&dest);
        SDL_SetTextureAlphaMod(texture,255);
        SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_NONE);
        if(!copied) return false;
    }
    if(const auto a=rest(.5f)) {
        int w{},h{};
        if(SDL_GetRendererOutputSize(renderer,&w,&h)) return false;
        SDL_BlendMode old{};
        SDL_GetRenderDrawBlendMode(renderer,&old);
        SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer,0,0,0,a);
        const int right=dest.x+dest.w,low=dest.y+dest.h;
        const SDL_Rect bars[]{{0,0,w,dest.y},{0,low,w,h-low},{0,dest.y,dest.x,dest.h},{right,dest.y,w-right,dest.h}};
        for(auto& bar:bars) if(bar.w>0 && bar.h>0 && SDL_RenderFillRect(renderer,&bar)) return false;
        SDL_SetRenderDrawBlendMode(renderer,old);
    }
    return !SDL_UpdateTexture(layer,nullptr,b.picture.interface.data(),320*4) &&
           !SDL_RenderCopy(renderer,layer,nullptr,&dest);
}
// The same for exploration. Here the ground and the party never move, so
// the original picture grows into the other one without a cross-fade.
void Display::stage_field(const app::WindowList* panes,bool translated) {
    auto& f=*field;
    const auto& s=running->state();
    const bool wanted=settings.field_3d && shaders;
    const auto frames=std::max(1u,std::exchange(f.frames,0u));
    f.staged=false;
    if(!f.reader.read(s,f.picture)) {
        // The next place opens in the chosen view.
        f.depth=wanted;
        if(!wanted) field.reset();
        return;
    }
    const float seconds=float(frames)/(60*f.rate);
    f.depth=std::clamp(f.depth+(wanted?seconds:-seconds)/.7f,0.f,1.f);
    if(f.depth==0) {
        if(!wanted) field.reset();
        return;
    }
    if(translated)
        text->paint(*running,f.picture.interface,color(s.video.palette[1]),color(s.video.palette[11]));
    f.windowed=panes;
    if(panes) app::GameWindows::over_scene(*panes,f.panes,f.picture.interface);
    f.staged=true;
}
bool Display::draw_field(const SDL_Rect& dest) {
    const auto& f=*field;
    if(!shaders->draw(f.picture,dest,f.depth*f.depth*(3-2*f.depth),!settings.battle_light)) return false;
    ++field_frames;
    return !SDL_UpdateTexture(layer,nullptr,f.picture.interface.data(),320*4) &&
           !SDL_RenderCopy(renderer,layer,nullptr,&dest);
}
// Get ready for the 3D views. The first time this changes the renderer, which
// holds play for a moment. Without OpenGL 3.3 the original views stay.
bool Display::choose_3d() {
    if(shaders) return true;
    if(rebuild(true)) return true;
    if(!quit) error("O 3D precisa de OpenGL 3.3, que não está disponível neste computador. A visão original continua.",
                    "The 3D views need OpenGL 3.3, which is not available on this computer. The original view stays.");
    return false;
}
// The largest whole multiple of the original picture, centered.
std::optional<SDL_Rect> Display::viewport() const {
    int width{},height{};
    if(SDL_GetRendererOutputSize(renderer,&width,&height)) return {};
    int n=std::max(1,std::min(width/320,height/224));
    return SDL_Rect{(width-320*n)/2,(height-224*n)/2,320*n,224*n};
}
bool Display::draw(const Video& v,bool settled,const app::WindowList* panes) {
    if(SDL_UpdateTexture(texture,nullptr,pixels.data(),320*4)) return false;
    const auto place=viewport();
    if(!place) return false;
    const auto dest=*place;
    const int n=dest.w/320;
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    if(SDL_RenderClear(renderer)) return false;
    if(shaders && battle && battle->staged) {
        if(!draw_battle(dest)) return false;
        panes=battle->windowed?&battle->panes:nullptr;
    } else if(shaders && field && field->staged) {
        if(!draw_field(dest)) return false;
        panes=field->windowed?&field->panes:nullptr;
    } else if(shaders && shaded) {
        if(!shaders->draw(pixels,dest)) return false;
        ++shaded_frames;
    } else if(SDL_RenderCopy(renderer,texture,nullptr,&dest)) return false;
    if(panes) artwork->windows(renderer,texture,dest,*panes);
    if(running && !held && !test && v.display()) {
        const auto now=Clock::now();
        if(settled && now<window_notice && artwork && app::free_exploration(*running)) {
            const bool pt=language==app::Language::Portuguese;
            app::WindowDraw note[]{
                {app::WindowDraw::Panel,4,4,101,18},
                {app::WindowDraw::Text,54,13,91,11,0x8effee,
                 view_notice?(settings.field_3d?(pt?"Exploração em 3D":"3D exploration"):
                                                 (pt?"Visão original":"Original view")):
                 settings.enhanced?(pt?"Interface nova":"Enhanced"):(pt?"Interface original":"Original"),1}};
            artwork->windows(renderer,texture,dest,note);
        }
        if(show_speed) {
            visible_until=now+std::chrono::seconds(2);
            show_speed=false;
        }
        if(now<visible_until) {
            // Draw on the host only. A bag count or a comparison can
            // occupy the original speed badge position in Enhanced.
            static constexpr unsigned glyphs[][7]{
                {4,12,20,4,4,4,31},{14,17,1,6,8,16,31},
                {2,6,10,18,31,2,2},{17,17,10,4,10,17,17}};
            int badge_x=298,badge_y=0;
            if(panes) {
                for(auto [x,y]:{std::pair{298,0},{298,43},{298,106},{298,164},{298,216},{2,106},{2,216}}) {
                    auto intersects=[&](const app::WindowDraw& pane) {
                        return pane.kind==app::WindowDraw::Panel && pane.y<y+8 &&
                               pane.y+pane.h>y && pane.x<x+20 && pane.x+pane.w>x;
                    };
                    if(std::none_of(panes->begin(),panes->end(),intersects)) {
                        badge_x=x;badge_y=y;break;
                    }
                }
            }
            SDL_Rect box{dest.x+badge_x*n,dest.y+badge_y*n,20*n,8*n};
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
            if(SDL_RenderFillRect(renderer,&box)) return false;
            SDL_SetRenderDrawColor(renderer,255,255,255,255);
            for(int i=0;i<2;++i) for(int y=0;y<7;++y) for(int x=0;x<5;++x)
                if(glyphs[i?3:speed/2][y]&(16>>x)) {
                    SDL_Rect dot{box.x+(3+8*i+x)*n,box.y+y*n,n,n};
                    if(SDL_RenderFillRect(renderer,&dot)) return false;
                }
        }
    }
    return true;
}
void Display::title(Options options) {
    if(!options.valid()) throw std::logic_error("Invalid window settings");
    std::string text="PSIIModern";
    if(options.encounters!=Options::normal) {
        constexpr const char* names[]{"Off","1x","1/2","2x","25%"};
        const bool pt=language==app::Language::Portuguese;
        text+=pt?" | Encontros ":" | Encounters ";
        text+=pt && !options.encounters?"Desligados":names[options.encounters];
    }
    if(options.experience!=1) text+=" | EXP "+std::to_string(options.experience)+"x";
    if(options.meseta!=1) text+=(language==app::Language::Portuguese?" | Mesetas ":" | Meseta ")+std::to_string(options.meseta)+"x";
    const bool pt=language==app::Language::Portuguese;
    if(speed!=1) text+=(pt?" | Velocidade ":" | Speed ")+std::to_string(speed)+"x";
    SDL_SetWindowTitle(window,text.c_str());
}
void Display::hold() {
    if(held) return;
    stop_audio();
    if(skipped && running) upload(running->live_video(),false);
}
void Display::stop_audio() {
    if(held) return;
    if(playing) {
        SDL_PauseAudioDevice(audio,1);
        previous_callback={};
        since_hold=0;
        hold_start=Clock::now();
        ++holds;
    }
    held=true;
}
void Display::resume() {
    if(held && playing && !quit) {
        stopped_audio+=Clock::now()-hold_start;
        SDL_PauseAudioDevice(audio,0);
    }
    held=false;
}

// Called by the instruction loop only, never during Machine::publish_frame.
// The player already owns the exclusive lock through SaveStore.
void Display::flush(const std::filesystem::path& profile,Options options,bool rules_changed) {
    // A presentation switch must never wait for storage in the middle
    // of a turn. Persist it at a host pause or a normal session exit.
    if(windows_changed && (held || quit)) {
        display_changed=true;
        windows_changed=false;
    }
    if(rules_changed || speed!=settings.speed) {
        title(options);
        settings.gameplay=options;
        settings.speed=speed;
        display_changed=true;
    }
    if(pending_controls) {
        auto next=settings;
        next.bindings=*pending_controls;
        pending_controls.reset();
        while(next!=settings) {
            if(app::write_settings(profile,next)) {
                settings=next;
                display_changed=false;
                break;
            }
            if(!retry(app::Result::Failed)) break;
        }
    }
    if(switch_pending) {
        auto next=settings;
        next.edition=*switch_pending;
        switch_pending.reset();
        if(!quit && !reset && choose_text(next,text)) {
            for(;;) {
                if(app::write_settings(profile,next)) {
                    text->switch_field(*running,next.edition);
                    settings=next;
                    display_changed=false;
                    break;
                }
                if(!retry(app::Result::Failed)) break;
            }
        }
    }
    if(display_changed) {
        while(!app::write_settings(profile,settings)) {
            hold();
            if(!retry(app::Result::Failed)) break;
        }
        display_changed=false;
    }
    resume();
}

void Display::finish(unsigned frames,std::uint64_t samples,double seconds,bool accelerated) {
    ending.store(true);
    if(!playing) SDL_PauseAudioDevice(audio,0);
    auto before=Clock::now();
    while(written.load()!=consumed.load()) {
        if(Clock::now()-before>std::chrono::seconds(2))
            throw std::runtime_error("Audio drain timed out");
        SDL_Delay(1);
    }
    SDL_PauseAudioDevice(audio,1);
    const auto busy=seconds-std::chrono::duration<double>(paced+stopped_audio).count();
    std::cout<<presented<<" frames presented, "<<consumed.load()<<" samples delivered, "
             <<underruns.load()<<" underruns, "<<seconds<<" s elapsed, "<<busy<<" s excluding pacing, "
             <<frames/busy<<" fps excluding pacing"<<std::endl;
    if(accelerated) {
        const double duration=std::chrono::duration<double>(last_audio-first_audio-stopped_audio).count();
        std::cout<<holds<<" holds, "<<std::chrono::duration<double>(stopped_audio).count()<<" s stopped\n";
        const double budget=double(samples)/Mixer::rate;
        std::cout<<"Active callback interval "<<duration<<" s, budget "<<budget<<" s\n";
        if(!presented || presented>=frames || consumed.load()!=samples || underruns.load() ||
           busy>budget || std::abs(duration-budget)>2.*device_frames/Mixer::rate+.001*budget)
            throw std::runtime_error("Accelerated delivery failed");
    } else if(test && (presented!=frames || consumed.load()!=samples || underruns.load() ||
                busy>double(samples)/Mixer::rate))
        throw std::runtime_error("Native-speed test failed");
}
} // namespace psii
