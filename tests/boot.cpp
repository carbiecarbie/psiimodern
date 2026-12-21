// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/machine.h"
#include "check.h"
#include <chrono>
#include <iostream>
#include <memory>
#include <fstream>
#include <map>

using namespace psii;
namespace {
struct Run final : Output,Observer {
    using Clock=std::chrono::steady_clock;
    Clock::time_point start;
    std::vector<std::uint8_t> pads;
    unsigned limit{},frames{},writes{},reads{},grants{},fm_writes{},interrupts{},entries{},saves{};
    unsigned first_access{},first_picture{},last_pc{},exceptions{};
    unsigned sample_count{},audible{};
    void dispatch(const Machine&,unsigned pc) override {
        last_pc=pc;
        if(pc==0x5a90) ++entries;
    }
    void access(const Machine&,const MainCycle& op) override {
        if(!first_access && op.address==0xa10001) first_access=op.value;
    }
    void sound(const Machine&,const SoundAccess& op) override {
        if(op.address<8192 && op.main) {
            if(op.write) ++writes; else ++reads;
        }
        if(op.address>=0x4000 && op.write) ++fm_writes;
    }
    void grant(const Machine&,bool state) override {grants+=state;}
    void interrupt(const Machine&,unsigned,bool ack) override {interrupts+=ack;}
    void exception(const Machine& m,unsigned vector) override {
        if(vector!=30 && exceptions++<3) std::cout<<"exception "<<vector<<" frame "<<frames<<" at "<<std::hex<<m.instruction()<<std::dec<<'\n';
    }
    void sample(Stereo v) override {
        ++sample_count;
        audible+=v.left || v.right;
    }
    void save(const Image& image) override {
        CHECK(consistent(image));++saves;
    }
    std::uint8_t frame(const Machine& m,unsigned index) override {
        ++frames;
        CHECK(index+1==frames);
        auto& v=m.state().video;
        if(!first_picture && std::any_of(v.image.begin(),v.image.end(),[](auto c){return c!=0;}))
            first_picture=frames;
        if(frames==1 || frames==78 || frames==limit || !(frames%1000)) {
            auto elapsed=std::chrono::duration<double>(Clock::now()-start).count();
            std::cout<<"frame "<<frames<<" t "<<m.time()<<" pc "<<std::hex<<m.instruction()<<std::dec
                     <<" width "<<v.columns()<<" active "<<v.display()
                     <<" IRQ "<<interrupts<<"/"<<entries<<" grant "<<grants<<" RAM "<<writes<<"/"<<reads
                     <<" FM "<<fm_writes<<" saves "<<saves<<" picture "<<first_picture
                     <<" audio "<<audible<<"/"<<sample_count<<" in "<<elapsed<<"s"<<std::endl;
        }
        return frames<pads.size()?pads[frames]:0;
    }
};
}
int main(int argc,char** argv) try {
    CHECK(argc>=3);
    auto cart=Cartridge::load(argv[1]);
    auto run=std::make_unique<Run>();
    run->limit=std::stoul(argv[2]);
    if(argc>=4) {
        std::ifstream file(argv[3],std::ios::binary);
        CHECK(file);
        run->pads.assign(std::istreambuf_iterator<char>(file),{});
    }
    auto machine=std::make_unique<Machine>(cart,blank_save(),*run,run.get());
    run->start=Run::Clock::now();
    while(run->frames<run->limit) {
        machine->step();
        if(machine->time()>steady_frame*(run->limit+3)) throw std::runtime_error("Frame limit exceeded");
    }
    CHECK(run->first_access==0xa0);
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
