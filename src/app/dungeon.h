// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/map_store.h"
#include "console/machine.h"
#include <set>
#include <map>

namespace psii::app {
bool dungeon(unsigned area);
Square leader(const ConsoleState&);
struct Trail {
    bool drop{},transition{},harm{},arriving=true,visited_outside{};
    void instruction(unsigned pc);
    void sample(const Machine&,Discoveries&);
};
struct Directions {
    std::vector<Square> steps;
    unsigned damage{};
};
// Presentation only. Each block covers four walking squares.
struct FloorPlan {
    unsigned width{},height{};
    Bytes blocks;
    std::array<std::uint8_t,256> contact{};
    static FloorPlan read(const Cartridge&,unsigned area);
    enum Terrain { Open, Wall, Exit };
    Terrain terrain(int x,int y) const;
};
enum Border : unsigned { North=1,South=2,West=4,East=8 };
struct Atlas {
    Discoveries& book;
    Square here,cursor;
    std::optional<Square> entrance;
    std::map<Square,std::set<Square>> edges;
    std::set<Square> ground,harm;
    std::map<Square,unsigned> visible;
    std::vector<unsigned> floors;
    std::vector<std::pair<Square,Square>> links,falls;
    Directions route;
    unsigned zoom=1;
    enum Mode { Overview, History, Return } mode{};
    explicit Atlas(Discoveries&,Square,const ConsoleState&,const Cartridge* = nullptr);
    void survey(unsigned area,const FloorPlan&);
    void change_floor(int);
    void mark();
    Directions directions(Square goal) const;
};
bool reveal(const ConsoleState&,std::span<std::uint32_t> pixels);
}
