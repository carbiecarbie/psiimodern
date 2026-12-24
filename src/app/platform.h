// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

// What differs between Windows and POSIX systems when a profile is kept on
// disk. The order of the operations belongs to the callers.
namespace psii::platform {
namespace fs=std::filesystem;

// Reports the error of the last operation that failed.
[[noreturn]] void fail(const char* message);
// The last failure was a file that is not there, or its folder if asked.
bool missing(bool folder=false);

class File {
    std::intptr_t handle=-1;
    fs::path name;
public:
    enum class Made { Yes, Exists, No };
    enum class Held { Yes, Busy, No };
    File()=default;
    File(const File&)=delete;
    File& operator=(const File&)=delete;
    ~File();
    explicit operator bool() const {return handle!=-1;}
    bool open(const fs::path&,bool shared=false); // to read. Shared: others may write
    Made create(const fs::path&);       // a new file, to write
    Held lock(const fs::path&);         // held until this object or the process ends
    std::optional<std::uint64_t> size();
    bool read(void*,std::size_t);       // all of it or a failure
    bool write(const void*,std::size_t);
    bool flush();
    bool close();
};

// Unconfirmed: the new file is in place, but the system did not confirm that
// a power cut would keep it there. Windows confirms as part of the change.
enum class Replaced { No, Unconfirmed, Yes };
Replaced replace(const fs::path& from,const fs::path& to);
bool confirm(const fs::path& directory);
File::Made copy(const fs::path& from,const fs::path& to);
void remove(const fs::path&);

// Survives a rename and tells two files apart, or zeros if unknown.
using Identity=std::array<unsigned,3>;
Identity identity(const fs::path&);

unsigned process();
std::uint64_t ticks();
std::optional<std::string> utf8(const fs::path&);
std::optional<fs::path> path(std::string_view utf8);
fs::path profile();
bool brazilian();
#ifndef _WIN32
// Android tells its program where to keep files and which language it uses.
struct Place {
    fs::path folder;
    std::optional<bool> brazilian;
};
inline Place place{};
#endif

// Tests only. Called before each change to the disk and after a replacement.
// It may end the process there. True refuses the operation.
enum class Step { Create, Write, Flush, Close, Copy, Replace, Confirm, Replaced };
using Watch=bool(*)(Step,const fs::path&);
inline Watch watch{};
} // namespace psii::platform
