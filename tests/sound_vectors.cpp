// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/processors.h"
#include <array>
#include <iostream>
#include <vector>

using namespace psii;
using Registers = std::array<unsigned,20>;
struct Access {
    unsigned index,address,write;
    bool operator==(const Access&) const = default;
};
struct Ram {
    unsigned phase{};
    std::array<std::uint8_t,65536> data{};
    std::vector<Access> strobes;
    std::uint8_t sound_read(std::uint16_t a) {
        strobes.push_back({(phase+1)/2,a,0});
        return data[a];
    }
    void sound_write(std::uint16_t a, std::uint8_t value) {
        strobes.push_back({phase/2,a,1});
        data[a]=value;
    }
};

Registers registers(const z80_t& core) {
    Registers r{};
    for (unsigned j=0; j<RFP_COUNT; ++j) r[j]=core.rf[j];
    r[13]=core.reg_i; r[14]=core.reg_r; r[15]=core.iff1; r[16]=core.iff2;
    r[17]=core.im; r[18]=core.ei_delay; r[19]=core.q;
    return r;
}

int main() {
    unsigned count=0, failed=0;
    std::cin.sync_with_stdio(false);
    while (std::cin>>std::ws && std::cin.peek()!=EOF) {
        Registers init{}, expected{};
        for (auto& part : init) std::cin>>part;
        for (auto& part : expected) std::cin>>part;
        SoundCpu cpu;
        auto start=cpu.checkpoint();
        auto& core=start.core;
        for (unsigned j=0;j<RFP_COUNT;++j) core.rf[j]=init[j];
        z80_set_pc(&core,core.rf[RFP_PC]);
        core.reg_i=init[13]; core.reg_r=init[14]; core.iff1=init[15]; core.iff2=init[16];
        core.im=init[17]; core.ei_delay=init[18]; core.q=init[19];
        cpu.restore(start);
        unsigned cycles,n;
        Ram ram;
        std::cin>>cycles>>n;
        for (;n;--n) {
            unsigned a,v;
            std::cin>>a>>v;
            ram.data.at(a)=v;
        }
        // Cross into the first edge of the next instruction so that the core
        // retires this one. No following read or write is allowed.
        for (;ram.phase<=2*cycles;++ram.phase) cpu.edge(ram,0);
        // z80_arch uses scratch storage. Only use it here, in this sequential
        // test, and take an immediate copy for the vector's architectural view.
        auto actual=registers(*z80_arch(&cpu.checkpoint().core));
        bool memory=true;
        for (std::cin>>n;n;--n) {
            unsigned a,v;
            std::cin>>a>>v;
            memory&=ram.data.at(a)==v;
        }
        std::cin>>n;
        std::vector<Access> trace(n);
        for (auto& a : trace) std::cin>>a.index>>a.address>>a.write;
        if (!std::cin) return 2;
        const auto& s=cpu.checkpoint().core;
        if (actual!=expected || !memory || trace!=ram.strobes || s.instr_count!=1) {
            if (++failed==1) {
                std::cerr<<"case "<<count<<" instr="<<s.instr_count<<" memory="<<memory;
                for (unsigned i=0;i<20;++i) if (expected[i]!=actual[i])
                    std::cerr<<" reg"<<i<<" "<<expected[i]<<"/"<<actual[i];
                if (trace!=ram.strobes) {
                    for(auto seq : {trace,ram.strobes}) {
                        std::cerr<<" |";
                        for(auto a : seq) std::cerr<<" "<<a.index<<":"<<a.address<<"/"<<a.write;
                    }
                }
            }
        }
        count++;
    }
    std::cout<<count<<" cases, "<<failed<<" differences\n";
    return count!=1000 || failed;
}
