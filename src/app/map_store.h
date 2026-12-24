// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/cartridge.h"
#include <memory>
#include <optional>

namespace psii {
// A location is a walking square in a cartridge area. No artwork or loot.
struct Square {
    unsigned area{},x{},y{};
    auto operator<=>(const Square&) const = default;
};
enum class Arrival : unsigned { Break, Entry, Walk, Passage, Drop };
struct Visit {
    Square at;
    Arrival via{};
    bool operator==(const Visit&) const = default;
};
struct SeenChest {
    Square at;
    unsigned number{};
    bool operator==(const SeenChest&) const = default;
};
struct Discoveries {
    std::vector<Visit> trail;
    std::vector<Square> hazards,marks;
    std::vector<SeenChest> chests;
    bool operator==(const Discoveries&) const = default;
};

class MapStore {
    struct State;
    std::unique_ptr<State> data;
public:
    enum class Stage { BackupPrepare, BackupSettle, Prepare, Settle, Identical };
    using Hook=bool(*)(Stage);
    MapStore();
    ~MapStore();
    void open(const std::filesystem::path& directory,const Image&,bool recovery) noexcept;
    void enable(bool);
    Discoveries* active();
    bool warning();
    bool write_failed() const;
    bool unconfirmed();        // since the last call. The record of the main save only
    bool has_metadata() const;
    void observe(SlotEvent,unsigned,const Image&) noexcept;
    // Only SaveStore calls these, while holding the profile lock.
    void prepare(bool backup,const std::filesystem::path& temp,const Image&) noexcept;
    void committed(bool backup,const Image&,bool replaced) noexcept;
    Hook fault{};
};
}
