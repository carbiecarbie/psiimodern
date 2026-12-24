// SPDX-License-Identifier: GPL-3.0-or-later
// Runs a recording without a window, as `psiimodern --headless` does, on a
// phone or any other system. Compare the digests with those of Windows.
// check: raw sound. heard: the same with the speaker filter, in floating point.
// speed: as in play, no digests. Reports how long each frame takes.
#include "app/replay.h"
#include "console/machine.h"
#include "game/timing.h"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <memory>
#include <string_view>

namespace {
using namespace psii;
using Clock=std::chrono::steady_clock;
struct Session final : Output {
    Replay replay;
    Options selection;
    bool hashing{},stop{};
    unsigned frames{},limit{};
    std::vector<Stereo> pending;
    Bytes pictures,audio;
    std::vector<float> times;
    Clock::time_point last{};
    std::uint8_t frame(const Machine& m,unsigned index) override {
        if(index!=frames) throw std::logic_error("Missing or repeated frame");
        ++frames;
        if(hashing) {
            const auto hash=[](Bytes& to,const auto& block) {
                const auto* p=reinterpret_cast<const std::uint8_t*>(block.data());
                const auto d=sha256({p,block.size()*sizeof(block[0])});
                to.insert(to.end(),d.begin(),d.end());
            };
            hash(pictures,m.state().video.image);
            hash(audio,pending);
        } else {
            const auto now=Clock::now();
            times.push_back(std::chrono::duration<float,std::milli>(now-last).count());
            last=now;
        }
        pending.clear();
        selection=replay.options_at(frames);
        if(frames==limit) stop=true;
        return replay.at(frames);
    }
    Options settings(Options) override {return selection;}
    void sample(Stereo v) override {pending.push_back(v);}
    void discard() override {pending.clear();}
};
}

int main(int argc,char** argv) try {
    const std::string_view mode=argc==6 || argc==7?argv[1]:"";
    if(mode!="check" && mode!="heard" && mode!="speed") {
        std::fprintf(stderr,"console_run check|heard|speed CARTRIDGE RECORDING SAVE|- SPINS [FINAL-SAVE]\n"
                            "SPINS is how often each side looks for the other before sleeping. 0 is the usual number.\n");
        return 2;
    }
    const std::string_view number=argv[5];
    unsigned spins{};
    const auto read=std::from_chars(number.data(),number.data()+number.size(),spins);
    if(read.ec!=std::errc{} || read.ptr!=number.data()+number.size() || spins>1000000)
        throw std::runtime_error("SPINS must be from 0 to 1000000");
    const auto rom=Cartridge::load(argv[2]);
    const auto save=std::string_view(argv[4])=="-"?blank_save():Replay::initial(argv[4]);
    Session host;
    host.replay=Replay::load(argv[3],save,rom.id());
    host.selection=host.replay.options_at(0);
    host.hashing=mode!="speed";
    host.limit=host.replay.limit;
    auto machine=std::make_unique<Machine>(rom,save,host);
    WorkerConfig config{};
    config.speaker=mode!="check";
    config.spins=spins;
    machine->pipeline(nullptr,config);
    machine->options(host.selection);
    machine->buttons(host.replay.at(0));
    const auto start=host.last=Clock::now();
    while(!host.stop) {
        machine->step();
        if(machine->time()>steady_frame*(Time(host.limit)+3)) throw std::runtime_error("Missing video frame boundary");
    }
    auto final=std::make_unique<Snapshot>();
    machine->checkpoint(*final);
    const double seconds=std::chrono::duration<double>(Clock::now()-start).count();
    if(host.frames!=host.limit) throw std::runtime_error("Recording interrupted");
    if(argc==7 && std::string_view(argv[6])!="-") {
        std::ofstream out(argv[6],std::ios::binary);
        out.write(reinterpret_cast<const char*>(final->state.image.data()),std::streamsize(final->state.image.size()));
        out.close();
        if(!out) throw std::runtime_error("Cannot write the final save");
    }
    if(host.hashing) std::printf("Outputs %s %s %s\n",sha256(host.pictures).c_str(),sha256(host.audio).c_str(),sha256(final->state.image).c_str());
    std::printf("%s %u frames %.3f s %.1f frames/s, processor %.3f s\n",argv[1],host.frames,seconds,
                host.frames/seconds,double(std::clock())/CLOCKS_PER_SEC);
    if(!host.times.empty()) {
        auto& t=host.times;
        const auto over=[&](double ms) {return std::count_if(t.begin(),t.end(),[&](float v) {return v>ms;});};
        const auto a=over(16.69),b=over(8.34),c=over(4.17);
        std::sort(t.begin(),t.end());
        const auto at=[&](double q) {return t[std::size_t(q*double(t.size()-1))];};
        std::printf("ms per frame: median %.2f, 95%% %.2f, 99%% %.2f, worst %.2f\n",at(.5),at(.95),at(.99),t.back());
        std::printf("frames too slow for 1x %d, 2x %d, 4x %d\n",int(a),int(b),int(c));
    }
} catch(const std::exception& e) {std::fprintf(stderr,"%s\n",e.what());return 1;}
