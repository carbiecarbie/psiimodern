// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/save_store.h"
#include "console/machine.h"
#include "check.h"
#ifdef PSII_REFERENCE_BOARD
#include "original.h"
#endif
#include <algorithm>
#include <fstream>
#include <iostream>
#include <numeric>

using namespace psii;
namespace fs=std::filesystem;
namespace {
Bytes read(const fs::path& path) {
    std::ifstream input(path,std::ios::binary);
    CHECK(input);
    return Bytes(std::istreambuf_iterator<char>(input),{});
}

void exact(const fs::path& path,const Image& expected) {
    const auto bytes=read(path);
    CHECK(std::equal(expected.begin(),expected.end(),bytes.begin(),bytes.end()));
}

using Slot=std::array<std::uint8_t,1024>;
// $D610 and $D71E transfer the eight character records (including XP and
// inventories), story flags, then party order, money and the rest of the slot.
Slot payload(const ConsoleState& s) {
    Slot slot;
    auto out=std::copy_n(s.ram.begin()+0xc000,512,slot.begin());
    out=std::copy_n(s.ram.begin()+0xc700,256,out);
    std::copy_n(s.ram.begin()+0xc600,256,out);
    return slot;
}

struct Host : Output,Observer,BoardObserver {
    unsigned new_games{},loads{},saves{},restarts{};
    void slot_event(SlotEvent kind,unsigned slot,const Image& bytes) override {
        if(kind==SlotEvent::NewGame) ++new_games;
        if(kind==SlotEvent::Reset) ++restarts;
        if(kind==SlotEvent::Load) {CHECK(slot==target);++loads;}
        if(kind==SlotEvent::Save) {CHECK(slot==target);++saves;}
        if(disk) disk->maps.observe(kind,slot,bytes);
    }
    Bytes pad;
    unsigned frame_number{};
    unsigned writes{},published{},reads{};
    unsigned target=4;
    bool writing{},loading{},loaded{},walking{};
    SaveStore* disk{};
    Image expected{};
    explicit Host(const fs::path& file) : pad(read(file)) {CHECK(!pad.empty());}
    void sound_at(Time,const SoundAccess&) override {}
    void grant_at(Time,bool) override {}
    std::uint8_t frame(const Machine& m,unsigned index) override {
        CHECK(index==frame_number && frame_number<pad.size());
        const auto& s=m.state();
        if(loaded && s.byte(0xf600)==12 && s.word(0xc640)==4 && s.word(0xe40a)
           && !s.word(0xf750) && !s.word(0xde04)) walking=true;
        return ++frame_number<pad.size()?pad[frame_number]:0;
    }
    void advance(Machine& m,unsigned until) {
        CHECK(until<=pad.size());
        while(frame_number<until) {
            m.step();
            CHECK(m.time()<(Time(until)+2)*steady_frame);
        }
    }
    void save(const Image& image) override {
        CHECK(disk && consistent(image) && !published);
        if(target<4) CHECK(writing && writes==2048 && image==expected);
        disk->store(image);
        ++published;
    }
    void dispatch(const Machine& m,unsigned pc) override {
        if(target==4) return;
        if(pc==0xd610) {
            CHECK(writing && !writes && (m.main().getD(5)&65535)==target);
            const_cast<Machine&>(m).synchronize();
            auto slot=payload(m.state());
            CHECK(slot[0x39c]);
            unsigned checksum=std::accumulate(slot.begin(),slot.begin()+0x39e,0u);
            slot[0x39e]=checksum>>8;
            slot[0x39f]=checksum;
            for(auto n:{target,target+4})
                std::copy(slot.begin(),slot.end(),expected.begin()+n*1024);
        }
        if(pc==0xd71e) {
            CHECK(!writing && !loading && !loaded && (m.main().getD(0)&65535)==target);
            loading=true;
        }
        if(pc==0xd75c) {
            CHECK(loading && reads==1024);
            const_cast<Machine&>(m).synchronize();
            auto actual=payload(m.state());
            CHECK(std::equal(actual.begin(),actual.end(),expected.begin()+target*1024));
            loading=false;
            loaded=true;
        }
    }
    void access(const Machine& m,const MainCycle& op) override {
        if(target==4 || op.address<0x200000 || op.address>=0x204000) return;
        CHECK((op.address&1) && op.width==1);
        unsigned pos=(op.address-0x200001)/2;
        if(op.write) {
            CHECK(writing && writes<2048);
            CHECK(pos==target*1024+(writes%1024)+(writes/1024)*4096);
            CHECK(op.value==expected[pos]);
            ++writes;
        } else if(loading && (m.instruction()==0xd734 || m.instruction()==0xd744 ||
                              m.instruction()==0xd754)) {
            CHECK(reads<1024 && pos==target*1024+reads && op.value==expected[pos]);
            ++reads;
        }
    }
};

// Exercise the same profile lock, short-write and recovery paths with
// cartridge data from the game, leaving the handoff itself intact.
void protect(const fs::path& dir,const Image& empty,const Image& saved,unsigned slot) {
    const auto copy=dir/"recovery";
    CHECK(fs::create_directory(copy));
    const auto file=copy/"psii.sav";
    CHECK(fs::copy_file(dir/"psii.sav",file));
    {
        SaveStore owner(copy);
        CHECK(owner.image()==saved);
        bool refused=false;
        try { SaveStore second(copy); }
        catch(const std::system_error&) { refused=true; }
        CHECK(refused);
        bool interrupted=false;
        try {
            owner.store(empty,[](SaveStore::Stage s){return s==SaveStore::Stage::Write;});
        } catch(const std::runtime_error& error) {
            interrupted=std::string_view(error.what())=="Short save write";
        }
        CHECK(interrupted && owner.image()==saved);
        exact(file,saved);
        exact(copy/"psii.sav.bak",saved);
    }
    Image conflict=saved;
    const auto mirror=(slot+4)*1024;
    std::copy_n(empty.begin()+mirror,1024,conflict.begin()+mirror);
    CHECK(valid_slot(conflict,slot) && valid_slot(conflict,slot+4) && !repairable(conflict));
    std::ofstream bad(file,std::ios::binary);
    bad.write(reinterpret_cast<const char*>(conflict.data()),conflict.size());
    bad.close();
    CHECK(bad);
    SaveStore recovered(copy);
    CHECK(recovered.used_backup() && recovered.image()==saved);
    exact(file,saved);
    exact(copy/"psii.sav.damaged-1",conflict);
}

// Reset at an instruction boundary between two good but different
// copies. Keep playing with this same cartridge RAM. The game can
// save another slot in RAM while disk publication is still blocked.
void interrupted(const Cartridge& cart,const fs::path& dir,const Snapshot& checkpoint,unsigned prefix) {
    const auto profile=dir/"interrupted",file=profile/"psii.sav";
    CHECK(fs::create_directory(profile));
    CHECK(fs::copy_file(dir/"boot"/"psii.sav",file));
    auto disk=std::make_unique<SaveStore>(profile);
    disk->maps.enable(true);
    disk->maps.active()->trail.push_back({{37,2,3}});
    const auto good=disk->image();
    Host host(dir/"save.pad");
    host.disk=disk.get();
    host.frame_number=prefix;
    host.target=0;
    host.writing=true;
    host.expected=good;
    auto m=std::make_unique<Machine>(cart,good,host,&host);
#ifdef PSII_REFERENCE_BOARD
    Original::select(*m);
#endif
    m->pipeline(&host,WorkerConfig{.synchronous=true});
    m->restore(checkpoint);
    while(m->main().getPC()!=0xd614) {
        CHECK(host.frame_number<host.pad.size()-1 && m->time()<5200*steady_frame);
        m->step();
    }
    m->synchronize();
    CHECK(host.writes==1024 && !host.published);
    auto split=good;
    std::copy_n(host.expected.begin(),1024,split.begin());
    CHECK(split==m->state().image && !consistent(split) && !repairable(split));
    CHECK(valid_slot(split,0) && valid_slot(split,4));
    exact(file,good);
    auto edge=std::make_unique<Snapshot>();
    m->checkpoint(*edge);
    edge->state.reset_at=edge->state.clock.now+m68k_cycle;
    m->restore(*edge);
    m->step();
    m->synchronize();
    CHECK(m->state().resets==1 && m->main().getPC()==0x206 && !m->continuation().depth);
    CHECK(m->state().image==split && m->state().dirty && !host.published);
    CHECK(disk->maps.active()->trail.empty() && host.restarts==1);

    // Replay physical buttons only. No v1 recording receives a reset
    // or a checkpoint. A new session on disk still sees the old image.
    unsigned base=host.frame_number;
    host.pad.insert(host.pad.begin()+prefix+1,{2,2,2,0,0,0,0,0,0,0,0,0});
    host.pad.insert(host.pad.begin(),base,0);
    host.writes=0;
    host.target=1;
    host.expected=split;
    host.advance(*m,host.pad.size());
    m->synchronize();
    CHECK(host.writes==2048 && host.published==0);
    CHECK(m->state().image==host.expected && !consistent(host.expected));
    CHECK(valid_slot(host.expected,1) && valid_slot(host.expected,5));
    CHECK(std::equal(host.expected.begin()+1024,host.expected.begin()+2048,host.expected.begin()+5120));
    CHECK(host.expected!=split && disk->image()==good);
    bool reported=false;
    try {m->state().check_save_at_exit();}
    catch(const std::runtime_error& e) {
        reported=std::string_view(e.what()).starts_with("Incomplete cartridge write");
    }
    CHECK(reported);
    exact(file,good);
    CHECK(!fs::exists(profile/"psii.sav.bak"));
    disk.reset();
    SaveStore next(profile);
    CHECK(!next.used_backup() && next.image()==good);
    std::ofstream proof(profile/"images.txt");
    proof<<sha256(split)<<' '<<sha256(host.expected)<<' '<<sha256(good)<<'\n';
    proof.close();
    CHECK(proof);
    std::cout<<"Reset between copies, later save held, RAM "<<sha256(host.expected)
             <<" preserved disk "<<sha256(good)<<std::endl;
}

void overwrite(const Cartridge& cart,const fs::path& dir,const Snapshot& checkpoint,
               unsigned prefix,const Image& occupied) {
    // Give both copies of the occupied slot a different, valid balance.
    // The desk must ask first. The only input after the branch is a pad.
    auto before=occupied;
    for(unsigned at:{0u,4096u}) {
        before[at+0x323]^=1;
        const unsigned sum=std::accumulate(before.begin()+at,before.begin()+at+926,0u);
        before[at+926]=sum>>8;
        before[at+927]=sum;
    }
    CHECK(consistent(before) && before!=occupied);
    for(bool decline:{true,false}) {
        const auto profile=dir/(decline?"decline":"overwrite");
        SaveStore store(profile);
        store.store(before);
        store.maps.enable(true);
        store.maps.active()->trail.push_back({{37,7,9}});
        Host host(dir/"save.pad");
        host.pad.resize(prefix+1000);
        host.disk=&store;
        host.frame_number=prefix;
        host.target=0;
        host.writing=true;
        host.expected=before;
        auto game=std::make_unique<Machine>(cart,before,host,&host);
#ifdef PSII_REFERENCE_BOARD
        Original::select(*game);
#endif
        game->pipeline(&host,WorkerConfig{.synchronous=true});
        auto state=std::make_unique<Snapshot>(checkpoint);
        state->state.image=before;
        game->restore(*state);
        auto until=[&](unsigned pc) {
            while(game->main().getPC()!=pc) {
                if(host.frame_number+1>=host.pad.size() || game->time()>host.pad.size()*steady_frame) {
                    game->synchronize();
                    throw std::runtime_error("Missing desk step "+std::to_string(pc)+
                        " at phase "+std::to_string(game->state().word(0xde58))+
                        " layout "+std::to_string(game->state().word(0xde54)));
                }
                game->step();
            }
            game->synchronize();
        };
        auto ask=[&](bool down) {
            auto n=host.frame_number;
            CHECK(n+240<host.pad.size());
            std::fill(host.pad.begin()+n,host.pad.end(),0);
            host.advance(*game,n+32);
            game->synchronize();
            CHECK(game->state().word(0xde54)==32);
            if(down) std::fill_n(host.pad.begin()+n+34,4,2);
            for(unsigned i=n+54;i+3<host.pad.size();i+=12)
                std::fill_n(host.pad.begin()+i,3,64);
        };
        until(0xb550);
        until(0xb568);
        ask(decline);
        until(0xb574);
        CHECK(bool(game->state().word(0xde90))==decline);
        if(decline) {
            until(0xb57a);
            host.advance(*game,host.frame_number+10);
            game->synchronize();
            CHECK(!host.writes && !host.published && game->state().image==before);
            CHECK(!host.saves && store.maps.active()->trail.size()==1);
            CHECK(!fs::exists(profile/"psii.sav.bak"));
        } else {
            until(0xb58c);
            until(0xb598);
            // Finish the name entry with the same three physical
            // choices as the revised save recording, relative to
            // the overwrite path's later opening of the keyboard.
            const auto n=host.frame_number;
            CHECK(n+180<host.pad.size());
            std::fill(host.pad.begin()+n,host.pad.end(),0);
            host.advance(*game,n+60);
            game->synchronize();
            CHECK(game->state().word(0xde54)==36);
            std::fill_n(host.pad.begin()+n+64,3,1);
            std::fill_n(host.pad.begin()+n+84,3,4);
            for(unsigned i=n+104;i+3<host.pad.size();i+=12)
                std::fill_n(host.pad.begin()+i,3,64);
            until(0xb614);
            until(0xb62e);
            CHECK(host.writes==2048 && host.published==1 && game->state().image==host.expected);
            CHECK(consistent(host.expected) && host.expected!=before);
            exact(profile/"psii.sav.bak",before);
            // Decline to continue. This takes the original service
            // restart without pressing the hardware reset button.
            ask(true);
            until(0xb642);
            until(0xb65e);
            CHECK(game->main().getSR()==0x2700 && game->main().getA(0)==desk_stack);
            const auto user=game->main().getUSP();
            CHECK(user!=desk_stack);
            game->step();
            CHECK(game->main().getPC()==0xb660 && game->main().getUSP()==desk_stack);
            const auto sp=game->main().getISP();
            game->step();
            game->synchronize();
            CHECK(game->main().getPC()==0x206 && game->main().getISP()==sp && !game->state().resets);
            CHECK(host.saves==1 && host.restarts==1 && store.maps.active()->trail.empty());
#ifndef PSII_REFERENCE_BOARD
            CHECK(game->main().getUSP()==desk_stack && game->main().getSR()==0x2700);
            const auto& root=game->continuation();
            CHECK(root.depth==1 && root.stack[0].kind==FrameKind::Root && root.stack[0].sp==sp);
            for(auto owner:{Routine::Boot,Routine::Room,Routine::Town})
                CHECK(game->executions().cancelled[unsigned(owner)]==1);
#endif
        }
        exact(profile/"psii.sav",host.expected);
        std::cout<<(decline?"Declined overwrite":"Confirmed overwrite and restarted from desk")
                 <<", disk "<<sha256(host.expected)<<std::endl;
    }
}

void save_slots(const Cartridge& cart,const fs::path& dir) {
    // Replay the common prefix once on this cartridge. Each branch keeps
    // its own disk profile and presses Down zero to three times at the desk.
    constexpr unsigned prefix=4709;
    auto checkpoint=std::make_unique<Snapshot>();
    SaveStore initial(dir/"boot");
    Host menu(dir/"save.pad");
    menu.disk=&initial;
    auto game=std::make_unique<Machine>(cart,blank_save(),menu);
#ifdef PSII_REFERENCE_BOARD
    Original::select(*game);
#endif
    game->pipeline(nullptr,WorkerConfig{.synchronous=true});
    game->buttons(menu.pad.front());
    menu.advance(*game,600);
    game->synchronize();
    CHECK(!menu.published && !game->state().dirty && game->state().image==blank_save());
    CHECK(!fs::exists(dir/"boot"/"psii.sav") && !fs::exists(dir/"boot"/"psii.sav.bak"));
    menu.advance(*game,prefix);
    game->checkpoint(*checkpoint);
    CHECK(menu.published==1 && consistent(initial.image()) && initial.image()==checkpoint->state.image);
    CHECK(menu.new_games==1);
    CHECK(checkpoint->state.word(0xde54)==0x25);
    interrupted(cart,dir,*checkpoint,prefix);
    for(unsigned slot=0;slot<4;slot++) {
        const auto profile=dir/std::to_string(slot);
        CHECK(fs::create_directory(profile));
        CHECK(fs::copy_file(dir/"boot"/"psii.sav",profile/"psii.sav"));
        SaveStore store(profile);
        CHECK(store.image()==initial.image() && !store.used_backup());
        Host branch(dir/"save.pad");
        CHECK(branch.pad.size()==5150 && branch.pad[prefix+1]==64);
        for(unsigned i=0;i<slot;++i)
            branch.pad.insert(branch.pad.begin()+prefix+1,{2,2,2,0,0,0,0,0,0,0,0,0});
        branch.disk=&store;
        store.maps.enable(true);
        store.maps.active()->trail.push_back({{37,slot,9}});
        branch.frame_number=prefix;
        branch.target=slot;
        branch.writing=true;
        branch.expected=store.image();
        auto m=std::make_unique<Machine>(cart,store.image(),branch,&branch);
#ifdef PSII_REFERENCE_BOARD
        Original::select(*m);
#endif
        m->pipeline(&branch,WorkerConfig{.synchronous=true});
        m->restore(*checkpoint);
        branch.advance(*m,branch.pad.size());
        m->synchronize();
        CHECK(branch.published==1 && branch.writes==2048 && m->state().image==branch.expected);
        CHECK(store.image()==branch.expected && consistent(branch.expected));
        CHECK(branch.saves==1 && !store.maps.warning() && fs::exists(profile/"maps.dat"));
        exact(profile/"psii.sav",branch.expected);
        exact(profile/"psii.sav.bak",initial.image());
        if(!slot) overwrite(cart,dir,*checkpoint,prefix,store.image());
        protect(profile,initial.image(),store.image(),slot);
        std::cout<<"Saved slot "<<slot<<" SHA-256 "<<sha256(store.image())<<std::endl;
    }
}

void load_slot(const Cartridge& cart,const fs::path& dir,unsigned slot) {
    CHECK(slot<4);
    auto profile=dir/std::to_string(slot);
    SaveStore store(profile);
    CHECK(consistent(store.image()) && !store.used_backup() && store.image()[slot*1024+0x39c]);
    Host host(dir/"load.pad");
    host.disk=&store;
    store.maps.enable(true);
    CHECK(host.pad.size()==3000 && host.pad[1672]==64);
    for(unsigned i=0;i<slot;++i)
        host.pad.insert(host.pad.begin()+1672,{2,2,2,0,0,0,0,0,0,0,0,0,0,0});
    host.expected=store.image();
    host.target=slot;
    auto m=std::make_unique<Machine>(cart,host.expected,host,&host);
#ifdef PSII_REFERENCE_BOARD
    Original::select(*m);
#endif
    m->pipeline(&host,WorkerConfig{.synchronous=true});
    m->buttons(host.pad.front());
    host.advance(*m,host.pad.size());
    m->synchronize();
    CHECK(host.loaded && host.walking && !host.writes && !host.published);
    CHECK(host.loads==1);
    if(fs::exists(profile/"maps.dat")) {
        CHECK(!store.maps.warning() && store.maps.active()->trail.size()==1);
        CHECK(store.maps.active()->trail.front().at.x==slot);
    } else CHECK(store.maps.warning() && store.maps.active()->trail.empty());
    CHECK(m->state().image==host.expected);
    exact(profile/"psii.sav",host.expected);
    std::cout<<"Loaded slot "<<slot<<" SHA-256 "<<sha256(host.expected)<<std::endl;
}

// Run through the battle's first name window. At the call site select a
// record for one read only, then let the game build, transfer and render it.
// The test changes only the selector. All glyphs come from the actual ROM.
struct Window : Output,Observer,BoardObserver {
    const Cartridge& cart;
    Bytes pad;
    unsigned frame_number{},index{},reads{},stores{};
    bool active{};
    Window(const Cartridge& c, const fs::path& dir):cart(c),pad(read(dir/"battle.pad")) {}
    void sound_at(Time,const SoundAccess&) override {}
    void grant_at(Time,bool) override {}
    std::uint8_t frame(const Machine&,unsigned i) override {
        CHECK(i==frame_number && frame_number+1<pad.size());
        return pad[++frame_number];
    }
    void access(const Machine& m,const MainCycle& op) override {
        if(!active) return;
        if(m.instruction()==0x10ea2 && op.function==5 && !op.write) {
            const auto address=0x1779e + 10*index+reads%10;
            CHECK(reads<20 && op.width==1 && op.address==address && op.value==cart.byte(address));
            ++reads;
        }
        if(m.instruction()==0x10eb0 && op.write) {
            CHECK(reads==stores+1 && op.width==1 && op.address==0xff8a9c+stores);
            const auto code=cart.byte(0x1779e + 10*index+stores%10);
            CHECK(op.value==cart.byte(0x12bc8+code*2+stores/10));
            ++stores;
            active=stores<20;
        }
    }
};

void names(const Cartridge& cart,const fs::path& dir) {
    Window host(cart,dir);
    auto game=std::make_unique<Machine>(cart,blank_save(),host,&host);
    game->pipeline(&host,WorkerConfig{.synchronous=true});
    game->buttons(host.pad.front());
    while(game->main().getPC()!=0x10e5e) {
        game->step();
        CHECK(game->time()<6200*steady_frame);
    }
    auto initial=std::make_unique<Snapshot>();
    game->checkpoint(*initial);
    CHECK(initial->state.byte(0xf600)==20 && !initial->state.byte(0xcb12));
    const unsigned start=host.frame_number;
    for(auto index:{63u,64u}) {
        auto branch=std::make_unique<Snapshot>(*initial);
        branch->state.ram[0xcb13]=index;
        game->restore(*branch);
        host.frame_number=start;
        host.index=index;
        host.reads=host.stores=0;
        host.active=true;
        game->step();
        CHECK(game->main().getPC()==0x10e62 && (game->main().getD(0)&65535)==index);
        game->checkpoint(*branch);
        branch->state.ram[0xcb13]=initial->state.byte(0xcb13);
        game->restore(*branch);
        while(host.frame_number<start+12) {
            game->step();
            CHECK(game->time()<(Time(start)+14)*steady_frame);
        }
        game->synchronize();
        CHECK(host.reads==20 && host.stores==20 && !host.active);
        const auto& video=game->state().video;
        CHECK(video.display() && video.wide());
        std::ofstream file(dir/(std::to_string(index)+".raw"),std::ios::binary);
        file.write(reinterpret_cast<const char*>(video.image.data()),sizeof(video.image));
        file.close();
        CHECK(file);
        std::cout<<"Battle record "<<index<<", "<<host.reads<<" table reads, "
                 <<host.stores<<" tile writes, picture "<<host.frame_number<<std::endl;
    }
}
}
int main(int argc,char** argv) try {
    CHECK(argc==4);
    auto cart=Cartridge::load(argv[1]);
    const std::string mode=argv[3];
    if(mode=="save") save_slots(cart,argv[2]);
    else if(mode=="names") names(cart,argv[2]);
    else load_slot(cart,argv[2],std::stoul(mode));
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
