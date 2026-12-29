// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/game_text.h"
#include "console/machine.h"
#include <algorithm>

namespace psii {
namespace {
void update_sum(Bytes& view) {
    unsigned sum=0;
    for(unsigned i=0x200;i<view.size();i+=2) sum+=256*view[i]+view[i+1];
    view[0x18e]=std::uint8_t(sum>>8);
    view[0x18f]=std::uint8_t(sum);
}
}

const Bytes& GameText::original() const {
    return selected==Edition::Original?active.bytes:inactive[unsigned(Edition::Original)];
}

const Bytes& GameText::prepared(Edition edition) const {
    if(edition==selected) return active.bytes;
    const auto& source=inactive.at(unsigned(edition));
    if(source.empty()) throw std::logic_error("Game text has not been prepared");
    return source;
}

void GameText::prepare_book(pt::Book book) {
    if(selected==Edition::NewPortuguese) throw std::logic_error("Cannot replace the active text source");
    auto cart=active;
    if(selected!=Edition::Original) cart.bytes=original();
    auto next=std::make_unique<pt::Reader>(cart,std::move(book));
    next->prepare(cart.bytes);
    update_sum(cart.bytes);
    inactive[unsigned(Edition::NewPortuguese)]=std::move(cart.bytes);
    reader=std::move(next);
}

void GameText::before(Machine& m) {
    const auto pc=m.main().getPC();
    if(pc!=0x110fc && pc!=0x1126a && pc!=0xfb56 && pc!=0x7994 && pc!=0x799a &&
       pc!=0x94f4 && pc!=0x206) return;
    if(translation() && !m.main().accepting()) reader->before(pc,m.s);
}

void GameText::paint(const Machine& m,pt::Pixels pixels,std::uint32_t ink,std::uint32_t paper) const {
    if(translation()) reader->paint(m.s,pixels,ink,paper);
}

void GameText::validate(Edition edition,const std::filesystem::path& path) {
    if(edition==Edition::NewPortuguese) pt::load_book(path);
    if(edition==Edition::TecToy) Cartridge::brazilian_data(path);
}

// The two original fonts differ at tile 109. Each ink mask covers some
// bytes of a tile. The uncovered positions follow as individual bytes.
GameText::Tile GameText::glyph(const Bytes& data) {
    unsigned at=0x29eb8;
    Tile tile{};
    for(unsigned index=0;index<=109;++index) {
        unsigned covered=0;
        for(unsigned n=data.at(at++);n;--n) {
            const auto ink=data.at(at++);
            unsigned mask=0;
            for(unsigned j=0;j<4;++j) mask=(mask<<8)|data.at(at++);
            covered|=mask;
            for(unsigned j=0;j<32;++j) if(mask&(1u<<(31-j))) tile[j]=ink;
        }
        for(unsigned j=0;j<32;++j) if(!(covered&(1u<<(31-j)))) tile[j]=data.at(at++);
    }
    return tile;
}

void GameText::prepare(Edition edition,const std::filesystem::path& path) {
    if(edition==Edition::Original) return;
    if(selected==edition) throw std::logic_error("Cannot replace the active text source");
    if(edition==Edition::NewPortuguese) return prepare_book(pt::load_book(path));
    auto data=Cartridge::brazilian_data(path);
    auto view=original();
    auto copy=[&](unsigned begin,unsigned end) {
        std::copy(data.begin()+begin,data.begin()+end,view.begin()+begin);
    };
    // Only the text operand changes at $E19E. The inventor, title,
    // original instructions and numeric item fields stay US-owned.
    view[0xe1a1]=data[0xe1a1];
    view[0xe6bb]=data[0xe6bb]; // Alternate dialogue table, speaker 12
    copy(0x11412,0x11496); // Prompts and jobs
    copy(0x114ea,0x1150e); // Short labels
    for(unsigned item=0;item<128;++item) {
        const unsigned name=0x12d68+16*item;
        copy(name,name+10);
    }
    copy(0x13b1e,0x149b6); // Fixed window drawings
    copy(0x155a0,0x155c4); // Command labels
    copy(0x15650,0x16250); // Working templates initialized at $116A4
    copy(0x1779e,0x17c9e); // Opponent names
    copy(0x18be2,0x23252); // Message directories and streams
    copy(0x29eb8,0x2ac66); // Packed font
    // Two consecutive scene pictures with lettering. The first changes
    // size. Its successor needs the corresponding data pointer.
    copy(0x3838a,0x38f22);
    copy(0x84a9,0x84ac);
    // Cold boot sums the words after the header. Keep that check intact
    // for the in-memory view as well as the unmodified English image.
    update_sum(view);
    english=glyph(original());
    portuguese=glyph(view);
    inactive[unsigned(Edition::TecToy)]=std::move(view);
}

void GameText::start(Edition edition) {
    if(selected==edition) return;
    prepared(edition);
    active.bytes.swap(inactive[unsigned(selected)]);
    active.bytes.swap(inactive[unsigned(edition)]);
    selected=edition;
    if(reader) reader->clear();
}

void GameText::switch_field(Machine& machine,Edition edition) {
    if(&machine.cartridge!=&active)
        throw std::logic_error("No matching game text session");
    if(selected==edition) return;
    if(selected!=Edition::TecToy && edition!=Edition::TecToy) {
        start(edition);
        machine.refresh_fast_clock();
        return;
    }
    const auto& alternate=prepared(edition);
    // Called between steps while the field menu holds playback. Never
    // replace the whole work area. It also contains numbers and names.
    auto& s=machine.s;
    for(unsigned i=0;i<3072;++i) {
        const auto from=active.bytes[0x15650+i],to=alternate[0x15650+i];
        if(from!=to && s.ram[0x8000+i]==from) s.ram[0x8000+i]=to;
    }
    const auto& tile=edition==Edition::TecToy?portuguese:english;
    std::copy(tile.begin(),tile.end(),s.video.ram.begin()+0xada0);
    start(edition);
    // The machine reads the program where it lies, and that just moved.
    machine.refresh_fast_clock();
}
} // namespace psii
