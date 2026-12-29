// SPDX-License-Identifier: GPL-3.0-or-later
// The parts that replaced system services, against published values and,
// on Windows, against the services themselves.
#include "app/adjust.h"
#include "app/pace.h"
#include "app/platform.h"
#include "app/preferences.h"
#include "console/cartridge.h"
#include "game/utf8.h"
#include "check.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#else
#include <cerrno>
#include <csignal>
#include <sys/resource.h>
#endif

using namespace psii;
namespace fs=std::filesystem;
namespace {
std::string hash(std::string_view text) {
    return sha1({reinterpret_cast<const std::uint8_t*>(text.data()),text.size()});
}
void digests() {
    // FIPS 180 examples and the empty message.
    CHECK(hash("")=="da39a3ee5e6b4b0d3255bfef95601890afd80709");
    CHECK(hash("abc")=="a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(hash("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")=="84983e441c3bd26ebaae4aa1f95129e5e54670f1");
    CHECK(hash(std::string(1000000,'a'))=="34aa973cd4c4daa4f61eeb2bdbad27316534016f");
#ifdef _WIN32
    std::vector<std::uint8_t> data(786432);
    std::uint32_t seed=1;
    for(auto& b:data) b=std::uint8_t((seed=seed*1664525+1013904223)>>24);
    auto compare=[&](std::size_t size) {
        unsigned char out[20];
        CHECK(!BCryptHash(BCRYPT_SHA1_ALG_HANDLE,nullptr,0,data.data(),ULONG(size),out,20));
        std::string text;
        for(auto b:out) {text+="0123456789abcdef"[b>>4];text+="0123456789abcdef"[b&15];}
        CHECK(sha1({data.data(),size})==text);
    };
    for(std::size_t n=0;n<=260;++n) compare(n);
    for(std::size_t n:{524287,524288,786432}) compare(n);
#endif
}
std::string encoded(char32_t c) {
    if(c<0x80) return {char(c)};
    if(c<0x800) return {char(0xc0|c>>6),char(0x80|(c&63))};
    if(c<0x10000) return {char(0xe0|c>>12),char(0x80|(c>>6&63)),char(0x80|(c&63))};
    return {char(0xf0|c>>18),char(0x80|(c>>12&63)),char(0x80|(c>>6&63)),char(0x80|(c&63))};
}
void texts() {
    for(char32_t c=0;c<=0x110000;++c) {
        const auto result=decode_utf8(encoded(c));
        const bool valid=c<0xd800 || (c>=0xe000 && c<0x110000);
        CHECK(bool(result)==valid && (!valid || *result==std::u32string(1,c)));
    }
    for(std::string_view bad:{"\x80","\xc0\x80","\xc1\xbf","\xe0\x80\x80","\xe0\x9f\xbf","\xf0\x80\x80\x80","\xf0\x8f\xbf\xbf",
                              "\xf5\x80\x80\x80","\xff","\xc3","\xe2\x82","\xf0\x9f\x98","a\xc3z","\xc3\xa9\xc3"})
        CHECK(!decode_utf8(bad) && !platform::path(bad));
    CHECK(*decode_utf8("Cart\xc3\xa3o \xe6\x97\xa5\xf0\x9f\x98\x80")==U"Cart\u00e3o \u65e5\U0001f600");
#ifdef _WIN32
    // The same verdict and text as Windows for every one and two bytes, and for
    // three wherever the second can continue a character. A sample of the rest.
    auto compare=[](std::string_view bytes) {
        wchar_t wide[8];
        const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),int(bytes.size()),wide,8);
        const auto ours=decode_utf8(bytes);
        CHECK(bool(ours)==(n>0));
        if(!ours) return;
        CHECK(int(ours->size())==n);
        for(int i=0;i<n;++i) CHECK((*ours)[i]==char32_t(wide[i]));
    };
    for(unsigned a=0;a<256;++a) {
        const char x[]{char(a),0,0};
        compare({x,1});
        for(unsigned b=0;b<256;++b) {
            const char y[]{char(a),char(b),0};
            compare({y,2});
            if(a>=0xc0) for(unsigned c=0;c<256;c+=(b>=0x80 && b<0xc0)?1:51) {
                const char z[]{char(a),char(b),char(c)};
                compare({z,3});
            }
        }
    }
#endif
}
std::string content(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),{}};
}
void files(const fs::path& root) {
    using namespace platform;
    const auto name=*platform::path("Cart\xc3\xa3o \xe6\x97\xa5");
    const auto dir=root/name;
    CHECK(platform::utf8(name)=="Cart\xc3\xa3o \xe6\x97\xa5");
    fs::create_directories(dir);
    File none;
    CHECK(!none && !none.flush() && !none.open(dir/"a") && missing() && missing(true));
    CHECK(!none.open(dir/"absent"/"a") && missing(true) && !none.open(dir) && !missing(true));
    {
        File f,again;
        CHECK(f.create(dir/"a")==File::Made::Yes && f.write("saved",5) && f.flush() && f.close() && !f);
        CHECK(again.create(dir/"a")==File::Made::Exists && content(dir/"a")=="saved");
        CHECK(again.create(dir/"absent"/"a")==File::Made::No);
    }
    char text[8]{};
    {
        File f;
        CHECK(f.open(dir/"a") && f.size()==5 && f.read(text,5) && std::string_view(text)=="saved" && !f.read(text,1));
    }
    CHECK(platform::copy(dir/"a",dir/"b")==File::Made::Yes && content(dir/"b")=="saved");
    CHECK(platform::copy(dir/"a",dir/"b")==File::Made::Exists && platform::copy(dir/"absent",dir/"c")==File::Made::No);
    CHECK(!fs::exists(dir/"c"));
#ifndef _WIN32
    // The rest of a copy that was cut never takes the name or its place.
    std::ofstream(dir/"c.part")<<"half";
    CHECK(platform::copy(dir/"a",dir/"c")==File::Made::Yes && content(dir/"c")=="saved" && !fs::exists(dir/"c.part"));
    platform::remove(dir/"c");
    // The system takes part of a write and then refuses the rest.
    {
        rlimit old{};
        CHECK(!getrlimit(RLIMIT_FSIZE,&old));
        auto small=old;
        small.rlim_cur=5000;
        const auto handler=signal(SIGXFSZ,SIG_IGN);
        const std::string long_text(8192,'x');
        File f;
        CHECK(f.create(dir/"c")==File::Made::Yes && !setrlimit(RLIMIT_FSIZE,&small));
        const bool wrote=f.write(long_text.data(),long_text.size());
        const int reason=errno;
        CHECK(!setrlimit(RLIMIT_FSIZE,&old));
        signal(SIGXFSZ,handler);
        CHECK(!wrote && reason==EFBIG && f.close() && fs::file_size(dir/"c")==5000);
        platform::remove(dir/"c");
    }
#endif
    // An identity follows its file through a replacement and is not inherited.
    const auto a=identity(dir/"a"),b=identity(dir/"b");
    CHECK(a!=Identity{} && b!=Identity{} && a!=b && identity(dir/"absent")==Identity{});
    CHECK(platform::replace(dir/"a",dir/"b")==Replaced::Yes && !fs::exists(dir/"a") && identity(dir/"b")==a);
    CHECK(platform::replace(dir/"a",dir/"b")==Replaced::No && content(dir/"b")=="saved");
#ifndef _WIN32
    // The number of a file alone is not enough. The last write counts too.
    fs::last_write_time(dir/"b",fs::last_write_time(dir/"b")-std::chrono::seconds(60));
    CHECK(identity(dir/"b")!=a && identity(dir/"b")!=Identity{});
#endif
    // Systems give the number of a deleted file to the next one.
    for(unsigned i=0;i<4;++i) {
        const auto past=identity(dir/"b");
        platform::remove(dir/"b");
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        File f;
        CHECK(f.create(dir/"b")==File::Made::Yes && f.write("saved",5) && f.close() && identity(dir/"b")!=past);
    }
    {
        File first,second;
        CHECK(first.lock(dir/"lock")==File::Held::Yes && second.lock(dir/"lock")==File::Held::Busy);
        CHECK(first.close() && second.lock(dir/"lock")==File::Held::Yes);
    }
    platform::remove(dir/"b");
    CHECK(!fs::exists(dir/"b"));
    // Names of cartridges in the settings, in every script.
    app::Settings s;
    s.path=fs::absolute(dir/"jogo.md");
    CHECK(app::write_settings(dir,s) && app::read_settings(dir)==s);
    s.path=fs::absolute(dir/"a\nb");
    CHECK(!app::write_settings(dir,s));
}
// Frames that bring a sixtieth of a second of sound and take 10 ms, except two.
void pace() {
    std::ostringstream text;
    auto* console=std::cout.rdbuf(text.rdbuf());
    app::Pace p;
    std::chrono::steady_clock::time_point now{std::chrono::hours(1)};
    const auto play=[&](int ms,unsigned rate,std::uint64_t left,std::uint64_t gaps) {
        p.resume(now);
        now+=std::chrono::milliseconds(ms);
        p.frame(now,rate,1/60.,left,gaps);
        now+=std::chrono::milliseconds(6);
    };
    for(int i=0;i<100;++i) play(i==40?30:i==41?17:10,1,i==42?64:3072,i<41?0:1);
    play(10,2,3072,1);
    p.report();
    p.report();
    std::cout.rdbuf(console);
    CHECK(text.str()=="Pace 1x: 100 frames, 1.66667 s of sound, work 62%, longest 30 ms, late 2, queue 64, gaps 1\n"
                      "Pace 2x: 1 frames, 0.0166667 s of sound, work 60%, longest 10 ms, late 0, queue 3072, gaps 0\n");
}
// A phone lowers the 3D when the pictures take longer than their sound lasts.
void adjustment() {
    using namespace app;
    using enum Level;
    // Play for some seconds of sound. Every picture takes a part of the time
    // that it has, and sound waits in a queue of 64 ms as in the player. At 2x
    // and 4x only the first of its frames is drawn. Every so many pictures, one
    // stops for a while. Gives the seconds until the level went down, or -1.
    struct Phone {
        Adjuster a;
        Level chosen=High;
        double left=.064,missing{};     // sound that waits, and sound that came too late
        int stops{};
        double stop{};
        double play(View view,unsigned rate,double part,double seconds) {
            const double frame=1/59.92/rate;
            missing=0;
            for(int n=0;n*frame<seconds;++n) {
                const auto now=std::min(chosen,a.limit(view,rate));
                const double work=.2*frame;
                double took=n%rate?work:part*rate*frame-(rate-1)*work;
                if(stops && n%(stops*rate)==(stops-1)*rate) took=stop;
                missing+=std::max(0.,took-left);
                left=std::max(0.,left-took);
                const bool lower=a.frame(view,now,rate,took,frame,left);
                left=std::min(.064,left+frame);
                if(lower) return n*frame;
            }
            return -1;
        }
        Level at(View view,unsigned rate) const {return std::min(chosen,a.limit(view,rate));}
    };
    for(unsigned rate:{1u,2u,4u}) for(auto view:{View::Battle,View::Field}) {
        const auto other=view==View::Battle?View::Field:View::Battle;
        Phone p;
        // The heaviest play that never lost sound on the phones measured.
        CHECK(p.play(view,rate,.86,60)<0 && p.at(view,rate)==High);
        // Just too much is lowered before the sound ends.
        const double slow=p.play(view,rate,1.1,60);
        CHECK(slow>=0 && slow<.6 && !p.missing && p.at(view,rate)==Light);
        // Far too much is heard for an instant, but no longer than this.
        p.left=.064;
        const double worse=p.play(view,rate,1.6,60);
        CHECK(worse>.3 && worse<.4 && p.missing<.18 && p.at(view,rate)==Flat);
        // The original picture has nothing left to lower, however slow it is.
        CHECK(p.play(view,rate,3,20)<0);
        // Nothing comes back by itself, nor after a pause or another scene.
        p.a.pause();
        CHECK(p.play(other,rate,.3,60)<0 && p.at(other,rate)==High);
        CHECK(p.play(View::None,rate,3,20)<0 && p.at(view,rate)==Flat);
        // Slower speeds keep what they had, and faster ones cannot have more.
        for(unsigned r:{1u,2u,4u}) CHECK(p.at(view,r)==(r<rate?High:Flat) && p.at(other,r)==High);
        // A new choice tries everything again.
        p.a.forget();
        for(unsigned r:{1u,2u,4u}) CHECK(p.at(view,r)==High);
        // Light has only one step to go.
        p.chosen=Light;
        CHECK(p.play(view,rate,1.6,60)>0 && p.at(view,rate)==Flat);
        // No time to spare is lowered too, though later.
        Phone tight;
        const double late=tight.play(view,rate,.97,60);
        CHECK(late>2.7 && late<2.9 && !tight.missing && tight.at(view,rate)==Light);
        // One stop is not a slow phone, even with little time to spare.
        for(double stop:{.04,.1,1.5}) for(double part:{.6,.94}) {
            Phone once;
            once.stops=600;
            once.stop=stop;
            CHECK(once.play(view,rate,part,60)<0 && once.at(view,rate)==High);
        }
    }
    // A slower speed learned later never raises what a faster one learned.
    {
        Phone p;
        CHECK(p.play(View::Field,4,1.5,9)>0 && p.play(View::Field,4,1.5,9)>0 && p.at(View::Field,4)==Flat);
        CHECK(p.play(View::Field,1,1.5,9)>0 && p.at(View::Field,1)==Light && p.at(View::Field,2)==Light && p.at(View::Field,4)==Flat);
    }
    // One long stop, or many short plays, are not a slow phone.
    Adjuster a;
    for(int n=0;n<6000;++n) CHECK(!a.frame(View::Battle,High,1,n%600==599?1.5:.010,1/60.,0));
    for(int n=0;n<6000;++n) {
        if(n%20==0) a.pause();
        CHECK(!a.frame(View::Battle,High,1,.030,1/60.,0));
    }
    // A change of speed or scene starts the count again.
    for(int n=0;n<6000;++n) CHECK(!a.frame(n/20%2?View::Battle:View::Field,High,1,.030,1/60.,0));
    a.pause();
    for(int n=0;n<6000;++n) CHECK(!a.frame(View::Battle,High,1+n/20%2,.030,1/60.,0));
    CHECK(!a.frame(View::Battle,High,1,.030,0,0) && a.limit(View::Battle,1)==High);
}
}
int main(int argc,char** argv) try {
    const auto root=(argc>1?fs::path(argv[1]):fs::temp_directory_path())/("psii-platform-"+std::to_string(platform::process()));
    CHECK(fs::create_directory(root));
    digests();
    texts();
    files(root);
    fs::remove_all(root);
    pace();
    adjustment();
    std::cout<<"SHA-1, UTF-8, file operations, pace record and automatic adjustment matched\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
