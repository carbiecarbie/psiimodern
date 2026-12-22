// SPDX-License-Identifier: GPL-3.0-or-later
#include "family.h"

int main(int argc,char** argv) try {
    using namespace verification;
    CHECK(argc>=4);
    const Run run(argc,argv);
    const auto cart=Cartridge::load(argv[1]);
    if(run.family) Family(cart,argv[2],argv[3],run).verify();
    else verify(cart,argv[2],argv[3],run);
    return 0;
} catch(const std::exception& error) {
    std::cerr<<"Verification stopped: "<<error.what()<<'\n';
    return 1;
}
