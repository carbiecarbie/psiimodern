// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/timing.h"
#include "game/music.h"
#include "game/display.h"
#include "game/exploration.h"
#include "game/battle.h"

namespace psii {
namespace {
using namespace timing;
struct Execution : Timing {
    const Options rules;

    Step encounter() {
        const auto& roll=r.d[0];
        const auto& risk=r.d[1];
        const auto& group=r.d[2];
        bool zero=r.sr&Zero;
        switch(r.pc) {
        // Busy flags, movement and tile alignment. Vehicles on the
        // overworld use a different alignment from parties on foot.
        case 0x116ba: return next();
        case 0x116bc: case 0x116c2: case 0x116c8: case 0x116ce:
        case 0x116d4: case 0x116da: case 0x116e0: return test(load(address(),2));
        case 0x116c0: case 0x116c6: case 0x116cc: case 0x116d8:
        case 0x116de: case 0x116e4: case 0x116f0: case 0x11708: return branch(!zero);
        case 0x116d2: case 0x116fc: case 0x11712: return branch(zero);
        case 0x116e6: case 0x116f2: case 0x11700: case 0x1170a: return move(0,load(address(),2));
        case 0x116ea: case 0x116f6: return add(0,8);
        case 0x116ec: case 0x116f8: case 0x11704: case 0x1170e: return filter(0);
        case 0x116fe: case 0x11714: return finish();

        // Consume this step. The ordinary world, area 3 and local maps
        // obtain their group number and build their risk differently.
        case 0x11716: return publish(literal(),2);
        case 0x1171c: case 0x1173c: case 0x11784: return move(1,load(address(),2));
        case 0x11720: case 0x11766: case 0x11770: case 0x1177c: case 0x117a8: return branch(!zero);
        case 0x11722: case 0x1177e: return table();
        case 0x11728: case 0x117b4: return test(load(address(),1),8);
        case 0x1172c: case 0x11736: case 0x117b8: case 0x117c0: return branch(zero);
        case 0x1172e: case 0x11738: return offset(1,literal());
        case 0x11732: case 0x11762: case 0x1176c: case 0x117a4: return test(load(address(),2));
        case 0x11740: case 0x11788: return filter(1);
        case 0x11744: return shift(1,6,true);
        case 0x11746: return move(2,risk);
        case 0x11748: return shift(1,1);
        case 0x1174a: case 0x11756: case 0x11798: return add(1,group);
        case 0x1174c: case 0x1178e: case 0x117b0: case 0x117ba: return move(2,load(address(),2));
        case 0x11750: case 0x11792: return filter(2);
        case 0x11754: case 0x11796: return shift(2,8,true);
        case 0x11758: case 0x1179a: return offset(1,risk);
        case 0x1175a: case 0x1179c: return move(2,0,32);
        case 0x1175c: case 0x1179e: return move(2,load(r.a[1],1),8);
        case 0x1175e: case 0x11768: return increment(1);
        case 0x11772: case 0x117a0: case 0x117aa: case 0x117c2: return increment(2);
        case 0x11776: case 0x117ae: return branch(true);
        case 0x11778: sum(risk,literal(),16,true,true);return next();
        case 0x1178c: return shift(1,5,true);
        case 0x117be: return test(group);

        // Wrap before drawing. On a hit use the other half of the very
        // same draw to choose one of the group's eight formations.
        case 0x117c6: {
            W keep=literal();
            U dest=address();
            W v=load(dest,2)&keep;
            flags(v,16);
            return write_back(dest,v,false);
        }
        case 0x117cc: return call_absolute();
        case 0x117d2: return filter(0);
        case 0x117d6: return move(1,load(address(),2));
        case 0x117da: return shift(1,3,true);
        case 0x117dc: {
            W threshold=risk;
            if(rules.encounters==Options::off) threshold=0;
            if(rules.encounters==Options::quarter) threshold/=4;
            if(rules.encounters==Options::half) threshold/=2;
            if(rules.encounters==Options::twice) threshold*=2;
            sum(roll,threshold,16,true,true);
            return next();
        }
        case 0x117de: return branch(!(r.sr&Carry));
        case 0x117e0: return publish(literal(),2);
        case 0x117e6: return swap(0);
        case 0x117e8: return table();
        case 0x117ee: return shift(2,3);
        case 0x117f0: return offset(1,group);
        case 0x117f2: return filter(0);
        case 0x117f6: return offset(1,roll);
        case 0x117f8: return move(1,0,32);
        case 0x117fa: return move(1,load(r.a[1],1),8);
        case 0x117fc: return publish(W(risk),2);
        case 0x11800: return publish(B(literal()),1);
        case 0x11806: return finish();
        default: throw std::logic_error("Unknown encounter continuation");
        }
    }

    Step party() {
        r.a[1]=U(std::int16_t(r.prefetch));
        operand();
        return next();
    }
    Step member() {
        r.a[2]=U(std::int16_t(r.prefetch));
        operand();
        return next();
    }
    Step take_member(unsigned d) {
        W index=load(r.a[1],2);
        r.a[1]+=2;
        return move(d,index);
    }
    U field() {return r.a[2]+std::int16_t(operand());}
    Step another_member() {
        clocks(2);
        W left=r.d[1];
        if(left) {
            r.pc+=std::int16_t(r.prefetch);
            r.prefetch=fetch();
            assign(1,left-1);
            return next();
        }
        assign(1,left-1);
        // The terminating iteration reads the fall-through word twice.
        r.fc=6;clocks(2);strobe(r.pc+4);clocks(2);
        jump(r.pc+4);
        return {};
    }
    Step divide_share() {
        U pool=r.d[0],living=W(r.d[2]);
        if(!living) throw std::logic_error("No experience divisor");
        if((pool>>16)>=living) {
            // A quotient that cannot fit leaves the dividend in the register.
            clocks(6);
            flags(0x8000,16,false,true);
        } else {
            // The first 15 quotient bits determine the variable division time.
            // A shifted-out high bit skips the trial subtraction delay.
            U remainder=pool>>16;
            unsigned delay=72;
            for(int bit=15;bit>0;--bit) {
                remainder=remainder*2+((pool>>bit)&1);
                if(remainder<65536) delay+=remainder<living?4:2;
                if(remainder>=living) remainder-=living;
            }
            clocks(delay);
            r.d[0]=(pool%living)<<16 | (pool/living);
            flags(r.d[0],16);
        }
        return next();
    }
    Step cap_member() {
        U limit=immediate();
        r.output=limit>>16;
        U dest=field();
        r.sr=(r.sr&~Negative)|((limit>>31)?Negative:0);
        if(limit>>16) r.sr&=~Zero;
        store(dest,limit>>16,2);
        flags(limit,16);
        store(dest+2,limit,2,false,true);
        flags(limit,32);
        return next(false,false);
    }
    Step credit(U dest,bool money=false) {
        U total=load(dest,4);
        if(money && rules.meseta!=1) {
            // Six battle digits, eight balance digits. Preserve an already
            // over-range balance and publish only what was actually added.
            U room=99999999-std::min(total,99999999u);
            r.d[0]=std::min<Time>({Time(r.d[0])*rules.meseta,999999,room});
        }
        return write_back(dest,sum(total,r.d[0],32),true);
    }
    Step experience() {
        auto& share=r.d[0];
        bool zero=r.sr&Zero;
        switch(r.pc) {
        // The game may re-enter this wait several times for one victory.
        case 0xf270: return test(load(address(),2));
        case 0xf274: case 0xf27a: return branch(zero);
        case 0xf276: return increment(-1);
        case 0xf27c: return finish();
        case 0xf27e: return publish(B(literal()),1);
        case 0xf284: {
            U target=r.pc+2+std::int16_t(r.prefetch),resume=r.pc+4;
            clocks(2);
            r.ssp-=4;
            store(r.ssp,resume,4);
            jump(target);
            return {Exit::Call,resume};
        }
        case 0xf288: case 0xf28e: case 0xf294: return publish(literal(),2);

        // Walk the actual roster twice. A zero life word excludes a member
        // from both the divisor and the list of recipients.
        case 0xf29a: case 0xf2d0: return party();
        case 0xf29e: case 0xf2d4: return move(1,load(address(),2));
        case 0xf2a2: return move(2,0,32);
        case 0xf2a4: case 0xf2d8: return member();
        case 0xf2a8: return take_member(0);
        case 0xf2aa: return shift(0,6);
        case 0xf2ac: return offset(2,share);
        case 0xf2ae: case 0xf2e2: return test(load(field(),2));
        case 0xf2b2: case 0xf2bc: case 0xf2e6: return branch(zero);
        case 0xf2b4: return add(2,1);
        case 0xf2b6: case 0xf2fe: return another_member();
        case 0xf2ba: return test(r.d[2]);
        case 0xf2be: return move(0,load(address(),4),32);
        case 0xf2c2: return divide_share();
        case 0xf2c4: {
            U keep=immediate();
            next(true);
            flags(share&keep,32);
            clocks(4);
            share&=keep;
            return {};
        }
        case 0xf2ca: return add(0,1,32);
        case 0xf2cc:
            // The low word plus one is at most 65,536 even on division
            // overflow. The largest scaled share fits the six-digit message.
            if(rules.experience!=1) share=U(Time(share)*rules.experience);
            return publish(share,4);
        case 0xf2dc: return take_member(2);
        case 0xf2de: return shift(2,6);
        case 0xf2e0: return offset(2,r.d[2]);
        case 0xf2e8: return credit(field());
        case 0xf2ec: {
            U limit=immediate();
            sum(load(field(),4),limit,32,true,true);
            return next();
        }
        case 0xf2f4: return branch(r.sr&Carry);
        case 0xf2f6: return cap_member();
        case 0xf302: return increment(1);
        case 0xf306: return finish();
        default: throw std::logic_error("Unknown experience continuation");
        }
    }
    Step money() {
        switch(r.pc) {
        case 0xf308: return publish(literal(),2);
        case 0xf30e: return move(0,load(address(),4),32);
        case 0xf312: return credit(address(),true);
        case 0xf316: return publish(r.d[0],4);
        case 0xf31a: return publish(literal(),2);
        case 0xf320: return increment(1);
        // The payout continues with the cleanup shared by every outcome.
        case 0xf324:
            clocks(2);
            jump(r.pc+2+std::int16_t(r.prefetch));
            return {};
        default: throw std::logic_error("Unknown meseta continuation");
        }
    }

    Step wait_for_update() {
        switch(r.pc) {
        case 0x6b8c: return interrupt_mask();
        case 0x6b90: return test(load(address(),1),8);
        // An interrupt between these steps can clear the request.
        // Decide from the saved test result, without another read.
        case 0x6b94: return branch(!(r.sr&Zero));
        case 0x6b96: return finish();
        default: throw std::logic_error("Unknown frame wait continuation");
        }
    }

    Step draw() {
        auto& seed=r.d[1];
        auto& original=r.d[0];
        switch(r.pc) {
        case 0x6b98: return move(1,load(address(),4),32);
        case 0x6b9c: return branch(!(r.sr&Zero));
        case 0x6b9e: return move(1,immediate(),32);
        // Keep a copy while building 41 * seed as (4 * seed + seed) * 8 + seed.
        case 0x6ba4: return move(0,seed,32);
        case 0x6ba6: return shift(1,2,false,32);
        case 0x6ba8: return add(1,original,32);
        case 0x6baa: return shift(1,3,false,32);
        case 0x6bac: return add(1,original,32);
        // The caller keeps its old high half. The stored high half is the fold.
        case 0x6bae: return move(0,seed);
        case 0x6bb0: return swap(1);
        case 0x6bb2: return add(0,seed);
        case 0x6bb4: return move(1,original);
        case 0x6bb6: return swap(1);
        case 0x6bb8: return publish(seed,4);
        case 0x6bbc: return finish();
        default: throw std::logic_error("Unknown draw continuation");
        }
    }
};
}
Step execute_routine(Routine owner,Working& state,MainBus& bus,Options rules,Presentation effect) {
    if(effect!=Presentation::Normal) [[unlikely]] return battle_presentation(state,bus,effect);
    switch(owner) {
    case Routine::Room:
    case Routine::Town:
        return Town{{{{state,bus}}}}.update(owner);
    case Routine::Lineup: case Routine::Cursors: case Routine::Scenery:
    case Routine::Fighters: case Routine::Cast: case Routine::Ending:
    case Routine::Combat: case Routine::Living: case Routine::Turns:
        return Battle{{{{{state,bus}}}}}.update(owner);
    case Routine::Money:
        if(state.pc>=0xf4be) return Battle{{{{{state,bus}}}}}.update(owner);
        return Execution{{state,bus},rules}.money();
    case Routine::Population: return Exploration{{{state,bus}}}.populate();
    case Routine::Terrain: return Exploration{{{state,bus}}}.terrain();
    case Routine::Movement: return Exploration{{{state,bus}}}.movement();
    case Routine::Actors: return Exploration{{{state,bus}}}.actors();
    case Routine::Obstacles: return Exploration{{{state,bus}}}.obstacles();
    case Routine::Triggers: return Exploration{{{state,bus}}}.triggers();
    case Routine::Boot:
        if(state.pc>=0x7c14) return Exploration{{{state,bus}}}.field_loop();
        return timing::Display{{state,bus}}.boot();
    case Routine::PartyGraphics: return Exploration{{{state,bus}}}.party_graphics();
    case Routine::Field: return timing::Display{{state,bus}}.field_menu();
    case Routine::Layout: return timing::Display{{state,bus}}.layout();
    case Routine::Window: return timing::Display{{state,bus}}.window();
    case Routine::Text: return timing::Display{{state,bus}}.text();
    case Routine::Objects: return timing::Display{{state,bus}}.objects();
    case Routine::TitleObjects: return timing::Display{{state,bus}}.title_objects();
    case Routine::Title: return timing::Display{{state,bus}}.title();
    case Routine::Introduction: return timing::Display{{state,bus}}.intro();
    case Routine::Disk: return timing::Display{{state,bus}}.disk();
    case Routine::Naming: return timing::Display{{state,bus}}.naming();
    case Routine::Selection: return timing::Display{{state,bus}}.selection();
    case Routine::Wait: return Execution{{state,bus},rules}.wait_for_update();
    case Routine::Copies: return timing::Display{{state,bus}}.copies();
    case Routine::Interrupt: return timing::Display{{state,bus}}.interrupt();
    case Routine::Pause: return timing::Display{{state,bus}}.pause();
    case Routine::Video: return timing::Display{{state,bus}}.video();
    case Routine::MapTiles: return timing::Display{{state,bus}}.map_tiles();
    case Routine::Draw: return Execution{{state,bus},rules}.draw();
    case Routine::Encounter: return Execution{{state,bus},rules}.encounter();
    case Routine::Experience: return Execution{{state,bus},rules}.experience();
    default:
        return music_step(owner,state,bus);
    }
}
} // namespace psii
