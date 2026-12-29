// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/preferences.h"
#include "app/platform.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <SDL2/SDL_gamecontroller.h>
#include <SDL2/SDL_scancode.h>
#include <string>

namespace psii {
namespace fs=std::filesystem;
namespace {
constexpr std::string_view header="psiimodern-options 1\n";
constexpr std::array<std::string_view,5> rates{"off","normal","half","double","quarter"};

// Empty when the file is not there or is longer than any valid one. Nothing
// when it exists and cannot be read: its contents must not be replaced.
std::optional<std::string> contents(const fs::path& file,std::size_t limit) {
    platform::File input;
    if(!input.open(file,true)) return platform::missing(true)?std::optional(std::string{}):std::nullopt;
    const auto size=input.size();
    if(!size) return {};
    if(*size>=limit) return std::string{};
    std::string bytes(std::size_t(*size),'\0');
    if(!input.read(bytes.data(),bytes.size())) return {};
    return bytes;
}
}

std::optional<Options> parse_options(std::string_view row) {
    // Require canonical decimal digits and exactly one space between fields.
    unsigned battle=Options::original;
    if(row.ends_with(" fast")) {battle=Options::fast;row.remove_suffix(5);}
    else if(row.ends_with(" entry")) {battle=Options::entry;row.remove_suffix(6);}
    const auto split=row.find(' ');
    if(split==row.npos) return {};
    const auto length=row.size()-split;
    if((length!=4 && length!=7 && length!=9) || row[split+2]!=' ') return {};
    for(unsigned i=0;i<rates.size();++i) {
        if(row.substr(0,split)!=rates[i]) continue;
        Options value{i,unsigned(row[split+1]-'0'),unsigned(row[split+3]-'0')};
        if(length!=4) {
            if(row[split+4]!=' ' || (row.back()!='0' && row.back()!='1')) return {};
            // Early M15 profiles stored three speeds. Keep a shared value
            // or use original movement if those settings disagreed.
            const auto speeds=row.substr(split+5,length-6);
            if(speeds.find_first_not_of("234")!=row.npos) return {};
            if(speeds.find_first_not_of(speeds.front())==row.npos)
                value.walking=speeds.front()-'0';
            value.run=row.back()=='1';
        }
        value.battle=battle;
        if(value.valid()) return value;
    }
    return {};
}

static std::optional<Options> load_options(const fs::path& directory) {
    const auto bytes=contents(directory/"options.txt",64);
    if(!bytes) return {};
    std::string_view text(*bytes);
    if(!text.starts_with(header) || !text.ends_with('\n')) return Options{};
    text.remove_prefix(header.size());
    if(text.empty()) return Options{};
    text.remove_suffix(1);
    return parse_options(text).value_or(Options{});
}
Options read_options(const fs::path& directory) {return load_options(directory).value_or(Options{});}

// The caller holds the profile lock. Never truncate the last good file.
static bool replace(const fs::path& directory,const std::string& name,const std::string& text) {
    const auto target=directory/(name+".txt");
    const auto tmp=directory/(name+".tmp-"+std::to_string(platform::process())+
                              "-"+std::to_string(platform::ticks()));
    platform::File file;
    if(file.create(tmp)!=platform::File::Made::Yes) return false;
    const bool ready=file.write(text.data(),text.size()) && file.flush();
    // In place is enough here. A power cut would bring back the last choices.
    if(file.close() && ready && platform::replace(tmp,target)!=platform::Replaced::No) return true;
    platform::remove(tmp);
    return false;
}

bool write_options(const fs::path& directory,Options value) {
    if(!value.valid()) return false;
    std::string movement;
    if(value.walking!=2 || value.run)
        movement=" "+std::to_string(value.walking)+(value.run?"1":"0");
    if(value.battle==Options::entry) movement+=" entry";
    if(value.battle==Options::fast) movement+=" fast";
    return replace(directory,"options",std::string(header)+std::string(rates[value.encounters])+" "+
                   std::to_string(value.experience)+" "+std::to_string(value.meseta)+movement+"\n");
}

namespace app {
Language system_language() {
    return platform::brazilian()?Language::Portuguese:Language::English;
}
Bindings::Bindings():
    keyboard{SDL_SCANCODE_UP,SDL_SCANCODE_DOWN,SDL_SCANCODE_LEFT,SDL_SCANCODE_RIGHT,
             SDL_SCANCODE_A,SDL_SCANCODE_S,SDL_SCANCODE_D,SDL_SCANCODE_RETURN,SDL_SCANCODE_F1,SDL_SCANCODE_TAB,SDL_SCANCODE_M,
             SDL_SCANCODE_V,SDL_SCANCODE_I,SDL_SCANCODE_B},
    controller{SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,
               SDL_CONTROLLER_BUTTON_DPAD_LEFT,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
               SDL_CONTROLLER_BUTTON_X,SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,
               SDL_CONTROLLER_BUTTON_START,SDL_CONTROLLER_BUTTON_BACK,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
               SDL_CONTROLLER_BUTTON_LEFTSHOULDER,SDL_CONTROLLER_BUTTON_Y,SDL_CONTROLLER_BUTTON_RIGHTSTICK,
               SDL_CONTROLLER_BUTTON_LEFTSTICK} {}

bool Bindings::allowed(bool pad,int code) {
    if(pad) return code>=SDL_CONTROLLER_BUTTON_A && code<=SDL_CONTROLLER_BUTTON_DPAD_RIGHT
                    && code!=SDL_CONTROLLER_BUTTON_GUIDE;
    return (code>=SDL_SCANCODE_A && code<=SDL_SCANCODE_F11 &&
            code!=SDL_SCANCODE_ESCAPE && code!=SDL_SCANCODE_CAPSLOCK &&
            !(code>=SDL_SCANCODE_F2 && code<=SDL_SCANCODE_F5)) ||
           (code>=SDL_SCANCODE_INSERT && code<=SDL_SCANCODE_NONUSBACKSLASH &&
            code!=SDL_SCANCODE_NUMLOCKCLEAR) ||
           (code>=SDL_SCANCODE_F13 && code<=SDL_SCANCODE_F24) ||
           code==SDL_SCANCODE_INTERNATIONAL1 || code==SDL_SCANCODE_LSHIFT || code==SDL_SCANCODE_RSHIFT;
}

static bool valid_map(const Mapping& map,bool pad) {
    for(unsigned i=0;i<map.size();++i) {
        if(!Bindings::allowed(pad,map[i])) return false;
        for(unsigned j=0;j<i;++j) if(map[i]==map[j]) return false;
    }
    return true;
}

// SDL2 scancodes and standard button IDs, independent of the current layout
// and of the instance number assigned to a newly attached controller.
static void read_bindings(std::string_view text,Bindings& result,unsigned count,bool legacy=true) {
    for(bool pad:{false,true}) {
        const std::string_view prefix=pad?"pad ":"keys ";
        auto rest=text;
        bool found=false;
        Mapping candidate{};
        while(!rest.empty()) {
            auto end=rest.find('\n');
            auto line=rest.substr(0,end);
            rest=end==rest.npos?std::string_view{}:rest.substr(end+1);
            if(!line.starts_with(prefix)) continue;
            if(found) {found=false;break;}
            found=true;
            line.remove_prefix(prefix.size()-1);
            for(unsigned i=0;i<count;++i) {
                auto& code=candidate[i];
                if(!line.starts_with(' ')) {found=false;break;}
                auto [ptr,ec]=std::from_chars(line.data()+1,line.data()+line.size(),code);
                if(ec!=std::errc{}) {found=false;break;}
                line.remove_prefix(ptr-line.data());
            }
            if(!found || !line.empty()) {found=false;break;}
        }
        // Fill only missing actions. Preserve an older binding even if
        // it already uses a suggested shortcut.
        if(found) for(unsigned i=count;i<candidate.size();++i) {
            auto free=[&](int c) {
                return Bindings::allowed(pad,c) &&
                    std::find(candidate.begin(),candidate.begin()+i,c)==candidate.begin()+i;
            };
            int code=result.device(pad)[i];
            if(!free(code)) {
                code=pad?(i==9?int(SDL_CONTROLLER_BUTTON_LEFTSHOULDER):int(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)):
                         int(SDL_SCANCODE_Z);
                while(code>0 && !free(code)) --code;
            }
            candidate[i]=code;
        }
        if(found && valid_map(candidate,pad)) {
            if(legacy && !pad && candidate[9]==SDL_SCANCODE_LSHIFT &&
               std::find(candidate.begin(),candidate.end(),SDL_SCANCODE_TAB)==candidate.end())
                candidate[9]=SDL_SCANCODE_TAB;
            result.device(pad)=candidate;
        }
    }
}

static constexpr std::string_view version="psiimodern-launcher 1\n";
static constexpr std::string_view bilingual="psiimodern-launcher 2\n";
static constexpr std::string_view unified="psiimodern-launcher 3\n";
static constexpr std::string_view editions="psiimodern-launcher 4\n";
static bool safe(const fs::path& path) {
    static constexpr fs::path::value_type breaks[]{0,'\r','\n'};
    return path.empty() || (path.is_absolute() && path.native().size()<32768 &&
           path.native().find_first_of(breaks,0,3)==fs::path::string_type::npos);
}

static Settings fresh() {
    Settings value;
    value.size=first_size;
    value.battle_light=first_light;
    return value;
}
Settings read_settings(const fs::path& directory) {
    const auto bytes=contents(directory/"launcher.txt",12*32768);
    if(!bytes) {
        Settings unknown=fresh();
        unknown.unread=true;
        return unknown;
    }
    std::string_view text(*bytes);
    auto take=[&](std::string_view prefix) {
        if(!text.starts_with(prefix)) return false;
        text.remove_prefix(prefix.size());
        return true;
    };
    Settings value;
    const bool packed=take(editions);
    const bool modern=packed?take("profile\n"):take(unified);
    const bool both=!packed && (modern?take("two\n"):take(bilingual));
    if(packed) {
        if(!modern && !take("basic\n")) return fresh();
    } else if(!both && !(modern?take("one\n"):take(version))) return fresh();
    if(take("pt-BR\n")) value.language=Language::Portuguese;
    else if(take("en\n")) value.language=Language::English;
    else if(!take("auto\n")) return fresh();
    if(take("fullscreen\n")) value.fullscreen=true;
    else if(!take("window\n")) return fresh();
    auto read_path=[&](fs::path& result) {
        const auto end=text.find('\n');
        if(end==text.npos) return false;
        const auto line=text.substr(0,end);
        text.remove_prefix(end+1);
        if(line.empty()) return true;
        const auto path=platform::path(line);
        if(!path) return false;
        result=*path;
        return safe(result);
    };
    if(!read_path(value.path)) return fresh();
    if(packed || both) {
        if(take("tec-toy\n")) value.edition=Edition::TecToy;
        else if(packed && take("pt-BR-ja\n")) value.edition=Edition::NewPortuguese;
        else if(!take("original\n")) return fresh();
        if(!read_path(value.text_path)) return fresh();
        if((both || value.edition==Edition::TecToy) && value.text_path.empty()) return fresh();
        if(packed && (!read_path(value.pack_path) || value.pack_path.empty())) return fresh();
    }
    value.reduce_flashes=take("reduce-flashes\n");
    take("transparent\n"); // An option of 1.0.0. The next save drops it.
    value.mapping=take("mapping\n");
    value.enhanced=take("enhanced\n");
    value.battle_3d=take("battle-3d\n");
    value.battle_light=take("battle-light\n");
    value.field_3d=take("field-3d\n");
    value.adjust=!take("adjust off\n");
    if(take("size fit\n")) value.size=PictureSize::Fit;
    else if(take("size tv\n")) value.size=PictureSize::Television;
    if(take("crt monitor\n")) value.tube=Tube::Monitor;
    else if(take("crt tv\n")) value.tube=Tube::Television;
    for(unsigned n=0;n<100;n+=10)
        if(take("volume "+std::to_string(n)+"\n")) {value.volume=n;break;}
    if(modern) {
        if(!take("gameplay ")) return fresh();
        if(take("4 ")) value.speed=4;
        else if(take("2 ")) value.speed=2;
        else if(!take("1 ")) return fresh();
        const auto end=text.find('\n');
        if(end==text.npos) return fresh();
        auto row=text.substr(0,end);
        const auto split=row.find(' ');
        if(split==row.npos || row.size()!=split+4) return fresh();
        value.gameplay=parse_options(row);
        if(!value.gameplay) return fresh();
        text.remove_prefix(end+1);
    }
    if(take("controls 1\n")) read_bindings(text,value.bindings,9);
    else if(take("controls 2\n")) read_bindings(text,value.bindings,10);
    else if(take("controls 3\n")) read_bindings(text,value.bindings,11);
    else if(take("controls 4\n")) read_bindings(text,value.bindings,11,false);
    else if(take("controls 5\n")) read_bindings(text,value.bindings,13,false);
    else if(take("controls 6\n")) read_bindings(text,value.bindings,BindingCount,false);
    else if(!text.empty() && !text.starts_with("controls ")) return fresh();
    return value;
}

Settings read_profile(const fs::path& directory) {
    auto value=read_settings(directory);
    if(!value.gameplay) {
        const auto known=load_options(directory);
        if(!known) value.unread=true;
        const auto old=known.value_or(Options{});
        value.gameplay=Options{old.encounters,old.experience,old.meseta};
    }
    return value;
}
bool write_settings(const fs::path& directory,const Settings& value) {
    const bool both=!value.text_path.empty();
    const bool packed=!value.pack_path.empty();
    if(value.unread || !safe(value.path) || !safe(value.text_path) || !safe(value.pack_path) ||
       (value.edition==Edition::TecToy && !both) ||
       (value.edition==Edition::NewPortuguese && !packed) ||
       unsigned(value.edition)>unsigned(Edition::NewPortuguese) ||
       value.volume>100 || value.volume%10) return false;
    // Preserve all three existing formats for profiles without a pack.
    std::string text(both?bilingual:version);
    if(value.gameplay) text=std::string(unified)+(both?"two\n":"one\n");
    else if(value.speed!=1) return false;
    if(packed) text=std::string(editions)+(value.gameplay?"profile\n":"basic\n");
    text+=!value.language?"auto\n":*value.language==Language::Portuguese?"pt-BR\n":"en\n";
    text+=value.fullscreen?"fullscreen\n":"window\n";
    auto append=[&](const fs::path& path) {
        if(!path.empty()) {
            const auto name=platform::utf8(path);
            if(!name) return false;
            text+=*name;
        }
        text+='\n';
        return true;
    };
    if(!append(value.path)) return false;
    if(packed || both) {
        text+=value.edition==Edition::TecToy?"tec-toy\n":
              value.edition==Edition::NewPortuguese?"pt-BR-ja\n":"original\n";
        if(!append(value.text_path)) return false;
        if(packed && !append(value.pack_path)) return false;
    }
    if(value.reduce_flashes) text+="reduce-flashes\n";
    if(value.mapping) text+="mapping\n";
    if(value.enhanced) text+="enhanced\n";
    if(value.battle_3d) text+="battle-3d\n";
    if(value.battle_light) text+="battle-light\n";
    if(value.field_3d) text+="field-3d\n";
    if(!value.adjust) text+="adjust off\n";
    if(value.size!=PictureSize::Exact) text+=value.size==PictureSize::Fit?"size fit\n":"size tv\n";
    if(value.tube!=Tube::Off) text+=value.tube==Tube::Monitor?"crt monitor\n":"crt tv\n";
    if(value.volume!=100) text+="volume "+std::to_string(value.volume)+"\n";
    if(value.gameplay) {
        auto o=*value.gameplay;
        if(!o.valid() || o!=Options{o.encounters,o.experience,o.meseta} ||
           (value.speed!=1 && value.speed!=2 && value.speed!=4)) return false;
        text+="gameplay "+std::to_string(value.speed)+" "+std::string(rates[o.encounters])+
              " "+std::to_string(o.experience)+" "+std::to_string(o.meseta)+"\n";
    }
    if(value.bindings!=Bindings{}) {
        text+="controls 6\n";
        for(bool pad:{false,true}) {
            const auto& map=value.bindings.device(pad);
            if(!valid_map(map,pad)) return false;
            text+=pad?"pad":"keys";
            for(auto code:map) text+=" "+std::to_string(code);
            text+='\n';
        }
    }
    return replace(directory,"launcher",text);
}

template<class T,class Read,class Write>
static Result update(const fs::path& dir,T& baseline,const T& next,Read read,Write write) {
    std::error_code ec;
    fs::create_directories(dir,ec);
    if(ec) return Result::Failed;
    platform::File lock;
    const auto held=lock.lock(dir/"psii.sav.lock");
    if(held!=platform::File::Held::Yes)
        return held==platform::File::Held::Busy?Result::Busy:Result::Failed;
    const std::optional<T> current=read(dir);
    if(!current) return Result::Failed;
    if(*current!=baseline) {
        baseline=*current;
        return Result::Conflict;
    }
    if(!write(dir,next)) return Result::Failed;
    baseline=next;
    return Result::Saved;
}
template<auto Read> static std::optional<Settings> known(const fs::path& dir) {
    auto value=Read(dir);
    if(value.unread) return {};
    return value;
}
Result publish(const fs::path& dir,Settings& baseline,const Settings& next) {
    return update(dir,baseline,next,known<read_settings>,write_settings);
}
Result publish_profile(const fs::path& dir,Settings& baseline,const Settings& next) {
    return update(dir,baseline,next,known<read_profile>,write_settings);
}
Result publish(const fs::path& dir,Options& baseline,Options next) {
    return update(dir,baseline,next,load_options,write_options);
}
} // namespace app
} // namespace psii
