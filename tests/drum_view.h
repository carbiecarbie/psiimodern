// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/sound_bus.h"
#include <sstream>

namespace drum_test {
using namespace psii;
// Architecture and live pins have a fixed historical order. The raw
// reference state (including its decoded control word and scratch space)
// is serialized separately from the independent reference run.
struct View {
    std::uint16_t rf[RFP_COUNT]{};
    std::uint8_t reg_i{},reg_r{},ir{},im{},phi{},t_state{},m_cycle{};
    bool iff1{},iff2{},halted{};
    std::uint64_t cycle{};
};
inline View registers(const Drums& d) {
    View v;
    v.rf[RFP_PC]=d.pc; v.rf[RFP_SP]=d.sp;
    v.rf[RFP_AF]=(d.a<<8)|d.flags; v.rf[RFP_AF2]=d.alternate;
    v.rf[RFP_BC]=(d.delay<<8)|d.port; v.rf[RFP_DE]=d.source;
    v.rf[RFP_HL]=d.remaining; v.rf[RFP_WZ]=d.pointer;
    v.reg_r=d.refresh; v.ir=d.instruction; v.phi=d.falling;
    v.t_state=d.tick; v.m_cycle=d.part; v.cycle=d.elapsed;
    return v;
}
inline std::uint64_t pins(const Drums& d) {
    const auto& l=d.lines;
    const auto bus=std::uint64_t(l.address)|(std::uint64_t(l.data)<<16);
    return bus|(l.read?Z80_RD:0)|(l.write?Z80_WR:0)|(l.memory?Z80_MREQ:0)
        |(l.fetch?Z80_M1:0)|(l.grant?Z80_BUSACK:0)|(l.refresh?Z80_RFSH:0)|(l.driving?Z80_DOE:0)
        |(d.requestLine?Z80_BUSREQ:0)|(d.resetLine?Z80_RES:0);
}
struct Position {
    unsigned frame{};
    Time event{},time{};
    [[noreturn]] void fail(const char* field,std::uint64_t old,std::uint64_t now) const {
        std::ostringstream out;
        out<<"frame "<<frame<<" event "<<event<<" half tick "<<time<<" field "<<field
           <<" expected "<<std::hex<<old<<" got "<<now;
        throw std::runtime_error(out.str());
    }
};

#ifdef PSII_REFERENCE_BOARD
// Only this test adapter knows the reference library's layout. Compare the
// actual half edge, including visible values before delayed writes land.
inline void inspect(const SoundState& state,const Drums& d,Position pos) {
    const auto& z=state.core;
#define SAME(name,left,right) do { if((left)!=(right)) pos.fail(name,left,right); } while(false)
    SAME("PC",z.rf[RFP_PC],d.pc);
    SAME("SP",z.rf[RFP_SP],d.sp);
    SAME("AF",z.rf[RFP_AF],(d.a<<8)|d.flags);
    SAME("AF2",z.rf[RFP_AF2],d.alternate);
    SAME("BC",z.rf[RFP_BC],(d.delay<<8)|d.port);
    SAME("DE",z.rf[RFP_DE],d.source);
    SAME("HL",z.rf[RFP_HL],d.remaining);
    SAME("WZ",z.rf[RFP_WZ],d.pointer);
    for(int i:{RFP_BC2,RFP_DE2,RFP_HL2,RFP_IX,RFP_IY}) SAME("unused pair",z.rf[i],0);
    SAME("I",z.reg_i,0);
    SAME("R",z.reg_r,d.refresh);
    SAME("IR",z.ir,d.instruction);
    SAME("interrupt",z.iff1 || z.iff2 || z.nmi_pending || z.im || z.halted,false);
    SAME("interrupt latch",z.nmi_resp || z.nmi_sampled || z.int_sampled || z.ei_delay ||
         z.suppress_decode || z.im0_ins,false);
    SAME("wait",z.wait_sampled || z.stalled || z.in_tw,false);
    SAME("elapsed",z.cycle,d.elapsed);
    SAME("retired",z.instr_count,d.completed);
    SAME("half",z.phi,d.falling);
    SAME("T",z.t_state,d.tick);
    SAME("M",z.m_cycle,d.part);
    SAME("length",z.m_len,d.length);
    SAME("address",z.m_addr,d.address);
    if(z.bus_op==BUSOP_M1 && !z.rst_idle)
        SAME("instruction",z.m_addr-(z.prefix==PFX_CB),d.site);
    SAME("write data",z.m_wdata,d.out);
    SAME("cycle",z.bus_op,d.cycle==Drums::Cycle::Delay ? BUSOP_INTERNAL : int(d.cycle)+1);
    SAME("prefix",z.prefix,d.second ? PFX_CB : PFX_NONE);
    SAME("data latch",z.tmp8,d.sampled);
    SAME("low byte",z.tmpl,d.low);
    SAME("pending flags",z.q,d.q);
    SAME("pending write",z.wbp,d.pending==Drums::Result::None ? 0 : d.pending==Drums::Result::Swap ? 8 : 1);
    if(z.wbp) {
        // The referee's architectural view uses shared scratch space.
        // Only the sequential comparison thread may read it, after the
        // raw state check. No value from this view goes into a machine.
        auto next=registers(d);
        using Result=Drums::Result;
        switch(d.pending) {
        case Result::Swap: std::swap(next.rf[RFP_AF],next.rf[RFP_AF2]);break;
        case Result::Amplitude: next.rf[RFP_AF]=(d.result<<8)|d.flags;break;
        case Result::Rate: next.rf[RFP_BC]=(d.result<<8)|d.port;break;
        case Result::Port: next.rf[RFP_BC]=(d.delay<<8)|d.result;break;
        case Result::Flags: next.rf[RFP_AF]=(d.a<<8)|d.nextFlags;break;
        case Result::Logic:case Result::Shift: next.rf[RFP_AF]=(d.result<<8)|d.nextFlags;break;
        case Result::None: break;
        }
        auto projected=z80_arch(&z);
        SAME("next AF",projected->rf[RFP_AF],next.rf[RFP_AF]);
        SAME("next AF2",projected->rf[RFP_AF2],next.rf[RFP_AF2]);
        SAME("next BC",projected->rf[RFP_BC],next.rf[RFP_BC]);
    }
    SAME("pending pointer",z.wzp_m,(d.lowAt?255:0)|(d.highAt?65280:0));
    if(z.wzp_m) {
        SAME("pointer data",z.wzp_v,d.pendingPointer);
        SAME("low phase",z.wzp_kz,d.lowAt);
        SAME("high phase",z.wzp_kw,d.highAt);
    }
    SAME("reset",z.res_s,d.resetSample);
    SAME("reset due",z.res2,d.resetDue);
    SAME("short reset",z.sres,d.shortPulse);
    // The reference clears the restart latch when it samples the byte
    // at T3. The C++ flag also remembers to retire that discarded fetch.
    SAME("restart fetch",z.srst_m1,d.restart && d.tick<3);
    SAME("idle",z.rst_idle,d.idle);
    SAME("hold",z.rd_hold,d.holdRead);
    SAME("request",z.busreq_s,d.requested);
    SAME("ownership",z.bus_granted,d.granted);
    SAME("reading",state.reading,d.reading);
    SAME("writing",state.writing,d.writing);
    SAME("pins",state.pins,pins(d));
    if(d.elapsed) {
        SAME("address drive",z.pins.addr_drive,!d.idle && !d.granted);
        SAME("control drive",z.pins.ctl_drive,!d.granted);
    }
#undef SAME
}
#endif
} // namespace drum_test
