// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/host.h"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <windows.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <commdlg.h>
#include <array>

namespace psii::host {
std::optional<fs::path> choose(SDL_Window* window,Document kind,bool pt) {
    const bool pack=kind==Document::Text;
    const wchar_t* title=kind==Document::Cartridge?(pt?L"Selecionar ROM":L"Select ROM"):
        pack?(pt?L"Texto do jogo · Tradução do japonês":L"Game text · Translation from Japanese"):
             (pt?L"Texto do jogo · ROM da TecToy":L"Game text · TecToy ROM");
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if(!SDL_GetWindowWMInfo(window,&info)) return {};
    std::array<wchar_t,32768> name{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize=sizeof dialog;
    dialog.hwndOwner=info.info.win.window;
    dialog.lpstrTitle=title;
    dialog.lpstrFile=name.data();
    dialog.nMaxFile=name.size();
    dialog.lpstrFilter=pack?L"PSIIModern\0*.psiitext\0*.*\0*.*\0":
                             L"Mega Drive / Genesis\0*.md;*.bin;*.gen\0*.*\0*.*\0";
    dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT|OFN_EXPLORER;
    if(GetOpenFileNameW(&dialog)) return fs::path(name.data());
    if(CommDlgExtendedError()) return {};
    return fs::path{};
}
std::optional<fs::path> keep(const fs::path& file,Document) {return file;}
std::optional<fs::path> shipped(Document) {return {};}
std::optional<Screen> screen(SDL_Window*) {return {};}

// Windows charges thread CPU in coarse increments. Compare a window
// of frames, never use it as a deadline or a verdict about contention.
std::uint64_t thread_time() {
    FILETIME created,exited,kernel,user;
    if(!GetThreadTimes(GetCurrentThread(),&created,&exited,&kernel,&user)) return 0;
    auto ticks=[](FILETIME t){return (std::uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
    return ticks(kernel)+ticks(user);
}

// Full screen is a plain window without a border. When an OpenGL window has
// exactly the size of the monitor, though, the graphics driver can hand it
// the whole screen, and changing to another program blinks. One line more
// than the monitor keeps it a window. viewport() leaves that line out.
void borderless(SDL_Window* window) {
    if(!(SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN)) return;
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    SDL_Rect screen{};
    const int at=SDL_GetWindowDisplayIndex(window);
    if(!SDL_GetWindowWMInfo(window,&info) || info.subsystem!=SDL_SYSWM_WINDOWS ||
       at<0 || SDL_GetDisplayBounds(at,&screen)) return;
    // Put the line where no other monitor would show it.
    const auto taken=[&](const SDL_Rect& line) {
        for(int i=0;i<SDL_GetNumVideoDisplays();++i) {
            SDL_Rect other{};
            if(!SDL_GetDisplayBounds(i,&other) && SDL_HasIntersection(&other,&line)) return true;
        }
        return false;
    };
    const bool beside=taken({screen.x,screen.y+screen.h,screen.w,1}) && !taken({screen.x+screen.w,screen.y,1,screen.h});
    const int w=screen.w+beside,h=screen.h+!beside;
    const auto handle=info.info.win.window;
    RECT now{};
    if(!GetWindowRect(handle,&now) || (now.left==screen.x && now.top==screen.y &&
       now.right==screen.x+w && now.bottom==screen.y+h)) return;
    SetWindowPos(handle,nullptr,screen.x,screen.y,w,h,SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_NOACTIVATE);
}
} // namespace psii::host
