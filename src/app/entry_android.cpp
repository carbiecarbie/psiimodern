// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/play.h"
#include "app/platform.h"
#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>
#include <android/log.h>
#include <sys/system_properties.h>
#include <fstream>
#include <iostream>
#include <mutex>
#include <vector>

namespace {
namespace fs=std::filesystem;
// What the player prints goes to the system log and to a small file beside
// the saves, which can be attached to a report. The last session stays too.
struct Report {
    std::mutex busy;
    std::ofstream file;
    std::size_t room{};
    void open(const fs::path& folder) {
        const std::lock_guard hold(busy);
        std::error_code ignored;
        file.close();
        file.clear();
        fs::rename(folder/"report.txt",folder/"report-previous.txt",ignored);
        file.open(folder/"report.txt",std::ios::trunc);
        room=256*1024;
    }
    void line(int kind,const std::string& text) {
        const std::lock_guard hold(busy);
        __android_log_write(kind,"PSIIModern",text.c_str());
        if(!file || text.size()>=room) return;
        room-=text.size()+1;
        file<<text<<'\n'<<std::flush;
    }
} report;

class Lines final : public std::streambuf {
    int kind;
    std::string text;
    int_type overflow(int_type c) override {
        if(c=='\n' || text.size()>=1000) {
            report.line(kind,text);
            text.clear();
        }
        if(c!='\n' && c!=traits_type::eof()) text.push_back(char(c));
        return traits_type::not_eof(c);
    }
public:
    explicit Lines(int priority):kind(priority) {}
};

std::string property(const char* name) {
    char value[PROP_VALUE_MAX]{};
    __system_property_get(name,value);
    return value;
}
bool brazilian() {
    auto* list=SDL_GetPreferredLocales();
    const bool pt=list && list->language && std::string_view(list->language)=="pt" &&
                  list->country && std::string_view(list->country)=="BR";
    SDL_free(list);
    return pt;
}
}

#ifdef PSII_TRIAL
int trial(int argc,char** argv);
#endif

// Android keeps the process after the window closes and may enter here again.
extern "C" __attribute__((visibility("default"))) int SDL_main(int argc,char** argv) {
    static Lines plain(ANDROID_LOG_INFO),errors(ANDROID_LOG_WARN);
    std::cout.rdbuf(&plain);
    std::cerr.rdbuf(&errors);
    const char* folder=SDL_AndroidGetExternalStoragePath();
    if(!folder || !*folder) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"PSIIModern",
            "A pasta do aplicativo não está disponível.\n\nThe folder of this app is unavailable.",nullptr);
        return 1;
    }
    psii::platform::place={folder,brazilian()};
    report.open(folder);
    std::cout<<"PSIIModern " PSII_VERSION ", "<<property("ro.product.manufacturer")<<' '<<property("ro.product.model")
             <<", Android "<<property("ro.build.version.release")<<std::endl;
    // Back must never close the game and lose what was not saved.
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON,"1");
#ifdef PSII_TRIAL
    if(argc>1) return trial(argc,argv);
#else
    (void)argc;(void)argv;
#endif
    return psii::app::play(std::vector<fs::path>{"psiimodern"});
}
