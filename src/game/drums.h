// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace psii {

// The sound bus can stop the drum player between any two machine cycles.
// The address of the current operation stays put while PC reads its operands.
// All times below count half T-states. No pointer survives a checkpoint.
struct Drums {
    using Byte=std::uint8_t;
    using Word=std::uint16_t;
    enum class Cycle : Byte { Fetch, Read, Write, Delay };
    enum class Result : Byte { None, Swap, Amplitude, Rate, Port, Flags, Shift, Logic };
    struct Lines {
        Word address{};
        Byte data{};
        bool fetch{}, memory{}, read{}, write{}, refresh{}, grant{}, driving{};
        bool operator==(const Lines&) const = default;
    } lines;
    std::uint64_t elapsed{}, completed{};
    Word pc{},site{},sp{},address{},source{},remaining{},pointer{},alternate{};
    Byte a{},flags{64},port{},delay{},refresh{},instruction{},sampled{},low{},out{};
    Cycle cycle{Cycle::Fetch};
    Byte length{4},part{1},tick{1};
    bool falling{},second{},reading{},writing{},granted{},requested{};
    bool requestLine{},resetLine{};
    bool resetSample{},resetDue{},shortPulse{},restart{},idle{},holdRead{};
    // A result can be waiting for the following fetch when ownership changes.
    Result pending{};
    Byte result{},nextFlags{},partialFlags{},q{};
    Word pendingPointer{};
    Byte lowAt{},highAt{};
    Word returnTo{};
    bool operator==(const Drums&) const = default;

    // Each held strobe contacts its device exactly once. Keep read data on
    // the bus through the sampling edge. A reset in T1 cancels the contact.
    template<class Bus> void edge(Bus& bus,bool request,bool reset) {
        requestLine=request;
        resetLine=reset;
        const Byte data=lines.data;
        clock(request,reset);
        const auto& l=lines;
        bool rd=l.memory && l.read && !(resetDue && falling && tick==1);
        if(rd) lines.data=reading ? data : bus.sound_read(l.address);
        if(l.write && !writing) bus.sound_write(l.address,l.data);
        reading=rd;
        writing=l.write;
    }
    bool step_block(std::uint64_t first,std::uint64_t spacing,unsigned n,
                    bool request,bool reset,bool grant,
                    void* user,int(*cb)(void*,std::uint64_t,unsigned,Word,Byte),
                    Byte* direct_ram=nullptr);
private:
    void clock(bool request,bool reset);
    void rise(bool request,bool reset);
    void drive();
    void advance(bool cut);
    void fetch(bool continuation=false);
    void finish(bool cut);
    void transfer(Cycle,Word,Byte=0);
    void wait(Word,Byte);
    void commit(bool cut);
    void point(Word,Byte,Byte);
    void land(bool cut);
    void operand();
    void immediate(Result,bool cut);
    void pair(Word&,bool cut);
    void absolute(bool write,bool cut);
    void jump(Word,bool,bool cut);
    void relative(Word,bool,bool cut);
    void call(bool cut);
    void pop(bool returning,bool cut);
    void select(unsigned bit,bool cut);
    void logic(Byte value,Byte operand,bool cut,bool shift=false);
};

} // namespace psii
