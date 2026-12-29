// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/adjust.h"
#include "app/preferences.h"
#include "console/cartridge.h"
#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>

namespace psii { struct ConsoleState; class Machine; }
namespace psii::app {
enum class StartAction { Play, SelectRom, Options, Quit };
struct StartStrings {
    std::string_view title, play, select_rom, options, quit, language;
};
const StartStrings& start_strings(Language language);

// Focus changes synchronously. Only its visual position trails input.
class Focus {
    unsigned selected_{};
    double position_{};
public:
    void reset(unsigned index=0) { selected_=index; position_=index; }
    void move(int direction,unsigned count=4);
    void advance(double seconds);
    unsigned selected() const { return selected_; }
    double position() const { return position_; }
    StartAction action() const { return static_cast<StartAction>(selected_); }
};

// The part of the output that shows the game picture. Television narrows each
// pixel to 32:35, as on a 4:3 screen.
SDL_Rect picture_area(int width,int height,PictureSize);

enum class Page { Setup, Rejected, Start, Categories, Rules, Video, Interface, Text, Controls, Restore };
enum class Key { None, Up, Down, Left, Right, Confirm, Back, Language, Fullscreen };
struct Navigation {
    Key direction=Key::None;
    std::uint64_t repeat{};
    bool blocked{};
    Key sample(int x,int y,std::uint64_t now,bool suppress=false);
};
// The cartridge polls held directions in game time. Keep the interval
// between menu moves in normal-speed frames, including speed changes.
struct PanelRepeat {
    unsigned held{},elapsed{};
    bool gated{},sampled{};
    unsigned filter(const ConsoleState&,unsigned buttons,unsigned speed);
};
enum class Intent { None, Choose, Play, Quit, Resume, ApplyRules, ApplyVideo, ApplyText, ApplyControls, Language, Toggle };
enum class Problem { None, Missing, Invalid, Brazilian, Japanese, Picker };
struct CartridgeChoice {
    std::filesystem::path path;
    bool revised{};
    Problem problem{};
    // Cancel is an empty path. A rejected replacement leaves the previous choice intact.
    std::optional<Cartridge> validate(const std::filesystem::path& candidate);
};

struct Menu {
    Page page=Page::Setup;
    Focus start,category,row,dialog;
    CartridgeChoice cartridge;
    Language language=Language::English,draft_language=Language::English;
    Options applied{},draft{};
    unsigned speed=1,draft_speed=1;
    bool expanded{};
    enum : unsigned { RestoreDevice=BindingCount, ApplyDevice, Movement, Rows };
    unsigned control_count() const {return expanded?Rows:Rows-4;}
    unsigned action(unsigned i) const {
        constexpr unsigned order[]{Movement,0,1,2,3,4,5,6,7,OptionsKey,MapKey,SpeedKey,
                                   WindowsKey,BagsKey,ViewKey,RestoreDevice,ApplyDevice};
        static_assert(std::size(order)==Rows);
        return order[!expanded && i?i+4:i];
    }
    Edition edition=Edition::Original,draft_edition=Edition::Original;
    bool reduce_flashes{},preview_flashes{};
    bool fullscreen{},preview{},paused{},pad{},enhanced{},preview_enhanced{};
    // On a phone there is no window to size and no CRT. The buttons of
    // a gamepad have a page only while one is connected. `touch` means that
    // the buttons on the glass are showing. They leave this area for the menu.
    bool phone{},touch{};
    std::optional<SDL_Rect> area;
    double dot=1;                       // output pixels in one of a desktop screen
    bool mapping{},draft_mapping{};
    bool battle_3d{},battle_light{},preview_battle{},preview_light{};
    bool field_3d{},preview_field{};
    bool adjust=true,preview_adjust=true;       // a row of phones
    Level battle_now=Level::High,field_now=Level::High;     // what the adjustment allows
    bool fine=true;                     // the phone can draw the High quality
    bool view_changes() const {
        return preview_battle!=battle_3d || preview_field!=field_3d || preview_light!=battle_light || preview_adjust!=adjust;
    }
    PictureSize size{},preview_size{};
    Tube tube{},preview_tube{};
    unsigned volume=100,preview_volume=100;
    void adopt(const Settings&);        // the saved picture and sound
    unsigned video_changes() const;
    Bindings bindings,edited;
    bool editing_pad{},connected{},reserved{};
    double capture_time{};
    std::optional<bool> wait_for_pad_release;
    std::optional<unsigned> conflict;
    void capture(int code);
    double slide{};
    void open(Page next,int direction=1);
    void advance(double seconds);
    Intent press(Key key);
    unsigned differences(Options other) const;
    static unsigned choice(Options,unsigned index);
    unsigned choice(unsigned index) const {return choice(draft,index);}
    unsigned section() const;           // of the five pages of options
    bool video() const {return section()==1 || section()==2;}
    bool listed(unsigned index) const {return index!=3 || !phone || connected;}
    void plug(bool gamepad);
    void applied_page();
};
bool free_exploration(const Machine&);

struct Atlas;
struct WindowDraw;
struct TouchLayout;
class Fingers;
class Artwork {
    SDL_Texture* sheet{};
public:
    explicit Artwork(SDL_Renderer*);
    ~Artwork();
    Artwork(const Artwork&)=delete;
    Artwork& operator=(const Artwork&)=delete;
    void windows(SDL_Renderer*,SDL_Texture*,SDL_Rect,std::span<const WindowDraw>) const;
    void map(SDL_Renderer*,const Menu&,const Atlas&,const psii::ConsoleState&) const;
    void draw(SDL_Renderer*,const Menu&,SDL_Texture* game=nullptr) const;
    void touch(SDL_Renderer*,const TouchLayout&,const Fingers&) const;
};
} // namespace psii::app
