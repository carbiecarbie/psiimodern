// SPDX-License-Identifier: GPL-3.0-or-later
#include "replay/frame.h"
#include <fstream>
#include <iostream>
using namespace verification;
namespace {
struct Victory : Output {
    Replay pad;
    unsigned index{},hit{},xp{},money{},digits{},start{},first_effect{},levelups{};
    unsigned capture_at{},pictures{};
    Time samples{};
    FrameProof proof;
    Snapshot before;
    fs::path folder;
    std::ifstream baseline;
    bool reset_between{},returned{};
    Options settings(Options) override {return pad.options_at(index);}
    void sample(Stereo) override {++samples;}
    std::uint8_t frame(const Machine& m,unsigned n) override {
        CHECK(n==index);
        ++index;
        if(!first_effect) {
            // Compare the complete original pre-latch fingerprint until
            // the first change in the amount about to be published.
            std::string line,id;
            CHECK(std::getline(baseline,line));
            std::istringstream row(line);
            for(unsigned i=0;i<=19;++i) CHECK(row>>id);
            proof.boundary=m.state();proof.registers=m.main().registers();
            proof.level=m.main().sampled_level();proof.instruction=m.instruction();
            proof.at_boundary=samples;
            CHECK(proof.fingerprint()==id);
        }
        if(capture_at && index>=capture_at && index<capture_at+36 && (index-capture_at)%4==0) {
            auto& image=m.state().video.image;
            std::ofstream raw(folder/(std::to_string(index)+".raw"),std::ios::binary);
            raw.write(reinterpret_cast<const char*>(image.data()),sizeof image);
            CHECK(raw);
            ++pictures;
        }
        if(money && m.state().byte(0xf600)==12) returned=true;
        return pad.at(index);
    }
    void observe(Machine& m) {
        const auto& core=m.main();
        if(core.sampled_level()>((core.getSR()>>8)&7)) return;
        auto pc=core.getPC();
        if(pc==0x11800) ++hit;
        if(pc==0xf39a) ++levelups;
        if(pc==0xf270 && !xp) {
            CHECK(m.continuation().victory==pad.options_at(0));
            m.checkpoint(before);
            const auto& s=before.state;
            unsigned living=0;
            for(unsigned i=0;i<=s.word(0xc600);++i)
                living+=s.word(0xc002+64*s.word(0xc608+2*i))!=0;
            CHECK(hit && living && s.word(0xcc94)==30);
            xp=(s.longword(0xcb30)/living+1)*pad.options_at(0).experience;
            CHECK(xp && xp<1000000);
        }
        if(pc==0xf2cc) first_effect=index;
        if(pc==0xf306 || pc==0xf324 || pc==0x1122e || pc==0x111f6 || pc==0xf308) {
            auto now=std::make_unique<Snapshot>();
            m.checkpoint(*now);
            auto& s=now->state;
            const auto& old=before.state;
            if(pc==0xf306) {
                CHECK(first_effect && s.longword(0xde6a)==xp);
                for(unsigned i=0;i<=old.word(0xc600);++i) {
                    unsigned member=0xc000+64*old.word(0xc608+2*i);
                    auto award=old.word(member+2)?xp:0;
                    CHECK(s.longword(member+12)==std::min(9999999u,old.longword(member+12)+award));
                }
            }
            if(pc==0xf308) {
                CHECK(digits==1 && now->progress.selected==Options{} && now->progress.victory);
                CHECK(*now->progress.victory==pad.options_at(0));
                reset_between=true;
                money=old.longword(0xcb34)*pad.options_at(0).meseta;
            }
            if(pc==0xf324) {
                CHECK(money && s.longword(0xde6a)==money);
                CHECK(s.longword(0xc620)==old.longword(0xc620)+money);
            }
            if(pc==0x111f6 && first_effect && digits<2) start=core.getA(2);
            if(pc==0x1122e && start) {
                auto expected=std::to_string(digits?money:xp);
                CHECK(core.getA(2)-start==expected.size());
                for(unsigned i=0;i<expected.size();++i) CHECK(s.byte(start+i)==expected[i]-'0'+1);
                std::cout<<"Displayed award "<<expected<<" formatted at frame "<<index<<std::endl;
                ++digits;start=0;capture_at=index+1;
            }
        }
    }
};
}
int main(int argc,char** argv) try {
    CHECK(argc==6);
    auto cart=Cartridge::load(argv[1]);
    auto save=Replay::initial(argv[2]);
    auto run=std::make_unique<Victory>();
    run->pad=Replay::load(argv[3],save,cart.id());
    run->folder=argv[4];
    run->baseline.open(argv[5]);
    CHECK(fs::create_directory(run->folder));
    auto m=std::make_unique<Machine>(cart,save,*run);
    CHECK(m->state().sound.native);
    m->pipeline(nullptr,WorkerConfig{.synchronous=true});m->buttons(run->pad.at(0));m->options(run->pad.options_at(0));
    while(run->index<run->pad.limit) {
        run->observe(*m);
        m->step();
        CHECK(m->time()<(Time(run->pad.limit)+3)*steady_frame);
    }
    CHECK(run->hit==1 && run->returned && run->reset_between && run->digits==2 && run->pictures>=10);
    // One victory and no escape or defeat: the money owner pays and
    // returns once, at the end of the shared cleanup.
    CHECK(m->executions().exits[unsigned(Routine::Money)]==1 && !m->continuation().victory);
    std::cout<<"Matched prefix "<<run->first_effect<<" frames. Returned to field after "
             <<run->levelups<<" level increases.\n";
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
