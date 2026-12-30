// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/host.h"
#include "app/platform.h"
#include "console/cartridge.h"
#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>
#include <jni.h>
#include <ctime>
#include <fstream>
#include <iostream>
#include <iterator>

namespace psii::host {
namespace {
// One byte more than the largest file of each kind that can be right. The
// ordinary check then refuses a longer document like any other wrong one.
constexpr jint cartridge_limit=2*1024*1024,text_limit=256*1024;
}

// The system's own picker. The activity copies the document into the folder
// `incoming`, which holds nothing else and is emptied before each choice.
std::optional<fs::path> choose(SDL_Window*,Document kind,bool) {
    auto* env=static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if(!env || env->PushLocalFrame(8)<0) return {};
    struct Frame {JNIEnv* env;~Frame() {env->PopLocalFrame(nullptr);}} frame{env};
    const auto activity=static_cast<jobject>(SDL_AndroidGetActivity());
    if(!activity) return {};
    const auto method=env->GetMethodID(env->GetObjectClass(activity),"chooseDocument","(I)Ljava/lang/String;");
    const auto chosen=method?static_cast<jstring>(env->CallObjectMethod(activity,method,
        kind==Document::Text?text_limit:cartridge_limit)):nullptr;
    if(env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        return {};
    }
    if(!chosen) return fs::path{};
    const char* text=env->GetStringUTFChars(chosen,nullptr);
    if(!text) {
        env->ExceptionClear();
        return {};
    }
    const fs::path file(text);
    env->ReleaseStringUTFChars(chosen,text);
    return file;
}

// Named after its contents, so another choice never touches the file that the
// profile still uses. Nothing changes if any step fails.
std::optional<fs::path> keep(const fs::path& file,Document kind) try {
    std::ifstream in(file,std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),{}};
    if(!in || bytes.empty()) return {};
    const auto folder=platform::profile()/"files";
    fs::create_directories(folder);
    const auto name=std::string(kind==Document::Cartridge?"cartridge-":kind==Document::TecToy?"tectoy-":"text-")+
                    sha1(bytes).substr(0,12)+(kind==Document::Text?".psiitext":".md");
    if(platform::replace(file,folder/name)==platform::Replaced::No) return {};
    return folder/name;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return {};
}

std::optional<fs::path> shipped(Document) {return {};}

// The activity notes the holes when Android lays out the window. Some phones
// report a wrong physical size, so check it against the size of the text.
std::optional<Screen> screen(SDL_Window* window) {
    Screen result;
    float text{},across{};
    if(SDL_GetDisplayDPI(SDL_GetWindowDisplayIndex(window),&text,&across,nullptr) || text<=0) text=across=400;
    result.dpi=across>text*.6 && across<text*1.7?across:text;
    auto* env=static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if(!env || env->PushLocalFrame(8)<0) return result;
    struct Frame {JNIEnv* env;~Frame() {env->PopLocalFrame(nullptr);}} frame{env};
    const auto activity=static_cast<jobject>(SDL_AndroidGetActivity());
    const auto method=activity?env->GetMethodID(env->GetObjectClass(activity),"holes","()[I"):nullptr;
    const auto edges=method?static_cast<jintArray>(env->CallObjectMethod(activity,method)):nullptr;
    if(env->ExceptionCheck()) env->ExceptionClear();
    else if(edges) {
        std::vector<jint> all(std::size_t(env->GetArrayLength(edges)));
        env->GetIntArrayRegion(edges,0,jsize(all.size()),all.data());
        for(std::size_t i=0;i+3<all.size();i+=4)
            result.holes.push_back({all[i],all[i+1],all[i+2]-all[i],all[i+3]-all[i+1]});
    }
    return result;
}

std::uint64_t thread_time() {
    timespec used{};
    if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&used)) return 0;
    return std::uint64_t(used.tv_sec)*10000000+std::uint64_t(used.tv_nsec)/100;
}
void borderless(SDL_Window*) {}
} // namespace psii::host

extern "C" JNIEXPORT void JNICALL Java_org_psiimodern_game_PlayerActivity_setAway(JNIEnv*,jclass,jboolean on) {
    psii::host::away=on!=0;
}
