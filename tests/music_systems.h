// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "music_pair.h"

namespace music_tests {
inline unsigned writes(const Trace& t,unsigned address) {
    return std::count_if(t.events.begin(),t.events.end(),[&](auto e){
        return e.kind==Event::Main && (e.d&256) && e.a==address;
    });
}
inline void slot(const Trace& t,unsigned site,unsigned index,unsigned first,unsigned handler) {
    auto it=std::find_if(t.steps.begin(),t.steps.end(),[&](auto& s){return s.pc==site;});
    CHECK(it!=t.steps.end() && it->state.pc==first+4*index);
    CHECK(++it!=t.steps.end() && it->pc==first+4*index && it->state.pc==handler);
}
inline void selectors(Pair& pair) {
    constexpr unsigned starts[]{0xb9d84,0xb9cdc,0xb9c6a,0xb9cbc,0xb9ccc,0xb9cdc,0xb9cdc};
    constexpr unsigned held[]{0xb9d84,0xb9d36,0xb9d18,0xb9d1a,0xb9d1a,0xb9d36,0xb9d36};
    for(unsigned i=0;i<7;++i) {
        // Run the command which installs the mode and period, then both
        // consumers. Each lane sees only its own track writes.
        Input in(0xb9a30);
        in.cpu.d[5]=0xe3;
        in.state.ram[0xc000]=i;in.state.ram[0xc001]=3;
        pair.prove(in,0xb9a34);
        CHECK(pair.y.state.byte(channel+24)==i && pair.y.state.byte(channel+25)==3);
        for(bool sustained:{false,true}) {
            for(auto lane:{&pair.a,&pair.b}) {
                auto start=in;
                start.state=lane->m.state();
                start.cpu.pc=sustained?0xb9cec:0xb9c34;
                lane->start(start);
                lane->until(stop);
            }
            pair.check();
            if(sustained) slot(pair.b.trace,0xb9cf8,i,0xb9cfc,held[i]);
            else slot(pair.b.trace,0xb9c4a,i,0xb9c4e,starts[i]);
        }
    }

    // Reach both control slots through real direct writers and the
    // priority scan. The high byte of D0 must not select another slot.
    for(unsigned i=0;i<2;++i) {
        unsigned writer=i?0xda08:0xcc14;
        Input in(writer);
        pair.prove(in,writer+6);
        for(auto lane:{&pair.a,&pair.b}) {
            auto start=in;
            start.state=lane->m.state();
            start.cpu.pc=0x5b06;
            start.cpu.d[0]=0x1234abcd;
            lane->start(start);
            lane->until(0x5b0c);
        }
        pair.check();
        CHECK(pair.b.trace.reached(0xba37e) && pair.b.trace.reached(0xba3da));
        slot(pair.b.trace,0xba418,i,0xba420,i?0xba682:0xba6ce);
    }

    // The instrument loader stores the algorithm at track offset 32.
    // Exercise every alias with the unrelated bits set.
    constexpr unsigned levels[]{0xba906,0xba906,0xba906,0xba906,0xba8f8,0xba8ea,0xba8ea,0xba8dc};
    constexpr unsigned counts[]{1,1,1,1,2,3,3,4};
    for(unsigned i=0;i<8;++i) {
        Input in(0xba832);
        in.cpu.a[0]=stream;
        in.state.ram[0xd218]=7;
        for(unsigned j=0;j<26;++j)
            if(pair.a.cart.byte(0xba818+j)==0xb0) in.state.ram[0xc000+j]=0xf8|i;
        pair.prove(in,stop);
        CHECK(pair.y.state.byte(channel+32)==(0xf8|i));
        slot(pair.b.trace,0xba8b8,i,0xba8bc,levels[i]);
        CHECK(writes(pair.b.trace,0xa04001)==26+counts[i]);
    }
    std::cout<<"Seven start and hold modes each, both controls and eight voice algorithms including aliases\n";
}

inline void song_cases(Pair& pair) {
    // Begin the actual interrupt call with controlled requests and the
    // cartridge's drum upload. Cold replays check the load sequence too.
    for(unsigned code:{0x80,0x81,0x8f,0x93,0xa0,0xb0,0xd8,0xe0,0xe1,0xe4}) {
        for(unsigned standard:{0,64}) {
            Input in(0x5b06);
            in.state.ram[0xd004]=code;
            in.state.ram[0xfff8]=standard;
            try {pair.prove(in,0x5b0c);}
            catch(...) {std::cerr<<"Request "<<std::hex<<code<<" standard "<<standard<<'\n';throw;}
            auto& t=pair.b.trace;
            CHECK(t.reached(0xba364) && t.reached(0xba3cc));
            // The later work-area clear can also cover this address
            // with a word. Count only byte clears by the queue scan.
            auto queued=std::count_if(t.events.begin(),t.events.end(),[](auto e) {
                return e.kind==Event::Main && e.a==0xffd004 && (e.d&256) &&
                       e.c==1 && !e.b && (e.pc==0xba38a || e.pc==0xba3b2);
            });
            CHECK(queued==(standard?2:1));
            if(code>0x80 && code<0xa0) {
                CHECK(t.reached(0xba4f0) && t.reached(0xba4f8) && t.reached(0xba5cc));
                CHECK(t.reached(0xba50a)==bool(standard));
                CHECK(writes(t,0xc00011)>=4);
            }
            if(code==0xd8) CHECK(t.reached(0xba4b0));
            CHECK(pair.y.state.byte(0xd004)==0 && pair.y.progress.depth==1);
            const auto& caller=pair.y.progress.stack[0];
            CHECK(caller.owner==Routine::Interrupt && caller.pc==0x5b0c &&
                  caller.entry==0x5b06 && caller.sp==stack && caller.target==stop);
        }
    }
    for(unsigned fade:{1,2}) {
        Input in(0xba726);
        in.state.ram[0xd016]=fade;
        pair.prove(in,stop);
        CHECK(pair.b.trace.reached(0xba5e4)==(fade==1));
        CHECK(pair.b.trace.reached(0xba768)==(fade==2));
    }
    for(unsigned bank:{0,4}) {
        Input in(0xba9ec);
        in.state.ram[0xd211]=bank;
        pair.prove(in,stop);
        CHECK(writes(pair.b.trace,0xa04000+bank/2)==1);
        CHECK(writes(pair.b.trace,0xa04001+bank/2)==1);
        CHECK(writes(pair.b.trace,0xa11100)==2);
    }
    std::cout<<"Music, effects, both video paths, fades, PSG and both FM banks verified\n";
}
// Exercise readers in sequence with their ordinary caller and with a
// controlled cursor at the first byte read. A direct entry here is a
// test input. Only the regular dispatcher can be used in the player.
inline void track_cases(Pair& pair) {
    for(unsigned slide:{0,32}) for(unsigned remaining:{1,2}) {
        Input in(0xb9938);
        in.state.ram[0xd210]=0x88|slide;
        put(in.state,channel+10,remaining,2);
        in.state.ram[0xd220]=0xfe;
        put(in.state,channel+12,0x27a,2);
        // Read the first music header and use its first stream as data.
        const auto& cart=pair.a.cart;
        auto base=0xb8000+std::int16_t(cart.byte(0xb8140)|(cart.byte(0xb8141)<<8));
        in.state.ram[0xd213]=cart.byte(base+4);
        in.state.ram[0xd214]=cart.byte(base+5);
        pair.prove(in,stop);
        CHECK(pair.b.trace.reached(0xb9b18));
        CHECK(pair.b.trace.reached(slide?0xb9b74:0xb9b20));
        CHECK(pair.b.trace.reached(remaining==1?0xb9db2:0xb9cec));
    }
    for(unsigned reader:{0xb9954,0xb9a26,0xb9a9c,0xb9b50,0xb9ba8}) {
        for(unsigned token:{0x80,0x82,0x94}) {
            Input in(reader);
            bool slide=reader==0xb9a9c || reader==0xb9ba8;
            bool raw=reader==0xb9b50 || reader==0xb9ba8;
            in.state.ram[0xd210]=0x80|(slide?32:0)|(raw?8:0);
            in.state.ram[0xd215]=0xfc;
            in.state.ram[0xc000]=0xf1;
            in.state.ram[0xc001]=token;
            in.state.ram[0xc002]=0x82;
            in.state.ram[0xc003]=5;
            in.state.ram[0xc004]=0x84;
            pair.prove(in,stop);
            CHECK(pair.b.trace.reached(0xb9eee) && pair.b.trace.reached(reader+14));
            CHECK(pair.b.trace.reached(0xba34a)==raw);
        }
    }
    for(unsigned value:{0x200,0x390}) {
        Input in(0xb9ad2);
        in.state.ram[0xd220]=0xfd;
        put(in.state,channel+12,value,2);
        pair.prove(in,stop);
        CHECK(pair.b.trace.reached(0xb9afe) && pair.b.trace.reached(0xb9b0e)==(value==0x200));
    }
    // $B9AE6 normally masks the pitch below the compare threshold.
    // Inject the opposite carry at the branch, not into the normal path.
    Input branch(0xb9aee);
    branch.cpu.sr&=~1u;
    pair.prove(branch,stop);
    CHECK(pair.b.trace.reached(0xb9af2));

    for(unsigned mode:{2,3}) for(unsigned counter:{0,1,2}) {
        Input in(mode==2?0xb9c34:0xb9cec);
        in.state.ram[0xd227]=0x80;
        in.state.ram[0xd228]=mode;
        in.state.ram[0xd229]=2;
        in.state.ram[0xd22a]=counter;
        in.state.ram[0xd22b]=3;
        pair.prove(in,stop);
        CHECK(pair.b.trace.reached(mode==2?0xb9c6a:0xb9d1a));
    }
    for(unsigned cmd:{0x80,0x81,0x83,0x84,0x85}) {
        Input in(0xb9df8);
        in.cpu.a[0]=stream;in.cpu.d[0]=1;in.cpu.d[3]=3;
        in.state.ram[0xc000]=7;
        in.state.ram[0xc001]=cmd;
        in.state.ram[0xc002]=0;
        in.state.ram[0xc003]=0xfe;
        pair.prove(in,stop);
        CHECK(pair.b.trace.reached(0xb9dfe));
    }
    std::cout<<"All five readers, durations, slides, envelopes and stereo counters matched\n";
}

inline void timing_cases(Pair& pair) {
    Input slow(0xb9886);
    slow.state.ram[0xfff8]=64;
    slow.state.ram[0xd01c]=2;
    slow.state.ram[0xd003]=0x80; // No selection to clear the sound work area.
    pair.prove(slow,stop);
    CHECK(pair.b.trace.reached(0xb98ae) && pair.y.state.byte(0xd01c)==1);
    Input tempo(0xba622);
    tempo.state.ram[0xd001]=1;
    tempo.state.ram[0xd002]=11;
    pair.prove(tempo,stop);
    CHECK(pair.y.state.byte(0xd001)==11);
    for(unsigned i=0;i<6;++i) CHECK(pair.y.state.word(0xd03a+48*i)==1);
    for(unsigned entry:{0xba656,0xba682}) {
        Input in(entry);
        in.state.ram[0xd150]=in.state.ram[0xd1e0]=0x80;
        pair.prove(in,stop);
        CHECK(!pair.y.state.byte(0xd150) && pair.b.trace.reached(0xba776));
        CHECK(pair.b.trace.reached(0xba6be)==(entry==0xba682));
    }
    Input linked(0xba6ce);
    linked.state.ram[0xd0e1]=2;
    linked.state.ram[0xd0e0]=6;
    pair.prove(linked,stop);
    CHECK(pair.b.trace.reached(0xba720));
    CHECK(pair.y.state.byte(0xd110)==6 && pair.y.state.byte(0xd140)==6);
    std::cout<<"Tempo reload, linked fade and both effect releases matched\n";
}
// Complete the remaining conditional outcomes in the same console pair.
// Start the busy and grant loops at the conditional instruction with an
// earlier unsuccessful poll represented by its flags. Each subsequent
// device access still runs on the real bus and its own device model.
inline void branch_cases(Pair& pair) {
    for(auto test:{Edge{0xb99cc,0xb99c4},Edge{0xba9b4,0xba9aa},Edge{0xba9e2,0xba9d8},
                   Edge{0xbaa2e,0xbaa24},Edge{0xbaa74,0xbaa6a},Edge{0xbaaa2,0xbaa9a}}) {
        Input in(test.first);
        in.cpu.sr&=~4u;
        in.state.sound.control(0xa11100,true);
        pair.prove(in,test.second);
        CHECK(pair.b.trace.steps.size()==1);
        for(auto lane:{&pair.a,&pair.b}) lane->until(stop);
        pair.check();
        CHECK(pair.b.trace.reached(test.second));
    }
    for(unsigned reader:{0xb9a26,0xb9a9c,0xb9b50,0xb9ba8}) {
        // The command changes the slide bit after the reader was chosen.
        Input in(reader);
        in.state.ram[0xc000]=0xfc;
        in.state.ram[0xc001]=(reader==0xb9a26 || reader==0xb9b50);
        in.state.ram[0xc002]=0x84;
        in.state.ram[0xc003]=1;
        in.state.ram[0xc004]=3;
        in.state.ram[0xc005]=7;
        pair.prove(in,stop);
        CHECK(pair.b.trace.reached(0xba280));
    }
    Input drum(0xb9954);
    drum.state.ram[0xc000]=9;
    pair.prove(drum,stop);
    CHECK(pair.b.trace.reached(0xb997c));
    Input suspended(0x5b06);
    suspended.state.ram[0xd012]=1;
    pair.prove(suspended,0x5b0c);
    CHECK(!pair.b.trace.reached(0xba364));
    Input hold(0xb9cec);
    hold.state.ram[0xd228]=1;
    hold.state.ram[0xd227]=0x80;
    hold.state.ram[0xd22a]=2;
    pair.prove(hold,stop);
    CHECK(pair.b.trace.reached(0xb9d46) && !pair.b.trace.reached(0xb9d4a));
    Input sustain(0xb9d94);
    sustain.state.ram[0xc000]=0xe6;
    pair.prove(sustain,stop);
    CHECK(!pair.b.trace.reached(0xba954));
    Input finished(0xb9da2);
    finished.state.ram[0xd216]=1;finished.state.ram[0xd226]=128;
    pair.prove(finished,stop);
    CHECK(!pair.b.trace.reached(0xb9db2));
    Input special(0xb9e80);
    special.state.ram[0xd211]=1;
    pair.prove(special,stop);
    CHECK(pair.b.trace.reached(0xb9eb4));
    Input lower(0xba364);
    lower.state.ram[0xd004]=0xa0;
    lower.state.ram[0xd008]=127;
    pair.prove(lower,stop);
    CHECK(pair.b.trace.reached(0xba3a0) && !pair.b.trace.reached(0xba3a4));
    // The previous comparison has the same threshold in ordinary play.
    Input duplicate(0xba3f4);
    duplicate.cpu.sr|=1;
    pair.prove(duplicate,stop);
    CHECK(pair.b.trace.reached(0xba5be));
    Input several(0x5b06);
    several.state.ram[0xd004]=0xa1;
    pair.prove(several,0x5b0c);
    CHECK(pair.visits.contains({0xba494,0xba44e}));
    Input borrowed(0xba832);
    borrowed.cpu.a[0]=stream;
    borrowed.state.ram[0xd210]=4;
    pair.prove(borrowed,stop);
    CHECK(pair.b.trace.reached(0xba86c) && !pair.b.trace.reached(0xba86e));
    Input suppressed(0xbaa04);
    suppressed.state.ram[0xd210]=4;
    pair.prove(suppressed,stop);
    CHECK(!pair.b.trace.reached(0xbaa92));
    std::cout<<"Polling, changed slide mode, suppression, priority and duplicate threshold matched\n";
}
// Require actual caller returns as well as the directed stop address.
// Several endings have no example on the short recordings. Choose
// synthetic track state, then execute each real call and its own return.
inline void caller_returns(Pair& pair) {
    for(unsigned slide:{0,32}) for(unsigned remaining:{1,2}) {
        Input in(0xb98f8);
        in.state.ram[0xd210]=0x88|slide;
        put(in.state,channel+10,remaining,2);
        constexpr unsigned cursor=0xbaba0-0xb8000;
        in.state.ram[0xd213]=cursor&255;
        in.state.ram[0xd214]=cursor>>8;
        pair.prove(in,0xb98fc);
        unsigned expected=slide?(remaining==1?0xb9b8c:0xb9b9e):(remaining==1?0xb9b38:0xb9b46);
        CHECK(pair.b.trace.steps.back().pc==expected);
    }
    Input repeated(0xb99fc);
    // Give the reader two consecutive notes so it reuses the duration.
    const auto& cart=pair.a.cart;
    unsigned pos=0xbaba0;
    auto note=[](unsigned b){return b>128 && b<224;};
    while(pos<0xbfffe && !(note(cart.byte(pos)) && note(cart.byte(pos+1)))) ++pos;
    CHECK(pos<0xbfffe);
    repeated.state.ram[0xd213]=pos-0xb8000;
    repeated.state.ram[0xd214]=(pos-0xb8000)>>8;
    pair.prove(repeated,0xb9a00);
    CHECK(pair.b.trace.steps.back().pc==0xb9a5c);
    for(auto caller:{0xb9a08,0xb9a0e}) {
        Input in(caller);
        in.state.ram[0xd228]=2;
        in.state.ram[0xd22a]=1;
        pair.prove(in,caller+4);
        CHECK(pair.b.trace.steps.back().pc==(caller==0xb9a08?0xb9cb6:0xb9d18));
    }
    // Force an envelope end in the private fixture, keeping the real
    // call and stack slot. This cursor is not an observed score position.
    Input end(0xb9dc2);
    end.state.ram[0xd216]=4;end.state.ram[0xd221]=241;
    pair.prove(end,0xb9dc6);
    CHECK(pair.b.trace.steps.back().pc==0xb9e40);
    std::cout<<"Verified additional caller slots for reader, stereo and envelope returns\n";
}
} // namespace music_tests
