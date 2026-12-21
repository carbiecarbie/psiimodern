// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/registry.h"

namespace psii {
// Sound RAM is byte addressed. Zero is a valid reset address. The two
// command polls below are internal joins, never alternative reset entries.
struct DrumSite {
    enum class Group { Boot, Output, Select, Setup, Playback };
    Group group{};
    unsigned size{};
    Flow flow{};
    unsigned target{};
    constexpr bool allows(unsigned from,unsigned to) const {
        if(!size) return false;
        if(flow==Flow::Return) return to==0x0c || to==0x104;
        if(flow!=Flow::Next && to==target) return true;
        return (flow==Flow::Next || flow==Flow::Branch) && to==from+size;
    }
};
inline constexpr auto drumSites=[] {
    std::array<DrumSite,280> sites{};
    auto group=[&](unsigned at,DrumSite::Group owner,std::string_view lengths) {
        for(auto n:lengths) {
            if(sites.at(at).size || n<'1' || n>'3') throw "Invalid drum region";
            sites[at]={owner,unsigned(n-'0')};
            at+=n-'0';
        }
    };
    using Group=DrumSite::Group;
    group(0,Group::Boot,"1132233");
    group(0x0f,Group::Output,"12313322113131");
    group(0x68,Group::Select,"3232323232323232333");
    for(unsigned i=0;i<8;++i) group(0x99+11*i,Group::Setup,i==7 ? "332" : "3323");
    group(0xee,Group::Playback,"3133121122311112313133");
    auto edge=[&](unsigned pc,unsigned target,Flow kind) {
        auto& item=sites.at(pc);
        if(!item.size || !sites.at(target).size) throw "Invalid drum transition";
        item.flow=kind;
        item.target=target;
    };
    for(auto pc:{9,0x101}) edge(pc,0xf,Flow::Call);
    for(auto pc:{0xc,0x96,0x115}) edge(pc,0x68,Flow::Jump);
    edge(0x1e,0x19,Flow::Branch);
    sites[0x29].flow=Flow::Return;
    edge(0x6d,0x96,Flow::Branch);
    constexpr unsigned choices[]{0xba,0xc5,0xa4,0x99,0xe6,0xd0,0xdb};
    for(unsigned i=0;i<7;++i) {
        edge(0x72+5*i,choices[i],Flow::Branch);
        edge(0xa1+11*i,0xee,Flow::Jump);
    }
    edge(0x93,0xaf,Flow::Jump);
    edge(0xf9,0xf9,Flow::Branch);
    edge(0x108,0x115,Flow::Branch);
    edge(0x10e,0x68,Flow::Branch);
    edge(0x112,0xf8,Flow::Jump);
    return sites;
}();
constexpr const DrumSite* drum_site(unsigned pc,Processor cpu=Processor::Sound,Space space=Space::SoundRam) {
    if(cpu!=Processor::Sound || space!=Space::SoundRam || pc>=drumSites.size()) return nullptr;
    return drumSites[pc].size ? &drumSites[pc] : nullptr;
}
} // namespace psii
