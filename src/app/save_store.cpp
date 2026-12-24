// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/save_store.h"
#include "app/platform.h"
#include <optional>
#include <stdexcept>
#include <utility>

namespace psii {
namespace fs=std::filesystem;
namespace {
using platform::fail,platform::File;
struct Existing {
    bool exists{};
    std::optional<Image> image;
};
Existing load(const fs::path& name) {
    File f;
    if(!f.open(name)) {
        if(platform::missing()) return {};
        fail("Open save");
    }
    const auto size=f.size();
    if(!size) fail("Get save size");
    Image data;
    if(*size!=data.size()) return {true,{}};
    if(!f.read(data.data(),data.size())) throw std::runtime_error("Failed to read entire save");
    return {true,data};
}

void preserve(const fs::path& original) {
    for(unsigned id=1;id<=1000;id++) {
        fs::path copy=original;
        copy+=".damaged-"+std::to_string(id);
        const auto made=platform::copy(original,copy);
        if(made==File::Made::Yes) return;
        if(made!=File::Made::Exists) fail("Preserve damaged save");
    }
    throw std::runtime_error("Cannot preserve damaged save");
}

// True once the system confirms that the new file survives a power cut.
bool publish(const fs::path& target,const Image& bytes,SaveStore::Hook hook,MapStore& maps,bool backup) {
    File f;
    fs::path tmp;
    for(unsigned i=1;i<=1000;i++) {
        tmp=target;
        tmp+=".tmp-"+std::to_string(platform::process())+"-"+std::to_string(i);
        const auto made=f.create(tmp);
        if(made==File::Made::Yes) break;
        if(made!=File::Made::Exists) fail("Create temporary save");
    }
    if(!f) throw std::runtime_error("No unused temporary save name");
    auto result=platform::Replaced::No;
    try {
        // The test hook can interrupt the write between partial chunks.
        constexpr std::size_t part=4096;
        for(std::size_t at=0;at<bytes.size();at+=part) {
            const bool shorten=at && hook && hook(SaveStore::Stage::Write);
            if(!f.write(bytes.data()+at,part-shorten)) fail("Write temporary save");
            if(shorten) throw std::runtime_error("Short save write");
        }
        const bool unavailable=hook && hook(SaveStore::Stage::Flush);
        File none;
        if(!(unavailable?none:f).flush()) fail("Flush temporary save");
        if(!f.close()) fail("Close temporary save");
        maps.prepare(backup,tmp,bytes);
        if(hook) hook(SaveStore::Stage::Replace);
        result=platform::replace(tmp,target);
        if(result==platform::Replaced::No) fail("Replace save");
    } catch(...) {
        if(f) f.close();
        platform::remove(tmp);
        throw;
    }
    // From here the new file is in place, confirmed or not.
    if(hook) hook(SaveStore::Stage::Published);
    maps.committed(backup,bytes,true);
    return result==platform::Replaced::Yes;
}
}

struct SaveStore::Handle : File {};
SaveStore::~SaveStore()=default;
fs::path SaveStore::standard() {return platform::profile();}

SaveStore::SaveStore(const fs::path& directory)
    :lock(std::make_unique<Handle>()),file(directory/"psii.sav"),backup(directory/"psii.sav.bak") {
    fs::create_directories(directory);
    const auto name=directory/"psii.sav.lock";
    if(lock->lock(name)!=File::Held::Yes) fail("Cannot lock save for exclusive use");
    const Existing main=load(file);
    // An erased primary must not displace a surviving backup on first
    // initialization. A fresh profile still boots with the original fill.
    const bool erased=main.image && (*main.image==blank_save() || *main.image==Image{});
    if(main.image && !erased && repairable(*main.image)) {
        bytes=*main.image;
        maps.open(directory,bytes,false);
        return;
    }
    const auto previous=load(backup);
    if(!previous.exists && (!main.exists || erased)) {
        bytes=main.image.value_or(blank_save());
        maps.open(directory,bytes,false);
        return;
    }
    if(!previous.image || !consistent(*previous.image))
        throw std::runtime_error("Save recovery failed. Existing files have been preserved.");
    bytes=*previous.image;
    if(main.exists) preserve(file);
    maps.open(directory,bytes,true);
    unsure=!publish(file,bytes,nullptr,maps,false);
    recovered=true;
}

void SaveStore::store(const Image& next,Hook hook) {
    if(!consistent(next)) throw std::runtime_error("Unsafe save boundary");
    if(bytes==next) {
        maps.committed(false,next,false);
        unsure|=maps.unconfirmed();
        if(unsure) unsure=!platform::confirm(file.parent_path());
        if(!unsure) told=false;
        return;
    }
    if(consistent(bytes)) publish(backup,bytes,nullptr,maps,true);
    // Confirming the folder also covers the backup placed just before.
    unsure=!publish(file,next,hook,maps,false);
    bytes=next;
    if(!unsure) told=false;
}
bool SaveStore::unconfirmed() {
    // The map record can be the only file that changed.
    unsure|=maps.unconfirmed();
    return unsure && !std::exchange(told,true);
}
} // namespace psii
