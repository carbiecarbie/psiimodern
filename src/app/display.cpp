// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/display.h"
#include "app/host.h"
#include "app/scenery.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <string>

namespace psii {
namespace {
void check(bool good) {
    if(!good) throw std::runtime_error(std::string("SDL failure: ")+SDL_GetError());
}
using app::scenery::color;

// Keep the first window about as large as Windows used to show it, and
// make the game picture fill it exactly.
int first_scale() {
    float dpi{};
    SDL_Rect room{};
    if(SDL_GetDisplayDPI(0,nullptr,&dpi,nullptr) || SDL_GetDisplayUsableBounds(0,&room)) return 3;
    int n=std::clamp(int(std::lround(3*dpi/96)),3,12);
    while(n>3 && (320*n>room.w || 224*n+room.h/20>room.h)) --n;
    return n;
}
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
    // Draw real pixels. Otherwise Windows enlarges the finished picture on
    // a scaled desktop, which blurs it.
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS,"permonitorv2");
    try {
        // Use the same timer setup for pacing in play and device checks.
        check(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER)==0);
        const int n=test?1:first_scale();
        if(!test) {window_w=320*n;window_h=224*n;}
        window=SDL_CreateWindow("PSIIModern",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,320*n,224*n,
                                (test?SDL_WINDOW_HIDDEN:SDL_WINDOW_RESIZABLE)|(host::windowed?0:SDL_WINDOW_FULLSCREEN_DESKTOP));
        check(window);
        // The UI works in output pixels.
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
        if(host::records) pace.report();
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
        host::borderless(window); // SDL can create the window again for OpenGL
        texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,320,224);
        check(texture);
        SDL_SetTextureScaleMode(texture,SDL_ScaleModeNearest);
        // Pause, map and bags draw the last picture again without the game.
        check(SDL_UpdateTexture(texture,nullptr,pixels.data(),320*4)==0);
        texture_old=false;
        if(art) artwork=std::make_unique<app::Artwork>(renderer);
        if(kind==app::Backend::Shaders) {
            shaders=std::make_unique<app::ShaderPass>(renderer);
            if(host::records) std::cout<<"3D with "<<shaders->driver()<<(shaders->fine()?"":", light only")<<std::endl;
            layer=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,320,224);
            check(layer && !SDL_SetTextureBlendMode(layer,SDL_BLENDMODE_BLEND));
            SDL_SetTextureScaleMode(layer,SDL_ScaleModeNearest);
        }
    } catch(const std::exception& e) {
        const std::string reason=e.what();
        teardown();
        SDL_SetError("%s",reason.c_str());
        if(kind==app::Backend::Shaders) refusal=reason;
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
           shaders->draw(app::rehearsal(),*dest,1,!settings.battle_light,room(*dest)) &&
           shaders->draw(app::field_rehearsal(),*dest,1,!settings.battle_light) &&
           (!host::tube || (shaders->tube(pixels,*dest,false) && shaders->tube(*dest,false,true))) && !SDL_RenderClear(renderer))) &&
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
    if(shaders) refusal=SDL_GetError();
    std::cerr<<"Cannot draw with the new renderer: "<<SDL_GetError()<<'\n';
    teardown();
    return false;
}
// Destroying the renderer also frees its textures. Let their owners go
// first, while the drawing context is still valid.
void Display::teardown() {
    shaders.reset();
    artwork.reset();
    for(auto* t:{&texture,&layer,&grown}) {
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
// A phone can take the drawing away while it shows something else. That is
// not a failure, so it does not count and the same renderer comes back.
bool Display::recover(bool same) {
    // A terminal or a message box can block for longer than the queue lasts.
    if(running) stop_audio();
    std::cerr<<"Display failure: "<<SDL_GetError()<<'\n';
    if(backend==app::Backend::Software) return no_display();
    if(presented-recovered_at>600) recoveries=0;
    recovered_at=presented;
    if(same) {rebuild(shaders!=nullptr);return renderer!=nullptr;}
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
    step_aside();
    SDL_Event e;
    while(renderer && SDL_PeepEvents(&e,1,SDL_GETEVENT,SDL_RENDER_TARGETS_RESET,SDL_RENDER_DEVICE_RESET)>0)
        renderer_event(e);
    // Android already took the drawing context of a program that must end.
    return renderer && !(phone && quit);
}
// Between two pictures, while Android shows something else. The choices go to
// storage first, because it may end the program without another word. Once the
// window is gone, SDL sleeps inside its events until there is a new one.
void Display::step_aside() {
    if(aside || !left()) return;
    const auto since=Clock::now();
    const bool resumes=!held;
    stop_audio();
    store_choices();
    if(host::records) pace.report();
    aside=true;
    // Whatever was pressed meanwhile is over. The touch that ends a pause
    // comes before the news of its end, so look once more after those.
    for(bool over=false;!quit;) {
        SDL_Event e;
        while(SDL_PollEvent(&e)) event(e);
        if(over && !left()) break;
        over=!left();
        if(!over) SDL_Delay(5);
    }
    block_held();
    if(resumes) resume();
    aside=false;
    std::cout<<"Away for "<<std::chrono::duration<double>(Clock::now()-since).count()<<" s"<<std::endl;
}
bool Display::renderer_event(const SDL_Event& e) {
    if(e.type!=SDL_RENDER_DEVICE_RESET && e.type!=SDL_RENDER_TARGETS_RESET) return false;
    if(!renderer) return true;
    if(e.type==SDL_RENDER_DEVICE_RESET) {
        SDL_SetError("Graphics device reset");
        recover(phone);
    } else if(SDL_UpdateTexture(texture,nullptr,pixels.data(),320*4)) {
        // The textures survive this one. Send the picture again in case its
        // contents did not, for the screens that reuse it.
        recover();
    } else texture_old=false;
    return true;
}
Display::~Display() {close();}

namespace {
// Hearing is closer to a power than to a straight line. A square makes the
// ten steps sound evenly spaced.
float loudness(unsigned volume) {return volume*volume/10000.f;}
}
// After the queue, so nothing waits and the game's own samples stay as they
// are. A change takes 20 ms, too short to notice and too long to click.
void Display::amplify(std::span<Stereo> samples) {
    const float target=host::away?0:loudness(volume.load(std::memory_order_relaxed));
    if(gain==1 && target==1) return;
    constexpr float step=1.f/(Mixer::rate/50);
    for(auto& s:samples) {
        gain=target>gain?std::min(target,gain+step):std::max(target,gain-step);
        s.left=std::int16_t(std::lround(s.left*gain));
        s.right=std::int16_t(std::lround(s.right*gain));
    }
}

void SDLCALL Display::callback(void* ctx,Uint8* data,int bytes) {
    static_assert(sizeof(Stereo)==4);
    auto& d=*static_cast<Display*>(ctx);
    // The sound fades at once, even if the game is busy at that moment, and
    // what is left in the queue waits for the return.
    const bool leaving=host::away;
    if(leaving && !d.gain) {
        std::memset(data,0,bytes);
        d.previous_callback={};
        return;
    }
    const bool draining=d.ending.load() || leaving;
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
    if(!at) d.gain=loudness(d.volume.load(std::memory_order_relaxed));
    d.amplify({reinterpret_cast<Stereo*>(data),std::size_t(n)});
    if(n<needed) std::memset(data+n*sizeof(Stereo),0,bytes-n*sizeof(Stereo));
    // Muting is confined to the last host boundary of a benchmark. It
    // does not change the emulated samples or any system volume setting.
    if(d.test) std::memset(data,0,bytes);
    d.consumed.store(at+n,std::memory_order_release);
}
void Display::observe_delivery(unsigned rate,Clock::time_point now) {
    const auto count=underruns.load();
    const Mark mark{now,paced,host::thread_time(),sound_ns};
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
    const auto left=at-consumed.load();
    if(left+samples.size()>ring.size())
        throw std::runtime_error("Audio ring full");
    for(std::size_t i=0;i<samples.size();i++) ring[(at+i)%ring.size()]=samples[i];
    written.store(at+samples.size(),std::memory_order_release);
    if(!playing && at+samples.size()>=3072) {
        SDL_PauseAudioDevice(audio,0);
        playing=true;
    }
    auto before=Clock::now();
    if(since_hold) {
        const double holds=double(samples.size())/Mixer::rate;
        if(host::records) pace.frame(before,rate,holds,left,underruns.load());
        if(adjusts && settings.adjust) adjust(std::chrono::duration<double>(before-released).count(),holds,double(left)/Mixer::rate);
    }
    while(playing && !host::away && written.load()-consumed.load()>3072) {
        if(Clock::now()-before>std::chrono::seconds(2))
            throw std::runtime_error("Audio device stalled");
        SDL_Delay(1);
    }
    const auto after=Clock::now();
    paced+=after-before;
    if(host::records) pace.resume(after);
    released=after;
    observe_delivery(rate,after);
}
app::Level Display::level(app::View view) const {
    const bool on=view==app::View::Battle?settings.battle_3d:settings.field_3d;
    if(!on || !shaders) return app::Level::Flat;
    const auto best=settings.battle_light || !shaders->fine()?app::Level::Light:app::Level::High;
    return adjusts && settings.adjust?std::min(best,adjuster.limit(view,play_rate)):best;
}
// The picture on the screen is the one before this frame. Its drawing is part
// of the time that the frame took.
void Display::adjust(double took,double holds,double left) {
    const auto view=!shaders?app::View::None:battle && battle->staged?app::View::Battle:
                    field && field->staged?app::View::Field:app::View::None;
    if(!adjuster.frame(view,level(view),play_rate,took,holds,left)) return;
    // Going away slowly would draw even more. The sound cannot wait for that.
    if(level(view)==app::Level::Flat) (view==app::View::Battle?battle->depth:field->depth)=0;
    if(host::records) std::cout<<"Pace too slow at "<<play_rate<<"x, "<<(view==app::View::Battle?"battles":"exploration")
        <<" now "<<(level(view)==app::Level::Light?"light":"flat")<<std::endl;
}

void Display::present(const Video& v,std::span<const Stereo> samples,unsigned rate) {
    play_rate=rate;
    enqueue(samples,rate);
    if(maps && running)
        if(auto* book=maps->active()) trail.sample(*running,*book);
    if(!battle && level(app::View::Battle)!=app::Level::Flat && running && text) battle=std::make_unique<Battle>();
    if(battle) {
        // Every frame, even one that will not be drawn. A blow is short.
        battle->reader.observe(running->state());
        ++battle->frames;
        battle->rate=rate;
    }
    if(!field && level(app::View::Field)!=app::Level::Flat && running && text) field=std::make_unique<Field>();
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
    const unsigned cols=v.columns(),rows=std::min(v.lines(),224u);
    for(unsigned y=0;y<rows;++y) {
        const auto* from=v.image.data()+320*y;
        auto* to=pixels.data()+320*y;
        if(cols==320) for(unsigned x=0;x<320;++x) to[x]=color(from[x]);
        else for(unsigned x=0;x<320;++x) to[x]=color(from[x*cols/320]);
    }
    std::fill(pixels.begin()+320*rows,pixels.end(),0xff000000u);
    texture_old=true;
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
    const auto best=level(app::View::Battle);
    const bool wanted=best!=app::Level::Flat;
    if(wanted) b.high=best==app::Level::High;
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
    const auto inside=room(dest);
    if(!shaders->draw(b.director.stage(),dest,k,b.high,inside)) return false;
    ++staged_frames;
    // Start from the original picture and its black borders.
    if(const auto a=rest(.12f)) {
        if(!sync_texture()) return false;
        auto* from=sharp(texture,dest);
        SDL_SetTextureBlendMode(from,SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaMod(from,a);
        const bool copied=!SDL_RenderCopy(renderer,from,nullptr,&dest);
        SDL_SetTextureAlphaMod(from,255);
        SDL_SetTextureBlendMode(from,SDL_BLENDMODE_NONE);
        if(!copied) return false;
    }
    if(const auto a=rest(.5f);a && !inside) {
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
    return !SDL_UpdateTexture(layer,nullptr,b.picture.interface.data(),320*4) && enlarge(layer,dest);
}
// The same for exploration. Here the ground and the party never move, so
// the original picture grows into the other one without a cross-fade.
void Display::stage_field(const app::WindowList* panes,bool translated) {
    auto& f=*field;
    const auto& s=running->state();
    const auto best=level(app::View::Field);
    const bool wanted=best!=app::Level::Flat;
    if(wanted) f.high=best==app::Level::High;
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
    if(!shaders->draw(f.picture,dest,f.depth*f.depth*(3-2*f.depth),f.high)) return false;
    ++field_frames;
    return !SDL_UpdateTexture(layer,nullptr,f.picture.interface.data(),320*4) && enlarge(layer,dest);
}
// Get ready for the 3D views and the CRT. The first time this changes the renderer, which
// holds play for a moment. If OpenGL fails the plain picture stays.
bool Display::choose_3d() {
    if(shaders) return true;
    if(rebuild(true)) return true;
    if(!quit) refused();
    return false;
}
void Display::refused() {
    if(phone) error(("Não foi possível ligar o 3D, que precisa de OpenGL ES 3. A imagem original continua.\n\nMotivo: "+refusal).c_str(),
                    ("The 3D views need OpenGL ES 3 and could not be turned on. The original picture stays.\n\nReason: "+refusal).c_str());
    else error(("Não foi possível ligar o 3D e o efeito CRT, que precisam de OpenGL 3.3. A imagem original continua.\n\nMotivo: "+refusal).c_str(),
                    ("The 3D views and the CRT effect need OpenGL 3.3 and could not be turned on. The original picture stays.\n\nReason: "+refusal).c_str());
}
// What a menu asks for. Without OpenGL a saved choice stays saved, and only
// what the player just turned on goes back, with a notice.
void Display::prepare_video(app::Menu& m) {
    if(shaders || !needs_shaders(m.preview_battle,m.preview_field,m.preview_tube)) return;
    const bool views=(m.preview_battle && !m.battle_3d) || (m.preview_field && !m.field_3d);
    const bool tube=host::tube && m.preview_tube!=app::Tube::Off && m.preview_tube!=m.tube;
    if(views || tube?choose_3d():rebuild(true)) return;
    m.preview_battle&=m.battle_3d;
    m.preview_field&=m.field_3d;
    if(tube) m.preview_tube=m.tube;
}
// Tell the menu what the automatic adjustment reduced.
void Display::lowered(app::Menu& m) const {
    const auto now=[&](app::View view,bool wanted) {
        return adjusts && settings.adjust && shaders && wanted?adjuster.limit(view,speed):app::Level::High;
    };
    m.battle_now=now(app::View::Battle,settings.battle_3d);
    m.field_now=now(app::View::Field,settings.field_3d);
    m.fine=!shaders || shaders->fine();
}
// Where the picture goes, centered.
std::optional<SDL_Rect> Display::viewport(app::PictureSize size) const {
    int width{},height{};
    if(SDL_GetRendererOutputSize(renderer,&width,&height)) return {};
    if(touching) {
        const auto free=arrange().picture;
        auto place=app::picture_area(free.w,free.h,size);
        place.x+=free.x;
        place.y+=free.y;
        return place;
    }
    SDL_Rect monitor{};
    if((SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN) &&
       !SDL_GetDisplayBounds(SDL_GetWindowDisplayIndex(window),&monitor)) {
        width=std::min(width,monitor.w);
        height=std::min(height,monitor.h);
    }
    return app::picture_area(width,height,size);
}
// Upright, the buttons lie below the picture, and a battle stays in the place
// of the picture. Held sideways, or without buttons, it fills the window.
std::optional<SDL_Rect> Display::room(const SDL_Rect& dest) const {
    int w{},h{};
    if(!touching || SDL_GetRendererOutputSize(renderer,&w,&h) || h<=w) return {};
    return dest;
}
// Uneven pixels shimmer when the scene moves. Enlarge to the next whole
// multiple with sharp pixels, then reduce that smoothly.
SDL_Texture* Display::sharp(SDL_Texture* from,const SDL_Rect& dest) {
    if(dest.w%320==0 && dest.h%224==0) return from;
    const SDL_Point by{(dest.w+319)/320,(dest.h+223)/224};
    if(!grown || by.x!=grown_by.x || by.y!=grown_by.y) {
        if(grown) SDL_DestroyTexture(grown);
        grown=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_TARGET,320*by.x,224*by.y);
        grown_by=by;
        if(grown) SDL_SetTextureScaleMode(grown,SDL_ScaleModeLinear);
    }
    // A card without this keeps the uneven pixels.
    if(!grown || SDL_SetRenderTarget(renderer,grown)) return from;
    SDL_BlendMode mode{};
    SDL_GetTextureBlendMode(from,&mode);
    SDL_SetTextureBlendMode(from,SDL_BLENDMODE_NONE);
    const bool copied=!SDL_RenderCopy(renderer,from,nullptr,nullptr);
    SDL_SetTextureBlendMode(from,mode);
    if(SDL_SetRenderTarget(renderer,nullptr) || !copied) return from;
    SDL_SetTextureBlendMode(grown,SDL_BLENDMODE_NONE);
    return grown;
}
bool Display::enlarge(SDL_Texture* from,const SDL_Rect& dest) {
    auto* t=sharp(from,dest);
    // Empty parts of the layer are black. Mixing them in as they are would
    // leave a dark edge around every window.
    if(t!=from && from==layer) SDL_SetTextureBlendMode(t,SDL_ComposeCustomBlendMode(
        SDL_BLENDFACTOR_ONE,SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,SDL_BLENDOPERATION_ADD,
        SDL_BLENDFACTOR_ONE,SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,SDL_BLENDOPERATION_ADD));
    return !SDL_RenderCopy(renderer,t,nullptr,&dest);
}
// The game's own picture in the chosen view, with the tube over it. The
// new panels and the notices come later and stay sharp.
bool Display::picture(const SDL_Rect& dest,const app::WindowList* panes) {
    const bool crt=host::tube && shaders && settings.tube!=app::Tube::Off,television=settings.tube==app::Tube::Television;
    if(shaders && battle && battle->staged) return draw_battle(dest) && (!crt || shaders->tube(dest,television,true));
    if(shaders && field && field->staged) return draw_field(dest) && (!crt || shaders->tube(dest,television,false));
    if(crt) {
        // A new panel hides an original window. Without this the window's
        // light would still glow around the panel. Its cut corners show what
        // lies behind.
        auto seen=pixels;
        if(panes) for(auto& p:*panes) {
            const bool panel=p.kind==app::WindowDraw::Kind::Panel;
            if(!panel && p.kind!=app::WindowDraw::Kind::Backing) continue;
            const int left=std::clamp(int(p.x),0,320),right=std::clamp(int(p.x+p.w),left,320);
            const int top=int(p.y),bottom=int(p.y+p.h);
            for(int y=std::max(0,top);y<std::min(224,bottom);++y) {
                const int cut=panel?std::max(0,app::panel_cut-std::min(y-top,bottom-1-y)):0;
                if(left+cut<right-cut)
                    std::fill(seen.begin()+320*y+left+cut,seen.begin()+320*y+right-cut,0xff000000u|(panel?0x03132b:p.color));
            }
        }
        return shaders->tube(seen,dest,television);
    }
    if(!shaders || !shaded) return sync_texture() && enlarge(texture,dest);
    ++shaded_frames;
    return shaders->draw(pixels,dest);
}
// A 3D view seldom needs the flat picture. Send it when something does.
bool Display::sync_texture() {
    if(!texture_old) return true;
    if(SDL_UpdateTexture(texture,nullptr,pixels.data(),320*4)) return false;
    texture_old=false;
    return true;
}
bool Display::draw(const Video& v,bool settled,const app::WindowList* panes) {
    const auto place=viewport();
    if(!place) return false;
    const auto dest=*place;
    if(!backdrop()) return false;
    if(!picture(dest,panes)) return false;
    if(shaders && battle && battle->staged) panes=battle->windowed?&battle->panes:nullptr;
    else if(shaders && field && field->staged) panes=field->windowed?&field->panes:nullptr;
    if(panes) {
        if(!sync_texture()) return false;
        artwork->windows(renderer,sharp(texture,dest),dest,*panes);
    }
    if(running && !held && !test && v.display()) {
        const auto now=Clock::now();
        if(settled && now<window_notice && artwork && app::free_exploration(*running)) {
            if(!sync_texture()) return false;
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
            auto place=[&](int x,int y,int w,int h) {
                auto across=[&](int v) {return dest.x+int(std::lround(v*dest.w/320.));};
                auto down=[&](int v) {return dest.y+int(std::lround(v*dest.h/224.));};
                return SDL_Rect{across(x),down(y),across(x+w)-across(x),down(y+h)-down(y)};
            };
            const auto box=place(badge_x,badge_y,20,8);
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
            if(SDL_RenderFillRect(renderer,&box)) return false;
            SDL_SetRenderDrawColor(renderer,255,255,255,255);
            for(int i=0;i<2;++i) for(int y=0;y<7;++y) for(int x=0;x<5;++x)
                if(glyphs[i?3:speed/2][y]&(16>>x)) {
                    const auto dot=place(badge_x+3+8*i+x,badge_y+y,1,1);
                    if(SDL_RenderFillRect(renderer,&dot)) return false;
                }
        }
    }
    if(touching) show_touch(playing_offers(settled));
    return true;
}
// Black around the picture. Where the buttons are, the color of the panels'
// own shadow.
bool Display::backdrop() {
    if(phone && (!screen_read || presented-screen_at>=60)) {
        if(auto now=host::screen(window)) screen=std::move(*now);
        screen_at=presented;
        screen_read=true;
    }
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    if(!touching) return !SDL_RenderClear(renderer);
    const auto free=arrange().picture;
    SDL_SetRenderDrawColor(renderer,2,5,15,255);
    if(SDL_RenderClear(renderer)) return false;
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    return !SDL_RenderFillRect(renderer,&free);
}
app::TouchLayout Display::arrange(app::Offers offers) const {
    int w{},h{};
    SDL_GetRendererOutputSize(renderer,&w,&h);
    constexpr double largest=1.35/25.4;     // inches, for the unit of a tablet
    return app::touch_layout(w,h,screen.dpi*largest,screen.holes,std::move(offers));
}
void Display::show_touch(app::Offers offers) {
    if(!touching || !artwork || !renderer) return;
    touch=arrange(std::move(offers));
    artwork->touch(renderer,touch,fingers);
}
// Between two steps of a walk the game is busy for a moment. Without a short
// memory the buttons that depend on it would blink.
app::Offers Display::playing_offers(bool settled) {
    const auto now=Clock::now();
    if(settled && running) {
        const auto& s=running->state();
        const bool free=app::free_exploration(*running);
        if(free) walking=now;
        if(settings.enhanced && text && (free || app::GameWindows::can_inspect(s))) inspecting=now;
        if(free && maps && maps->active() && app::dungeon(s.word(0xc640))) exploring=now;
    }
    const auto recent=[&](Clock::time_point at) {return now-at<std::chrono::milliseconds(300);};
    return app::play_offers(language,{recent(walking),settings.enhanced,settings.enhanced && recent(inspecting),
                                      recent(exploring),speed});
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
        adjuster.pause();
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
            if(keep(profile,next)) {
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
                if(keep(profile,next)) {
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
        while(!keep(profile,settings)) {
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
#ifdef PSII_TRIAL
    std::cout<<"In 3D, battles "<<staged_frames<<", exploration "<<field_frames<<std::endl;
#endif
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
