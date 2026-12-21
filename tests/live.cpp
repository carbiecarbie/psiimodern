// SPDX-License-Identifier: GPL-3.0-or-later
// Local D controls only. Send generated evidence to an isolated private
// directory. The timed audio inputs contain cartridge-derived material.
#include "console/machine.h"
#include "app/replay.h"
#include "check.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <numeric>

using namespace psii;
namespace {
struct Live : Observer, Output, BoardObserver {
    Replay pad;
    const Machine* machine_ptr{};
    unsigned limit{},frames{},entries{},returns{},palette{},sprites{},fills{},stalls{},adjustments{};
    Time previous{},first_end{},last_access{},last_entry{},shortest=never,longest{},delta{};
    unsigned saved_pc{},saved_status{},stack{},version{},last_opcode{};
    std::array<std::uint8_t,8192> ram{};
    std::array<bool,8192> written{};
    unsigned uploaded{},verified{},commands{},tail_reads{},cold_commands{},early_reads{};
    Time crossing{};
    unsigned seed_words{},pad_reads{},ports{},held_moves{},overlap{};
    unsigned first_busy{};
    bool crossed_release{},cold_ready{},drum_address{};
    unsigned request{},release{},grant_count{},polls{},retries{},branches{},max_group{},group{};
    unsigned fm_writes[2]{},busy[2]{},status[2]{};
    bool entered{},retry{},released{},first_hit{},returned{},done{};
    unsigned previous_pc{},first_mode{},switches{},bus_words{};
    Time last_dma{},last_command{},last_grant{},duration{},samples{};
    std::array<char,65536> audio_buf,pcm_buf;
    std::ofstream audio,pcm;
    std::vector<Time> rebases;
    explicit Live(const std::filesystem::path& root,Replay replay) : pad(std::move(replay)) {
        limit=pad.limit;
        CHECK(std::filesystem::create_directory(root));
        audio.rdbuf()->pubsetbuf(audio_buf.data(),audio_buf.size());
        pcm.rdbuf()->pubsetbuf(pcm_buf.data(),pcm_buf.size());
        audio.open(root/"chip.inputs",std::ios::binary);
        pcm.open(root/"mix.pcm",std::ios::binary);
        CHECK(audio && pcm);
    }
    void input(Time t,unsigned op,unsigned value) {
        if(done) return;
        CHECK(t>=last_access);
        last_access=t;
        audio.write(reinterpret_cast<const char*>(&t),8);
        audio.put(static_cast<char>(op));audio.put(static_cast<char>(value));
    }
    void sample(Stereo s) override {
        if(done) return;
        ++samples;
        pcm.write(reinterpret_cast<const char*>(&s),sizeof s);
    }
    void sample_at(Time,Stereo s) override { sample(s); }
    void grant_at(Time t,bool active) override {
        if(active) {
            CHECK(machine_ptr->live_sound().pins.request && request && t>=last_command);
            ++grant_count;
            last_grant=t;
            group=0;
        } else max_group=std::max(max_group,group);
    }
    void sound_at(Time,const SoundAccess&) override {}
    void sound_at_detail(Time t,const SoundAccess& op,std::uint16_t,bool fm_busy) override {
        handle_sound(t,op,machine_ptr->live_sound().pins.request,machine_ptr->live_sound().pins.grant,
                     fm_busy,machine_ptr->instruction());
    }
    std::uint8_t frame(const Machine& m,unsigned index) override {
        CHECK(frames==index);
        const auto& v=m.state().video;
        CHECK(v.row==v.lines() && v.slot==(v.wide()?165:248));
        const Time at=m.time();
        CHECK(samples==at*Mixer::rate/Mixer::frequency);
        // Original observation numbers are zero-based. Request and
        // release reach the board at the end of the upper-byte strobe.
        if(limit==9950 && index==5876) {
            CHECK(m.state().sound.pins.request && m.state().sound.pins.grant);
            CHECK(at==last_command+4966 && m.instruction()==0xbaa7c);
            crossing=at;
        }
        if(index<77) CHECK(at==(index+1)*steady_frame-5640);
        if(index==77) {
            CHECK(v.wide() && first_mode);
            first_end=at;
            const auto blast=(index+1)*steady_frame+212200;
            std::cout<<"H40 boundary delta from BlastEm "<<static_cast<std::int64_t>(at-blast)
                     <<" half ticks, first mode write on frame "<<first_mode<<std::endl;
        }
        if(index>77) {
            CHECK(at==previous+steady_frame && at==first_end+(index-77)*steady_frame);
            for(auto epoch:rebases)
                if(previous<=epoch && epoch<at) ++adjustments;
        }
        if(index%2000==1999) std::cout<<"checked "<<index+1<<" frames"<<std::endl;
        previous=at;
        if(++frames==limit) {
            pcm.close();
            input(at,6,0);
            done=true;
            audio.close();
            CHECK(audio && pcm);
        } else if(frames==1 || (frames&15)==0) {
            pcm.flush();
            audio.flush();
        }
        return pad.at(frames);
    }
    void grant(const Machine& m,bool active) override {
        if(active) {
            CHECK(m.live_sound().pins.request && request && m.time()>=last_command);
            ++grant_count;
            last_grant=m.time();
            group=0;
        } else max_group=std::max(max_group,group);
    }
    void sound(const Machine& m,const SoundAccess& op) override {
        handle_sound(m.time(),op,m.live_sound().pins.request,m.live_sound().pins.grant,
                     m.live_sound().fm.busy(),m.instruction());
    }
    void handle_sound(Time at,const SoundAccess& op,bool req,bool gnt,bool fm_busy,unsigned instr) {
        if(done) return;
        const auto addr=op.address;
        if(op.main) CHECK(gnt && last_grant<=at);
        if(addr<0x4000) {
            const auto off=addr&8191;
            if(op.write) {
                ram[off]=op.value;written[off]=true;
                if(op.main && request==1) {
                    CHECK(off==uploaded && uploaded<6830);
                    ++uploaded;
                }
                if(off==8191 && op.main) ++commands;
            } else {
                CHECK(op.value==ram[off]);
                if(op.main && request==1) {
                    CHECK(written[off] && off==verified && verified<6830);
                    ++verified;
                }
                if(!op.main && off>=6830) {
                    ++tail_reads;
                    if(!written[off]) {
                        CHECK(op.value==0);
                        if(off==8191) ++cold_commands; else ++early_reads;
                    }
                }
                if(op.main && off==0x1ffd && (op.value&128)) {
                    CHECK(!retry);
                    retry=true;released=false;
                    ++retries;
                }
            }
            return;
        }
        CHECK(addr>=0x4000 && addr<=0x4003);
        const unsigned who=op.main;
        if(op.write) {
            if(!op.main && addr==0x4000) drum_address=op.value==0x2a;
            if(!op.main && addr==0x4001 && drum_address && req) ++overlap;
            if(op.main) {
                ports|=1u<<(addr&3);
                if(instr>=0xba98c && instr<0xba9ec) ++held_moves;
            }
            ++fm_writes[who];
            if(op.main) ++group;
            input(at,addr&3,op.value);
        } else {
            CHECK(addr==0x4000 && (op.value>>7)==fm_busy);
            ++status[who];
            busy[who]+=op.value>>7;
            input(at,5,addr&3);
        }
    }
    void access(const Machine& m,const MainCycle& op) override {
        if(done) return;
        const auto a=op.address;
        if(!op.write && m.instruction()==0xbaa36 && a==0xa04000 && !cold_ready) {
            if(op.value&128) ++first_busy;
            else {CHECK(first_busy==6);cold_ready=true;}
        }
        if(crossing && !crossed_release && a==0xa11100 && op.write) {
            const_cast<Machine&>(m).synchronize();
            CHECK(!(op.value&256) && m.instruction()==0xbaa88);
            CHECK(m.state().clock.input==crossing+1194);
            crossed_release=true;
        }
        if(crossing && seed_words<4 && op.write && m.instruction()==0x6bb8) {
            constexpr unsigned times[]{1390701,1390799,1469269,1469325};
            CHECK(crossed_release && a==0xfff636+2*(seed_words%2) && op.width==2);
            CHECK(m.time()==crossing+times[seed_words++]);
        }
        if(crossing && pad_reads<2 && !op.write && a==0xa10003) {
            CHECK(seed_words==4 && m.time()==crossing+(pad_reads?1802371:1801727));
            ++pad_reads;
        }
        if(!op.write && a==0xa10001) {
            CHECK(op.value==160);
            ++version;
        }
        if(op.write && a==0xa11200) {
            CHECK(op.width==2);
            const_cast<Machine&>(m).synchronize();
            input(m.state().clock.input,7+((op.value>>8)&1),0);
        }
        if(op.write && a>=0xc00010 && a<0xc00018) input(m.time(),4,op.value&255);
        if(op.write && a==0xc00004 && (op.value>>8)==0x8c && (op.value&1)) {
            if(!switches++) first_mode=frames;
        }
        if(a==0xa11100) {
            if(op.write) {
                if(op.value&256) {
                    const_cast<Machine&>(m).synchronize();
                    CHECK(request==release);
                    ++request;
                    last_command=m.state().clock.input;
                } else {
                    ++release;
                    if(retry) released=true;
                    CHECK(release==request);
                }
            } else {
                CHECK(bool(op.value&1)!=m.live_sound().pins.grant);
                ++polls;
            }
        }
    }
    void dispatch(const Machine& m,unsigned pc) override {
        if(done) return;
        if(last_opcode==0x4e73 && entered) {
            CHECK(pc==saved_pc && m.main().getSR()==saved_status && m.main().getISP()==stack+6);
            ++returns;
            auto elapsed=m.time()-last_entry;
            shortest=std::min(shortest,elapsed);
            longest=std::max(longest,elapsed);
            entered=false;
        }
        if(pc==0x5a90) {
            CHECK(!entered);
            ++entries;entered=true;
            stack=m.main().getISP();
            const_cast<Machine&>(m).synchronize();
            saved_pc=m.state().longword(stack+2);
            saved_status=m.state().word(stack);
            last_entry=m.time();
        }
        if(pc==0xbaa92 && retry && released) {
            ++branches;
            retry=false;
        }
        if(pc==0xf428) first_hit=true;
        if(first_hit && !returned) {
            const_cast<Machine&>(m).synchronize();
            if(m.state().byte(0xf600)==12 && !m.state().word(0xc640)) returned=true;
        }
        previous_pc=pc;
        last_opcode=m.main().getIRD();
    }
    void video(const Machine& m,VideoEvent e) override {
        if(e.kind==VideoEvent::Fill) ++fills;
        if(e.kind==VideoEvent::BusRequest) {
            last_dma=m.time();bus_words=0;
            const auto& v=m.live_video();
            if(m.instruction()==0x5c3c) {
                CHECK(v.source()==0xfffb00 && v.address==0 && v.length()==64);
                ++palette;
            }
            if(m.instruction()==0x5c64) {
                CHECK(v.source()==0xfff800 && v.address==0xb800 && v.length()==320);
                ++sprites;
            }
        }
        if(e.kind==VideoEvent::Source) {
            CHECK(m.live_video().granted);
            ++bus_words;
        }
        if(e.kind==VideoEvent::BusFree) {
            CHECK(bus_words && m.time()>last_dma);
            ++stalls;
            duration+=m.time()-last_dma;
        }
    }
    void finish() const {
        std::cout<<"frames "<<frames<<", entries/returns "<<entries<<'/'<<returns
                 <<", handler range in half ticks "<<shortest<<".."<<longest
                 <<", palette and sprite triggers "<<palette<<'/'<<sprites
                 <<", fills "<<fills<<", DMA holds "<<stalls<<" for "<<duration<<" half ticks\n"
                 <<"requests/releases/grants "<<request<<'/'<<release<<'/'<<grant_count
                 <<", polls "<<polls<<", longest write group "<<max_group
                 <<", retries "<<retries<<'/'<<branches<<", upload/readback "<<uploaded<<'/'<<verified
                 <<", commands "<<commands<<", cold command reads "<<cold_commands
                 <<", other unwritten reads "<<early_reads<<", all tail reads "<<tail_reads<<'\n'
                 <<"FM writes Z80/main "<<fm_writes[0]<<'/'<<fm_writes[1]
                 <<", busy/reads "<<busy[0]<<'/'<<status[0]<<", "<<busy[1]<<'/'<<status[1]
                 <<", reference counter crossings "<<adjustments<<", combat and return "
                 <<first_hit<<'/'<<returned<<std::endl;
        CHECK(cold_ready && first_busy==6 && ports==15 && held_moves);
        if(limit==9950) {
            CHECK(crossing && crossed_release && seed_words==4 && pad_reads==2 && overlap);
            std::cout<<"Battle frame 5876 request -4966/+1194, two draws, two pad reads\n";
        }
        std::cout<<"First busy loop "<<first_busy<<", instrument writes "<<held_moves
                 <<", DAC writes during a pending request "<<overlap<<std::endl;
        CHECK(version && entries && returns && entries==returns+unsigned(entered));
        CHECK(palette && sprites && stalls && fills && longest>shortest);
        CHECK(request==release && grant_count>=request && polls && max_group>=4);
        CHECK(retries && retries==branches && commands && cold_commands && !early_reads);
        CHECK(uploaded==6830 && verified==6830);
        for(unsigned n=0;n<2;n++) CHECK(fm_writes[n] && busy[n] && busy[n]<status[n]);
        CHECK(adjustments==rebases.size());
        if(limit==9950) CHECK(first_hit && returned);
    }
};
}
int main(int argc,char**argv) try {
    CHECK(argc==4);
    auto cart=Cartridge::load(argv[1]);
    auto input=Replay::load(argv[2],blank_save(),cart.id());
    CHECK(input.original());
    Live run(argv[3],std::move(input));
    Time time;
    while(std::cin>>time) run.rebases.push_back(time*2);
    if(run.limit==18000) CHECK(run.rebases.size()==3);
    auto machine=std::make_unique<Machine>(cart,blank_save(),run,&run);
    run.machine_ptr=machine.get();
    machine->pipeline(&run,WorkerConfig{.synchronous=true});
    machine->buttons(run.pad.at(0));
    while(!run.done) machine->step();
    run.finish();
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
