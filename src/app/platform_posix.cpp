// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/platform.h"
#include "console/cartridge.h"
#include "game/utf8.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <stdexcept>
#include <sys/file.h>
#include <sys/stat.h>
#include <system_error>
#include <unistd.h>

namespace psii::platform {
namespace {
bool refused(Step step,const fs::path& name) {
    if(!watch || !watch(step,name)) return false;
    errno=EIO;
    return true;
}
template<class Call> auto retried(Call call) {
    decltype(call()) result;
    do result=call(); while(result==-1 && errno==EINTR);
    return result;
}
// Android ends an app without notice. Nothing here may survive in a child.
int opened(const fs::path& path,int flags,mode_t mode=0) {
    return retried([&]{return ::open(path.c_str(),flags|O_CLOEXEC,mode);});
}
}
void fail(const char* message) {throw std::system_error(errno,std::system_category(),message);}
bool missing(bool) {return errno==ENOENT;}

File::~File() { if(*this) ::close(int(handle)); }
bool File::open(const fs::path& path,bool) {
    handle=opened(path,O_RDONLY);
    if(!*this) return false;
    // Opening a directory succeeds here, unlike on Windows.
    struct stat info{};
    int reason=EINVAL;
    if(fstat(int(handle),&info)) reason=errno;
    else if(S_ISREG(info.st_mode)) return true;
    ::close(int(handle));
    handle=-1;
    errno=reason;
    return false;
}
File::Made File::create(const fs::path& path) {
    if(refused(Step::Create,path)) return Made::No;
    handle=opened(path,O_WRONLY|O_CREAT|O_EXCL,0666);
    if(!*this) return errno==EEXIST?Made::Exists:Made::No;
    name=path;
    return Made::Yes;
}
File::Held File::lock(const fs::path& path) {
    handle=opened(path,O_RDWR|O_CREAT,0666);
    if(!*this) return Held::No;
    // flock belongs to this opening. A second one in the same process is
    // refused too, which fcntl locks would allow.
    if(!retried([&]{return flock(int(handle),LOCK_EX|LOCK_NB);})) return Held::Yes;
    const int reason=errno;
    ::close(int(handle));
    handle=-1;
    errno=reason;
    return reason==EWOULDBLOCK?Held::Busy:Held::No;
}
std::optional<std::uint64_t> File::size() {
    struct stat info{};
    if(fstat(int(handle),&info)) return {};
    return info.st_size;
}
bool File::read(void* data,std::size_t size) {
    auto* to=static_cast<char*>(data);
    while(size) {
        const auto n=retried([&]{return ::read(int(handle),to,size);});
        if(!n) errno=EIO; // shorter than its own size
        if(n<=0) return false;
        to+=n;size-=std::size_t(n);
    }
    return true;
}
bool File::write(const void* data,std::size_t size) {
    if(refused(Step::Write,name)) return false;
    auto* from=static_cast<const char*>(data);
    while(size) {
        const auto n=retried([&]{return ::write(int(handle),from,size);});
        if(!n) errno=EIO;
        if(n<=0) return false;
        from+=n;size-=std::size_t(n);
    }
    return true;
}
bool File::flush() {
    if(*this && refused(Step::Flush,name)) return false;
    return !retried([&]{return fsync(int(handle));});
}
bool File::close() {
    const bool no=*this && refused(Step::Close,name);
    // The descriptor is gone even when close reports an error.
    const int old=int(handle);
    handle=-1;
    const bool ok=!::close(old) || errno==EINTR;
    if(no) errno=EIO;
    return ok && !no;
}

bool confirm(const fs::path& directory) {
    if(refused(Step::Confirm,directory)) return false;
    const int folder=opened(directory,O_RDONLY|O_DIRECTORY);
    if(folder==-1) return false;
    const bool ok=!retried([&]{return fsync(folder);});
    const int reason=errno;
    ::close(folder);
    errno=reason;
    return ok;
}
Replaced replace(const fs::path& from,const fs::path& to) {
    // Nothing after the rename may fail in a way that hides it.
    const auto folder=to.parent_path();
    if(refused(Step::Replace,to) || std::rename(from.c_str(),to.c_str())) return Replaced::No;
    if(watch) watch(Step::Replaced,to);
    return confirm(folder)?Replaced::Yes:Replaced::Unconfirmed;
}
File::Made copy(const fs::path& from,const fs::path& to) {
    if(refused(Step::Copy,to)) return File::Made::No;
    struct stat info{};
    if(!lstat(to.c_str(),&info)) return File::Made::Exists;
    if(errno!=ENOENT) return File::Made::No;
    File in,out;
    if(!in.open(from)) return File::Made::No;
    const auto size=in.size();
    if(!size) return File::Made::No;
    // Half a copy must not pass for the original, so it takes its name when
    // complete. The profile lock keeps other writers away meanwhile.
    auto part_name=to;
    part_name+=".part";
    platform::remove(part_name);
    if(out.create(part_name)!=File::Made::Yes) return File::Made::No;
    std::array<char,4096> part;
    bool ok=true;
    for(auto left=*size;ok && left;) {
        const auto n=std::size_t(std::min<std::uint64_t>(left,part.size()));
        ok=in.read(part.data(),n) && out.write(part.data(),n);
        left-=n;
    }
    // Unconfirmed is enough. The caller replaces the original next, which asks
    // for the same folder again and reports the answer.
    if(ok && out.flush() && out.close() && replace(part_name,to)!=Replaced::No) return File::Made::Yes;
    const int reason=errno;
    platform::remove(part_name);
    errno=reason;
    return File::Made::No;
}
void remove(const fs::path& path) {unlink(path.c_str());}

// A file number returns to use after a deletion. The time of the last write
// survives a rename and separates the old owner of a number from the new one.
Identity identity(const fs::path& path) {
    struct stat info{};
    if(stat(path.c_str(),&info) || !info.st_ino) return {};
    const std::int64_t parts[]{std::int64_t(info.st_dev),std::int64_t(info.st_ino),
                               std::int64_t(info.st_mtim.tv_sec),std::int64_t(info.st_mtim.tv_nsec)};
    const auto hash=sha256({reinterpret_cast<const std::uint8_t*>(parts),sizeof parts});
    Identity id;
    for(unsigned i=0;i<3;++i) id[i]=unsigned(std::stoul(hash.substr(i*8,8),nullptr,16));
    return id;
}

unsigned process() {return unsigned(getpid());}
std::uint64_t ticks() {
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC,&now);
    return std::uint64_t(now.tv_sec)*1000+std::uint64_t(now.tv_nsec)/1000000;
}

// Names are bytes here. Only valid text can go into a profile.
std::optional<std::string> utf8(const fs::path& path) {
    if(path.empty() || !decode_utf8(path.native())) return {};
    return path.native();
}
std::optional<fs::path> path(std::string_view text) {
    if(text.empty() || text.size()>=32768 || !decode_utf8(text)) return {};
    return fs::path(text);
}
// There is no Linux player yet.
fs::path profile() {
    if(place.folder.empty()) throw std::runtime_error("No standard profile folder on this system");
    return place.folder;
}
bool brazilian() {
    if(place.brazilian) return *place.brazilian;
    for(const char* name:{"LC_ALL","LC_MESSAGES","LANG"})
        if(const char* value=std::getenv(name);value && *value) return std::string_view(value).starts_with("pt_BR");
    return false;
}
} // namespace psii::platform
