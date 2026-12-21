// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/sound.h"
#include "check.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string_view>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include "signals/follow.h"

using namespace psii;
namespace {
struct Trial {
    Timeline time;
    Fm fm;
    Psg psg;
    Mixer mixer;
    std::FILE* live{};
    const char* follow{};
    Time steps{},output{},reads{},writes{},ticks{};
    std::array<Stereo,65536> buffer;
    std::size_t index{},count{},partial{};
    Time pairs{};
    std::array<char,65536> in_io_buf,live_io_buf;

    ~Trial() { if(live) std::fclose(live); }

    [[noreturn]] void pipe_error(const char* problem,const char* event) const {
        std::cerr<<problem<<" for "<<event<<" at pair "<<pairs<<", half tick "<<time.now
                 <<", mix index "<<output<<'\n';
        throw std::runtime_error("Invalid reference audio stream");
    }
    void check(const char* event,Stereo value) {
        if(index==count) {
            if(partial) pipe_error("Partial reference pair",event);
            if(std::ferror(stdin)) pipe_error("Reference read error",event);
            const auto bytes=std::fread(buffer.data(),1,sizeof buffer,stdin);
            count=bytes/sizeof(Stereo);
            partial=bytes%sizeof(Stereo);
            index=0;
            if(!count) {
                if(partial) pipe_error("Partial reference pair",event);
                if(std::ferror(stdin)) pipe_error("Reference read error",event);
                pipe_error("Missing reference pair",event);
            }
        }
        const auto ref=buffer[index++];
        if(ref!=value) {
            std::cerr<<event<<" at half tick "<<time.now<<", FM step "<<steps
                     <<", mix index "<<output<<", after "<<writes<<" writes and "<<reads
                     <<" reads. Expected ("<<ref.left<<','<<ref.right<<"), got ("
                     <<value.left<<','<<value.right<<"), pair "<<pairs<<'\n';
            throw std::runtime_error("Sound mismatch");
        }
        ++pairs;
    }
    Stereo next_live() {
        Stereo next;
        if(!read_record(live,&next,sizeof next,follow))
            throw std::runtime_error("Incomplete live stereo sample "+std::to_string(output)+
                                     " at half tick "+std::to_string(time.now));
        return next;
    }
    void mix() {
        mixer.advance(time.now,[&](Stereo sample) {
            check("Stereo sample",sample);
            if(live) {
                const Stereo value=next_live();
                if(value!=sample) {
                    std::cerr<<"Live stereo mismatch at sample "<<output<<'\n';
                    throw std::runtime_error("Live mix mismatch");
                }
            }
            ++output;
        });
    }
    void advance_audio(Time at) {
        if(at<time.now || at==never) throw std::logic_error("Bad clock deadline");
        auto ft=time.fm, pt=time.psg;
        for(;;) {
            while(ft<=pt && ft<=at) {
                time.now=ft;
                mix();
                mixer.fm=fm.tick();
                ++steps;
                auto s=mixer.fm;
                if(fm.busy()) s.right+=1024;
                check("Native FM / busy",s);
                ft=later(ft,fm_step);
            }
            if(pt>at) break;
            time.now=pt;
            mix();
            mixer.psg=psg.tick();
            check("Native PSG",{mixer.psg,-3});
            ++ticks;
            pt=later(pt,psg_step);
        }
        time.fm=ft;
        time.psg=pt;
        time.now=at;
    }

    void run(const char* path) {
        static_assert(sizeof(Stereo)==4);
        std::FILE* in=std::fopen(path,"rb");
        CHECK(in!=nullptr);
        std::setvbuf(in,in_io_buf.data(),_IOFBF,in_io_buf.size());
        std::uint8_t rec[10];
        Time consumed=0;
        while (read_record(in,rec,sizeof rec,follow)) {
            consumed+=sizeof rec;
            Time at;
            std::memcpy(&at,rec,sizeof at);
            const int cmd=rec[8],value=rec[9];
            advance_audio(at);
            mix();
            switch (cmd) {
            case 0: case 1: case 2: case 3:
                fm.write(cmd,value);
                ++writes;
                break;
            case 4: psg.write(value); break;
            case 5: check("Status",{fm.read(value),-5}); ++reads; break;
            case 6:
                if(!exact_end(in,follow,consumed))
                    throw std::runtime_error("Invalid command length after "+std::to_string(consumed)+" bytes");
                CHECK(std::fclose(in)==0);
                if(index!=count || partial || std::fgetc(stdin)!=EOF)
                    pipe_error("Extra reference data","end");
                if(std::ferror(stdin)) pipe_error("Reference read error","end");
                if(live && !exact_end(live,follow,output*sizeof(Stereo)))
                    throw std::runtime_error("Invalid PCM length after sample "+std::to_string(output));
                CHECK(steps && ticks && output && writes && reads);
                std::cout<<steps<<" FM steps, "<<ticks<<" PSG steps, "<<writes<<" FM writes, "
                         <<reads<<" reads and "<<output<<" stereo samples match\n";
                return;
            case 7: case 8: fm.reset(cmd==7); break;
            default: std::fclose(in); throw std::runtime_error("Unknown operation");
            }
        }
        std::fclose(in);
        throw std::runtime_error("Missing command end after "+std::to_string(consumed)+" bytes");
    }
};
}

int main(int argc,char** argv) try {
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
#endif
    const char* follow=nullptr;
    if(argc>=4 && std::string_view(argv[argc-2])=="--follow") {
        follow=argv[argc-1];
        argc-=2;
    }
    CHECK(argc==2 || argc==3);
    Trial test;
    test.follow=follow;
    if(argc==3) {
        test.live=std::fopen(argv[2],"rb");
        CHECK(test.live!=nullptr);
        std::setvbuf(test.live,test.live_io_buf.data(),_IOFBF,test.live_io_buf.size());
    }
    test.run(argv[1]);
    return 0;
} catch (const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
