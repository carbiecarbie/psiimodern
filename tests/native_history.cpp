// SPDX-License-Identifier: GPL-3.0-or-later
// Only the test's historical fingerprint uses the reference pin numbering.
extern "C" {
#include <z80.h>
}
#include "replay/frame.h"
#include <fstream>
#include <iostream>

namespace {
using namespace verification;
struct History final : Output {
    const Replay& pad;
    SaveStore& disk;
    std::ifstream ledger;
    unsigned frames{};
    Time samples{},retirement{};
    History(const Replay& pad,SaveStore& disk,const fs::path& file)
        :pad(pad),disk(disk),ledger(file,std::ios::binary) {CHECK(ledger.good());}
    void sample(Stereo) override {++samples;}
    void save(const Image& image) override {disk.store(image);}
    Byte frame(const Machine& m,unsigned index) override {
        CHECK(index==frames && index<pad.limit);
        const auto& s=m.state();
        const Byte next=index+1<pad.limit ? pad.at(index+1) : 0;
        CHECK(s.ports.buttons==pad.at(index));
        std::string line;
        CHECK(std::getline(ledger,line));
        std::istringstream row(line);
        unsigned n;
        Time at,count;
        CHECK(row>>n>>at>>retirement>>count);
        CHECK(n==index+1 && at==m.time() && count==samples);
        std::string field;
        for(unsigned i=4;i<19;++i) {
            CHECK(row>>field);
            if(i==13) CHECK(field==std::to_string(s.ports.buttons));
            if(i==14) CHECK(field==std::to_string(next));
        }
        std::string digest,post,cpu,events;
        CHECK((row>>digest>>post>>cpu>>events) && !(row>>field));
        FrameProof p;
        p.boundary=s;
        p.registers=m.main().boundary();
        p.level=m.main().sampled_level();
        p.instruction=m.instruction();
        p.at_boundary=samples;
        if(p.fingerprint()!=digest)
            throw std::runtime_error("Native frame mismatch at "+std::to_string(n));
        ++frames;
        return next;
    }
};
}

int main(int argc,char** argv) try {
    using namespace verification;
    CHECK(argc==5 || argc==6);
    const auto cart=Cartridge::load(argv[1]);
    const fs::path directory=argv[4];
    CHECK(fs::create_directory(directory));
    if(argc==6) CHECK(fs::copy_file(argv[5],directory/"psii.sav"));
    SaveStore disk(directory);
    CHECK(!disk.used_backup());
    auto pad=Replay::load(argv[2],disk.image(),cart.id());
    CHECK(pad.original() && pad.limit);
    History out(pad,disk,argv[3]);
    auto machine=std::make_unique<Machine>(cart,disk.image(),out);
    machine->pipeline();
    machine->buttons(pad.at(0));
    for(unsigned f=1;f<=pad.limit;++f) {
        while(out.frames<f) {
            machine->step();
            CHECK(machine->time()<(Time(f)+2)*steady_frame);
        }
        CHECK(machine->time()==out.retirement);
    }
    CHECK(out.ledger.peek()==EOF && !out.ledger.bad());
    auto final=std::make_unique<Snapshot>();
    machine->checkpoint(*final);
    final->state.check_save_at_exit();
    CHECK(final->state.image==disk.image());
    std::cout<<"Native history matched "<<out.frames<<" frames, save "<<sha256(disk.image())<<'\n';
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
