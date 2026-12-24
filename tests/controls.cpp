// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/display.h"
#include "app/preferences.h"
#include "app/replay.h"
#include "console/board.h"
#include "check.h"
#include <exception>
#include <fstream>
#include <functional>
#include <iostream>
#include <thread>

namespace psii {
// Drive the actual worker and compare it to the individual pins. Split
// some mixer calls between edges, as at a video frame boundary.
static void speaker_board(bool synchronous) {
    struct Sink final : Output {
        std::vector<Stereo> raw,heard;
        void speaker_sample(Time,Stereo r,Stereo h) override {
            raw.push_back(r);
            heard.push_back(h);
        }
    } worker,reference;
    SoundBus bus;
    bus.fm.reset(false);
    bus.psg.write(0x87);
    bus.psg.write(0x11);
    bus.psg.write(0x90);
    auto pins=bus;
    Timeline clock{.z80=never};
    std::uint64_t waits{};
    SoundWorker board(bus,clock,false,WorkerConfig{.synchronous=synchronous,.speaker=true,.wait_ns=&waits});
    Speaker speaker(pins.mixer,clock);
    Time fm=fm_step,psg=psg_step;
    auto emit=[&](Time time) {
        pins.mixer.advance(time,[&](Stereo raw){
            reference.speaker_sample(time,raw,speaker.sample());
        });
    };
    auto until=[&](Time end) {
        board.flush(end-1,worker,nullptr);
        board.finish_mix(end,worker);
        while(std::min(fm,psg)<end) {
            if(fm<=psg) {
                emit(fm);
                speaker.fm_edge(fm,pins.mixer);
                pins.mixer.fm=pins.fm.tick();
                fm+=fm_step;
            } else {
                emit(psg);
                speaker.psg_edge(psg,pins.mixer.psg);
                pins.mixer.psg=pins.psg.tick();
                psg+=psg_step;
            }
        }
        emit(end);
    };
    auto write=[&](Time time,unsigned port,unsigned byte) {
        until(time);
        bus.fm.write(port,std::uint8_t(byte));
        pins.fm.write(port,std::uint8_t(byte));
    };
    write(16801,0,43);
    write(17221,1,128);
    write(25201,0,42);
    write(25621,1,64);
    for(Time n=15;n<=2048;n+=7) until((n*715909+319)/320);
    CHECK(bus.mixer==pins.mixer && worker.raw==reference.raw);
    CHECK(worker.heard.size()>2000 && worker.heard==reference.heard);
    CHECK(worker.heard!=worker.raw);
    CHECK(synchronous ? waits==0 : waits>0);
}

struct DeliveryProof {
    using Block=std::array<Stereo,512>;
    static void read(Display& display,Block& out) {
        Display::callback(&display,reinterpret_cast<Uint8*>(out.data()),sizeof out);
    }
    static void boundaries(Display& display) {
        // The dummy device is still paused. Drive each callback ourselves.
        Block in{},out{};
        for(int i=0;i<512;++i) in[i]={std::int16_t(i+1),std::int16_t(-i-1)};
        display.enqueue(in);
        read(display,out);
        CHECK(in==out && !display.underruns && display.low_water==512);
        display.enqueue(std::span(in).first(511));
        read(display,out);
        CHECK(display.consumed==1023 && display.underruns==1 && display.missing==1);
        CHECK(std::equal(in.begin(),in.end()-1,out.begin()) && out.back()==Stereo{});
        CHECK(display.shortages[0].available==511 && display.shortages[0].requested==512);

        // A full queue can straddle the end of the ring. One more
        // sample must be refused before overwriting the unread prefix.
        auto& ring=display.ring;
        const auto start=ring.size()-123;
        for(unsigned i=0;i<ring.size();++i) ring[(start+i)%ring.size()]=in[i%in.size()];
        display.consumed=start;
        display.written=start+ring.size();
        bool rejected=false;
        try {display.enqueue(std::span(in).first(1));}
        catch(const std::runtime_error& e){rejected=std::string_view(e.what())=="Audio ring full";}
        CHECK(rejected);
        for(unsigned i=0;i<ring.size()/in.size();++i) {
            read(display,out);
            CHECK(in==out && display.underruns==1);
        }
        CHECK(display.written.load()==display.consumed.load());
        display.end_play();
        display.written+=1;
        read(display,out);
        CHECK(out[0]==in[0] && out[1]==Stereo{} && display.underruns==1 && display.missing==1);
    }
    static void benchmark(Display& display) {
        Block in{},out{};
        in.fill({1,-1});
        // Cross the producer history boundary before starving the queue.
        for(unsigned i=0;i<40;++i) display.enqueue(std::span(in).subspan(i*12,12));
        display.enqueue(std::span(in).last(32));
        auto config=display.sound_config();
        CHECK(config.speaker && config.wait_ns);
        *config.wait_ns=2500;
        read(display,out);
        CHECK(out==Block{} && display.consumed==512 && !display.underruns);
        // Withhold the next block. Muting must never hide the gap, even
        // if the producer has recovered by the time it observes it.
        for(unsigned i=0;i<18;++i) read(display,out);
        bool failed=false;
        try {display.enqueue(in,4);}
        catch(const std::runtime_error& e){failed=std::string_view(e.what())=="SDL audio underrun";}
        CHECK(failed && display.underruns==18 && display.missing==18*512);
        CHECK(display.low_water==0 && display.reported==16);
        for(unsigned i=0;i<display.reported;++i) {
            const auto& work=display.activity[i];
            CHECK(display.shortages[i].requested==512 && display.shortages[i].available==0);
            CHECK(work.frame==42 && work.rate==4 && work.sound_ns==2500);
            CHECK(work.frames==32 && work.elapsed>=work.waiting);
        }
    }
    static void exercise(Display& display) {
        std::array<Stereo,512> buffer{};
        // Empty queue outside a hold must be counted, even on a dummy device.
        Display::callback(&display,reinterpret_cast<Uint8*>(buffer.data()),sizeof buffer);
        CHECK(display.underruns==1);
        display.enqueue(buffer);
        display.enqueue(buffer);
        display.enqueue(buffer);
        display.enqueue(buffer);
        display.enqueue(buffer);
        display.enqueue(buffer);
        display.pause_for_storage();
        const auto at=display.consumed.load();
        const auto gaps=display.underruns.load();
        SDL_Delay(100);
        CHECK(display.consumed.load()==at && display.underruns.load()==gaps);
        CHECK(display.previous_callback==Display::Clock::time_point{});
        display.resume();
        CHECK(display.holds==1 && display.stopped_audio>=std::chrono::milliseconds(64));
        CHECK(display.since_hold==0);
        // The next observation must exclude all pre-hold frames.
        SDL_PauseAudioDevice(display.audio,1);
        display.consumed=display.written.load();
        read(display,buffer);
        display.enqueue(buffer);
        CHECK(display.activity[display.reported-1].frames==0);
    }
    // Volume works after the queue. Full volume may not touch a sample.
    static void loudness(Display& display) {
        Block in{},out{};
        for(int i=0;i<512;++i) in[i]={std::int16_t(i%2?-32768:32767),std::int16_t(i*64-16384)};
        auto hear=[&] {display.enqueue(in);read(display,out);return out;};
        CHECK(hear()==in && hear()==in);
        for(unsigned volume:{50u,0u,30u,100u}) {
            const auto before=out;
            display.change_volume(volume);
            const float start=display.gain,end=volume*volume/10000.f;
            hear();
            // The first sample barely moves, so a change never clicks.
            CHECK(std::abs(out[0].left-in[0].left*start)<=32768.f/900 && before.size()==out.size());
            for(int i=0;i<512;++i) CHECK(std::abs(out[i].left)<=std::abs(int(in[i].left)) && std::abs(out[i].right)<=std::abs(int(in[i].right)));
            hear();hear();
            CHECK(display.gain==end);
            for(int i=0;i<512;++i) CHECK(std::abs(out[i].left-in[i].left*end)<=.51f && std::abs(out[i].right-in[i].right*end)<=.51f);
            if(!volume) CHECK(out==Block{});
        }
        CHECK(hear()==in && !display.underruns);
        // A player who starts with a low volume never hears a loud start.
        display.consumed=display.written=0;
        display.change_volume(10);
        display.gain=1;
        hear();
        CHECK(std::abs(out[0].left)<=328 && display.gain==.01f);
    }
    // Every size keeps sharp pixels. Without OpenGL a saved tube stays in
    // the settings and the plain picture stays on screen.
    static void sizes(Display& display) {
        for(unsigned i=0;i<display.pixels.size();++i) display.pixels[i]=0xff000000u|i*2654435761u>>8;
        CHECK(!SDL_UpdateTexture(display.texture,nullptr,display.pixels.data(),320*4));
        for(auto [w,h]:{std::pair{960,672},{1000,700},{1920,1080},{700,1100},{320,224}})
            for(auto size:{app::PictureSize::Exact,app::PictureSize::Fit,app::PictureSize::Television}) {
                SDL_SetWindowSize(display.window,w,h);
                SDL_PumpEvents();
                CHECK(display.drawable());
                auto config=display.settings;
                config.size=size;
                config.tube=app::Tube::Monitor;
                display.configure(config);
                CHECK(!display.shaders && display.settings.tube==app::Tube::Monitor);
                CHECK(!SDL_UpdateTexture(display.texture,nullptr,display.pixels.data(),320*4));
                const auto at=display.viewport();
                CHECK(at && !SDL_RenderClear(display.renderer) && display.picture(*at,nullptr));
                std::vector<std::uint32_t> seen(at->w*at->h);
                CHECK(!SDL_RenderReadPixels(display.renderer,&*at,SDL_PIXELFORMAT_ARGB8888,seen.data(),at->w*4));
                if(at->w<640) continue; // below two output pixels some fall between
                for(int y=0;y<224;++y) for(int x=0;x<320;++x) {
                    const auto a=seen[int((y+.5)*at->h/224)*at->w+int((x+.5)*at->w/320)],b=display.pixels[320*y+x];
                    for(int bit:{0,8,16}) CHECK(std::abs(int(a>>bit&255)-int(b>>bit&255))<=2);
                }
            }
    }
    // No graphics card here. A refused change must leave a working window
    // with the same picture, and never touch sound or input. The real
    // renderers have their own program, graphics_checks.
    static void renderers(Display& display) {
        using app::Backend;
        auto picture=[&] {
            const auto at=display.viewport();
            CHECK(at && at->w==960 && at->h==672);
            CHECK(!SDL_RenderCopy(display.renderer,display.texture,nullptr,&*at));
            std::vector<std::uint32_t> seen(at->w*at->h);
            CHECK(!SDL_RenderReadPixels(display.renderer,&*at,SDL_PIXELFORMAT_ARGB8888,seen.data(),at->w*4));
            for(int y=0;y<at->h;++y) for(int x=0;x<at->w;++x)
                CHECK((seen[y*at->w+x]^display.pixels[y/3*320+x/3])<<8==0);
        };
        CHECK(display.backend==Backend::Software && !display.shaders);
        for(unsigned i=0;i<display.pixels.size();++i) display.pixels[i]=0xff000000u|i*2654435761u>>8;
        CHECK(!SDL_SetRenderDrawBlendMode(display.renderer,SDL_BLENDMODE_BLEND));
        const auto audio=display.audio;
        const auto* window=display.window;
        for(int i=0;i<2;++i) {
            CHECK(!display.rebuild(true));
            CHECK(display.backend==Backend::Software && !display.shaders && display.artwork);
            SDL_BlendMode mode{};
            CHECK(!SDL_GetRenderDrawBlendMode(display.renderer,&mode) && mode==SDL_BLENDMODE_BLEND);
            CHECK(display.audio==audio && display.window==window && !display.held && !display.holds && !display.quit);
            picture();
        }
        // Spoil the texture, so only the recovery can bring it back.
        const std::vector<std::uint32_t> noise(320*224,0xff123456);
        CHECK(!SDL_UpdateTexture(display.texture,nullptr,noise.data(),320*4));
        SDL_Event reset{};
        reset.type=SDL_RENDER_TARGETS_RESET;
        CHECK(SDL_PushEvent(&reset)==1);
        Options options;
        const auto* renderer=display.renderer;
        CHECK(!display.poll(options) && display.renderer==renderer && !display.quit);
        picture();
        // A held change of renderer waits for flush(), as fullscreen does.
        display.playing=true;
        display.hold();
        CHECK(!display.rebuild(true) && display.held && display.holds==1);
        display.resume();
        CHECK(!display.held);
        display.playing=false;
        SDL_PauseAudioDevice(display.audio,1);
    }
    static app::Language spoken(const Display& display) {return display.language;}
    // The same program as on a phone, with its buttons on a dummy window.
    static void hold_phone(Display& display,bool on,int w=1560,int h=720) {
        SDL_SetWindowSize(display.window,on?w:960,on?h:672);
        SDL_FlushEvent(SDL_WINDOWEVENT);
        display.phone=display.touching=on;
        display.focused=true;
        display.pad=false;
        display.touch={};
        display.fingers={};
        if(on) display.show_touch(app::play_offers(display.language,{true,true,true,true,display.speed}));
    }
    static SDL_Event finger(const Display& display,unsigned key,bool down) {
        const auto& l=display.touch;
        const bool way=key<app::AKey;
        const auto& r=way?l.pad:l.at[key];
        float x=r.x+r.w/2,y=r.y+r.h/2;
        if(way) (key<app::LeftKey?y:x)+=(key==app::UpKey || key==app::LeftKey?-1:1)*r.w/3;
        SDL_Event e{};
        e.tfinger={Uint32(down?SDL_FINGERDOWN:SDL_FINGERUP),0,1,SDL_FingerID(key+1),x/l.w,y/l.h,0,0,1,0};
        return e;
    }
    static void glass(Display& display) {
        using namespace app;
        const auto whole=display.viewport();
        // Windows has nothing of this.
        CHECK(!display.phone && !display.touching && !display.event(finger(display,CKey,true)) && !display.touch.w);
        hold_phone(display,true);
        const auto beside=display.viewport();
        CHECK(whole && beside && beside->h==672 && display.touch.w==1560 && display.touch.unit>0);
        CHECK(beside->x>=display.touch.pad.x+display.touch.pad.w);

        Menu menu;
        auto last=Display::Clock::now();
        const auto draw=[&] {display.draw_menu(menu,last);};
        const auto down=[&](unsigned key) {return display.menu_event(finger(display,key,true),menu);};
        const auto up=[&](unsigned key) {CHECK(display.menu_event(finger(display,key,false),menu)==Intent::None);};
        const auto tap=[&](unsigned key) {const auto got=down(key);up(key);return got;};
        SDL_Event back{};
        back.type=SDL_KEYDOWN;
        back.key.keysym.sym=SDLK_AC_BACK;
        back.key.keysym.scancode=SDL_SCANCODE_AC_BACK;
        const auto system_back=[&] {return display.menu_event(back,menu);};
        menu.open(Page::Start);
        draw();
        CHECK(menu.touch && menu.phone && menu.area);
        CHECK(tap(AKey)==Intent::Language && tap(BKey)==Intent::None && tap(StartKey)==Intent::None);
        CHECK(system_back()==Intent::None && menu.page==Page::Start && !display.quit && display.touching);
        CHECK(tap(DownKey)==Intent::None && menu.start.action()==StartAction::SelectRom);
        tap(DownKey);
        CHECK(menu.start.action()==StartAction::Options && tap(CKey)==Intent::None && menu.page==Page::Categories);
        CHECK(system_back()==Intent::None && menu.page==Page::Start);
        tap(CKey);
        draw();
        // A thumb that opens a page does not move its cursor.
        tap(CKey);
        CHECK(menu.page==Page::Rules);
        tap(BKey);
        CHECK(menu.page==Page::Categories);
        for(int i=0;i<3;++i) tap(DownKey);
        CHECK(tap(CKey)==Intent::None && menu.page==Page::Text);       // no gamepad here
        tap(RightKey);
        CHECK(menu.draft_language!=menu.language && tap(CKey)==Intent::ApplyText);
        tap(BKey);
        CHECK(menu.page==Page::Categories && menu.draft_language==menu.language);
        menu.editing_pad=true;
        menu.open(Page::Controls);
        tap(DownKey);
        draw();
        // A capture waits for the gamepad. The glass can only give it up.
        menu.connected=true;
        menu.press(Key::Confirm);
        CHECK(menu.capture_time>0);
        draw();
        CHECK(tap(DownKey)==Intent::None && menu.capture_time>0);
        tap(BKey);
        CHECK(!menu.capture_time && menu.page==Page::Controls);
        menu.connected=true;
        menu.press(Key::Confirm);
        CHECK(menu.capture_time>0);
        CHECK(system_back()==Intent::None && !menu.capture_time && menu.page==Page::Controls);

        // Play reads the same bits as from a pad, and none of the menu's.
        display.block_held();
        display.show_touch(play_offers(display.language,{true,true,true,true,1}));
        const auto game=[&](unsigned key,bool on) {auto e=finger(display,key,on);CHECK(SDL_PushEvent(&e)==1);};
        Options options;
        CHECK(!display.poll(options));
        for(unsigned key=UpKey;key<=StartKey;++key) {
            game(key,true);
            CHECK(display.poll(options)==1u<<key && display.poll(options)==1u<<key);
            game(key,false);
            CHECK(!display.poll(options));
            game(key,true);game(key,false);
            CHECK(display.poll(options)==1u<<key && !display.poll(options));
        }
        game(LeftKey,true);game(CKey,true);
        CHECK(display.poll(options)==(4|64));
        game(LeftKey,false);game(CKey,false);
        CHECK(!display.poll(options));
        for(unsigned speed:{2,4,1}) {
            game(SpeedKey,true);game(SpeedKey,false);
            CHECK(!display.poll(options) && display.speed==speed);
        }
        // Another program in front, and a phone that turns.
        game(RightKey,true);
        CHECK(display.poll(options)==8);
        SDL_Event e{};
        e.type=SDL_WINDOWEVENT;
        e.window.event=SDL_WINDOWEVENT_FOCUS_LOST;
        display.event(e);
        CHECK(!display.poll(options));
        e.window.event=SDL_WINDOWEVENT_FOCUS_GAINED;
        display.event(e);
        CHECK(!display.poll(options));
        game(RightKey,false);game(RightKey,true);
        CHECK(display.poll(options)==8);
        const auto old=finger(display,CKey,true);
        SDL_SetWindowSize(display.window,720,1560);
        CHECK(!display.poll(options) && !display.touch.w);
        CHECK(!display.event(old));
        display.show_touch(play_offers(display.language,{true,true,true,true,1}));
        CHECK(display.touch.h==1560 && display.viewport()->w<=720 && display.viewport()->y+display.viewport()->h<=display.touch.pad.y);
        display.fingers={};
        game(CKey,true);
        CHECK(display.poll(options)==64);

        // A keyboard or a gamepad hides the buttons. The first touch only
        // brings them back.
        const auto press=[&](SDL_Scancode code) {
            SDL_Event k{};
            k.type=SDL_KEYDOWN;
            k.key.keysym.scancode=code;
            k.key.keysym.sym=SDL_GetKeyFromScancode(code);
            return display.event(k);
        };
        CHECK(!press(SDL_SCANCODE_VOLUMEUP) && !press(SDL_SCANCODE_AUDIOPLAY) && !press(SDL_SCANCODE_UNKNOWN) && display.touching);
        CHECK(press(SDL_SCANCODE_X) && !display.touching && !display.poll(options));
        CHECK(display.viewport()->y+display.viewport()->h/2==780);     // the middle of the glass
        game(CKey,false);
        CHECK(!display.poll(options) && !display.touching);
        game(SpeedKey,true);
        CHECK(!display.poll(options) && display.touching && display.speed==1);
        display.show_touch(play_offers(display.language,{true,true,true,true,1}));
        CHECK(!display.poll(options));
        game(SpeedKey,false);game(SpeedKey,true);
        CHECK(!display.poll(options) && display.speed==2);
        display.speed=1;

        SDL_VirtualJoystickDesc desc{};
        desc.version=SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        desc.type=SDL_JOYSTICK_TYPE_GAMECONTROLLER;
        desc.vendor_id=0x1234;
        desc.product_id=0x5678;
        desc.nbuttons=SDL_CONTROLLER_BUTTON_MAX;
        desc.naxes=SDL_CONTROLLER_AXIS_MAX;
        const auto id=SDL_JoystickAttachVirtualEx(&desc);
        CHECK(id>=0 && !display.poll(options) && display.controller && display.touching);
        auto* stick=SDL_JoystickOpen(id);
        const auto controller=[&](SDL_GameControllerButton button,bool on) {
            CHECK(!SDL_JoystickSetVirtualButton(stick,button,on));
            SDL_JoystickUpdate();
        };
        display.place(menu);
        menu.open(Page::Categories);
        menu.category.reset(3);
        display.place(menu);
        CHECK(menu.connected && menu.category.selected()==3);
        controller(SDL_CONTROLLER_BUTTON_B,true);
        CHECK(display.poll(options)==64 && !display.touching && display.pad);
        controller(SDL_CONTROLLER_BUTTON_B,false);
        CHECK(!display.poll(options));
        game(SpeedKey,false);game(SpeedKey,true);
        CHECK(!display.poll(options) && display.touching && !display.pad && display.speed==1);
        CHECK(!SDL_JoystickSetVirtualAxis(stick,SDL_CONTROLLER_AXIS_LEFTX,-32000));
        SDL_JoystickUpdate();
        CHECK(display.poll(options)==4 && !display.touching);
        SDL_JoystickClose(stick);
        CHECK(!SDL_JoystickDetachVirtual(id));
        CHECK(!display.poll(options) && !display.controller);
        display.place(menu);
        CHECK(!menu.connected && menu.category.selected()==4);
        std::cout<<"Buttons on the glass: menus, play, focus, turning and other devices verified\n";
    }
    // Android's part, from a thread of its own as on a phone: act once the
    // display stands still and then give the window back, whatever happened.
    class System {
        std::exception_ptr failure;
        std::thread thread;
    public:
        System(Display& d,std::function<void()> outside,std::vector<SDL_Event> after={}):thread([=,this,&d] {
            try {
                for(int i=0;i<2000 && !d.aside;++i) SDL_Delay(5);
                CHECK(d.aside);
                outside();
            } catch(...) {failure=std::current_exception();}
            host::away=false;
            tell(SDL_APP_DIDENTERFOREGROUND);
            while(d.aside) SDL_Delay(1);
            for(auto e:after) SDL_PushEvent(&e);
        }) {}
        ~System() {if(thread.joinable()) thread.join();}
        void done() {
            thread.join();
            if(failure) std::rethrow_exception(failure);
        }
        static void tell(Uint32 type) {
            SDL_Event e{};
            e.type=type;
            SDL_PushEvent(&e);
        }
    };
    static void leaving(Display& display,const std::filesystem::path& dir) {
        using namespace app;
        // The sound fades by itself, even while the game is busy. Then it
        // takes nothing from the queue and its silence is no gap.
        Block in{},out{};
        in.fill({20000,-20000});
        const auto falls=[&](bool down) {
            for(int i=1;i<512;++i) if(down?out[i].left>out[i-1].left:out[i].left<out[i-1].left) return false;
            return true;
        };
        for(int i=0;i<3;++i) display.enqueue(in);
        read(display,out);
        CHECK(in==out);
        host::away=true;
        read(display,out);
        CHECK(falls(true) && out[0].left>19900 && out[511].left<10000);
        read(display,out);
        CHECK(falls(true) && out[511]==Stereo{} && !display.gain && display.consumed==3*512);
        display.enqueue(in);
        for(int i=0;i<3;++i) {read(display,out);CHECK(out==Block{});}
        CHECK(display.consumed==3*512 && !display.underruns && !display.missing);
        host::away=false;
        read(display,out);
        CHECK(falls(false) && out[0].left<100 && out[511].left>10000 && display.consumed==4*512 && !display.underruns);
        // An empty queue is no gap either, and a full one no reason to wait.
        display.gain=1;
        host::away=true;
        read(display,out);
        CHECK(out==Block{} && !display.underruns);
        display.playing=true;
        for(int i=0;i<10;++i) display.enqueue(in);
        host::away=false;
        display.playing=false;
        display.consumed=display.written.load();

        // From here on with the device of the test, in play at 1x.
        Options options;
        hold_phone(display,true);
        display.block_held();
        for(int i=0;i<7;++i) display.enqueue(in);
        CHECK(display.playing);
        const auto game=[&](unsigned key,bool on) {auto e=finger(display,key,on);CHECK(SDL_PushEvent(&e)==1);};
        game(RightKey,true);
        CHECK(display.poll(options)==8);
        const auto pictures=display.presented;
        std::uint64_t queue{};
        auto since=Display::Clock::now();
        host::away=true;
        {
            System android(display,[&] {
                queue=display.consumed;
                game(CKey,true);game(CKey,false);game(SpeedKey,true);game(SpeedKey,false);
                SDL_Delay(100);
                CHECK(display.held && display.consumed==queue && display.presented==pictures);
            });
            CHECK(display.drawable());
            android.done();
        }
        CHECK(Display::Clock::now()-since>=std::chrono::milliseconds(100) && !display.held && !display.aside);
        // Nothing pressed meanwhile counts, and a thumb that never left the
        // glass has to come back first.
        CHECK(!display.poll(options) && display.speed==1 && !display.quit);
        game(RightKey,false);game(RightKey,true);
        CHECK(display.poll(options)==8);
        game(RightKey,false);
        CHECK(!display.poll(options));
        // SDL's own news, when only the drawing surface is lost.
        since=Display::Clock::now();
        {
            System android(display,[] {SDL_Delay(50);});
            System::tell(SDL_APP_WILLENTERBACKGROUND);
            System::tell(SDL_APP_DIDENTERBACKGROUND);
            CHECK(!display.poll(options));
            android.done();
        }
        CHECK(!display.poll(options) && !display.left() && Display::Clock::now()-since>=std::chrono::milliseconds(50));
        // A pause of the player's own stays one.
        display.hold();
        host::away=true;
        {
            System android(display,[] {});
            CHECK(display.drawable());
            android.done();
        }
        CHECK(display.held);
        display.resume();

        // Choices that wait for a stop of the game are on disk by then.
        std::filesystem::create_directories(dir);
        const auto file=dir/"launcher.txt";
        Settings before;
        before.language=Language::English;
        before.gameplay=options;
        display.configure(before);
        const auto leave=[&](std::function<void()> outside) {
            host::away=true;
            System android(display,std::move(outside));
            CHECK(display.drawable());
            android.done();
        };
        options.encounters=Options::half;
        display.speed=2;
        leave([&] {CHECK(!exists(file));});      // nobody said where they go
        display.remember(dir,options);
        display.settings.enhanced=display.windows_changed=true;
        display.pending_controls=display.settings.bindings;
        std::swap(display.pending_controls->controller[AKey],display.pending_controls->controller[BKey]);
        auto expected=display.settings;
        expected.gameplay=options;
        expected.speed=2;
        expected.bindings=*display.pending_controls;
        leave([&] {CHECK(read_profile(dir)==expected);});
        CHECK(display.needs_flush() && display.windows_changed && display.pending_controls);
        display.hold();
        display.flush(dir,options,true);
        CHECK(read_profile(dir)==expected && display.settings==expected && !display.needs_flush());
        // Nothing new writes nothing, and unreadable choices stay as they are.
        CHECK(std::filesystem::remove(file));
        leave([&] {CHECK(!exists(file));});
        display.settings.unread=display.display_changed=true;
        leave([&] {CHECK(!exists(file));});
        display.settings.unread=display.display_changed=false;

        // Android can also end the program there. No picture and no question.
        host::away=true;
        {
            System android(display,[] {System::tell(SDL_QUIT);while(SDL_HasEvent(SDL_QUIT)) SDL_Delay(1);});
            CHECK(!display.drawable() && display.quit && !display.ask("","",""));
            display.error("","The window is gone");
            android.done();
        }
        std::cout<<"Leaving: sound, pictures, input, choices and the end verified\n";
    }
};
}
psii::app::Language spoken(const psii::Display& display) {return psii::DeliveryProof::spoken(display);}
void hold_phone(psii::Display& display,bool on) {psii::DeliveryProof::hold_phone(display,on);}
void tap(psii::Display& display,unsigned key) {
    for(bool down:{true,false}) {
        auto e=psii::DeliveryProof::finger(display,key,down);
        CHECK(SDL_PushEvent(&e)==1);
    }
}
// Leave once the events so far were handled. Tap the key after coming back.
// Call the result at the end.
std::function<void()> leave(psii::Display& display,std::function<void()> outside,unsigned key) {
    using namespace psii;
    std::vector<SDL_Event> after{DeliveryProof::finger(display,key,true),DeliveryProof::finger(display,key,false)};
    DeliveryProof::System::tell(SDL_APP_WILLENTERBACKGROUND);
    DeliveryProof::System::tell(SDL_APP_DIDENTERBACKGROUND);
    auto system=std::make_shared<DeliveryProof::System>(display,std::move(outside),std::move(after));
    return [system] {system->done();};
}

namespace {
using namespace psii;
namespace fs=std::filesystem;

void write(const fs::path& path,const std::string& bytes) {
    std::ofstream out(path,std::ios::binary);
    out<<bytes;
    out.close();
    CHECK(out);
}

void manifests(const fs::path& dir) {
    const auto path=dir/"input.txt";
    auto blank=blank_save();
    auto header=[&](std::string_view id,const Image& image) {
        return "rom "+std::string(id)+"\ncart "+sha256(image)+"\ntiming ntsc-v1\npower 0\n";
    };
    auto rejected=[&](std::string_view id,const std::string& text,const Image& image) {
        write(path,text);
        bool refused=false;
        try { Replay::load(path,image,id); }
        catch(const std::runtime_error&) {refused=true;}
        CHECK(refused);
    };

    const std::string version="psiimodern-recording 1\n", local="psiimodern-input 1\n";
    auto v1=version+header(rev_a,blank);
    write(path,v1+"pad 0 S\nend 1\n");
    const auto reference=Replay::load(path,blank,rev_a);
    CHECK(reference.original() && reference.at(0)==128 && !reference.at(1));
    CHECK(reference.options_at(0)==Options{} && reference.options_at(1)==Options{});
    rejected(first_us,v1+"end 1\n",blank);
    rejected(first_us,version+header(first_us,blank)+"end 1\n",blank);
    rejected(rev_a,v1+"options normal 1 1\nend 1\n",blank);
    rejected(rev_a,v1+"set 1 half 2 1\nend 2\n",blank);

    for(auto id:{first_us,rev_a}) {
        const auto prefix=local+header(id,blank);
        const auto base=prefix+"options normal 1 1\n";
        write(path,base+"end 1\n");
        CHECK(Replay::load(path,blank,id).original());
        write(path,prefix+"options off 2 1\npad 0 URCS\npad 3 B\nset 3 half 4 2\n"
                          "set 7 normal 1 1\npad 8 -\nend 9\n");
        const auto input=Replay::load(path,blank,id);
        CHECK(!input.original() && input.limit==9);
        for(unsigned i=0;i<=9;++i) {
            const auto expected=i<3 ? Options{0,2,1} : i<7 ? Options{2,4,2} : Options{};
            CHECK(input.options_at(i)==expected);
            CHECK(input.at(i)==(i<3?201:i<8?32:0));
        }
        write(path,base+"set 1 off 2 4\nend 2\n");
        CHECK(!Replay::load(path,blank,id).original());
        rejected(id==rev_a?first_us:rev_a,base+"end 1\n",blank);
        rejected(id,base+"end 1\n",Image{});
        rejected(id,prefix+"end 1\n",blank);
        rejected(id,prefix+"options normal 3 1\nend 1\n",blank);
        for(auto row:{"set 0 half 1 1","set 3 half 1 1","set 2 normal 1 1","set 1 off 2 1\nset 1 half 1 1",
                      "set 2 off 1 1\nset 1 half 2 4","set 2 off 1 1\npad 1 A","set 1 half 1 1\npad 1 B",
                      "pad 2 A\nset 1 half 1 1","set 01 off 1 1","set 1 low 2 4","set 1 off 2 0",
                      "set 1 half 2 4 ","set 2  half 2 4","set 2 off 04 1","pad 1 UD","pad 2 LR",
                      "pad 1 BA","pad 1 AA","pad 1 X","pad 1 -","pad 3 C","pad 1 S\npad 1 B",
                      "pad 1 B\npad 2 B","pad 4294967296 B","reset 1"})
            rejected(id,base+row+"\nend 3\n",blank);
        for(auto end:{"end 0\n","end 03\n","end 3","end 3\n\n","end 3\r\n","end 3\npad 4 B\n"})
            rejected(id,base+end,blank);
        for(auto field:{"ntsc-v1","power 0","rom ","cart ","psiimodern-input 1"}) {
            auto changed=base;
            changed.at(changed.find(field))='?';
            rejected(id,changed+"end 3\n",blank);
        }
        auto conflict=Image{};
        conflict[1023]=1;
        rejected(id,local+header(id,conflict)+"options off 1 1\nend 1\n",conflict);
    }
    rejected("unknown",local+header("unknown",blank)+"options normal 1 1\nend 1\n",blank);
}

void preferences(const fs::path& dir) {
    CHECK(read_options(dir)==Options{});
    for(auto text:{"","psiimodern-options 2\noff 2 4\n","psiimodern-options 1\n",
                   "psiimodern-options 1\nrare 4 2\n","psiimodern-options 1\nhalf 2 8\n",
                   "psiimodern-options 1\nhalf 2 4","psiimodern-options 1\nhalf 2 4\nextra\n"}) {
        write(dir/"options.txt",text);
        CHECK(read_options(dir)==Options{});
    }
    for(unsigned rate=0;rate<5;++rate)
        for(unsigned exp:{1u,2u,4u}) for(unsigned meseta:{1u,2u,4u}) {
            const Options choice{rate,exp,meseta};
            CHECK(write_options(dir,choice));
            CHECK(read_options(dir)==choice);
        }
    for(unsigned speed:{0,1,2}) for(unsigned a:{2,3,4}) for(bool run:{false,true}) {
        Options value{4,2,4,a,run};
        value.battle=speed;
        CHECK(write_options(dir,value) && read_options(dir)==value);
        value.held=true;
        CHECK(write_options(dir,value) && !read_options(dir).held);
    }
    CHECK((parse_options("half 1 1 4440")==Options{2,1,1,4,false}));
    CHECK((parse_options("quarter 2 4 3331")==Options{4,2,4,3,true}));
    CHECK((parse_options("quarter 2 4 3421")==Options{4,2,4,2,true}));
    CHECK(!parse_options("normal 1 1 fast entry") && !parse_options("normal 1 1 turbo"));
    CHECK(!parse_options("normal 1 1 30x") && !parse_options("normal 1 1 32"));
    CHECK(!parse_options("quarter 1 1 1230") && !parse_options("quarter 1 1 2342"));
    const auto previous=read_options(dir);
    CHECK(!write_options(dir,{5,1,1}) && !write_options(dir,{2,8,4}) && !write_options(dir,{3,4,0}));
    CHECK(read_options(dir)==previous);
}

void press(SDL_Keycode key,bool repeat=false,Uint16 mod=0) {
    SDL_Event event{};
    event.type=SDL_KEYDOWN;
    event.key.keysym.sym=key;
    event.key.keysym.scancode=SDL_GetScancodeFromKey(key);
    event.key.repeat=repeat;
    event.key.keysym.mod=mod;
    CHECK(SDL_PushEvent(&event)==1);
}

void controls(const fs::path& dir) {
    // Dummy devices exercise SDL events and the actual window title. No
    // observation here establishes gamepad feel or audio delivery.
    CHECK(SDL_setenv("SDL_VIDEODRIVER","dummy",1)==0);
    CHECK(SDL_setenv("SDL_AUDIODRIVER","dummy",1)==0);
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT,"0x1234/0x5678");
    Options selected;
    { Display isolated(false);DeliveryProof::boundaries(isolated); }
    { Display isolated(false);DeliveryProof::exercise(isolated); }
    { Display isolated(false);DeliveryProof::renderers(isolated); }
    { Display isolated(false);DeliveryProof::loudness(isolated); }
    { Display isolated(false);DeliveryProof::sizes(isolated); }
    { Display isolated(false);DeliveryProof::glass(isolated); }
    { Display isolated(false);DeliveryProof::leaving(isolated,dir/"leaving"); }
    {
        Display display(false);
        SDL_VirtualJoystickDesc desc{};
        desc.version=SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        desc.type=SDL_JOYSTICK_TYPE_GAMECONTROLLER;
        desc.vendor_id=0x1234;
        desc.product_id=0x5678;
        desc.nbuttons=SDL_CONTROLLER_BUTTON_MAX;
        desc.naxes=SDL_CONTROLLER_AXIS_MAX;
        auto id=SDL_JoystickAttachVirtualEx(&desc);
        CHECK(id>=0 && SDL_IsGameController(id));
        auto pad=SDL_JoystickOpen(id);
        CHECK(pad && !display.poll(selected));
        auto attached=SDL_GameControllerFromInstanceID(SDL_JoystickInstanceID(pad));
        CHECK(attached && SDL_GameControllerGetJoystick(attached)==pad);
        // SDL stages virtual changes until a joystick update. Publish the
        // fixture first and check both the raw and mapped button. The
        // player still has exactly one poll to report the correct bits.
        auto inject=[&](SDL_GameControllerButton button,Uint8 value) {
            CHECK(!SDL_JoystickSetVirtualButton(pad,button,value));
            SDL_JoystickUpdate();
            CHECK(SDL_JoystickGetButton(pad,button)==value);
            CHECK(SDL_GameControllerGetButton(attached,button)==value);
        };
        for(auto [button,bit]:{std::pair{SDL_CONTROLLER_BUTTON_X,16},
                              std::pair{SDL_CONTROLLER_BUTTON_A,32},
                              std::pair{SDL_CONTROLLER_BUTTON_B,64}}) {
            inject(button,SDL_PRESSED);
            const auto bits=display.poll(selected);
            if(bits!=bit) std::cerr<<"Virtual "<<SDL_GameControllerGetStringForButton(button)
                                  <<" expected "<<bit<<" received "<<unsigned(bits)<<"\n";
            CHECK(bits==bit);
            inject(button,SDL_RELEASED);
            CHECK(!display.poll(selected));
        }
        auto stick=[&](int x,int y,int expected) {
            CHECK(!SDL_JoystickSetVirtualAxis(pad,SDL_CONTROLLER_AXIS_LEFTX,x));
            CHECK(!SDL_JoystickSetVirtualAxis(pad,SDL_CONTROLLER_AXIS_LEFTY,y));
            SDL_JoystickUpdate();
            CHECK(SDL_JoystickGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTX)==x);
            CHECK(SDL_JoystickGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTY)==y);
            CHECK(display.poll(selected)==expected);
        };
        stick(8000,-8000,0);
        stick(8001,0,8);
        stick(-32768,5000,4);
        stick(12000,-25000,1);
        stick(0,32767,2);
        inject(SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_PRESSED);
        CHECK(display.poll(selected)==1);
        inject(SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_RELEASED);
        SDL_Event focus{};
        focus.type=SDL_WINDOWEVENT;
        for(auto change:{SDL_WINDOWEVENT_FOCUS_LOST,SDL_WINDOWEVENT_FOCUS_GAINED}) {
            focus.window.event=change;
            CHECK(SDL_PushEvent(&focus)==1);
            CHECK(!display.poll(selected));
        }
        stick(0,-32000,0);
        stick(0,0,0);
        stick(0,-32000,1);
        stick(0,0,0);
        inject(SDL_CONTROLLER_BUTTON_A,SDL_PRESSED);
        stick(-16000,0,36);
        stick(0,0,32);
        auto verify=[&](Options value,std::string_view title) {
            const auto held=display.poll(selected);
            if(held!=32 || selected!=value)
                std::cerr<<"Expected "<<title<<", held "<<unsigned(held)<<" selected "<<selected.encounters
                         <<" "<<selected.experience<<" "<<selected.meseta<<"\n";
            CHECK(held==32 && selected==value);
            display.title(selected);
            auto window=SDL_GetWindowFromID(1);
            CHECK(window && SDL_GetWindowTitle(window)==title);
        };
        press(SDLK_F2);
        press(SDLK_F2,true);
        press(SDLK_F4,false,KMOD_ALT);
        press(SDLK_F3,false,KMOD_CTRL);
        verify({2,1,1},"PSIIModern | Encounters 1/2");
        press(SDLK_F2);
        press(SDLK_F3);
        press(SDLK_F4);
        press(SDLK_F4);
        verify({3,2,4},"PSIIModern | Encounters 2x | EXP 2x | Meseta 4x");
        press(SDLK_F2);
        press(SDLK_F3);
        press(SDLK_F4);
        press(SDLK_F5,true);
        verify({0,4,1},"PSIIModern | Encounters Off | EXP 4x");
        press(SDLK_F2);
        verify({4,4,1},"PSIIModern | Encounters 25% | EXP 4x");
        press(SDLK_F2);
        press(SDLK_F3);
        verify({},"PSIIModern");
        press(SDLK_F2);
        press(SDLK_F3);
        press(SDLK_F4);
        press(SDLK_TAB);
        press(SDLK_TAB,true);
        verify({2,2,2},"PSIIModern | Encounters 1/2 | EXP 2x | Meseta 2x | Speed 2x");
        press(SDLK_TAB);
        verify(selected,"PSIIModern | Encounters 1/2 | EXP 2x | Meseta 2x | Speed 4x");
        CHECK(display.speed==4);
        display.flush(dir,selected,true);
        CHECK(app::read_profile(dir).speed==4 && app::read_profile(dir).gameplay==selected);
        app::Settings quiet;
        quiet.language=app::Language::English;
        quiet.reduce_flashes=true;
        quiet.speed=4;
        display.configure(quiet);
        press(SDLK_F5);
        verify({},"PSIIModern");
        CHECK(display.reduce_flashes());
        press(SDLK_F4);
        verify({1,1,2},"PSIIModern | Meseta 2x");
        CHECK(write_options(dir,selected));
        SDL_JoystickClose(pad);
        CHECK(SDL_JoystickDetachVirtual(id)==0);
        CHECK(!display.poll(selected));
        id=SDL_JoystickAttachVirtualEx(&desc);
        CHECK(id>=0);
        pad=SDL_JoystickOpen(id);
        CHECK(pad && !SDL_JoystickSetVirtualButton(pad,SDL_CONTROLLER_BUTTON_START,SDL_PRESSED));
        CHECK(!SDL_JoystickSetVirtualAxis(pad,SDL_CONTROLLER_AXIS_LEFTX,-32000));
        // Never act on a held button from a replacement controller.
        SDL_JoystickUpdate();
        CHECK(!display.poll(selected));
        attached=SDL_GameControllerFromInstanceID(SDL_JoystickInstanceID(pad));
        CHECK(attached && SDL_GameControllerGetJoystick(attached)==pad);
        stick(0,0,0);
        stick(24000,0,8);
        stick(0,0,0);
        inject(SDL_CONTROLLER_BUTTON_START,SDL_RELEASED);
        CHECK(!display.poll(selected));
        inject(SDL_CONTROLLER_BUTTON_START,SDL_PRESSED);
        CHECK(display.poll(selected)==128);
        inject(SDL_CONTROLLER_BUTTON_START,SDL_RELEASED);
        app::Settings settings;
        auto running=selected;
        running.run=true;
        settings.bindings.controller={9,10,7,8,0,1,2,3,6,4,14,13,12,11};
        display.configure(settings);
        for(unsigned i=0;i<app::BindingCount;++i) {
            auto code=settings.bindings.controller[i];
            inject(SDL_GameControllerButton(code),SDL_PRESSED);
            CHECK(display.poll(running)==(i>=8?0u:1u<<i));
            CHECK(display.speed==(i>=9?2:1));
            CHECK(display.poll(running)==(i>=8?0u:1u<<i));
            inject(SDL_GameControllerButton(code),SDL_RELEASED);
            CHECK(!display.poll(running) && display.speed==(i>=9?2:1));
        }
        SDL_JoystickClose(pad);
        CHECK(!SDL_JoystickDetachVirtual(id));
    }
    Display benchmark(true);
    press(SDLK_F5);
    CHECK(!benchmark.poll(selected) && selected==read_options(dir));
    DeliveryProof::benchmark(benchmark);
    std::cout<<"Audio delivery: exact fill, short read, ring wrap, drain, hold and benchmark failure verified\n";
}
}

void r4_controls(const std::filesystem::path&);
void reading_controls();
void touch_controls();
void r4_cartridge(const std::filesystem::path&,const std::filesystem::path&,const std::filesystem::path&);

int main(int argc,char** argv) try {
    if(argc==4) {
        r4_cartridge(argv[1],argv[2],argv[3]);
        return 0;
    }
    CHECK(argc==3);
    const std::filesystem::path dir=argv[1];
    if(std::string_view(argv[2])=="restart") {
        CHECK((psii::read_options(dir)==psii::Options{1,1,2}));
        CHECK(psii::write_options(dir,{}));
        return 0;
    }
    manifests(dir);
    preferences(dir);
    controls(dir);
    psii::speaker_board(true);
    psii::speaker_board(false);
    reading_controls();
    touch_controls();
    r4_controls(dir);
    std::cout<<"Input identities and ordering, 45 preferences, title, function keys and virtual pad verified\n";
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
