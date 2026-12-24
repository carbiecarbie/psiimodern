// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/platform.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdexcept>
#include <system_error>

namespace psii::platform {
namespace {
HANDLE raw(std::intptr_t value) {return reinterpret_cast<HANDLE>(value);}
std::intptr_t kept(HANDLE value) {return reinterpret_cast<std::intptr_t>(value);}
bool refused(Step step,const fs::path& name) {
    if(!watch || !watch(step,name)) return false;
    SetLastError(ERROR_WRITE_FAULT);
    return true;
}
}
void fail(const char* message) {
    throw std::system_error(static_cast<int>(GetLastError()),std::system_category(),message);
}
bool missing(bool folder) {
    const auto error=GetLastError();
    return error==ERROR_FILE_NOT_FOUND || (folder && error==ERROR_PATH_NOT_FOUND);
}

File::~File() { if(*this) CloseHandle(raw(handle)); }
bool File::open(const fs::path& path,bool shared) {
    handle=kept(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|(shared?FILE_SHARE_WRITE:0),
                            nullptr,OPEN_EXISTING,0,nullptr));
    return bool(*this);
}
File::Made File::create(const fs::path& path) {
    if(refused(Step::Create,path)) return Made::No;
    handle=kept(CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(!*this) return GetLastError()==ERROR_FILE_EXISTS?Made::Exists:Made::No;
    name=path;
    return Made::Yes;
}
File::Held File::lock(const fs::path& path) {
    handle=kept(CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,0,nullptr));
    if(*this) return Held::Yes;
    return GetLastError()==ERROR_SHARING_VIOLATION?Held::Busy:Held::No;
}
std::optional<std::uint64_t> File::size() {
    LARGE_INTEGER value;
    if(!GetFileSizeEx(raw(handle),&value)) return {};
    return value.QuadPart;
}
bool File::read(void* data,std::size_t size) {
    DWORD n{};
    return ReadFile(raw(handle),data,DWORD(size),&n,nullptr) && n==size;
}
bool File::write(const void* data,std::size_t size) {
    if(refused(Step::Write,name)) return false;
    DWORD n{};
    if(!WriteFile(raw(handle),data,DWORD(size),&n,nullptr)) return false;
    if(n!=size) SetLastError(ERROR_WRITE_FAULT);
    return n==size;
}
bool File::flush() {
    if(*this && refused(Step::Flush,name)) return false;
    return FlushFileBuffers(raw(handle));
}
bool File::close() {
    const bool no=*this && refused(Step::Close,name);
    if(!CloseHandle(raw(handle))) return false;
    handle=-1;
    if(no) SetLastError(ERROR_WRITE_FAULT);
    return !no;
}

Replaced replace(const fs::path& from,const fs::path& to) {
    if(refused(Step::Replace,to) ||
       !MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) return Replaced::No;
    if(watch) watch(Step::Replaced,to);
    return Replaced::Yes;
}
bool confirm(const fs::path&) {return true;}
File::Made copy(const fs::path& from,const fs::path& to) {
    if(refused(Step::Copy,to)) return File::Made::No;
    if(CopyFileW(from.c_str(),to.c_str(),TRUE)) return File::Made::Yes;
    return GetLastError()==ERROR_FILE_EXISTS?File::Made::Exists:File::Made::No;
}
void remove(const fs::path& path) {DeleteFileW(path.c_str());}

Identity identity(const fs::path& path) {
    HANDLE f=CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                         nullptr,OPEN_EXISTING,0,nullptr);
    if(f==INVALID_HANDLE_VALUE) return {};
    BY_HANDLE_FILE_INFORMATION i{};
    const bool ok=GetFileInformationByHandle(f,&i);
    CloseHandle(f);
    if(!ok || (!i.nFileIndexHigh && !i.nFileIndexLow)) return {};
    return {unsigned(i.dwVolumeSerialNumber),unsigned(i.nFileIndexHigh),unsigned(i.nFileIndexLow)};
}

unsigned process() {return GetCurrentProcessId();}
std::uint64_t ticks() {return GetTickCount64();}

std::optional<std::string> utf8(const fs::path& path) {
    const auto& name=path.native();
    const int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name.data(),int(name.size()),nullptr,0,nullptr,nullptr);
    if(!n) return {};
    std::string text(n,0);
    if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name.data(),int(name.size()),text.data(),n,nullptr,nullptr))
        return {};
    return text;
}
std::optional<fs::path> path(std::string_view text) {
    const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0);
    if(!n || n>=32768) return {};
    std::wstring name(n,0);
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),name.data(),n)) return {};
    return fs::path(name);
}
fs::path profile() {
    std::wstring value(32768,0);
    const DWORD count=GetEnvironmentVariableW(L"APPDATA",value.data(),DWORD(value.size()));
    if(!count || count>=value.size() || !fs::path(value.data()).is_absolute())
        throw std::runtime_error("Invalid APPDATA directory");
    return fs::path(value.data())/"PSIIModern"/"shared";
}
bool brazilian() {
    return GetUserDefaultUILanguage()==MAKELANGID(LANG_PORTUGUESE,SUBLANG_PORTUGUESE_BRAZILIAN);
}
} // namespace psii::platform
