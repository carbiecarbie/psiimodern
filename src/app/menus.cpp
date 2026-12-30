// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/display.h"
#include "app/host.h"
#include <algorithm>
#include <iostream>
#include <utility>

namespace psii {
using namespace app;
namespace {
Key key_for(const SDL_Event& e) {
    if(e.type==SDL_KEYDOWN && !e.key.repeat) {
        const auto& k=e.key.keysym;
        if(k.sym==SDLK_RETURN && (k.mod&KMOD_ALT)) return Key::Fullscreen;
        if(k.mod&(KMOD_ALT|KMOD_GUI|KMOD_CTRL)) return Key::None;
        switch(k.sym) {
            case SDLK_UP: return Key::Up;
            case SDLK_DOWN: return Key::Down;
            case SDLK_LEFT: return Key::Left;
            case SDLK_RIGHT: return Key::Right;
            case SDLK_l: return Key::Language;
            case SDLK_RETURN: return Key::Confirm;
            case SDLK_ESCAPE: return Key::Back;
        }
    } else if(e.type==SDL_CONTROLLERBUTTONDOWN) {
        switch(e.cbutton.button) {
            case SDL_CONTROLLER_BUTTON_DPAD_UP: return Key::Up;
            case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return Key::Down;
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return Key::Left;
            case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return Key::Right;
            case SDL_CONTROLLER_BUTTON_A: return Key::Confirm;
            case SDL_CONTROLLER_BUTTON_B: return Key::Back;
            case SDL_CONTROLLER_BUTTON_Y: return Key::Language;
        }
    }
    return Key::None;
}
}

void Display::error(const char* pt,const char* en) {
    std::cerr<<en<<'\n';
    if(phone && quit) return;       // Android closed the window. Nobody can answer
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"PSIIModern",language==Language::Portuguese?pt:en,window);
}
void Display::profile_error() {
    error("Não foi possível abrir os saves. Feche outra partida e confira os arquivos e as permissões.",
          "Cannot open saves. Close any other session and check the files and permissions.");
}
void Display::not_kept() {
    error("Não foi possível guardar uma cópia do arquivo. Confira o espaço disponível.",
          "Could not keep a copy of the file. Check free space.");
}
bool Display::retry(Result reason) {
    const bool pt=language==Language::Portuguese;
    const char* message=reason==Result::Busy?
        (pt?"Perfil em uso. Feche a outra partida.":"Profile in use. Close the other game."):
        (pt?"Não foi possível gravar as preferências. Confira as permissões da pasta.":
            "Could not save preferences. Check folder permissions.");
    return ask(message,pt?"Tentar novamente":"Retry",pt?"Cancelar":"Cancel");
}
bool Display::ask(const char* message,const char* yes,const char* no) {
    if(phone && quit) return false;
    SDL_MessageBoxButtonData choices[]{{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,1,yes},
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,0,no}};
    SDL_MessageBoxData data{SDL_MESSAGEBOX_ERROR,window,"PSIIModern",message,2,choices,nullptr};
    int result{};
    return !SDL_ShowMessageBox(&data,&result) && result==1;
}

// Without its file the player can still play with the usual choices. Those
// carry the mark that stops any later change from replacing the real ones.
// Changes then last until the program closes.
Settings Display::read_choices(const std::filesystem::path& profile) {
    for(;;) {
        auto value=read_profile(profile);
        if(!value.unread) return value;
        if(unread_told) return settings.unread?settings:value;
        if(!settings.language) language=value.language.value_or(system_language());
        const bool pt=language==Language::Portuguese;
        const char* message=pt?"Não foi possível ler as preferências. O arquivo não será alterado.":
                               "Could not read preferences. The file will not be changed.";
        std::cerr<<message<<'\n';
        unread_told=!ask(message,pt?"Tentar novamente":"Retry",pt?"Continuar sem elas":"Continue without them");
    }
}

// True once the file has these choices, or when it must stay as it is.
bool Display::keep(const std::filesystem::path& profile,const Settings& next) {
    return next.unread || write_settings(profile,next);
}
// What the player already accepted and flush() has not written yet. It writes
// the same again later and can then ask about a failure. Here nobody answers.
void Display::store_choices() {
    if(!rules) return;
    auto next=settings;
    next.gameplay=*rules;
    next.speed=speed;
    if(pending_controls) next.bindings=*pending_controls;
    if(next!=settings || display_changed || windows_changed) keep(home,next);
}

bool Display::fullscreen(bool on) {
    if(!host::windowed) return true;
    const bool was=SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN;
    if(was==on) return true;
    if(on) SDL_GetWindowSize(window,&window_w,&window_h);
    const auto mode=[](bool value)->Uint32 {return value?SDL_WINDOW_FULLSCREEN_DESKTOP:0;};
    if(SDL_SetWindowFullscreen(window,mode(on)) ||
       bool(SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN)!=on) {
        SDL_SetWindowFullscreen(window,mode(was));
        if(!was) SDL_SetWindowSize(window,window_w,window_h);
        error("Não foi possível mudar o modo de exibição.","Cannot switch display mode.");
        return false;
    }
    if(!on) SDL_SetWindowSize(window,window_w,window_h);
    host::borderless(window);
    return true;
}
void Display::configure(const Settings& value) {
    settings=value;
    windows_changed=false;
    window_notice={};
    speed=settings.speed;
    language=settings.language.value_or(system_language());
    if(!fullscreen(settings.fullscreen)) settings.fullscreen=false;
    // Without OpenGL the choices stay in the profile and the picture stays plain.
    change_volume(settings.volume);
    if(needs_shaders(settings.battle_3d,settings.field_3d,settings.tube) && !shaders && !test && !rebuild(true) &&
       phone && !quit && !std::exchange(told,true)) refused();
}
bool Display::from_controller(const SDL_Event& e) const {
    return controller && e.cbutton.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller));
}
unsigned Display::stick_direction() const {
    if(!controller) return 0;
    const int x=SDL_GameControllerGetAxis(controller,SDL_CONTROLLER_AXIS_LEFTX);
    const int y=SDL_GameControllerGetAxis(controller,SDL_CONTROLLER_AXIS_LEFTY);
    // One cardinal direction on the walking grid. Ignore small offsets at rest.
    if(std::max(std::abs(x),std::abs(y))<=8000) return 0;
    if(std::abs(x)>std::abs(y)) return x<0?4:8;
    return y<0?1:2;
}
Key Display::navigate(bool suppress) {
    if(touching)
        if(const auto key=fingers.repeat(SDL_GetTicks64(),suppress || !focused);key!=Key::None) return key;
    if(!controller) { navigation={};return Key::None; }
    const auto keys=SDL_GetKeyboardState(nullptr);
    bool digital=keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_DOWN] ||
                 keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_RIGHT];
    for(int i=SDL_CONTROLLER_BUTTON_DPAD_UP;i<=SDL_CONTROLLER_BUTTON_DPAD_RIGHT;++i)
        digital|=SDL_GameControllerGetButton(controller,SDL_GameControllerButton(i))!=0;
    auto key=navigation.sample(SDL_GameControllerGetAxis(controller,SDL_CONTROLLER_AXIS_LEFTX),
                               SDL_GameControllerGetAxis(controller,SDL_CONTROLLER_AXIS_LEFTY),
                               SDL_GetTicks64(),suppress || !focused || digital);
    if(key!=Key::None) {pad=true;leave_touch();}
    return key;
}
// A controller or a keyboard takes the buttons off the glass. The next touch
// brings them back and does nothing else.
void Display::leave_touch() {
    if(!phone) return;
    touching=false;
    fingers.drop();
}
bool Display::finger(const SDL_Event& e) {
    if(!phone) return false;
    if(!touching || !focused || quit) {
        fingers.event(e.tfinger,{},0);
        fingers.drop();
        if(focused && !quit && e.type==SDL_FINGERDOWN) {touching=true;pad=false;touch={};}
        return false;
    }
    tapped=fingers.event(e.tfinger,touch,SDL_GetTicks64());
    if(tap()) pad=false;
    return tap();
}
Key Display::pressed_key(const SDL_Event& e) const {return tap()?menu_key(tapped):key_for(e);}
void Display::place(Menu& menu) const {
    menu.pad=pad;
    menu.phone=phone;
    menu.plug(controller!=nullptr);
    menu.touch=touching;
    menu.area=touching?std::optional(arrange().picture):std::nullopt;
    if(phone) menu.dot=screen.dpi/96;
}
// Suppression follows physical inputs across edits, never the old action.
void Display::block_held(bool include_keyboard) {
    blocked_stick=stick_direction()!=0;
    fingers.drop();
    cursor={};pulse=panel=0;
    panel_repeat={};
    navigate(true);
    if(include_keyboard) {
        auto down=SDL_GetKeyboardState(nullptr);
        for(unsigned i=0;i<blocked_keys.size();++i) blocked_keys[i]=down[i];
    }
    for(unsigned i=0;i<blocked_pad.size();++i)
        blocked_pad[i]=controller && SDL_GameControllerGetButton(controller,SDL_GameControllerButton(i));
}

bool Display::event(const SDL_Event& e) {
    tapped=TouchLayout::Nothing;
    if(renderer_event(e)) return false;
    if(e.type==SDL_QUIT) quit=true;
    if(phone && e.type==SDL_APP_DIDENTERFOREGROUND) background=false;
    if(phone && e.type==SDL_APP_WILLENTERBACKGROUND) {background=true;step_aside();return false;}
    if(e.type==SDL_WINDOWEVENT) {
        // SDL fits the window to the monitor again when the desktop changes.
        if(e.window.event==SDL_WINDOWEVENT_SIZE_CHANGED || e.window.event==SDL_WINDOWEVENT_MOVED) host::borderless(window);
        if(e.window.event==SDL_WINDOWEVENT_FOCUS_LOST) focused=false;
        // Another size, as after turning the phone, moves the buttons away
        // from the fingers. Nothing answers until the next picture.
        if(e.window.event==SDL_WINDOWEVENT_SIZE_CHANGED) {fingers.drop();touch={};screen_read=false;adjuster.pause();}
        if(e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED) {focused=true;block_held();}
    }
    if(e.type==SDL_CONTROLLERDEVICEADDED || e.type==SDL_CONTROLLERDEVICEREMOVED) {
        if(!controller || !SDL_GameControllerGetAttached(controller)) {
            open_controller();
            block_held(false);
            pad=false;
        }
    }
    if(e.type==SDL_FINGERDOWN || e.type==SDL_FINGERMOTION || e.type==SDL_FINGERUP) return finger(e);
    if(e.type==SDL_KEYUP) blocked_keys[e.key.keysym.scancode]=false;
    if(e.type==SDL_CONTROLLERBUTTONUP && from_controller(e) && e.cbutton.button<blocked_pad.size())
        blocked_pad[e.cbutton.button]=false;
    if(!focused || quit) return false;
    if(phone && e.type==SDL_KEYDOWN) {
        const auto code=e.key.keysym.scancode;
        if(code==SDL_SCANCODE_AC_BACK) {
            if(!e.key.repeat) tapped=SystemBack;
            return tap();
        }
        // Volume, earphones and the like are not a keyboard.
        if(code==SDL_SCANCODE_UNKNOWN || code>=SDL_SCANCODE_AUDIONEXT ||
           (code>=SDL_SCANCODE_MUTE && code<=SDL_SCANCODE_VOLUMEDOWN)) return false;
    }
    if(e.type==SDL_KEYDOWN && !e.key.repeat && !blocked_keys[e.key.keysym.scancode]) pad=false;
    else if(e.type==SDL_CONTROLLERBUTTONDOWN && from_controller(e) &&
            e.cbutton.button<blocked_pad.size() && !blocked_pad[e.cbutton.button]) pad=true;
    else return false;
    leave_touch();
    return true;
}
std::uint8_t Display::buttons(const Machine* game) {
    if(!focused) return 0;
    const Uint8* down=SDL_GetKeyboardState(nullptr);
    auto bits=settings.bindings.sample(
        [&](int k){return down[k] && !blocked_keys[k];},
        [&](int b){return controller && !blocked_pad[b] &&
                          SDL_GameControllerGetButton(controller,SDL_GameControllerButton(b));});
    if(touching) {
        const auto touched=fingers.bits();
        bits=(touched&15?bits&~15u:bits)|touched;
    }
    const auto stick=stick_direction();
    if(!stick) blocked_stick=false;
    else if(!blocked_stick) leave_touch();
    // A live cartridge panel reads the same pad as walking. Supply a
    // held direction until the game samples it, then release before a
    // timed repeat. Never synthesize confirm/cancel or edit game RAM.
    unsigned current=game?game->state().word(0xde54):0;
    if(panel!=current) {
        if(panel && stick) blocked_stick=true;
        panel=current;
        pulse=0;cursor={};
    }
    const bool digital=bits&15;
    if(game) bits=panel_repeat.filter(game->state(),bits,speed);
    if(!stick || blocked_stick || digital) {pulse=0;cursor={};}
    else if(!panel) bits|=stick;
    else if(game->state().word(0xde56)==2) {
        auto key=cursor.sample(SDL_GameControllerGetAxis(controller,SDL_CONTROLLER_AXIS_LEFTX),
                               SDL_GameControllerGetAxis(controller,SDL_CONTROLLER_AXIS_LEFTY),
                               SDL_GetTicks64());
        if(pulse && (game->state().byte(0xf602)&pulse)) pulse=0;
        if(key!=Key::None) pulse=1u<<(unsigned(key)-unsigned(Key::Up));
        bits|=pulse;
    }
    return bits;
}

Intent Display::menu_event(const SDL_Event& e,Menu& menu) {
    const bool detached=e.type==SDL_CONTROLLERDEVICEREMOVED && controller &&
        e.cdevice.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller));
    const bool pressed=event(e);
    place(menu);
    if(!focused || (detached && (menu.editing_pad || menu.wait_for_pad_release.value_or(false))))
        menu.capture_time=0;
    // SDL may already report the state at the end of a whole queued batch.
    // Wait for the initiating event's release in order, even on a fast tap.
    if(menu.capture_time && menu.wait_for_pad_release) {
        const bool released=*menu.wait_for_pad_release?
            e.type==SDL_CONTROLLERBUTTONUP && from_controller(e) && e.cbutton.button==SDL_CONTROLLER_BUTTON_A:
            e.type==SDL_KEYUP && e.key.keysym.sym==SDLK_RETURN;
        if(released) menu.wait_for_pad_release.reset();
        if(pressed && (tap()?menu_key(tapped)==Key::Back:!pad && e.key.keysym.sym==SDLK_ESCAPE)) menu.capture_time=0;
        return Intent::None;
    }
    if(!pressed) return Intent::None;
    if(menu.capture_time) {
        if(tap()) {if(menu_key(tapped)==Key::Back) menu.capture_time=0;}
        else if(!pad && e.key.keysym.sym==SDLK_ESCAPE) menu.capture_time=0;
        else if(pad==menu.editing_pad) {
            const auto scan=pad?SDL_SCANCODE_UNKNOWN:e.key.keysym.scancode;
            const bool shift=scan==SDL_SCANCODE_LSHIFT || scan==SDL_SCANCODE_RSHIFT;
            if(!pad && (e.key.keysym.mod&(KMOD_ALT|KMOD_CTRL|KMOD_GUI|(shift?0:KMOD_SHIFT))))
                menu.reserved=true;
            else menu.capture(pad?int(e.cbutton.button):int(e.key.keysym.scancode));
        }
        return Intent::None;
    }
    if(menu.paused && !tap() && !pad && e.key.keysym.sym==SDLK_F12) {
        reset=true;
        return Intent::Resume;
    }
    // A thumb that stays on a direction repeats it, but not on another page.
    const auto page=menu.page;
    if(tapped>RightKey) navigate(true);
    auto intent=menu.press(pressed_key(e));
    if(tap() && menu.page!=page) navigate(true);
    if(menu.capture_time && !tap()) menu.wait_for_pad_release=pad;
    // Android's Back never closes the game.
    if(tapped==SystemBack && intent==Intent::Quit) return Intent::None;
    return intent;
}
void Display::draw_menu(Menu& menu,Clock::time_point& last) {
    if(auto k=navigate(menu.capture_time>0);k!=Key::None) {
        auto page=menu.page;
        menu.pad=pad;
        menu.press(k);
        if(menu.page!=page) navigate(true);
    }
    const auto now=Clock::now();
    menu.advance(std::chrono::duration<double>(now-last).count());
    last=now;
    if(!drawable()) return;
    if(menu.paused && !sync_texture()) {recover();return;}
    if(phone) backdrop();
    place(menu);
    SDL_Texture* game=nullptr;
    if(menu.paused) {
        const auto area=viewport(menu.preview_size);
        game=area?sharp(texture,*area):texture;
    }
    artwork->draw(renderer,menu,game);
    show_touch(menu_offers(menu));
    show();
    // Keep the next SDL_PollEvent batch fresh. Waiting with a null event
    // leaves a poll sentinel ahead of input that arrives during the wait.
    const auto deadline=now+std::chrono::milliseconds(8);
    while(Clock::now()<deadline) {
        SDL_Delay(1);
        SDL_PumpEvents();
        if(SDL_HasEvents(SDL_FIRSTEVENT,SDL_LASTEVENT)) break;
    }
}

// File access is confined to the launcher or a stopped instruction loop.
// Picking another file is explicit. Cancellation never changes the profile.
bool Display::choose_text(Settings& candidate,GameText* session,bool startup) {
    const bool pt=language==Language::Portuguese;
    auto files=candidate;
    bool picked=false;
    while(candidate.edition!=Edition::Original) {
        const bool pack=candidate.edition==Edition::NewPortuguese;
        const auto kind=pack?host::Document::Text:host::Document::TecToy;
        auto& path=pack?files.pack_path:files.text_path;
        // The player's own file of this kind, unless another one is in place.
        if(std::error_code ec;path.empty() || !std::filesystem::is_regular_file(path,ec))
            if(const auto own=host::shipped(kind)) path=*own;
        if(!path.empty()) {
            try {
                if(session) session->prepare(candidate.edition,path);
                else GameText::validate(candidate.edition,path);
                if(const auto kept=picked?host::keep(path,kind):path) path=*kept;
                else {not_kept();return false;}
                (pack?candidate.pack_path:candidate.text_path)=path;
                return true;
            } catch(const std::runtime_error&) {
                const char* issue=pack?
                    (pt?"Pacote ausente ou incompatível. Use a versão 1 da tradução do japonês.":
                        "Missing or incompatible text pack. Use version 1 of the translation from Japanese."):
                    (pt?"Não foi possível validar a ROM brasileira. Use a original da TecToy.":
                        "Cannot verify the Brazilian ROM. Use the original TecToy cartridge.");
                SDL_MessageBoxButtonData choices[]{
                    {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,1,pt?"Outro arquivo":"Another file"},
                    {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,0,pt?"Cancelar":"Cancel"},
                    {0,2,pt?"Inglês original":"Original English"},
                    {0,3,pack?"TecToy":(pt?"Tradução do japonês":"Translation from Japanese")}};
                SDL_MessageBoxData data{SDL_MESSAGEBOX_ERROR,window,"PSIIModern",issue,startup?4:2,choices,nullptr};
                int answer{};
                if(SDL_ShowMessageBox(&data,&answer) || answer<=0) return false;
                if(answer==2) {candidate.edition=Edition::Original;return true;}
                if(answer==3) {
                    candidate.edition=pack?Edition::TecToy:Edition::NewPortuguese;
                    continue;
                }
            }
        }
        auto file=host::choose(window,kind,pt);
        if(!file) error("Não foi possível abrir o seletor de arquivo.","Cannot open the file picker.");
        if(!file || file->empty()) return false;
        path=*file;
        picked=true;
    }
    return true;
}

bool Display::start_text(GameText& session,const std::filesystem::path& profile) {
    text=&session;
    auto next=settings;
    if(!choose_text(next,text,true)) return false;
    if(next!=settings) {
        while(!keep(profile,next)) if(!retry(Result::Failed)) return false;
        settings=next;
    }
    text->start(settings.edition);
    return true;
}

void Display::save_warning(bool playing) {
    if(playing) hold();
    error("O save está gravado, mas o sistema não confirmou. Se o aparelho desligar agora, ele pode se perder.",
          "The save is in place, but the system did not confirm it. If the device loses power now, it could be lost.");
}
void Display::map_warning(bool failed) {
    hold();
    if(failed) error("Não foi possível gravar os dados do mapa. Confira o espaço disponível.",
                     "Could not store map data. Check free space.");
    else {
        const char* msg=language==Language::Portuguese?
            "Este save está sem mapa correspondente. Você pode continuar jogando e explorar de novo.":
            "No matching map is available for this save. You can keep playing and explore again.";
        std::cerr<<msg<<'\n';
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION,"PSIIModern",msg,window);
    }
}
// This inspection panel has no counterpart in the game. Like the map,
// hold the host between steps. No synthetic actions or writes to the party.
void Display::open_bags(const Machine& machine) {
    hold();
    navigate(true);
    int page=0;
    const auto& state=machine.state();
    auto flip=[&](Key key) {
        if(key==Key::Up || key==Key::Left) page=0;
        if(key==Key::Down || key==Key::Right) page=1;
    };
    while(!quit && !reset) {
        flip(navigate());
        if(!drawable()) break;
        if(!sync_texture()) {recover();continue;}
        const auto dest=viewport().value_or(SDL_Rect{0,0,320,224});
        backdrop();
        const auto& panes=windows.compose(state,*text,page);
        if(!picture(dest,&panes)) SDL_RenderCopy(renderer,texture,nullptr,&dest);
        artwork->windows(renderer,sharp(texture,dest),dest,panes);
        show_touch(bag_offers(language));
        show();
        SDL_Event e;
        if(!SDL_WaitEventTimeout(&e,12) || !event(e)) continue;
        if(!tap() && !pad && e.key.keysym.sym==SDLK_F12) {reset=true;break;}
        auto key=pressed_key(e);
        if(key==Key::Fullscreen) {
            if(fullscreen(!settings.fullscreen)) {settings.fullscreen=!settings.fullscreen;display_changed=true;}
            continue;
        }
        const auto& map=settings.bindings.device(pad);
        int code=tap()?-1:pad?int(e.cbutton.button):int(e.key.keysym.scancode);
        if(code==map[WindowsKey] && (pad || !(e.key.keysym.mod&(KMOD_CTRL|KMOD_ALT|KMOD_GUI)))) {
            settings.enhanced=false;
            display_changed=true;
            break;
        }
        if(code==map[BagsKey] || key==Key::Back || key==Key::Confirm) break;
        flip(key);
    }
    skip_upload=0;
    block_held();
}

void Display::open_map(const Machine& machine) {
    hold();
    navigate(true);
    Menu menu;
    menu.language=language;
    auto& state=machine.state();
    auto& book=*maps->active();
    auto here=leader(state);
    if(state.word(0xe428) && !book.trail.empty() && book.trail.back().at.area==here.area)
        here=book.trail.back().at;
    Atlas view(book,here,state,text?&text->cartridge():nullptr);
    auto move=[&](Key key) {
        auto& q=view.cursor;
        if(key==Key::Left && q.x) --q.x;
        if(key==Key::Right && q.x<239) ++q.x;
        if(key==Key::Up && q.y) --q.y;
        if(key==Key::Down && q.y<239) ++q.y;
    };
    while(!quit && !reset) {
        move(navigate());
        if(!drawable()) break;
        if(phone) backdrop();
        place(menu);
        artwork->map(renderer,menu,view,state);
        show_touch(map_offers(language));
        show();
        SDL_Event e;
        if(!SDL_WaitEventTimeout(&e,12)) continue;
        // Holding a direction pans. Keep all other actions edge-triggered.
        if(e.type==SDL_KEYDOWN && e.key.repeat &&
           e.key.keysym.sym>=SDLK_RIGHT && e.key.keysym.sym<=SDLK_UP) e.key.repeat=0;
        if(!event(e)) continue;
        auto k=pad || tap()?SDLK_UNKNOWN:e.key.keysym.sym;
        auto b=pad && !tap()?int(e.cbutton.button):-1;
        if(k==SDLK_ESCAPE || b==SDL_CONTROLLER_BUTTON_B || menu_key(tapped)==Key::Back) break;
        if(k==SDLK_F12) {reset=true;break;}
        if(pressed_key(e)==Key::Fullscreen) {
            if(fullscreen(!settings.fullscreen)) {settings.fullscreen=!settings.fullscreen;display_changed=true;}
            continue;
        }
        if(k==SDLK_q || b==SDL_CONTROLLER_BUTTON_LEFTSHOULDER || tapped==FloorDownKey) view.change_floor(-1);
        if(k==SDLK_e || b==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER || tapped==FloorUpKey) view.change_floor(1);
        if(k==SDLK_EQUALS || k==SDLK_PLUS || k==SDLK_KP_PLUS || b==SDL_CONTROLLER_BUTTON_Y || tapped==ZoomKey)
            view.zoom=view.zoom==4?1:view.zoom*2;
        if(k==SDLK_MINUS || k==SDLK_KP_MINUS) view.zoom=view.zoom==1?4:view.zoom/2;
        if(k==SDLK_h || b==SDL_CONTROLLER_BUTTON_X || tapped==AKey) view.mode=view.mode==Atlas::History?Atlas::Overview:Atlas::History;
        if(k==SDLK_r || b==SDL_CONTROLLER_BUTTON_START || tapped==StartKey) {
            view.mode=view.mode==Atlas::Return?Atlas::Overview:Atlas::Return;
            view.cursor=here;
        }
        if(k==SDLK_RETURN || b==SDL_CONTROLLER_BUTTON_A || tapped==CKey) view.mark();
        if(tapped>RightKey) navigate(true);
        move(pressed_key(e));
    }
    block_held();
}

void Display::pause(Options& selection) {
    hold();
    navigate(true);
    if(running && speed>1) upload(running->live_video());
    Menu menu;
    menu.paused=true;
    menu.bindings=pending_controls.value_or(settings.bindings);
    menu.pad=pad;
    menu.language=language;
    menu.applied=selection;
    menu.speed=speed;
    menu.edition=settings.edition;
    menu.adopt(settings);
    menu.mapping=settings.mapping;
    lowered(menu);
    menu.open(Page::Categories);
    auto last=Clock::now();
    while(!quit) {
        SDL_Event e;
        while(SDL_PollEvent(&e)) {
            switch(menu_event(e,menu)) {
                case Intent::Resume: block_held();return;
                case Intent::ApplyRules:
                    selection=menu.draft;
                    change_speed(menu.draft_speed);
                    lowered(menu);
                    display_changed|=settings.mapping!=menu.draft_mapping;
                    if(settings.mapping!=menu.draft_mapping) trail={};
                    settings.mapping=menu.draft_mapping;
                    if(maps) maps->enable(settings.mapping);
                    menu.applied_page();
                    break;
                case Intent::ApplyControls:
                    pending_controls=menu.edited;
                    menu.applied_page();
                    break;
                case Intent::ApplyText:
                    if(menu.draft_language!=language) {
                        settings.language=language=menu.draft_language;
                        display_changed=true;
                        title(selection);
                    }
                    if(menu.draft_edition!=settings.edition && running && text) {
                        block_held();
                        switch_pending=menu.draft_edition;
                        return;
                    }
                    menu.applied_page();
                    break;
                case Intent::ApplyVideo:
                    if(fullscreen(menu.preview)) {
                        if(menu.view_changes()) adjuster.forget();
                        settings.battle_light=menu.preview_light;
                        settings.adjust=menu.preview_adjust;
                        prepare_video(menu);
                        settings.battle_3d=menu.preview_battle;
                        settings.field_3d=menu.preview_field;
                        if(quit) return;
                        display_changed|=menu.video_changes()!=0;
                        settings.size=menu.preview_size;
                        settings.tube=menu.preview_tube;
                        change_volume(menu.preview_volume);
                        settings.enhanced=menu.preview_enhanced;
                        settings.reduce_flashes=menu.preview_flashes;
                        settings.fullscreen=menu.preview;
                        lowered(menu);
                        menu.applied_page();
                    }
                    break;
                default: break;
            }
        }
        if(!quit) draw_menu(menu,last);
    }
}

std::uint8_t Display::poll(Options& options,const Machine* machine) {
    SDL_Event e;
    while(SDL_PollEvent(&e)) {
        if(test) {if(e.type==SDL_QUIT) quit=true;else renderer_event(e);continue;}
        if(!event(e)) continue;
        if(!pad && !tap()) {
            auto k=e.key.keysym;
            if(k.sym==SDLK_ESCAPE) quit=true;
            if(k.sym==SDLK_F12) reset=true;
            if(key_for(e)==Key::Fullscreen) {
                blocked_keys[SDL_SCANCODE_RETURN]=true;
                hold();
                if(fullscreen(!settings.fullscreen)) {
                    settings.fullscreen=!settings.fullscreen;
                    display_changed=true;
                }
                continue;
            }
            const bool shift=k.scancode==SDL_SCANCODE_LSHIFT || k.scancode==SDL_SCANCODE_RSHIFT;
            if(k.mod&(KMOD_ALT|KMOD_CTRL|KMOD_GUI|(shift?0:KMOD_SHIFT))) continue;
            auto cycle=[](unsigned n){return n==4?1:2*n;};
            switch(k.sym) {
                case SDLK_F2: {
                    constexpr unsigned next[]{Options::quarter,Options::half,Options::twice,
                                              Options::off,Options::normal};
                    options.encounters=next[options.encounters];
                    break;
                }
                case SDLK_F3: options.experience=cycle(options.experience); break;
                case SDLK_F4: options.meseta=cycle(options.meseta); break;
                case SDLK_F5: options={};change_speed(1);break;
            }
        }
        const auto& map=settings.bindings;
        auto pressed=[&](HostAction key) {
            if(tap()) return tapped==key || (tapped==SystemBack && key==OptionsKey);
            return pad?e.cbutton.button==map.controller[key]:e.key.keysym.scancode==map.keyboard[key];
        };
        if(pressed(WindowsKey) && !reset && machine) {
            settings.enhanced=!settings.enhanced;
            windows_changed=true;
            view_notice=false;
            if(app::free_exploration(*machine))
                window_notice=Clock::now()+std::chrono::milliseconds(1500);
            skip_upload=0;
            continue;
        }
        if(pressed(ViewKey) && !reset && machine && artwork) {
            // Change what is on the screen now.
            const bool fight=app::BattleReader::recognizes(machine->state());
            auto& view=fight?settings.battle_3d:settings.field_3d;
            // A view that the adjustment turned off gets another chance.
            view=level(fight?View::Battle:View::Field)==Level::Flat && choose_3d();
            adjuster.forget();
            windows_changed=true;
            view_notice=true;
            if(app::free_exploration(*machine))
                window_notice=Clock::now()+std::chrono::milliseconds(1500);
            skip_upload=0;
            continue;
        }
        if(pressed(BagsKey) && settings.enhanced && !reset && machine && text && artwork &&
           !switch_pending && (app::GameWindows::can_inspect(machine->state()) || app::free_exploration(*machine))) {
            open_bags(*machine);
            continue;
        }
        const bool cycle_speed=pressed(SpeedKey);
        if(cycle_speed && !reset) {change_speed(speed==4?1:speed*2);continue;}
        const bool request=pressed(OptionsKey);
        const bool atlas=pressed(MapKey);
        if(atlas && maps && maps->active() && machine && !switch_pending && !reset &&
           free_exploration(*machine) && dungeon(machine->state().word(0xc640))) open_map(*machine);
        if(request && !switch_pending && !reset && machine && free_exploration(*machine)) pause(options);
    }
    return test?0:buttons(machine);
}

std::optional<Cartridge> Display::launch(const std::filesystem::path& profile) {
    Settings baseline;
    Menu menu;
    auto reload=[&] {
        baseline=read_choices(profile);
        configure(baseline);
        menu={};
        menu.language=language;
        menu.pad=pad;
        menu.bindings=baseline.bindings;
        menu.applied=*baseline.gameplay;
        menu.speed=speed;
        menu.draft_edition=menu.edition=settings.edition;
        menu.adopt(settings);
        menu.mapping=settings.mapping;
        if(!settings.path.empty())
            menu.open(menu.cartridge.validate(settings.path)?Page::Start:Page::Rejected);
    };
    auto conflict=[&] {
        error("Outra janela mudou o perfil. As preferências serão recarregadas.",
              "Another window changed the profile. Reloading preferences.");
        reload();
    };
    auto save=[&](Settings& old,Settings& next) {
        for(;;) {
            if(next.unread) return true;
            auto result=publish_profile(profile,old,next);
            if(result==Result::Saved) return true;
            if(result==Result::Conflict) {conflict();return false;}
            // The file can also become unreadable while the launcher is open.
            if(result==Result::Failed && read_profile(profile).unread) {
                old.unread=next.unread=read_choices(profile).unread;
                continue;
            }
            if(!retry(result)) return false;
        }
    };
    reload();
    auto last=Clock::now();
    while(!quit) {
        SDL_Event e;
        while(SDL_PollEvent(&e)) {
            Intent action=menu_event(e,menu);
            switch(action) {
            case Intent::Quit: return {};
            case Intent::Choose: {
                auto file=host::choose(window,host::Document::Cartridge,language==Language::Portuguese);
                if(!file) {
                    menu.cartridge.problem=Problem::Picker;
                    menu.open(Page::Rejected);
                    break;
                }
                if(file->empty()) break;
                auto candidate=menu.cartridge;
                if(!candidate.validate(*file)) {
                    menu.cartridge.problem=candidate.problem;
                    menu.open(Page::Rejected);
                    break;
                }
                const auto kept=host::keep(*file,host::Document::Cartridge);
                if(!kept) {not_kept();break;}
                Settings next=settings;
                candidate.path=next.path=*kept;
                if(save(baseline,next)) {
                    settings=next;
                    menu.cartridge=candidate;
                    menu.start.reset();
                    menu.open(Page::Start);
                }
                break;
            }
            case Intent::Play: {
                const auto now=read_profile(profile);
                if(now!=baseline && !(now.unread && baseline.unread)) {
                    conflict(); break;
                }
                // Return the bytes just validated, never reopen by path after recovery.
                auto rom=menu.cartridge.validate(menu.cartridge.path);
                if(rom) {block_held();return rom;}
                menu.cartridge.path.clear();
                menu.open(Page::Rejected);
                break;
            }
            case Intent::Language: {
                Settings next=settings;
                next.language=language==Language::Portuguese?Language::English:Language::Portuguese;
                if(save(baseline,next)) {
                    settings=next;
                    menu.language=language=*next.language;
                }
                break;
            }
            case Intent::ApplyRules: {
                Settings next=settings;
                next.gameplay=menu.draft;
                next.speed=menu.draft_speed;
                next.mapping=menu.draft_mapping;
                if(next==settings || save(baseline,next)) {
                    settings=next;
                    speed=next.speed;
                    menu.applied_page();
                }
                break;
            }
            case Intent::ApplyControls: {
                Settings next=settings;
                next.bindings=menu.edited;
                if(next==settings || save(baseline,next)) {
                    settings=next;
                    menu.applied_page();
                }
                break;
            }
            case Intent::ApplyText: {
                Settings next=settings;
                const bool words=menu.draft_language!=language;
                if(words) next.language=menu.draft_language;
                next.edition=menu.draft_edition;
                // The language of the app alone needs no file.
                if(((words && next.edition==settings.edition) || choose_text(next,nullptr)) &&
                   (next==settings || save(baseline,next))) {
                    settings=next;
                    language=menu.draft_language;
                    menu.applied_page();
                }
                break;
            }
            case Intent::ApplyVideo: case Intent::Toggle: {
                Settings next=settings;
                if(action==Intent::ApplyVideo) {
                    next.reduce_flashes=menu.preview_flashes;
                    next.enhanced=menu.preview_enhanced;
                    next.battle_light=menu.preview_light;
                    next.adjust=menu.preview_adjust;
                    prepare_video(menu);
                    next.size=menu.preview_size;
                    next.tube=menu.preview_tube;
                    next.volume=menu.preview_volume;
                    next.battle_3d=menu.preview_battle;
                    next.field_3d=menu.preview_field;
                    if(quit) break;
                }
                next.fullscreen=action==Intent::Toggle?!settings.fullscreen:menu.preview;
                if(!fullscreen(next.fullscreen)) break;
                if(next==settings || save(baseline,next)) {
                    settings=next;
                    change_volume(settings.volume);
                    menu.preview=menu.fullscreen=next.fullscreen;
                    if(action==Intent::ApplyVideo) menu.applied_page();
                } else fullscreen(settings.fullscreen);
                break;
            }
            default: break;
            }
        }
        lowered(menu);
        if(!quit) draw_menu(menu,last);
    }
    return {};
}
} // namespace psii
