// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "music_restore.h"
#include "music_faults.h"

namespace music_tests {
enum Window { Pending, Granted, Retry, Busy, UploadRetry, Command, Split, DrumBusy, Windows };
using Stops=std::array<Snapshot,Windows>;

inline void run_window(Lane& lane,unsigned i) {
    if(i<UploadRetry) lane.until(0x5b10,80000);
    else if(i==UploadRetry) lane.until(0x5dda,20);
    else while(lane.m.time()<820147000) lane.m.step();
}

// Keep a baseline before any restore at this stop. In particular a
// deterministic restoration bug could otherwise agree with itself.
inline void uninterrupted(Lane& lane,const Stops& stops,Window i) {
    const auto& start=stops[i];
    auto full=std::make_unique<Snapshot>(),resumed=std::make_unique<Snapshot>();
    lane.recording=true;
    lane.trace={};
    run_window(lane,i);
    lane.checkpoint(*full);
    auto expected=std::move(lane.trace);
    lane.restore(start);
    run_window(lane,i);
    lane.checkpoint(*resumed);
    expected.compare(lane.trace,start.state.video.frames+1);
    compare(*full,*resumed);
    CHECK(full->progress==resumed->progress);
    lane.restore(start);
    lane.recording=false;
}

inline void locate(Lane& lane,const Replay& pad,Stops& stops) {
    lane.pad=pad;
    lane.m.buttons(pad.at(0));
    lane.recording=false;
    // Find each observation independently on this machine. Do not use
    // a grant, delay, sample or any other result from a different lane.
    bool pending=false,held=false,waiting=false,retry=false;
    bool upload=false,command=false,split=false,drumBusy=false;
    while(lane.frames<500 && !(pending && held && waiting && retry && upload && command && split && drumBusy)) {
        const auto now=lane.m.time();
        if(command && !split && now<820144380) {
            auto& probe=stops[Split];
            lane.checkpoint(probe);
            auto& b=probe.state.sound;
            const auto& z=b.cpu.checkpoint();
            auto addr=b.native ? b.drums.lines.address : z.core.pins.addr;
            split=(b.native ? b.drums.reading : z.reading) && addr>=280 && addr<6830;
            if(split) uninterrupted(lane,stops,Split);
        }
        if(!drumBusy && now>=820144380 && now<820145370) {
            lane.checkpoint(stops[DrumBusy]);
            auto& b=stops[DrumBusy].state.sound;
            auto pc=b.native ? b.drums.pc : b.cpu.checkpoint().core.rf[RFP_PC];
            drumBusy=pc>=0x1c && pc<=0x20 && (b.ram[0x1ffd]&128);
            if(drumBusy) uninterrupted(lane,stops,DrumBusy);
        }
        switch(lane.pc()) {
        case 0x5dde:
            if(!upload && lane.m.main().getA(1)==0xa00000+3415) {
                // Keep the live cold sequence pristine. Capture a separate
                // retry just after a bad write and before its read-back.
                auto clean=std::make_unique<Snapshot>();
                lane.checkpoint(*clean);
                Original::disturb_upload(lane.m,3415);
                lane.checkpoint(stops[UploadRetry]);
                uninterrupted(lane,stops,UploadRetry);
                lane.restore(*clean);
                upload=true;
            }
            break;
        case 0xb99ce:
            if(!command) {
                lane.m.step();
                lane.checkpoint(stops[Command]);
                auto& b=stops[Command].state.sound;
                CHECK(b.pins.grant && (b.ram[0x1fff]&128));
                uninterrupted(lane,stops,Command);
                command=true;
                continue;
            }
            break;
        case 0xbaa9a:
            if(!pending) {
                lane.checkpoint(stops[Pending]);
                auto& pins=stops[Pending].state.sound.pins;
                pending=pins.request && !pins.grant;
                if(pending) uninterrupted(lane,stops,Pending);
            }
            break;
        case 0xbaaa4:
            if(!held) {
                lane.checkpoint(stops[Granted]);
                auto& pins=stops[Granted].state.sound.pins;
                held=pins.request && pins.grant;
                if(held) uninterrupted(lane,stops,Granted);
            }
            break;
        case 0xbaab0:
            if(!retry) {
                lane.checkpoint(stops[Retry]);
                auto& board=stops[Retry].state.sound;
                retry=board.pins.request && board.pins.grant && (board.ram[0x1ffd]&128);
                if(retry) uninterrupted(lane,stops,Retry);
            }
            break;
        case 0xbaa3c:
            if(!waiting && (lane.m.main().getD(2)&128)) {
                lane.checkpoint(stops[Busy]);
                auto& board=stops[Busy].state.sound;
                waiting=board.pins.grant && board.fm.busy();
                if(waiting) uninterrupted(lane,stops,Busy);
            }
            break;
        }
        lane.m.step();
        CHECK(lane.m.time()<502*steady_frame);
    }
    CHECK(pending && held && waiting && retry);
    CHECK(upload && command && split && drumBusy);
}

inline void board_faults(const Snapshot& s,const Trace& history) {
    Position pos{s.state.video.frames+1,s.state.clock.now,0};
    auto check=[&](auto change,const char* what) {
        auto changed=s.state;
        change(changed);
        compare_state(s.state,s.state,pos,"checkpoint");
        reject_change([&]{compare_state(s.state,changed,pos,"checkpoint");},pos.time,0,what,pos.frame);
    };
    check([](auto& x){x.sound.pins.request=false;},"checkpoint sound.pins.request");
    check([](auto& x){x.sound.pins.grant=true;},"checkpoint sound.pins.grant");
    check([](auto& x){++x.clock.z80;},"checkpoint clock.z80");
    check([](auto& x){++x.sound.mixer.phase;},"checkpoint sound.mixer.phase");
    auto corrupt=[&](Event::Kind kind,const char* field) {
        auto copy=history.events;
        auto i=std::find_if(copy.begin(),copy.end(),[&](auto e){return e.kind==kind;});
        CHECK(i!=copy.end());
        auto index=i-copy.begin();
        auto compare=[&]{compare_events(history.events,copy,pos);};
        compare();
        i->a^=1;
        reject_change(compare,i->at,index,field,pos.frame);
    };
    corrupt(Event::Sample,"a");
    corrupt(Event::Grant,"a");
}

inline void simultaneous(const Cartridge& cart,Edges& visits) {
    // The request word strobes at VCLK 14. Its latch changes 21 half
    // ticks later. Align all three board clocks at that same edge, then
    // move the Z80 edge one unit to each side.
    constexpr Time latch=14*m68k_cycle+21;
    auto single=std::make_unique<Pair>(cart,Mode::SinglePhase);
    auto worker=std::make_unique<Pair>(cart,Mode::Worker);
    for(int shift:{-1,0,1}) {
        Input in(0xbaa92);
        auto& clock=in.state.clock;
        clock.fm=latch%fm_step;clock.psg=latch;clock.z80=latch%z80_edge+shift;
        single->prove(in,stop);
        worker->prove(in,stop);
        compare(single->y,worker->y);
        const auto& a=single->b.trace;
        const auto& b=worker->b.trace;
        CHECK(a.steps==b.steps && a.samples==b.samples && a.strobes==b.strobes);
        CHECK(single->y.progress==worker->y.progress && single->y.state.sound.pins.grant);
        bool request=false;
        for(auto e:a.events) if(e.kind==Event::Main && e.a==0xa11100 && (e.d&256)) {
            CHECK(e.at+21==latch && e.b==256);
            request=true;
        }
        CHECK(request);
    }
    visits.insert(single->visits.begin(),single->visits.end());
    visits.insert(worker->visits.begin(),worker->visits.end());
    std::cout<<"Single-phase and worker sound edges matched at the request latch and both neighbors\n";
}

inline void board_cases(const Cartridge& c,const fs::path& tape,Mode mode,Edges& visits) {
    auto test=std::make_unique<Restore>(c,mode,visits);
    auto pad=Replay::load(tape,blank_save(),c.id());
    CHECK(pad.original());
    auto original=std::make_unique<Stops>();
    auto converted=std::make_unique<Stops>();
    auto player=std::make_unique<Stops>();
    locate(test->reference,pad,*original);
    locate(test->converted,pad,*converted);
    locate(test->player,pad,*player);
    auto resume=[&](unsigned i) {
        test->reference.restore(original->at(i));
        test->converted.restore(converted->at(i));
        test->player.restore(player->at(i));
    };
    for(unsigned i=0;i<Windows;++i) {
        resume(i);
        auto& start=original->at(i);
        std::cout<<"Sound window "<<i<<" frame "<<start.state.video.frames<<" at "
                 <<start.state.clock.now<<std::endl;
        test->suffix([&](Lane& lane){run_window(lane,i);});
        if(i>=UploadRetry) {
            const auto& t=test->converted.trace;
            if(i==UploadRetry) {
                CHECK(t.reached(0x5ddc) && t.reached(0x5de4));
                CHECK(test->changed.state.sound.ram[3415]==c.byte(0xbdc2a+3415));
                CHECK(std::count_if(t.steps.begin(),t.steps.end(),[](auto& s){return s.pc==0x5dde;})==2);
            } else {
                bool clear=false,write=false,consumed=false;
                for(auto& e:t.events) if(e.kind==Event::Sound && !e.d) {
                    if(e.a==0x4000 && !e.c && !(e.b&128) && e.at==820145370) clear=true;
                    if(e.a==0x4001 && e.c && e.at==820146660) write=true;
                    if(e.a==0x1fff && e.c && !e.b) consumed=true;
                }
                CHECK(clear && write && (i!=Command || consumed));
            }
            continue;
        }
        const auto& trace=test->converted.trace;
        CHECK(!trace.samples.empty() && trace.reached(0x6bb8));
        CHECK(!test->changed.state.sound.pins.request);
        if(i==Pending) {
            CHECK(trace.reached(0xbaa9a) && trace.reached(0xbaaa4));
            board_faults(start,trace);
        }
        if(i==Busy) CHECK(trace.reached(0xbaa36));
        if(i==Retry) {
            CHECK(trace.reached(0xbaab0) && trace.reached(0xbaac2) && trace.reached(0xbaa92));
            CHECK(trace.reached(0xbaac4));
        }
    }
    // Reset with an actual grant outstanding. It must cancel all valid
    // continuations and preserve SRAM even when the handler never returns.
    resume(Granted);
    for(auto lane:{&test->reference,&test->converted,&test->player}) {
        Snapshot snap;
        lane->checkpoint(snap);
        snap.state.reset_at=snap.state.clock.now+2*m68k_cycle;
        lane->restore(snap);
    }
    test->suffix([](Lane& lane){lane.m.step();});
    CHECK(test->player.pc()==0x206 && test->plain.progress.depth==0);
    CHECK(test->plain.state.resets==1 && test->plain.state.sound.pins.reset);
    CHECK(test->plain.state.image==original->at(Granted).state.image);
    std::cout<<(mode==Mode::Worker?"Worker":"Single phase")
             <<" pending, granted, retry, busy and reset suffixes matched. "
             <<"Upload retry, pending command, split sample and busy drum suffixes matched\n";
}
} // namespace music_tests
