// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/r4.h"
#include "console/machine.h"
#include <algorithm>
#include <cmath>

namespace psii::app {
SDL_Rect picture_area(int width,int height,PictureSize size) {
    int w{},h{};
    if(size==PictureSize::Exact) {
        const int n=std::max(1,std::min(width/320,height/224));
        w=320*n;h=224*n;
    } else {
        const double shape=(size==PictureSize::Fit?320.:320*32/35.)/224;
        const bool tall=width<height*shape;
        w=tall?width:int(std::lround(height*shape));
        h=tall?int(std::lround(width/shape)):height;
    }
    return {(width-w)/2,(height-h)/2,w,h};
}
unsigned PanelRepeat::filter(const ConsoleState& s,unsigned buttons,unsigned speed) {
    const auto direction=buttons&15;
    if(!direction || !s.word(0xde54) || s.word(0xde56)!=2) {
        *this={};
        return buttons;
    }
    // List cursors reload 31 at $15AA. The name grid reloads 15.
    // Both repeat on underflow. Count quarters so 1x/2x/4x stay exact.
    const auto depth=s.word(0xde04);
    const bool grid=depth && depth<=8 && s.word(0xe000+64*(depth-1))==2;
    const unsigned interval=4*(grid?16:32);
    if(held!=direction) {
        *this={direction,0,speed!=1,false};
        return buttons;
    }
    elapsed+=4/speed;
    gated|=speed!=1;
    if(elapsed>=interval) {
        elapsed-=interval;
        sampled=false;
        return buttons;
    }
    // Pass the first press through until a pad read actually sees it.
    // Keep the original unfiltered path for ordinary 1x play.
    sampled|=(s.byte(0xf602)&direction)!=0;
    return gated && sampled ? buttons&~15u : buttons;
}

Key Navigation::sample(int x,int y,std::uint64_t now,bool suppress) {
    int ax=std::abs(x),ay=std::abs(y);
    if(std::max(ax,ay)<=8000) { *this={};return Key::None; }
    if(suppress) blocked=true;
    if(blocked || (direction==Key::None && std::max(ax,ay)<13000)) return Key::None;
    bool horizontal=ax>ay;
    if(direction!=Key::None && std::abs(ax-ay)<4000)
        horizontal=direction==Key::Left || direction==Key::Right;
    auto next=horizontal?(x<0?Key::Left:Key::Right):(y<0?Key::Up:Key::Down);
    if(direction==next && now<repeat) return Key::None;
    repeat=now+(direction==next?105:340);
    return direction=next;
}
const StartStrings& start_strings(Language language) {
    static constexpr StartStrings pt{"INÍCIO", "Jogar", "Selecionar ROM", "Opções", "Sair", "Idioma / Language"};
    static constexpr StartStrings en{"START", "Play", "Select ROM", "Options", "Quit", "Language / Idioma"};
    return language==Language::Portuguese ? pt : en;
}
void Focus::move(int direction,unsigned count) {
    if(direction<0) selected_=(selected_+count-1)%count;
    if(direction>0) selected_=(selected_+1)%count;
}
void Focus::advance(double seconds) {
    if(!std::isfinite(seconds) || seconds<=0) return;
    // Exponential easing stays stable across frame rates and large pauses.
    position_+=(double(selected_)-position_)*(-std::expm1(-28.0*std::min(seconds,1.0)));
}

std::optional<Cartridge> CartridgeChoice::validate(const std::filesystem::path& candidate) {
    if(candidate.empty()) return {};
    try {
        auto rom=Cartridge::load(candidate);
        path=candidate;
        revised=rom.id()==rev_a;
        problem=Problem::None;
        return rom;
    } catch(const std::runtime_error& e) {
        std::string_view reason=e.what();
        if(reason.starts_with("Japanese")) problem=Problem::Japanese;
        else if(reason.starts_with("Brazilian")) problem=Problem::Brazilian;
        else if(reason.starts_with("Cannot open")) problem=Problem::Missing;
        else problem=Problem::Invalid;
        return {};
    }
}

void Menu::open(Page next,int direction) {
    page=next;
    slide=std::clamp(slide+direction*12,-12.,12.);
    if(page==Page::Categories) {
        edited=bindings;
        conflict.reset();
        capture_time=0;
        reserved=false;
        draft=applied;
        draft_speed=speed;
        expanded=false;
        preview=fullscreen;
        preview_flashes=reduce_flashes;
        preview_enhanced=enhanced;
        preview_battle=battle_3d;
        preview_light=battle_light;
        preview_field=field_3d;
        preview_adjust=adjust;
        preview_size=size;
        preview_tube=tube;
        preview_volume=volume;
        draft_mapping=mapping;
        draft_edition=edition;
        draft_language=language;
        row.reset();
        if(!listed(category.selected())) category.move(1,5);
    }
    if(page==Page::Restore) dialog.reset();
}
void Menu::advance(double seconds) {
    if(!std::isfinite(seconds) || seconds<=0) return;
    capture_time=std::max(0.,capture_time-seconds);
    if(!capture_time) wait_for_pad_release.reset();
    slide*=std::exp(-24*seconds);
    start.advance(seconds);
    category.advance(seconds);
    row.advance(seconds);
    dialog.advance(seconds);
}
static constexpr Page sections[]{Page::Rules,Page::Video,Page::Interface,Page::Controls,Page::Text};
void Menu::plug(bool gamepad) {
    connected=gamepad;
    if(page==Page::Categories && !listed(category.selected())) category.move(1,5);
}
unsigned Menu::section() const {
    if(page==Page::Categories) return category.selected();
    const auto it=std::find(std::begin(sections),std::end(sections),page);
    return it==std::end(sections)?0:unsigned(it-std::begin(sections));
}
void Menu::adopt(const Settings& s) {
    fullscreen=s.fullscreen;
    reduce_flashes=s.reduce_flashes;
    enhanced=s.enhanced;
    battle_3d=s.battle_3d;
    battle_light=s.battle_light;
    field_3d=s.field_3d;
    adjust=s.adjust;
    size=s.size;
    tube=s.tube;
    volume=s.volume;
}
unsigned Menu::video_changes() const {
    return (preview!=fullscreen)+(preview_size!=size)+(preview_tube!=tube)+(preview_volume!=volume)+(preview_flashes!=reduce_flashes)+
           (preview_enhanced!=enhanced)+(preview_battle!=battle_3d)+(preview_field!=field_3d)+(preview_light!=battle_light)+
           (preview_adjust!=adjust);
}
unsigned Menu::differences(Options other) const {
    return (draft.encounters!=other.encounters)+(draft.experience!=other.experience)+(draft.meseta!=other.meseta)+
           (draft_speed!=speed)+(draft_mapping!=mapping);
}
// UI order differs from the F2 cycle and the serialized Options values.
static constexpr unsigned rates[]{Options::off,Options::quarter,Options::half,Options::normal,Options::twice};
unsigned Menu::choice(Options draft,unsigned index) {
    if(!index) return std::find(std::begin(rates),std::end(rates),draft.encounters)-std::begin(rates);
    return (index==1?draft.experience:draft.meseta)/2;
}
void Menu::applied_page() {
    if(page==Page::Controls) bindings=edited;
    if(page==Page::Rules) {
        applied=draft;speed=draft_speed;
        mapping=draft_mapping;
    }
    if(page==Page::Video || page==Page::Interface) {
        fullscreen=preview;reduce_flashes=preview_flashes;enhanced=preview_enhanced;
        battle_3d=preview_battle;battle_light=preview_light;
        field_3d=preview_field;adjust=preview_adjust;
        size=preview_size;tube=preview_tube;volume=preview_volume;
    }
    if(page==Page::Text) {edition=draft_edition;language=draft_language;}
    open(Page::Categories,-1);
}
void Menu::capture(int code) {
    if(!capture_time) return;
    if(!Bindings::allowed(editing_pad,code)) {reserved=true;return;}
    capture_time=0;
    reserved=false;
    auto& map=edited.device(editing_pad);
    auto it=std::find(map.begin(),map.end(),code);
    const auto index=action(row.selected());
    if(it==map.end()) map.at(index)=code;
    else if(unsigned(it-map.begin())!=index) {
        conflict=unsigned(it-map.begin());
        dialog.reset();
    }
}

Intent Menu::press(Key key) {
    const bool confirm=key==Key::Confirm,back=key==Key::Back;
    const int vertical=(key==Key::Down)-(key==Key::Up);
    const int horizontal=(key==Key::Right)-(key==Key::Left);
    if(page==Page::Setup || page==Page::Rejected || page==Page::Start) {
        if(key==Key::Language) return Intent::Language;
        if(key==Key::Fullscreen) return Intent::Toggle;
        if(back) {
            if(page!=Page::Rejected || cartridge.path.empty()) return Intent::Quit;
            open(Page::Start,-1);
        } else if(page!=Page::Start) {
            if(confirm) return Intent::Choose;
        } else {
            start.move(vertical);
            if(confirm) switch(start.action()) {
                case StartAction::Play: return Intent::Play;
                case StartAction::SelectRom: return Intent::Choose;
                case StartAction::Options: open(Page::Categories); break;
                case StartAction::Quit: return Intent::Quit;
            }
        }
    } else if(page==Page::Categories) {
        if(vertical) {
            do category.move(vertical,5); while(!listed(category.selected()));
            slide=std::clamp(slide+vertical*7,-7.,7.);
        }
        if(confirm || horizontal>0) {
            editing_pad=pad || phone;
            open(sections[category.selected()]);
        }
        if(back) {
            if(paused) return Intent::Resume;
            open(Page::Start,-1);
        }
    } else if(page==Page::Controls) {
        auto& map=edited.device(editing_pad);
        if(conflict) {
            dialog.move(horizontal,2);
            if(confirm && dialog.selected()) std::swap(map.at(action(row.selected())),map[*conflict]);
            if(confirm || back) conflict.reset();
        } else if(back) open(Page::Categories,-1);
        else {
            row.move(vertical,control_count());
            if(horizontal && !phone) editing_pad=!editing_pad;
            if(confirm) {
                const auto index=action(row.selected());
                if(index==ApplyDevice) return Intent::ApplyControls;
                if(index==Movement) expanded=!expanded;
                else if(index==RestoreDevice) map=Bindings{}.device(editing_pad);
                else if(!editing_pad || connected) {
                    capture_time=10;
                    reserved=false;
                }
            }
        }
    } else if(page==Page::Restore) {
        dialog.move(horizontal,2);
        if(confirm || back) {
            if(confirm && dialog.selected()) { draft={}; draft_speed=1;row.reset(); }
            open(Page::Rules,-1);
        }
    } else if(back) {
        open(Page::Categories,-1);
    } else if(page==Page::Text) {
        row.move(vertical,2);
        if(horizontal && row.selected()) draft_edition=Edition((int(draft_edition)+3+horizontal)%3);
        else if(horizontal) draft_language=draft_language==Language::English?Language::Portuguese:Language::English;
        if(confirm) return Intent::ApplyText;
    } else if(page==Page::Video) {
        row.move(vertical,phone?4:5);
        if(horizontal) switch(row.selected()+phone) {
            case 0: preview=!preview;break;
            case 1: preview_size=PictureSize((int(preview_size)+3+horizontal)%3);break;
            case 2: if(!phone) preview_tube=Tube((int(preview_tube)+3+horizontal)%3);break;
            case 3: preview_volume=unsigned(std::clamp(int(preview_volume)+10*horizontal,0,100));break;
            default: preview_flashes=!preview_flashes;
        }
        if(confirm) return Intent::ApplyVideo;
    } else if(page==Page::Interface) {
        row.move(vertical,phone?5:4);
        if(horizontal) {
            bool* const choices[]{&preview_enhanced,&preview_battle,&preview_field,&preview_light,&preview_adjust};
            auto& choice=*choices[row.selected()];
            choice=!choice;
        }
        if(confirm) return Intent::ApplyVideo;
    } else {
        row.move(vertical,6);
        const unsigned selected=row.selected();
        if(selected==5) {
            if(confirm) open(Page::Restore);
        } else if(confirm) return Intent::ApplyRules;
        else if(horizontal && selected==0) draft_speed=1u<<((int(draft_speed/2)+3+horizontal)%3);
        else if(horizontal && selected==4) draft_mapping=!draft_mapping;
        else if(horizontal) {
            const auto i=selected-1;
            const int count=i?3:5;
            unsigned next=(int(choice(i))+horizontal+count)%count;
            if(i==0) draft.encounters=rates[next];
            else (i==1?draft.experience:draft.meseta)=1u<<next;
        }
    }
    return Intent::None;
}

bool free_exploration(const Machine& machine) {
    // Only the field loop's normal display wait ($7D74), never a fade,
    // an arrival, a service, a battle or the cartridge's own pause.
    const auto& s=machine.state();
    if(s.byte(0xf600)!=12 || !s.video.display() || s.word(0xf63a) ||
       s.word(0xf734) || s.word(0xfff0)) return false;
    // The same busy flags checked before opening a new field menu at $99D2.
    for(auto address:{0xde70,0xde10,0xde54,0xcd10,0xde58,0xf750})
        if(s.word(address)) return false;
    if(s.byte(0xc710) || s.word(0xde40)) return false;
    // A request can precede the reader's busy flag by a frame.
    for(unsigned a=0xcd00;a<0xcd10;a+=2) if(s.word(a)) return false;
    // $94CC shifts the seven following requests and the empty tail.
    for(unsigned a=0xde12;a<0xde20;a+=2) if(s.word(a)) return false;
    auto& p=machine.continuation();
    for(unsigned i=0;i<p.depth;++i)
        if(p.stack[i].caller==0x7d74) return true;
    return false;
}
} // namespace psii::app
