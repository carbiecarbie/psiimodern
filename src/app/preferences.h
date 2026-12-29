// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/options.h"
#include "game/edition.h"
#include <filesystem>
#include <array>
#include <optional>
#include <string_view>

namespace psii {
namespace app {
enum class Language { Portuguese, English };
// Only the first eight entries are virtual pad bits. Append host actions
// so existing profiles keep their meaning.
enum HostAction : unsigned { OptionsKey=8, SpeedKey, MapKey, WindowsKey, BagsKey, ViewKey, BindingCount };
using Mapping=std::array<int,BindingCount>;
struct Bindings {
    Mapping keyboard,controller;
    Bindings();
    Mapping& device(bool pad) {return pad?controller:keyboard;}
    const Mapping& device(bool pad) const {return pad?controller:keyboard;}
    static bool allowed(bool pad,int code);
    template<class KeyDown,class ButtonDown>
    unsigned sample(KeyDown key,ButtonDown button) const {
        unsigned result=0;
        for(unsigned i=0;i<8;++i)
            if(key(keyboard[i]) || button(controller[i])) result|=1u<<i;
        if((result&3)==3) result&=~3u;
        if((result&12)==12) result&=~12u;
        return result;
    }
    bool operator==(const Bindings&) const = default;
};
enum class PictureSize { Exact, Fit, Television };
// A profile that chose nothing yet. A file without a size keeps meaning Exact.
#ifdef __ANDROID__
inline constexpr PictureSize first_size=PictureSize::Fit;
inline constexpr bool first_light=true;
#else
inline constexpr PictureSize first_size=PictureSize::Exact;
inline constexpr bool first_light=false;
#endif
enum class Tube { Off, Monitor, Television };
struct Settings {
    std::filesystem::path path;
    std::optional<Language> language;
    bool fullscreen{};
    std::filesystem::path text_path{},pack_path{};
    Edition edition=Edition::Original;
    Bindings bindings{};
    bool reduce_flashes{},mapping{},enhanced{};
    bool battle_3d{},field_3d{};
    bool battle_light{};                // the lighter quality, for both
    bool adjust=true;                   // lower the 3D to keep the pace. Phones only
    PictureSize size=PictureSize::Exact;
    Tube tube=Tube::Off;
    unsigned volume=100;                // 0 to 100 in steps of ten
    unsigned speed=1;
    std::optional<Options> gameplay;
    bool unread{};                      // the files exist and could not be read. Never written over
    bool operator==(const Settings&) const = default;
};
Language system_language();
Settings read_settings(const std::filesystem::path& directory);
Settings read_profile(const std::filesystem::path& directory);
bool write_settings(const std::filesystem::path& directory,const Settings&);

// A launcher takes the same exclusive lock as a running player, but
// never opens a cartridge save. A failed comparison returns the new
// baseline so a stale page cannot silently overwrite a newer choice.
enum class Result { Saved, Busy, Conflict, Failed };
Result publish_profile(const std::filesystem::path&,Settings& baseline,const Settings& next);
Result publish(const std::filesystem::path&,Settings& baseline,const Settings& next);
Result publish(const std::filesystem::path&,Options& baseline,Options next);
}
// The private input manifest and player preferences use one value grammar.
std::optional<Options> parse_options(std::string_view);
Options read_options(const std::filesystem::path& directory);
bool write_options(const std::filesystem::path& directory,Options);
} // namespace psii
