// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/save_store.h"
#include "check.h"
#include "app/platform.h"
#include "app/preferences.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <new>
#include <string>
#include <vector>

using namespace psii;
namespace fs=std::filesystem;
#ifndef _WIN32
// The library allocates through these here, so memory can run out on request.
static bool starved;
void* operator new(std::size_t size) {
    if(void* p=starved?nullptr:std::malloc(size?size:1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept {std::free(p);}
void operator delete(void* p,std::size_t) noexcept {std::free(p);}
#endif
namespace {
Image fixture(unsigned tag) {
    Image data{};
    for(unsigned j=0;j<8;j++) {
        auto p=&data[1024*j];
        unsigned sum=0;
        for(unsigned i=0;i<1024;i++) {
            p[i]=(i*29+(i/16)*11+(j%4)*17+tag)&255;
            if(i<0x39e) sum+=p[i];
        }
        p[0x39e]=sum>>8;p[0x39f]=sum;
    }
    CHECK(consistent(data));
    return data;
}
Image disk(const fs::path& path) {
    Image data;
    std::ifstream file(path,std::ios::binary);
    CHECK(file.read(reinterpret_cast<char*>(data.data()),data.size()) && file.peek()==EOF);
    return data;
}
template<class F> void fails(F&& run) {
    bool error=false;
    try {run();} catch(const std::exception&) {error=true;}
    CHECK(error);
}
void write_image(const fs::path& path,const Image& value) {
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    out.write(reinterpret_cast<const char*>(value.data()),value.size());
    out.close();
    CHECK(out);
}

void recovery(const fs::path& dir) {
    fs::create_directories(dir);
    const auto path=dir/"psii.sav", backup=dir/"psii.sav.bak";
    const auto a=fixture(37), b=fixture(59);
    write_image(path,blank_save());
    {SaveStore fresh(dir); CHECK(fresh.image()==blank_save() && !fresh.used_backup());}
    auto tail=b;
    tail[0x7a0]^=1;
    auto conflict=b;
    std::copy_n(a.begin()+1024,1024,conflict.begin()+1024);
    for(const auto& bad:{tail,conflict}) {
        CHECK(valid_slot(bad,1) && valid_slot(bad,5) && !repairable(bad));
        write_image(path,bad);
        fails([&]{SaveStore store(dir);});
        CHECK(disk(path)==bad && !fs::exists(backup));
    }
    unsigned n=0;
    for(const auto& bad:{blank_save(),Image{},tail,conflict}) {
        write_image(path,bad);
        write_image(backup,a);
        SaveStore store(dir);
        // Reproduce initialization followed by a desk save. With a good
        // backup, there must be no initialization of empty slots.
        if(store.image()==blank_save()) store.store(fixture(73));
        CHECK(store.used_backup() && store.image()==a && disk(path)==a && disk(backup)==a);
        CHECK(disk(dir/("psii.sav.damaged-"+std::to_string(++n)))==bad);
        store.store(b);
        CHECK(disk(path)==b && disk(backup)==a);
    }
    write_image(path,blank_save());
    write_image(backup,tail);
    fails([&]{SaveStore store(dir);});
    CHECK(disk(path)==blank_save() && disk(backup)==tail);
}

void empty_slot(const fs::path& dir) {
    fs::create_directories(dir);
    const auto path=dir/"psii.sav",backup=dir/"psii.sav.bak";
    auto good=fixture(37);
    for(unsigned slot:{1,5}) {
        auto p=good.begin()+slot*1024;
        const auto sum=std::uint16_t(256*p[926]+p[927]-p[0x39c]);
        p[0x39c]=0;
        p[926]=std::uint8_t(sum>>8);
        p[927]=std::uint8_t(sum);
    }
    CHECK(consistent(good));
    unsigned n=0;
    for(unsigned slot:{1,5}) {
        auto bad=good;
        bad[slot*1024+19]^=1;
        write_image(path,bad);
        fails([&]{SaveStore store(dir);});
        CHECK(disk(path)==bad && !fs::exists(backup));
        write_image(backup,good);
        {
            SaveStore store(dir);
            CHECK(store.used_backup() && store.image()==good);
            CHECK(disk(path)==good && disk(backup)==good);
            CHECK(disk(dir/("psii.sav.damaged-"+std::to_string(++n)))==bad);
        }
        CHECK(fs::remove(backup));
        // A surviving occupied mark still allows the game's own repair.
        bad=good;
        bad[slot*1024+0x39c]=1;
        write_image(path,bad);
        SaveStore store(dir);
        CHECK(!store.used_backup() && store.image()==bad);
    }
}
Discoveries discovered(unsigned x) {
    Square a{37,x,8},b{37,x,9};
    return {{{a,Arrival::Entry},{b,Arrival::Walk},{{21,0,0},Arrival::Drop}},
            {a},{b},{{b,12}}};
}
void event(SaveStore& store,SlotEvent action,unsigned slot,const Image& bytes) {
    store.maps.observe(action,slot,bytes);
    unsigned n=action==SlotEvent::Load?0:action==SlotEvent::Repair?1024:2048;
    while(n--) store.maps.observe(SlotEvent::Write,slot,bytes);
    store.maps.observe(SlotEvent::Return,0,bytes);
}
void mapped(SaveStore& s,const Image& a) {
    s.maps.enable(true);
    for(unsigned i=0;i<4;++i) {
        *s.maps.active()=discovered(i);
        event(s,SlotEvent::Save,i,a);
    }
    s.store(a);
    CHECK(!s.maps.warning());
}
void check_maps(SaveStore& s,unsigned first) {
    s.maps.enable(true);
    for(unsigned i=0;i<4;++i) {
        event(s,SlotEvent::Load,i,s.image());
        CHECK(s.maps.warning()==(!i && first==99));
        CHECK(*s.maps.active()==(!i && first==99?Discoveries{}:discovered(i?i:first)));
    }
}
Image changed(Image a) {
    auto b=fixture(62);
    for(unsigned k:{0,4096}) std::copy_n(b.begin()+k,1024,a.begin()+k);
    return a;
}
using Point=MapStore::Stage;
Point failure;
bool deny(Point p) {return p==failure;}
void maps(const fs::path& dir) {
    const auto a=fixture(37),b=changed(a);
    {
        SaveStore s(dir);
        s.store(a);
        CHECK(!fs::exists(dir/"maps.dat"));
        mapped(s,a);
        *s.maps.active()=discovered(7);
        event(s,SlotEvent::Save,0,a);
        s.store(a);
        CHECK(!fs::exists(dir/"psii.sav.bak"));
    }
    {
        SaveStore s(dir);
        check_maps(s,7);
        s.maps.enable(false);
        CHECK(!s.maps.active());
        event(s,SlotEvent::Load,0,a);
        event(s,SlotEvent::Save,0,b);
        s.store(b);
        check_maps(s,7);
    }
    write_image(dir/"psii.sav",blank_save());
    {SaveStore s(dir);CHECK(s.used_backup());check_maps(s,7);}
    {SaveStore s(dir);check_maps(s,7);}
    for(auto where:{Point::BackupPrepare,Point::BackupSettle,Point::Prepare,Point::Settle,Point::Identical}) {
        auto profile=dir/std::to_string(int(where));
        const auto& next=where==Point::Identical?a:b;
        {
            SaveStore s(profile);
            mapped(s,a);
            failure=where;s.maps.fault=deny;
            *s.maps.active()=discovered(8);
            event(s,SlotEvent::Save,0,next);
            s.store(next);
            CHECK(s.maps.warning() && disk(profile/"psii.sav")==next);
        }
        SaveStore s(profile);
        check_maps(s,where==Point::Prepare?99:where==Point::Identical?0:8);
    }
    for(bool changed_record:{false,true}) {
        const auto profile=dir/(changed_record?"prefix":"same");
        {
            SaveStore s(profile);
            mapped(s,a);
            auto& image=changed_record?b:a;
            auto signal=[&](SlotEvent k){s.maps.observe(k,0,image);};
            signal(SlotEvent::Save);
            for(unsigned i=0;i<(changed_record?2000:1000);++i) signal(SlotEvent::Write);
            s.store(image);
            CHECK(!s.maps.warning());
            if(changed_record) for(unsigned i=0;i<48;++i) signal(SlotEvent::Write);
            signal(SlotEvent::Reset);
            bool warned=s.maps.warning();
            std::cout<<"Intermediate changed="<<changed_record<<" reset warning="<<warned<<std::endl;
            CHECK(warned==changed_record);
            if(!changed_record) check_maps(s,0);
        }
        SaveStore s(profile);
        check_maps(s,changed_record?99:0);
    }
    for(unsigned cut=0;cut<4;++cut) {
        auto path=dir/("cut"+std::to_string(cut));
        {
            SaveStore s(path);
            mapped(s,a);
            *s.maps.active()=discovered(8);
            auto signal=[&](SlotEvent k){s.maps.observe(k,0,b);};
            signal(SlotEvent::Save);
            for(unsigned j=0;j<2048;++j) signal(SlotEvent::Write);
            if(cut==0) signal(SlotEvent::Reset);
            if(cut==1) {signal(SlotEvent::Return);signal(SlotEvent::Reset);}
            s.store(b);
            if(cut==2) signal(SlotEvent::Reset);
            if(cut==3) signal(SlotEvent::Return);
            CHECK(s.maps.warning()==(cut==0 || cut==2));
        }
        SaveStore s(path);
        check_maps(s,cut==0 || cut==2?99:8);
    }
    {
        SaveStore s(dir/"split");
        mapped(s,a);
        auto split=a;std::copy_n(b.begin(),1024,split.begin());
        s.maps.observe(SlotEvent::Save,0,split);
        s.maps.observe(SlotEvent::Write,0,split);
        s.maps.observe(SlotEvent::Reset,0,split);
        *s.maps.active()=discovered(11);
        event(s,SlotEvent::Save,1,split);
        event(s,SlotEvent::Load,0,split);
        CHECK(s.maps.warning() && s.maps.active()->trail.empty());
        event(s,SlotEvent::Load,1,split);
        CHECK(*s.maps.active()==discovered(11));
        event(s,SlotEvent::Save,2,split);
        event(s,SlotEvent::Save,0,b);
        CHECK(disk(dir/"split"/"psii.sav")==a);
        s.store(b);
    }
    {
        SaveStore s(dir/"split");s.maps.enable(true);
        for(unsigned i:{0,1,2}) {
            event(s,SlotEvent::Load,i,b);
            CHECK(*s.maps.active()==discovered(11));
        }
        event(s,SlotEvent::Clear,0,b);
        s.store(b);
        event(s,SlotEvent::Load,0,b);
        CHECK(s.maps.active()->trail.empty());
    }
    std::ofstream(dir/"maps.dat",std::ios::binary|std::ios::trunc)<<"bad";
    SaveStore corrupt(dir);
    corrupt.maps.enable(true);
    event(corrupt,SlotEvent::Load,1,a);
    CHECK(corrupt.maps.warning() && corrupt.maps.active()->trail.empty() && corrupt.image()==a);
    std::cout<<"Map rollback, split, coalescing, recovery, identity and write failures matched\n";
}
using Stage=SaveStore::Stage;
Stage fault;
bool crash;
bool inject(Stage where) {
    if(crash && where==fault) std::_Exit(20);
    return where==fault;
}

// Every change to the disk, one at a time. Older is what the backup holds,
// before is the last save and after the one being written.
using platform::Step;
constexpr const char* step_names[]{"create","write","flush","close","copy","replace","confirm","replaced"};
const Image older=fixture(21),before=fixture(37),after=changed(before),later=fixture(88);
unsigned steps,stop_at,placed;
bool ending;
std::string main_file;
std::vector<std::string> trace;
bool watched(Step step,const fs::path& path) {
    auto name=path.filename().string();
    if(step==Step::Replaced) {
        if(name==main_file) placed|=1;
        if(name=="psii.sav.bak") placed|=2;
    }
    if(step==Step::Confirm) name.clear();
    if(const auto at=name.find(".tmp-");at!=name.npos) name.resize(at+4);
    trace.push_back(step_names[unsigned(step)]+(name.empty()?"":" "+name));
    if(++steps!=stop_at) return false;
    if(ending) std::_Exit(20+int(placed));
    return true;
}
void watch(std::string_view scene,unsigned step,bool end) {
    main_file=scene=="settings"?"launcher.txt":scene=="maps"?"maps.dat":"psii.sav";
    trace.clear();
    steps=placed=0;stop_at=step;ending=end;
    platform::watch=watched;
}
unsigned tag(const Image& image,unsigned slot) {
    return image==older?20+slot:image==later?30+slot:image==after && !slot?8:slot;
}
// First, if given, replaces what the first slot has discovered.
void put(SaveStore& s,const Image& image,unsigned first=0) {
    s.maps.enable(true);
    for(unsigned i=0;i<4;++i) {
        *s.maps.active()=discovered(first && !i?first:tag(image,i));
        event(s,SlotEvent::Save,i,image);
    }
    s.store(image);
}
// Exact: the map of each slot. Otherwise an empty one is allowed with a warning.
void inspect(SaveStore& s,const Image& image,bool exact,unsigned first=0) {
    CHECK(s.image()==image);
    s.maps.enable(true);
    for(unsigned i=0;i<4;++i) {
        event(s,SlotEvent::Load,i,image);
        const bool warned=s.maps.warning();
        const bool right=*s.maps.active()==discovered(first && !i?first:tag(image,i));
        CHECK(right || (!exact && warned && s.maps.active()->trail.empty()));
        CHECK(!exact || !warned);
    }
}
app::Settings choices(bool next) {
    app::Settings s;
    s.language=app::Language::Portuguese;
    s.gameplay=Options{};
    s.volume=next?30:70;
    if(next) s.size=app::PictureSize::Fit;
    return s;
}
void prepare(const fs::path& dir,std::string_view scene) {
    fs::create_directories(dir);
    if(scene=="settings") {CHECK(app::write_settings(dir,choices(false)));return;}
    if(scene=="first") return;
    {
        SaveStore s(dir);
        put(s,older);
        put(s,before);
        CHECK(!s.maps.warning() && disk(dir/"psii.sav.bak")==older);
    }
    if(scene=="recovery") write_image(dir/"psii.sav",blank_save());
}
bool perform(const fs::path& dir,std::string_view scene) {
    if(scene=="settings") return app::write_settings(dir,choices(true));
    SaveStore s(dir);
    if(scene=="first") put(s,before);
    else if(scene=="save") put(s,after);
    else if(scene=="maps") put(s,before,9);
    else CHECK(scene=="recovery");
    return true;
}
// Whatever has the name of a preserved save is all of it.
unsigned preserved(const fs::path& dir) {
    unsigned n=0;
    for(;fs::exists(dir/("psii.sav.damaged-"+std::to_string(n+1)));++n)
        CHECK(disk(dir/("psii.sav.damaged-"+std::to_string(n+1)))==blank_save());
    return n;
}
void tidy(const fs::path& dir) {
    for(const auto& entry:fs::directory_iterator(dir)) {
        const auto name=entry.path().filename().string();
        CHECK(name.find(".tmp-")==name.npos && !name.ends_with(".part"));
    }
}
void verify(const fs::path& dir,std::string_view scene,bool main,bool backup) {
    if(scene=="settings") {CHECK(app::read_settings(dir)==choices(main));return;}
    if(scene=="first") {
        SaveStore s(dir);
        if(main) inspect(s,before,true);
        else CHECK(s.image()==blank_save() && !s.used_backup());
        return;
    }
    if(scene=="recovery") {
        const unsigned kept=preserved(dir);
        CHECK(main?kept==1:disk(dir/"psii.sav")==blank_save());
        SaveStore s(dir);
        inspect(s,older,true);
        CHECK(preserved(dir)>=1);
        return;
    }
    if(scene=="maps") {
        SaveStore s(dir);
        inspect(s,before,true,main?9:0);
        CHECK(disk(dir/"psii.sav.bak")==older);
        return;
    }
    {SaveStore s(dir);CHECK(!s.used_backup());inspect(s,main?after:before,true);}
    // The backup and its maps too, once the main file is lost.
    write_image(dir/"psii.sav",blank_save());
    SaveStore s(dir);
    CHECK(s.used_backup());
    inspect(s,backup?before:older,true);
}
int child(const fs::path& dir,int argc,char** argv) {
    const std::string_view mode=argv[2];
    if(mode=="hold") {
        // Another process must find the profile busy until this one ends.
        SaveStore s(dir);
        std::cout<<"held"<<std::endl;
        std::cin.get();
        return 0;
    }
    const std::string_view scene=argv[3];
    if(mode=="busy") {
        app::Settings baseline;
        const bool busy=app::publish(dir,baseline,baseline)==app::Result::Busy;
        CHECK(busy==(scene=="yes"));
        if(busy) fails([&]{SaveStore other(dir);});
        return 0;
    }
    if(mode=="prepare") {prepare(dir,scene);return 0;}
    CHECK(argc>=5);
    if(mode=="cut") {
        watch(scene,unsigned(std::stoi(argv[4])),true);
        CHECK(perform(dir,scene));
        platform::watch=nullptr;
        for(const auto& step:trace) std::cout<<step<<'\n';
        return 0;
    }
    CHECK(mode=="verify");
    const int state=std::stoi(argv[4])-20;
    verify(dir,scene,state&1,state&2);
    return 0;
}

// The new file must not take its place after any of its own steps failed.
bool stops(unsigned n) {
    if(n>steps) return false;
    const auto& step=trace[n-1];
    return !step.starts_with("replaced") && step!="confirm" &&
           (main_file=="maps.dat" || step.find("maps.")==step.npos);
}
// The same steps refused by the system instead of cut. The store must know
// what is on the disk, and the next save must back that up.
void refusals(const fs::path& root) {
    unsigned total=0,failed=0;
    // Once going on with the same store and once opening what is on the disk.
    for(bool reopen:{false,true}) for(std::string_view scene:{"save","recovery","settings","maps"}) for(unsigned n=1;;++n) {
        const auto dir=root/(reopen?"reopened":"same")/scene/std::to_string(n);
        prepare(dir,scene);
        if(scene=="settings") {
            watch(scene,n,false);
            const bool done=app::write_settings(dir,choices(true));
            platform::watch=nullptr;
            CHECK(done==bool(placed&1) && app::read_settings(dir)==choices(done) && done==!stops(n));
            tidy(dir);
            if(steps<n) {CHECK(done);break;}
            ++total;failed+=!done;
            continue;
        }
        std::unique_ptr<SaveStore> s;
        if(scene=="recovery") {
            watch(scene,n,false);
            bool open=true;
            try {s=std::make_unique<SaveStore>(dir);} catch(const std::exception&) {open=false;}
            platform::watch=nullptr;
            CHECK(open==bool(placed&1) && open==!stops(n));
            CHECK(open?preserved(dir)==1:disk(dir/"psii.sav")==blank_save() && preserved(dir)<=1);
            tidy(dir);
            // A preserved copy that is not confirmed is said at the start.
            const bool doubt=n>1 && n<=steps && trace[n-1]=="confirm" && (n==steps || trace[n-2]=="replaced psii.sav");
            CHECK(!open || s->unconfirmed()==doubt);
            if(!open) s=std::make_unique<SaveStore>(dir);
            CHECK(disk(dir/"psii.sav")==older && s->used_backup());
            if(steps<n) {inspect(*s,older,true);break;}
            inspect(*s,older,false);
            ++total;failed+=!open;
            if(reopen) {
                s.reset();
                s=std::make_unique<SaveStore>(dir);
                CHECK(!s->used_backup());
                inspect(*s,older,false);
            }
        } else if(scene=="maps") {
            s=std::make_unique<SaveStore>(dir);
            watch(scene,n,false);
            put(*s,before,9);
            platform::watch=nullptr;
            CHECK(disk(dir/"psii.sav")==before && disk(dir/"psii.sav.bak")==older && s->image()==before);
            tidy(dir);
            const bool kept=placed&1;
            CHECK(s->maps.warning()==!kept && kept==!stops(n));
            if(steps<n) {CHECK(kept && !s->unconfirmed());break;}
            ++total;failed+=!kept;
            if(reopen) {
                s.reset();
                s=std::make_unique<SaveStore>(dir);
                inspect(*s,before,true,kept?9:0);
            }
        } else {
            s=std::make_unique<SaveStore>(dir);
            watch(scene,n,false);
            bool saved=true;
            try {put(*s,after);} catch(const std::exception&) {saved=false;}
            platform::watch=nullptr;
            CHECK(saved==bool(placed&1) && saved==!stops(n));
            CHECK(disk(dir/"psii.sav")==(saved?after:before) && s->image()==(saved?after:before));
            CHECK(disk(dir/"psii.sav.bak")==(placed&2?before:older));
            tidy(dir);
            if(reopen) {
                // Nothing may show the wrong map, in the save or in its backup.
                s.reset();
                {SaveStore now(dir);CHECK(!now.used_backup());inspect(now,saved?after:before,steps<n);}
                write_image(dir/"psii.sav",blank_save());
                {SaveStore now(dir);CHECK(now.used_backup());inspect(now,placed&2?before:older,steps<n);}
                if(steps<n) break;
                ++total;failed+=!saved;
                continue;
            }
            if(steps<n) {CHECK(saved && !s->unconfirmed() && !s->maps.warning());break;}
            ++total;failed+=!saved;
        }
        const auto known=s->image();
        put(*s,later);
        CHECK(disk(dir/"psii.sav")==later && disk(dir/"psii.sav.bak")==known);
        s.reset();
        SaveStore again(dir);
        inspect(again,later,true);
    }
    CHECK(total>20 && failed && failed<total);
    // In place, but not confirmed. Only possible where the two are separate.
    const auto dir=root/"unconfirmed";
    prepare(dir,"save");
    bool separate=false;
    {
        SaveStore s(dir);
        static unsigned asked;
        asked=0;
        platform::watch=[](Step step,const fs::path&) {return step==Step::Confirm && ++asked;};
        put(s,after);
        CHECK(s.image()==after && disk(dir/"psii.sav")==after && disk(dir/"psii.sav.bak")==before);
        separate=asked;
        CHECK(s.unconfirmed()==separate && !s.unconfirmed());
        const auto refuse=platform::watch;
        platform::watch=nullptr;
        s.store(after);
        put(s,later);
        CHECK(!s.unconfirmed() && disk(dir/"psii.sav.bak")==after);
        // Said again after a save that was confirmed.
        platform::watch=refuse;
        put(s,after);
        CHECK(s.unconfirmed()==separate && !s.unconfirmed() && disk(dir/"psii.sav.bak")==later);
        platform::watch=nullptr;
        put(s,later);
        CHECK(!s.unconfirmed());
        // Only the discoveries changed.
        platform::watch=refuse;
        put(s,later,9);
        CHECK(s.unconfirmed()==separate && !s.maps.warning());
        platform::watch=nullptr;
    }
    write_image(dir/"psii.sav",blank_save());
    {
        platform::watch=[](Step step,const fs::path&) {return step==Step::Confirm;};
        SaveStore s(dir);
        platform::watch=nullptr;
        CHECK(s.used_backup() && s.image()==after && preserved(dir)==1);
        CHECK(s.unconfirmed()==separate && !s.unconfirmed());
    }
#ifndef _WIN32
    // No memory from the moment the save takes its place.
    const auto poor=root/"memory";
    prepare(poor,"save");
    {
        SaveStore s(poor);
        platform::watch=[](Step step,const fs::path& name) {
            if(step==Step::Replaced && name.native().ends_with("/psii.sav")) starved=true;
            return false;
        };
        bool saved=true;
        try {put(s,after);} catch(const std::bad_alloc&) {saved=false;}
        starved=false;
        platform::watch=nullptr;
        CHECK(saved && s.image()==after && disk(poor/"psii.sav")==after);
        put(s,later);
        CHECK(disk(poor/"psii.sav.bak")==after);
    }
#endif
    std::cout<<"Refused disk steps: "<<total<<", of which "<<failed<<" stopped the write\n";
}

// Settings that exist but cannot be read are not the same as none. A folder
// with the name of the file fails to open on every system.
void unread(const fs::path& dir) {
    using namespace app;
    fs::create_directories(dir);
    Settings none;
    none.size=first_size;
    CHECK(read_settings(dir)==none && read_profile(dir/"absent").gameplay==Options{} && !read_profile(dir/"absent").unread);
    const auto good=choices(true);
    CHECK(write_settings(dir,good));
    const auto file=dir/"launcher.txt",aside=dir/"aside";
    fs::rename(file,aside);
    fs::create_directory(file);
    auto seen=read_profile(dir);
    CHECK(seen.unread && seen.gameplay==Options{} && read_settings(dir).unread);
    auto baseline=seen,next=seen;
    next.volume=10;
    CHECK(publish_profile(dir,baseline,next)==Result::Failed && baseline==seen);
    CHECK(fs::remove(file));
    fs::rename(aside,file);
    // Readable again. Choices made without it must still not replace it.
    CHECK(!write_settings(dir,next) && read_profile(dir)==good);
    CHECK(publish_profile(dir,baseline,next)==Result::Conflict && baseline==good && read_profile(dir)==good);
    next=good;next.volume=10;
    CHECK(publish_profile(dir,baseline,next)==Result::Saved && read_profile(dir)==next);
    // The older options file counts while the newer one does not cover it.
    const auto old=dir/"old";
    fs::create_directories(old/"options.txt");
    CHECK(!read_settings(old).unread && read_profile(old).unread);
    Settings start;
    CHECK(publish_profile(old,start,next)==Result::Failed && !fs::exists(old/"launcher.txt"));
    Options rules;
    CHECK(publish(old,rules,Options{2,2,4})==Result::Failed);
    // Damaged contents remain replaceable, as before.
    std::ofstream(file,std::ios::binary|std::ios::trunc)<<"damaged";
    CHECK(read_settings(dir)==none && write_settings(dir,good) && read_settings(dir)==good);
#ifdef _WIN32
    HANDLE held=CreateFileW(file.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
    CHECK(held!=INVALID_HANDLE_VALUE && read_profile(dir).unread);
    CHECK(CloseHandle(held) && read_profile(dir)==good);
#endif
    std::cout<<"Unreadable settings were preserved\n";
}
}

int main(int argc,char** argv) try {
    CHECK(argc>=2);
    const fs::path dir=argv[1];
    const auto path=dir/"psii.sav",backup=dir/"psii.sav.bak";
    const auto a=fixture(37),b=fixture(59);
    if(argc>=4 || (argc==3 && std::string_view(argv[2])=="hold")) return child(dir,argc,argv);
    if(argc==3) {
        SaveStore store(dir);
        const int index=std::stoi(argv[2]);
        if(index>=7) {
            if(index==7) {mapped(store,a);return 0;}
            if(index==8 || index==9) {
                check_maps(store,index==8?0:8);
                CHECK(store.image()==(index==8?a:changed(a)));
                return 0;
            }
            auto next=changed(a);
            store.maps.enable(true);
            *store.maps.active()=discovered(8);
            event(store,SlotEvent::Save,0,next);
            fault=Stage(index-10);crash=true;
            store.store(next,inject);
            return 1;
        }
        if(index==4) {
            CHECK(store.image()==a || store.image()==blank_save());
            store.store(a);
            return 0;
        }
        if(index==5 || index==6) {
            CHECK(store.image()==(index==5?a:b));
            return 0;
        }
        fault=Stage(index);
        crash=true;
        store.store(b,inject);
        return 1;
    }
    {
        SaveStore store(dir);
        CHECK(store.image()==blank_save() && !fs::exists(path));
        fails([&]{SaveStore other(dir);});
        store.store(a);
        CHECK(disk(path)==a);
        auto bad=b;
        bad[17]^=1;
        fails([&]{store.store(bad);});
        for(auto stage:{Stage::Write,Stage::Flush}) {
            fault=stage;
            fails([&]{store.store(b,inject);});
            CHECK(disk(path)==a && store.image()==a);
        }
#ifdef _WIN32
        // Elsewhere a reader cannot stop a replacement. See refusals().
        HANDLE handle=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        CHECK(handle!=INVALID_HANDLE_VALUE);
        fails([&]{store.store(b);});
        CHECK(CloseHandle(handle));
        CHECK(disk(path)==a && store.image()==a);
#endif
        store.store(b);
        CHECK(disk(path)==b && disk(backup)==a);
    }
    {
        SaveStore store(dir);
        CHECK(store.image()==b && !store.used_backup());
    }
    recovery(dir/"recovery");
    maps(dir/"maps");
    refusals(dir/"refusals");
    unread(dir/"unread");
    empty_slot(dir/"empty");
    std::ofstream(path,std::ios::binary|std::ios::trunc)<<"damaged";
    {
        SaveStore store(dir);
        CHECK(store.used_backup() && store.image()==a && disk(path)==a && disk(backup)==a);
        CHECK(fs::file_size(dir/"psii.sav.damaged-1")==7);
    }
    std::ofstream(path,std::ios::binary|std::ios::trunc)<<"bad";
    std::ofstream(backup,std::ios::binary|std::ios::trunc)<<"invalid";
    fails([&]{SaveStore store(dir);});
    CHECK(fs::file_size(path)==3 && fs::file_size(backup)==7);
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
