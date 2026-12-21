// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/lettering.h"
#include "game/captions.h"

namespace psii {
struct ConsoleState;
namespace pt {
struct Noun {
    Text name,article,compact;
    View list_name() const { return compact.empty()?name:compact; }
};
struct Book {
    std::map<unsigned,Text> messages;
    std::array<Noun,128> items;
    std::array<Noun,127> enemies;
    std::array<Text,64> techniques;
    std::map<std::string,Noun,std::less<>> labels;
    // Two technique lists can gain the same technique on one level.
    std::array<std::array<bool,51>,8> learns_pair{};
    const Noun& label(std::string_view id) const;
    void lessons(const Cartridge&);
    Text format(unsigned key,const ConsoleState&) const;
};
// The file reader checks the identity of the complete local edition.
// The structural decoder is also tested without a ROM or a real script.
Book decode_book(std::string_view data);
Book load_book(const std::filesystem::path&);

// One progress clock per visible page. Ticks are video frames (two
// per panel check during the ending). No host waits or wall time.
struct Reading {
    std::vector<Page> pages;
    unsigned page{},elapsed{},visible{};
    bool turn(unsigned ticks,bool pressed,bool timed);
    bool complete() const {
        return !pages.empty() && visible==pages[page].characters;
    }
};

class Reader {
    Lettering font;
    Book book;
    Captions captions;
    std::map<unsigned,unsigned> endings;
    unsigned key{},origin{},mode{},last_frame{};
    unsigned panel{},level{};
    bool released{};
    Reading reading;
    void begin(ConsoleState&);
    void control(ConsoleState&);
public:
    Reader(const Cartridge&,Book);
    // Profile page clocks point into this reader's book.
    Reader(const Reader&)=delete;
    Reader& operator=(const Reader&)=delete;
    void prepare(Bytes& view) const;
    void before(unsigned pc,ConsoleState&);
    void paint(const ConsoleState&,Pixels,std::uint32_t ink,std::uint32_t paper);
    void clear();
    const Reading& progress() const {return reading;}
    unsigned message() const {return key;}
    const Page* profile(unsigned index) const {return captions.profile(index);}
    const Book& vocabulary() const {return book;}
    unsigned window() const {return panel;}
    bool visible(const ConsoleState&) const;
};
} // namespace pt
} // namespace psii
