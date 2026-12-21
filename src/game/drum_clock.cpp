// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/drums.h"
#include "game/drum_registry.h"
#include <stdexcept>
#include <utility>

namespace psii {

void Drums::clock(bool request,bool reset) {
    // The initial rising edge is already prepared at power on.
    if(elapsed++) {
        falling=!falling;
        if(!falling) rise(request,reset);
    }
    if(!idle && !granted && tick==3) {
        if(cycle==Cycle::Fetch && !falling) {
            instruction=sampled=lines.data;
            if(restart) {
                instruction=0;
                pc=returnTo=0;
            } else ++pc;
        }
        if(cycle==Cycle::Read && falling) sampled=lines.data;
    }
    drive();
}

void Drums::fetch(bool continuation) {
    if(!continuation) site=pc;
    second=continuation;
    address=pc;
    cycle=Cycle::Fetch;
    out=0;
    part=tick=1;
    length=4;
    restart=shortPulse && !continuation;
}

void Drums::finish(bool cut) {
    const auto* step=drum_site(site);
    if(!cut && !restart && (!step || !step->allows(site,pc)))
        throw std::logic_error("Undeclared drum transfer");
    if(pending==Result::None || pending==Result::Swap) q=0;
    ++completed;
    fetch();
}

void Drums::transfer(Cycle type,Word target,Byte data) {
    cycle=type;
    address=target;
    out=data;
    ++part;
    tick=1;
    length=3;
}

void Drums::wait(Word work,Byte duration) {
    transfer(Cycle::Delay,work);
    length=duration;
}

void Drums::point(Word next,Byte lo,Byte hi) {
    pendingPointer=next;
    lowAt=lo;
    highAt=hi;
}

void Drums::land(bool cut) {
    // The address latch changes one byte at a time. Reset can save just
    // the low half of a branch destination.
    if(lowAt && (!cut || tick>lowAt)) pointer=(pointer&0xff00)|Byte(pendingPointer);
    if(highAt && (!cut || tick>highAt)) pointer=(pointer&255)|(pendingPointer&0xff00);
    lowAt=highAt=0;
}

void Drums::commit(bool cut) {
    if(pending==Result::Swap) {
        if(tick!=1) return;
        if(!cut) {
            Word old=alternate;
            alternate=Word(a*256+flags);
            a=Byte(old>>8);
            flags=Byte(old);
        }
    } else {
        if(tick!=2) return;
        if(!cut) {
            switch(pending) {
            case Result::Rate: delay=result;break;
            case Result::Port: port=result;break;
            case Result::Flags: break;
            default: a=result;break;
            }
        }
        if(pending==Result::Logic || pending==Result::Shift || pending==Result::Flags)
            q=flags=cut ? partialFlags : nextFlags;
        else q=0;
    }
    pending=Result::None;
}

void Drums::rise(bool request,bool reset) {
    const bool cut=resetDue;
    const bool wasRequested=requested;
    const bool fetching=cycle==Cycle::Fetch;
    const bool cutAddress=cut && tick==1 && !idle && !granted &&
                          (cycle!=Cycle::Delay || length>2);
    // A brief pulse at fetch T2 can restart the following fetch instead
    // of holding the board in reset.
    if(!idle && fetching && tick==2) shortPulse=resetSample;
    else resetDue=resetSample;
    if(resetDue) shortPulse=false;
    resetSample=reset;
    requested=request;
    holdRead=idle && holdRead && !cut;
    if(idle) {
        if(!cut) {idle=false;fetch();}
        return;
    }
    const bool keepFlags=!granted && fetching && (tick==2 || tick==3 ||
                         (tick==1 && pending==Result::None));
    if(granted) {
        if(!wasRequested) granted=false;
    } else {
        if(fetching) {
            if(pending!=Result::None) commit(cut);
            if(tick==4) refresh=Byte((refresh+1)&127);
        }
        if(site==0xf9 && part==3 && tick==2) --delay;
        if(tick==length) {
            if(lowAt || highAt) land(cut);
            advance(cut);
            // Short extensions still belong to the preceding bus cycle.
            granted=wasRequested && (cycle!=Cycle::Delay || length>2);
        } else {
            if(cut && (lowAt || highAt)) land(true);
            ++tick;
        }
    }
    if(cut) {
        if(!keepFlags) q=0;
        idle=true;
        holdRead=cutAddress;
        pending=Result::None;
        lowAt=highAt=0;
        pc=returnTo=0;
        refresh=0;
        second=restart=granted=false;
    }
}

void Drums::drive() {
    const Word held=lines.address;
    lines={};
    lines.address=held;
    lines.data=out;
    if(idle) {
        lines.read=holdRead && (!falling || !resetDue);
        return;
    }
    if(granted) {
        lines.grant=!falling || (requested && !resetDue);
        return;
    }
    const unsigned half=2*(tick-1)+falling;
    if(cycle!=Cycle::Delay) lines.address=address;
    switch(cycle) {
    case Cycle::Fetch:
        if(half<4) {
            lines.fetch=true;
            lines.memory=lines.read=half!=0;
        } else {
            lines.address=refresh;
            lines.refresh=true;
            lines.memory=half==5 || half==6;
        }
        break;
    case Cycle::Read:
        lines.memory=lines.read=half>0 && half<5;
        break;
    case Cycle::Write:
        lines.memory=half>0 && half<5;
        lines.driving=half!=0;
        lines.write=half==3 || half==4;
        break;
    case Cycle::Delay:
        if(length<=2) return;
        if(resetDue && tick==1) lines.address=address;
        if((resetSample && half==1) || (resetDue && half==2)) lines.memory=true;
        break;
    }
    if(holdRead && !falling) lines.read=true;
    else if(resetDue && half==1) {
        lines.memory=lines.read=true;
        lines.write=lines.driving=false;
    } else if(resetDue && half==3) lines.memory=lines.read=lines.write=false;
}

bool Drums::step_block(std::uint64_t first,std::uint64_t spacing,unsigned n,
                       bool request,bool reset,bool grant,
                       void* user,int(*cb)(void*,std::uint64_t,unsigned,Word,Byte)) {
    std::uint64_t at=first;
    unsigned i=0;
    auto single_step=[&]() -> bool {
        requestLine=request;
        resetLine=reset;
        const Byte data=lines.data;
        clock(request,reset);
        const auto& l=lines;
        const bool rd=l.memory && l.read && !(resetDue && falling && tick==1);
        if(rd) {
            if(reading) lines.data=data;
            else {
                int v=cb(user,at,0,l.address,0);
                if(v<0) return false;
                lines.data=Byte(v);
            }
        }
        if(l.write && !writing) {
            if(cb(user,at,1,l.address,l.data)<0) return false;
        }
        reading=rd;
        writing=l.write;
        if(grant!=l.grant) {
            grant=l.grant;
            if(cb(user,at,2u+unsigned(grant),0,0)<0) return false;
        }
        ++i;
        at+=spacing;
        return true;
    };

    while(i<n) {
        const unsigned rem=n-i;
        if(elapsed) {
            // Fast path 1: steady reset idle
            if(idle && reset && resetSample && resetDue && !holdRead && !grant && !lines.grant) {
                requestLine=request;
                resetLine=true;
                if(rem>=2 || falling) requested=request;
                elapsed+=rem;
                falling^=bool(rem&1);
                const Word held=lines.address;
                lines={};
                lines.address=held;
                lines.data=out;
                reading=writing=false;
                return false;
            }
            // Fast path 2: steady bus grant held
            if(granted && request && !reset && requested && !resetSample && !resetDue &&
               !idle && grant && lines.grant) {
                requestLine=true;
                resetLine=false;
                elapsed+=rem;
                falling^=bool(rem&1);
                const Word held=lines.address;
                lines={};
                lines.address=held;
                lines.data=out;
                lines.grant=true;
                reading=writing=false;
                return true;
            }
            // Fast path 3: steady running at cycle start (tick==1, falling==0)
            if(!idle && !granted && !request && !reset && !requested && !resetSample &&
               !resetDue && !shortPulse && !restart && !holdRead && !grant && !lines.grant &&
               !falling && tick==1 && !reading && !writing) {
                requestLine=false;
                resetLine=false;
                // Retire the last rising edge in the same code as edge(). Publish
                // the preceding falling pins and the exact elapsed count before
                // validating a continuation, including on exceptions. For a fetch
                // drive() latches the old refresh address before rise increments it.
                auto retire=[&](unsigned cost) {
                    tick=length;
                    falling=true;
                    drive();
                    elapsed+=cost;
                    i+=cost;
                    at+=cost*spacing;
                    falling=false;
                    rise(false,false);
                };
                bool stepped=false;
                while(i<n) {
                    const unsigned left=n-i;
                    if(cycle==Cycle::Fetch) {
                        if(left<8) break;
                        int v=cb(user,at,0,address,0);
                        if(v<0) {
                            elapsed+=1; falling=true;
                            drive();
                            return grant;
                        }
                        if(pending==Result::Swap) commit(false);
                        if(pending!=Result::None) { tick=2; commit(false); }
                        instruction=sampled=Byte(v);
                        ++pc;
                        retire(8);
                        stepped=true;
                    } else if(cycle==Cycle::Read) {
                        if(left<6) break;
                        int v=cb(user,at,0,address,0);
                        if(v<0) {
                            elapsed+=1; falling=true;
                            drive();
                            return grant;
                        }
                        if(site==0xf9 && part==3) --delay;
                        sampled=Byte(v);
                        retire(6);
                        stepped=true;
                    } else if(cycle==Cycle::Write) {
                        if(left<6) break;
                        if(cb(user,at+2*spacing,1,address,out)<0) {
                            elapsed+=3; tick=2; falling=true;
                            drive();
                            return grant;
                        }
                        retire(6);
                        stepped=true;
                    } else { // Cycle::Delay
                        const unsigned cost=2u*length;
                        if(left<cost) break;
                        retire(cost);
                        stepped=true;
                    }
                }
                if(stepped) {
                    drive();
                    reading=writing=false;
                    if(i==n) return false;
                }
            }
        }
        if(!single_step()) return grant;
    }
    return grant;
}

} // namespace psii
