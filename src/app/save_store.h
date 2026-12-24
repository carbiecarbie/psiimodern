// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/cartridge.h"
#include "app/map_store.h"
#include <memory>

namespace psii {
class SaveStore {
    struct Handle;
    std::unique_ptr<Handle> lock;
    std::filesystem::path file,backup;
    Image bytes{};
    bool recovered{},unsure{},told{};
public:
    MapStore maps;
    enum class Stage { Write, Flush, Replace, Published };
    using Hook=bool(*)(Stage);
    static std::filesystem::path standard();
    explicit SaveStore(const std::filesystem::path& directory);
    SaveStore(const SaveStore&)=delete;
    SaveStore& operator=(const SaveStore&)=delete;
    ~SaveStore();
    const Image& image() const {return bytes;}
    bool used_backup() const {return recovered;}
    // The last save is in place, but a power cut could still undo it. Said once
    // until the system confirms a save again.
    bool unconfirmed();
    void store(const Image&,Hook test=nullptr);
};
} // namespace psii
