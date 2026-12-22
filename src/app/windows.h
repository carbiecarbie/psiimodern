// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/game_text.h"
#include <optional>

namespace psii::app {
// The corners of a panel are cut, and what lies behind shows there.
constexpr int panel_cut=3;

// Host drawing commands in 320 x 224 coordinates. Keep text as text until
// the final draw, so the existing R4 atlas can use the whole output scale.
struct WindowDraw {
    enum Kind { Backing, Shade, Panel, Highlight, Previous, Line, Jewel, Text, Picture, Gauge, Dim } kind;
    double x,y,w,h;
    unsigned color{};
    std::string value;
    unsigned align{};
};
using WindowList=std::vector<WindowDraw>;
double window_width(std::string_view,double size);

// Rebuild solely from what the game is showing at this presentation boundary.
// No second cursor, message timer or copy of the player's pending choices.
class GameWindows {
public:
    struct Box { int x,y,w,h; };
    enum class Role { None, Choices, People, Bag, Actions, Target, Vitals, Message,
        Condition, Money, Order, Techniques, Attributes, Gear, Identity, Learned,
        Name, Slots, Shop, Profile, Art, Battle, Destination, Track };
    static Role role(unsigned id);
    static void dialogue(WindowList&,Box,const pt::Page&,unsigned visible);
    static bool can_inspect(const ConsoleState&);
    // The same battle windows over the 3D view. The parts that covered the
    // old windows remove those from the interface layer instead.
    static void over_scene(const WindowList&,WindowList& result,std::span<std::uint32_t,320*224> interface);
    const WindowList& compose(const ConsoleState&,const GameText&,int bags=-1,
                              std::span<std::uint32_t> pixels={});
private:
    // Visual continuity only. The number beside the bar always reads
    // the live HP. Track members, not their current battle positions.
    struct Damage {
        unsigned frame{},hp{},limit{},remaining{};
        double shown{},start{};
        double update(unsigned now,unsigned value,unsigned maximum);
    };
    std::array<Damage,8> damage{};
    struct Panel {
        unsigned id{},plane{};
        Box box{};
    };
    struct Frame;
    std::array<Panel,117> panels{};
    using Table=std::vector<std::string>;
    Table items,techniques,places,jobs;
    std::array<char,256> letters{};
    std::optional<Edition> edition;
    WindowList list;
    void prepare(const GameText&);
};
} // namespace psii::app
