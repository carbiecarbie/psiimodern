// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "music_pair.h"

namespace music_tests {
struct Request {
    unsigned source,after;
    bool tail=false;
};
constexpr Request requests[]{
    {0x72b4,0x72b8},{0x7406,0x740a},{0x7594,0x7598},{0x77d6,0x77da},
    {0x7808,0x780c},{0x83b8,0x83bc},{0x869e,0x86a2},{0x899c,0x89a0},
    {0x9136,0x913a},{0xe2ac,0xe2b2},{0xbc8,0x7cdc,true},{0xd530,0x89d0,true}
};

inline Input pending_request(Request req,bool repeated) {
    Input in(req.source);
    in.cpu.sr=0x2019;
    in.cpu.d[0]=0x978247e1;
    in.state.ram[0xd004]=0xe0;
    in.state.ram[0xf640]=repeated?0xe1:0x89;
    put(in.state,0xf636,0x1526374);
    if(req.tail) put(in.state,stack,req.after);
    if(req.source==0xd530 || req.source==0xbc8) {
        in.caller=req.source==0xd530 ? 0x89cc : 0x7cd8;
        put(in.state,stack+4,stop);
    }
    return in;
}

inline void request_resume(const Lane& lane,Request req) {
    const auto& p=lane.m.continuation();
    if(!lane.original && region(req.after)) {
        CHECK(p.depth==1);
        auto& frame=p.stack[0];
        CHECK(frame.owner==region(req.after)->owner && frame.pc==req.after);
        CHECK(frame.sp==stack+(req.tail?4:0) && frame.target==stop && frame.next_sp==frame.sp);
    } else CHECK(p.depth==0);
}

inline void order(const Trace& t,bool repeated) {
    std::vector<unsigned> destinations;
    for(auto e:t.events) if(e.kind==Event::Main && (e.d&256) &&
                             (e.pc==0x5e10 || e.pc==0x5e14)) {
        // On interrupt acceptance the CPU stacks three words under
        // the interrupted PC before retiring that PC's instruction.
        if(e.c==2) {
            CHECK(e.a>=stack-10 && e.a<stack);
            continue;
        }
        CHECK(e.b==0xe1 && e.c==1);
        destinations.push_back(e.a);
    }
    if(repeated) CHECK(destinations.empty());
    else CHECK((destinations==std::vector<unsigned>{0xffd004,0xfff640}));
}

inline void interrupt_request(Lane& lane,Request req,bool repeated,unsigned prior,unsigned resume) {
    // Assert a real level six request at the start of the preceding
    // instruction. Let that instruction sample the line on its own.
    lane.until(prior);
    auto before=std::make_unique<Snapshot>();
    lane.checkpoint(*before);
    auto& s=before->state;
    s.video.reg[1]|=32;
    s.video.irq=true;
    s.vertical.raise(s.clock.now);
    auto prefix=std::move(lane.trace);
    lane.restore(*before);
    lane.trace=std::move(prefix);
    lane.m.step();
    const auto suspended=lane.m.main().registers();
    CHECK(lane.pc()==resume && lane.m.main().sampled_level()==6);
    const auto queued=!repeated && (prior==0x5e10 || prior==0x5e14 || prior==0x5e18);
    const auto remembered=repeated || prior==0x5e14 || prior==0x5e18;
    CHECK(lane.m.state().byte(0xd004)==(queued?0xe1:0xe0));
    CHECK(lane.m.state().byte(0xf640)==(remembered?0xe1:0x89));
    lane.m.step();
    CHECK(lane.pc()==0x5a90 && lane.trace.steps.back().interrupt);
    auto slot=lane.m.main().getISP();
    CHECK(slot+6==suspended.ssp && lane.m.state().longword(slot+2)==resume);
    CHECK(lane.m.state().word(slot)==suspended.sr);
    lane.until(0x5b06);
    lane.until(0x5b0c);
    CHECK(lane.m.state().byte(0xd004)==0);
    CHECK(lane.m.state().byte(0xf640)==(remembered?0xe1:0x89));
    lane.until(0x5b1a);
    lane.m.step();
    CHECK(lane.m.main().registers()==suspended);
    lane.until(req.after);
    const auto& t=lane.trace;
    CHECK(t.reached(0xb9886) && t.reached(0xba418) && t.reached(queued?0xba424:0xba420));
    CHECK(t.reached(0x5b0c) && t.reached(0x6bb8));
    unsigned reads=0,words=0;
    for(auto e:t.events) if(e.kind==Event::Main) {
        if(e.pc==0xba37e && e.a==0xffd004 && e.d==5) {
            CHECK(e.c==1 && e.b==(queued?0xe1:0xe0));
            ++reads;
        }
        if(e.pc==0x6bb8 && (e.d&256)) {
            CHECK(e.a==0xfff636+2*words && e.c==2);
            ++words;
        }
    }
    CHECK(reads==1 && words==2 && lane.m.state().byte(0xf640)==0xe1);
    CHECK(lane.m.state().byte(0xd004)==(!queued && !repeated ? 0xe1 : 0));
    CHECK(lane.m.main().getISP()==stack+(req.tail?4:0));
    request_resume(lane,req);
    order(t,repeated);
}

inline void request_cases(Pair& pair) {
    unsigned accepted=0;
    for(auto req:requests) for(bool repeated:{false,true}) {
        auto input=pending_request(req,repeated);
        pair.prove(input,req.after);
        order(pair.b.trace,repeated);
        CHECK(pair.y.state.byte(0xd004)==(repeated?0xe0:0xe1) && pair.y.state.byte(0xf640)==0xe1);
        request_resume(pair.b,req);
        std::vector<unsigned> path{req.source,0x5e0a,0x5e0e};
        if(!repeated) path.insert(path.end(),{0x5e10,0x5e14});
        path.insert(path.end(),{0x5e18,req.after});
        for(unsigned i=1;i<path.size();++i) {
            try {
                pair.start(input);
                interrupt_request(pair.a,req,repeated,path[i-1],path[i]);
                interrupt_request(pair.b,req,repeated,path[i-1],path[i]);
                pair.check();
            } catch(...) {
                std::cerr<<std::hex<<"Request $"<<req.source<<" resume $"<<path[i]
                         <<" repeated "<<repeated<<'\n';
                throw;
            }
            ++accepted;
        }
    }
    CHECK(accepted==120);
    // These direct writers bypass the duplicate filter entirely.
    for(auto [pc,code]:{Edge{0xcc14,0xe0},Edge{0xda08,0xe1},Edge{0x7e5c,0x90}}) {
        Input in(pc);
        in.state.ram[0xf640]=0x88;
        pair.prove(in,pc+6);
        CHECK(pair.y.state.byte(0xd004)==code && pair.y.state.byte(0xf640)==0x88);
    }
    std::cout<<"12 request sources including two tails, 24 controls, "<<accepted
             <<" accepted interrupts through and after return, 3 direct writers\n";
}
} // namespace music_tests
