// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/replay.h"
#include "app/preferences.h"
#include <algorithm>
#include <charconv>
#include <fstream>
#include <stdexcept>

namespace psii {
namespace {
void require(bool test) {
    if(!test) throw std::runtime_error("Recording identity, timing, line ending or input mismatch");
}
unsigned number(std::string_view text) {
    require(!text.empty() && (text.size()==1 || text[0]!='0'));
    unsigned n{};
    auto [end,err]=std::from_chars(text.data(),text.data()+text.size(),n);
    require(err==std::errc{} && end==text.data()+text.size());
    return n;
}
}
Image Replay::initial(const std::filesystem::path& path) {
    std::ifstream in(path,std::ios::binary);
    Image image;
    if(!in.read(reinterpret_cast<char*>(image.data()),image.size()) || in.peek()!=EOF || in.bad())
        throw std::runtime_error("Expected an 8192-byte initial cartridge image");
    return image;
}

Replay Replay::load(const std::filesystem::path& path,const Image& image,std::string_view rom) {
    std::ifstream in(path,std::ios::binary);
    std::string line;
    auto next=[&] {
        require(static_cast<bool>(std::getline(in,line)) && !in.eof());
        return std::string_view(line);
    };
    const auto header=next();
    const bool local=header=="psiimodern-input 1";
    require(local ? (rom==rev_a || rom==first_us) : (header=="psiimodern-recording 1" && rom==rev_a));
    require(next()=="rom "+std::string(rom));
    require(next()=="cart "+sha256(image));
    require(next()=="timing ntsc-v1");
    require(next()=="power 0");
    Replay result;
    if(local) {
        require(image==blank_save() || repairable(image));
        const auto row=next();
        require(row.starts_with("options "));
        const auto initial=parse_options(row.substr(8));
        require(initial.has_value());
        result.selections.push_back({0,*initial});
    }
    std::uint8_t mask=0;
    constexpr std::string_view keys="UDLRABCS";
    for(;;) {
        auto row=next();
        if(row.starts_with("end ")) {
            result.limit=number(row.substr(4));
            require(result.limit && in.peek()==EOF && !in.bad());
            if(local) require(result.selections.back().frame<result.limit);
            if(!result.changes.empty()) require(result.changes.back().frame<result.limit);
            return result;
        }
        const bool setting=local && row.starts_with("set ");
        require(setting || row.starts_with("pad "));
        row.remove_prefix(4);
        auto split=row.find(' ');
        require(split!=row.npos);
        auto frame=number(row.substr(0,split));
        // A physical change and the resulting selection may share a
        // latch. When both occur the pad always comes first.
        if(setting) {
            require(frame>result.selections.back().frame);
            if(!result.changes.empty()) require(frame>=result.changes.back().frame);
            const auto value=parse_options(row.substr(split+1));
            require(value && *value!=result.selections.back().value);
            result.selections.push_back({frame,*value});
            continue;
        }
        if(local && result.selections.size()>1) require(frame>result.selections.back().frame);
        if(!result.changes.empty()) require(frame>result.changes.back().frame);
        auto held=row.substr(split+1);
        std::uint8_t value=0;
        if(held!="-") {
            unsigned i=0;
            require(!held.empty());
            for(char ch:held) {
                auto pos=keys.find(ch,i);
                require(pos!=keys.npos);
                value|=1u<<pos;
                i=pos+1;
            }
        }
        require(mask!=value && (value&3)!=3 && (value&12)!=12);
        result.changes.push_back({frame,value});
        mask=value;
    }
}
std::uint8_t Replay::at(unsigned frame) const {
    // A recording ends before this latch, even if its last button was held.
    if(frame>=limit) return 0;
    auto it=std::upper_bound(changes.begin(),changes.end(),frame,
        [](unsigned index,Change change){return index<change.frame;});
    return it==changes.begin()?0:std::prev(it)->buttons;
}
Options Replay::options_at(unsigned frame) const {
    auto it=std::upper_bound(selections.begin(),selections.end(),frame,
        [](unsigned index,Selection change){return index<change.frame;});
    return it==selections.begin()?Options{}:std::prev(it)->value;
}
} // namespace psii
