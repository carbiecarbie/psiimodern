// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/playback.h"
#include "app/replay.h"
#include "check.h"
#include <iostream>

namespace psii {
struct PlaybackProof final : Output {
    const Replay& tape;
    Playback audio;
    std::vector<Stereo> main,heard,raw;
    std::vector<Image> saves;
    unsigned frames;
    Time cut{},units{},previous{},base{},accepted{};
    bool exercise;
    PlaybackProof(const Replay& r,unsigned start,bool enabled):tape(r),frames(start),exercise(enabled) {}
    void sample(Stereo s) override {
        main.push_back(s);
        if(!audio.active()) heard.push_back(s);
    }
    void speaker_sample(Time,Stereo reference,Stereo device) override {
        raw.push_back(reference);
        sample(device);
    }
    void save(const Image& s) override {saves.push_back(s);}
    std::uint8_t frame(const Machine& game,unsigned index) override {
        CHECK(index==frames++);
        if(!exercise) return tape.at(frames);
        if(audio.active()) {
            units+=(game.time()-previous)*(4/audio.rate());
            previous=game.time();
        }
        audio.frame(game.time(),heard);
        // No driver entry during this part of the encounter transition.
        if(index==5861) audio.select(game.time(),4);
        if(index==5862) audio.select(game.time(),1);
        if(index==5876) {
            CHECK(!audio.active() && game.instruction()==0xbaa7c);
            audio.select(game.time(),4);
        }
        if(index==5900) audio.select(game.time(),1);
        if(index==5901) audio.select(game.time(),2);
        if(index==5913) audio.select(game.time(),4);
        if(index==5966) audio.select(game.time(),1);
        if(index==5980) audio.select(game.time(),4);
        return tape.at(frames);
    }
    void step(Machine& g) {
        if(exercise) {
            audio.before(g,heard);
            if(!cut && audio.active()) {
                if(frames!=5877) throw std::logic_error("Unexpected cut at "+std::to_string(frames));
                cut=previous=g.time();
                base=heard.size();
                CHECK(g.main().getPC()==0xb9886);
            }
            if(cut && g.main().getPC()==0xba3cc) {
                g.synchronize();
                accepted+=g.state().byte(0xd003)!=0x80;
            }
        }
        g.step();
    }
    void unity(Machine& g) {
        Playback shadow;
        shadow.start(g);
        CHECK(shadow.active());
        const auto before=main.size();
        shadow.run(shadow.entry,0x5b0c);
        auto& c=*shadow.copy;
        c.synchronize();
        do {step(g);} while(g.main().getPC()!=0x5b0c);
        g.synchronize();
        CHECK(c.time()==g.time() && c.state().sound==g.state().sound);
        CHECK(c.state().ram==g.state().ram);
        CHECK(main.size()>before);
        CHECK(std::any_of(main.begin()+before,main.end(),[](Stereo s){return s!=Stereo{};}));
        CHECK(std::equal(main.begin()+before,main.end(),shadow.pcm.begin(),shadow.pcm.end()));
    }
    void finish(Time offset) {
        audio.drain(heard);
        CHECK(cut && accepted && audio.commands==accepted && audio.nonzero);
        CHECK(audio.updates==1+units/(4*steady_frame));
        CHECK(audio.clock.heard==cut+units/4 && audio.clock.fraction==units%4);
        CHECK(offset+heard.size()==(cut+units/4)*Mixer::rate/Mixer::frequency);
        CHECK(heard.size()==base+audio.private_samples);
        CHECK(std::equal(heard.begin(),heard.begin()+base,main.begin()));
    }
    static Routine driver_site(unsigned pc) {
        const auto* site=region(pc);
        CHECK(site && (site->owner==Routine::Driver || site->owner==Routine::Sequence ||
                       site->owner==Routine::Command));
        return site->owner;
    }
    // Force a long call by returning to driver entry instead of its caller.
    // Count the work before selection too. Neither a new full budget there
    // nor a scope error at some later point should satisfy this check.
    static void time_limit(Machine& source,Time delay) {
        Playback ref,test;
        ref.start(source);
        test.start(source);
        CHECK(ref.active() && test.active());
        auto w=ref.entry;
        w.ssp=0xff2000;
        const auto entry=source.time();
        const Playback::Event event{entry+delay,0xd003,0x92,0};
        auto limit=entry+steady_frame;
        Time selected{};
        while(ref.copy->time()<limit) {
            if(!selected && w.pc==0xba3cc) {
                const auto now=ref.copy->time();
                selected=std::max(now,event.at);
                ref.copy->advance(selected);
                limit+=selected-now;
            }
            execute_routine(driver_site(w.pc),w,*ref.copy);
        }
        driver_site(w.pc);
        CHECK(w.ssp<0xff2400);
        CHECK(selected>entry && ref.copy->time()<selected+steady_frame);
        CHECK((limit>entry+steady_frame)==(delay>0));
        w=test.entry;
        w.ssp=0xff2000;
        bool stopped=false;
        // Leave a later PCM queue overflow uncaught. It cannot substitute
        // for stopping at the first instruction outside the time budget.
        try {test.run(w,0x5b0c,&event);}
        catch(const std::logic_error&) {stopped=true;}
        CHECK(stopped && test.commands==1 && test.copy->time()==ref.copy->time());
    }
    void late_selection(Machine& g,const Cartridge& cart) {
        auto point=std::make_unique<Snapshot>();
        g.checkpoint(*point);
        auto& ram=point->state.ram;
        ram[0xd003]=0x92;
        ram[0xd004]=ram[0xd005]=ram[0xd006]=ram[0xd008]=0;
        PlaybackProof ref(tape,frames,false);
        auto live=std::make_unique<Machine>(cart,blank_save(),ref);
        live->pipeline(nullptr,WorkerConfig{.synchronous=true});
        live->restore(*point);
        Playback p;
        p.start(*live);
        CHECK(p.active());
        const auto start=live->time();
        const auto delay=steady_frame*3/4;
        const auto at=start+delay;
        do {
            live->step();
            CHECK(live->time()<at);
        } while(live->main().getPC()!=0xba3cc);
        // The artificial wait advances devices only. Finish the call
        // with the ordinary dispatcher and the saved working registers.
        auto w=live->main().boundary();
        live->advance(at);
        Time last_step{};
        do {
            last_step=live->time();
            CHECK(last_step<at+steady_frame);
            execute_routine(driver_site(w.pc),w,*live);
        } while(w.pc!=0x5b0c);
        live->synchronize();
        auto expected=live->state().sound;
        expected.mixer.advance(live->time(),[&](Stereo s){ref.sample(s);});
        CHECK(last_step>=start+steady_frame);
        p.work={{at,0xd003,0x92,0}};
        const auto prior=p.last*Mixer::rate/Mixer::frequency;
        std::vector<Stereo> delivered;
        for(auto end:{at,start+steady_frame-1}) {
            p.produce(end);
            p.work.clear();
            CHECK(p.commands==1 && p.updates==1 && !p.ready.empty() && !p.pcm.empty());
            CHECK(p.copy->time()==live->time() && p.copy->state().sound==expected);
            delivered.insert(delivered.end(),p.ready.begin(),p.ready.end());
            CHECK(prior+delivered.size()==end*Mixer::rate/Mixer::frequency);
            CHECK(delivered.size()+p.pcm.size()==ref.main.size());
            CHECK(std::equal(delivered.begin(),delivered.end(),ref.main.begin()));
            CHECK(std::equal(p.pcm.begin(),p.pcm.end(),ref.main.begin()+delivered.size()));
        }
        auto outside=p.entry;
        outside.pc=0x5b0c;
        bool blocked=false,late=false;
        try {p.run(outside,0x5b0c);}
        catch(const std::logic_error&) {blocked=true;}
        try {p.advance(p.copy->time()-steady_frame-1);}
        catch(const std::runtime_error&) {late=true;}
        CHECK(blocked && late && p.copy->time()==live->time());

        for(unsigned i=0x2000;i<0x2400;i+=4)
            for(unsigned j=0;j<4;++j) ram[i+j]=std::uint8_t(p.entry.pc>>(24-8*j));
        auto looping=std::make_unique<Machine>(cart,blank_save(),ref);
        looping->restore(*point);
        time_limit(*looping,delay);
        time_limit(*looping,0);
        std::cout<<"Delayed selection, PCM tail and driver time limits verified\n";
    }
    // Drive the ordinary game dispatcher from a known state at the
    // interrupt call. The private producer receives only the timed event.
    void selections(Machine& g,const Cartridge& cart) {
        auto point=std::make_unique<Snapshot>();
        g.checkpoint(*point);
        for(unsigned code:{0x81,0xa0,0xa1,0xd5,0xd6,0xe0,0xe1,0x80}) {
            PlaybackProof ref(tape,frames,false);
            auto original=std::make_unique<Machine>(cart,blank_save(),ref);
            original->pipeline(nullptr,WorkerConfig{.synchronous=true});
            Playback p;
            p.start(g);
            CHECK(p.active());
            auto& ram=point->state.ram;
            ram[0xd003]=code;
            ram[0xd004]=ram[0xd005]=ram[0xd006]=0;
            ram[0xd008]=42;
            original->restore(*point);
            do {original->step();} while(original->main().getPC()!=0xba3cc);
            if(code!=0x80)
                p.work.push_back({original->time(),0xd003,std::uint8_t(code),42});
            do {original->step();} while(original->main().getPC()!=0x5b0c);
            original->synchronize();
            auto expected=original->state().sound;
            expected.mixer.advance(original->time(),[&](Stereo s){ref.sample(s);});
            p.produce(original->time());
            CHECK(p.ready==ref.main && p.copy->state().sound==expected);
            CHECK(p.commands==(code!=0x80));
            if(code==0xa0) {
                // A second already-accepted request while the effect is busy.
                p.work={{original->time()+84,0xd003,0xa1,30}};
                p.produce(original->time()+168);
                CHECK(p.commands==2 && p.updates==1);
            }
        }
        // A rejected low-priority effect must not reach playback.
        auto& ram=point->state.ram;
        ram[0xd003]=0x80;ram[0xd004]=0xa0;ram[0xd008]=127;
        PlaybackProof ref(tape,frames,false);
        auto reject=std::make_unique<Machine>(cart,blank_save(),ref);
        reject->restore(*point);
        do {reject->step();} while(reject->main().getPC()!=0xba3cc);
        CHECK(reject->state().byte(0xd003)==0x80);
        Playback rejected;
        rejected.event(*reject,0xba3cc);
        CHECK(rejected.incoming.empty());

        // A pending save must survive the sound cut. Simulate the software
        // restart handoff separately from the real reset-line test below.
        point->state.dirty=true;
        point->state.saving=false;
        PlaybackProof saving(tape,frames,false);
        auto live=std::make_unique<Machine>(cart,blank_save(),saving);
        live->restore(*point);
        Playback cutover;
        cutover.start(*live);
        CHECK(cutover.active() && live->state().dirty && saving.saves.empty());
        do {live->step();} while(saving.frames==frames);
        CHECK(saving.saves.size()==1 && saving.saves.front()==point->state.image);
        std::vector<Stereo> tail;
        cutover.restart(*live,tail);
        CHECK(cutover.software==1 && !cutover.hardware && !tail.empty());
    }
    void pause_gate(Machine& game,const Cartridge& cart) {
        auto point=std::make_unique<Snapshot>();
        game.checkpoint(*point);
        auto& ram=point->state.ram;
        PlaybackProof output(tape,frames,false);
        auto source=std::make_unique<Machine>(cart,blank_save(),output);
        source->pipeline(nullptr,WorkerConfig{.synchronous=true,.speaker=true});
        for(unsigned pause:{0,1}) for(unsigned gate:{0,1,0x38}) {
            ram[0xf63a]=0;
            ram[0xf63b]=std::uint8_t(pause);
            ram[0xd012]=std::uint8_t(gate);
            source->restore(*point);
            Playback mirror;
            mirror.clock={source->time(),source->time(),0,4};
            mirror.last_gate=0x38;
            mirror.event(*source,0xb98b4);
            if(pause && gate==1) CHECK(mirror.incoming.empty());
            else {
                CHECK(mirror.incoming.size()==1 && mirror.incoming[0].address==0xd012);
                CHECK(mirror.incoming[0].value==gate);
            }
            mirror.incoming.clear();
            mirror.event(*source,0xb98b4);
            CHECK(mirror.incoming.empty()==(pause && (gate==0 || gate==1)));
        }
        // A cut while already suspended must keep the closed gate.
        ram[0xd012]=1;
        source->restore(*point);
        Playback suspended;
        suspended.start(*source);
        suspended.produce(source->time()+400);
        CHECK(suspended.copy->state().byte(0xd012)==1);

        // Run the actual pause cue. Its final tick can land in the
        // frame split between an observed zero and the next selection.
        ram[0xd012]=0;
        for(bool between:{false,true}) {
            source->restore(*point);
            Playback p;
            p.start(*source);
            auto update=[&](unsigned selection=0) {
                if(selection) p.work.push_back({p.next,0xd003,std::uint8_t(selection),0});
                p.produce(p.next+steady_frame/2);
                p.work.clear();
            };
            auto gate=[&] {return p.copy->state().byte(0xd012);};
            auto tracks=[&] {
                const auto& bytes=p.copy->state().ram;
                return Bytes(bytes.begin()+0xd030,bytes.begin()+0xd150);
            };
            auto silent=[&] {
                return !p.ready.empty() && std::all_of(p.ready.begin(),p.ready.end(),
                    [](Stereo sample){return sample==Stereo{};});
            };
            update(0x84);
            for(unsigned n=0;n<60;++n) update();
            CHECK(!silent());
            update(0xd5);
            CHECK(!gate());
            for(unsigned n=0;n<40 && !gate();++n) {
                p.work={{p.next,0xd012,0,0}};
                update();
            }
            CHECK(gate()==1);
            const auto stopped=tracks();
            if(between) {
                // A delayed repeat of the last zero read during the
                // cue is not a successful resume.
                p.clock={source->time(),p.next,0,1};
                p.event(*source,0xb98b4);
                p.incoming.swap(p.work);
                for(unsigned n=0;n<45;++n) update();
                CHECK(gate()==1 && stopped==tracks() && silent());
            }
            const auto at=p.next-(between?steady_frame/4:0);
            p.work={{at,0xd003,0xd6,0}};
            p.produce(at+500);
            p.work.clear();
            CHECK(p.commands==3 && !gate());
            for(unsigned n=0;n<60;++n) update();
            CHECK(!gate() && tracks()!=stopped && !silent());
            update(0xd5);
            for(unsigned n=0;n<75;++n) update();
            CHECK(p.commands==4 && gate()==1 && silent());
        }
        std::cout<<"Private pause gate, split resume and later selection verified\n";
    }
};

void playback_cases(const Cartridge& cart,Machine& source,const Replay& tape) {
    auto start=std::make_unique<Snapshot>();
    source.checkpoint(*start);
    PlaybackProof normal(tape,5800,false),fast(tape,5800,true),device(tape,5800,true);
    PlaybackProof threaded(tape,5800,false);
    auto make=[&](PlaybackProof& output,bool speaker=false,bool sync=true) {
        auto m=std::make_unique<Machine>(cart,blank_save(),output);
        m->pipeline(nullptr,WorkerConfig{.synchronous=sync,.speaker=speaker});
        m->restore(*start);
        return m;
    };
    auto a=make(normal),b=make(fast),c=make(device,true);
    auto d=make(threaded,true,false);
    const auto offset=start->state.sound.mixer.last*Mixer::rate/Mixer::frequency;
    auto one=std::make_unique<Snapshot>(),two=std::make_unique<Snapshot>();
    bool crossed=false,commands=false,cloned=false;
    for(unsigned frame=5801;frame<=6225;++frame) {
        while(normal.frames<frame) normal.step(*a);
        while(fast.frames<frame) {
            if(fast.frames==5876 && b->main().getPC()==0xb9886) {
                fast.unity(*b);
                crossed=true;
            } else {
                if(fast.frames==5877 && b->main().getPC()==0xb9886) {
                    fast.late_selection(*b,cart);
                    fast.selections(*b,cart);
                    fast.pause_gate(*b,cart);
                    commands=true;
                }
                fast.step(*b);
            }
        }
        // A driver may finish after the frame callback.
        while(a->time()<b->time()) normal.step(*a);
        while(c->time()<b->time()) {
            if(!cloned && device.frames==5876 && c->main().getPC()==0xb9886) {
                device.unity(*c);
                cloned=true;
            } else device.step(*c);
        }
        a->checkpoint(*one);
        b->checkpoint(*two);
        CHECK(one->state==two->state && one->progress==two->progress && one->cpu==two->cpu);
        CHECK(normal.main==fast.main && normal.saves==fast.saves);
        c->checkpoint(*two);
        CHECK(one->state==two->state && one->progress==two->progress && one->cpu==two->cpu);
        CHECK(normal.main==device.raw && normal.saves==device.saves);
        while(d->time()<b->time()) threaded.step(*d);
        d->synchronize();
        CHECK(threaded.main==device.main && threaded.raw==normal.main);
    }
    CHECK(crossed && commands && cloned);
    fast.finish(offset);
    device.finish(offset);
    CHECK(fast.heard.size()==device.heard.size() && fast.heard!=device.heard);
    fast.exercise=false;
    b->reset();
    while(b->main().getPC()!=0x206) {
        fast.audio.before(*b,fast.heard);
        b->step();
    }
    fast.audio.before(*b,fast.heard);
    CHECK(!fast.audio.active() && fast.audio.hardware==1);
    device.exercise=false;
    c->reset();
    while(c->main().getPC()!=0x206) {
        device.audio.before(*c,device.heard);
        c->step();
    }
    device.audio.before(*c,device.heard);
    CHECK(!device.audio.active() && device.audio.hardware==1);
    CHECK(fast.heard.size()==device.heard.size() && fast.main==device.raw);
    std::cout<<"Playback cut, mixed speeds, private requests and 425 equal game frames verified\n";
}
} // namespace psii
