// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/drums.h"
#include <bit>
#include <stdexcept>

namespace psii {
namespace {
void require(bool ok) {
    if(!ok) throw std::logic_error("Invalid drum continuation");
}
unsigned parity(unsigned value) {return (std::popcount(value)&1) ? 0u : 4u;}
}

void Drums::operand() {transfer(Cycle::Read,pc++);}
void Drums::immediate(Result use,bool cut) {
    if(part==1) return operand();
    pending=use;
    result=sampled;
    finish(cut);
}

void Drums::pair(Word& target,bool cut) {
    if(part==1) return operand();
    if(part==2) {
        low=sampled;
        if(!cut) target=(target&0xff00)|low;
        return operand();
    }
    if(!cut) target=(target&255)|(sampled<<8);
    finish(cut);
}

void Drums::absolute(bool writingPort,bool cut) {
    // The operand and the actual transfer occupy three separate cycles.
    if(part==1) {
        point(Word(((q^flags)|a)<<8),0,1);
        return operand();
    }
    if(part==2) {
        low=sampled;
        if(!cut) pointer=(pointer&0xff00)|low;
        return operand();
    }
    if(part==3) {
        const Word dest=Word(low+(sampled<<8));
        if(!cut) pointer=dest;
        point(Word(dest+1),2,2);
        if(writingPort) return transfer(Cycle::Write,dest,a);
        return transfer(Cycle::Read,dest);
    }
    if(!cut) {
        if(writingPort) pointer=(pointer&255)|(a<<8);
        else a=sampled;
    }
    finish(cut);
}

void Drums::jump(Word dest,bool take,bool cut) {
    if(part<3) return pair(pointer,cut);
    if(!cut) {
        pointer=Word((sampled<<8)|low);
        require(pointer==dest);
    }
    if(take) pc=dest;
    finish(cut);
}

void Drums::relative(Word target,bool take,bool cut) {
    const bool rateLoop=site==0xf9;
    if(rateLoop && part==1) return wait(pc,1);
    if(part==1+rateLoop) return operand();
    if(part==2+rateLoop && take) {
        if(!cut) require(Word(pc+std::int8_t(sampled))==target);
        pc=target;
        point(pc,2,5);
        return wait(pointer,5);
    }
    finish(cut);
}

void Drums::call(bool cut) {
    // The two callers share the handshake and its one stack return.
    if(part==1) return operand();
    if(part==2) {
        low=sampled;
        if(!cut) pointer=(pointer&0xff00)|low;
        return operand();
    }
    if(part==3) {
        if(!cut) {
            pointer=Word((sampled<<8)|low);
            require(pointer==0x0f);
        }
        return wait(pc,1);
    }
    if(part==4) {
        if(!cut) {require(!returnTo && sp==0x1ff0);returnTo=pc;--sp;}
        return transfer(Cycle::Write,Word(sp-cut),Byte(pc>>8));
    }
    if(part==5) return transfer(Cycle::Write,--sp,Byte(pc));
    pc=0x0f;
    finish(cut);
}

void Drums::pop(bool returning,bool cut) {
    if(part==1) return transfer(Cycle::Read,sp);
    ++sp;
    if(part==2) {
        low=sampled;
        if(!cut) {
            if(returning) pointer=(pointer&0xff00)|low;
            else flags=low;
        }
        return transfer(Cycle::Read,sp);
    }
    if(returning) {
        // A cut can cancel the high byte of the address latch while
        // still setting up the returning fetch before reset takes over.
        pc=Word((sampled<<8)|low);
        if(!cut) {
            pointer=pc;
            require(sp==0x1ff0 && pc==returnTo && (pc==0x0c || pc==0x104));
        }
        returnTo=0;
    } else if(!cut) a=sampled;
    finish(cut);
}

void Drums::select(unsigned bit,bool cut) {
    // The second fetch of a bit test has its own refresh and grant point.
    if(!second) {q=0;return fetch(true);}
    const unsigned active=a&(1u<<bit);
    pending=Result::Flags;
    nextFlags=Byte((flags&1)|16|(a&40)|(active ? (active&128) : 68));
    partialFlags=Byte((flags&129)|80|(a&40)|((active&7) ? 0 : 4));
    finish(cut);
}

void Drums::logic(Byte value,Byte operand,bool cut,bool shift) {
    result=value;
    pending=shift ? Result::Shift : Result::Logic;
    const Byte carry=shift ? operand&1 : 0;
    nextFlags=Byte((result&168)|parity(result)|(result ? 0 : 64)|carry);
    partialFlags=Byte((flags&128)|64|parity(result&7)|(operand&40)|(shift ? carry : flags&1));
    finish(cut);
}

// Every branch is a decision of this particular program. Fetches still
// take the bus and leave observable data. Their bytes never select code.
void Drums::advance(bool cut) {
    const bool zero=flags&64;
    if(restart) return finish(cut);
    switch(site) {
    // Power up the DAC, then wait for a command with the high bit set.
    case 0:case 1:case 0x21: return finish(cut);
    case 2: return pair(sp,cut);
    case 5:case 0x10: return immediate(Result::Amplitude,cut);
    case 7:case 0xff: return immediate(Result::Port,cut);
    case 9:case 0x101: return call(cut);
    case 0x0c:case 0x96:case 0x115: return jump(0x68,true,cut);

    // Bracket the address and data strobes with the shared work flag.
    case 0x0f:
        if(part==1) return wait(pc,1);
        if(part==2) {
            if(!cut) --sp;
            return transfer(Cycle::Write,Word(sp-cut),a);
        }
        if(part==3) return transfer(Cycle::Write,--sp,flags);
        return finish(cut);
    case 0x12:case 0x16:case 0x22:case 0x26: return absolute(true,cut);
    case 0x15: pending=Result::Amplitude;result=port;return finish(cut);
    case 0x19: return absolute(false,cut);
    case 0x1c: return select(7,cut);
    case 0x1e: return relative(0x19,!zero,cut);
    case 0x20: return pop(false,cut);
    case 0x25:case 0xf1: return logic(0,a,cut);
    case 0x29: return pop(true,cut);

    // The first set low bit wins. With only the high bit set use the
    // default hit. Several choices read the same bytes at different rates.
    case 0x68: return absolute(false,cut);
    case 0x6b: return select(7,cut);
    case 0x6d: return jump(0x96,zero,cut);
    case 0x70:case 0x75:case 0x7a:case 0x7f:case 0x84:case 0x89:case 0x8e:
        return select((site-0x70)/5,cut);
    case 0x72: return jump(0xba,!zero,cut);
    case 0x77: return jump(0xc5,!zero,cut);
    case 0x7c: return jump(0xa4,!zero,cut);
    case 0x81: return jump(0x99,!zero,cut);
    case 0x86: return jump(0xe6,!zero,cut);
    case 0x8b: return jump(0xd0,!zero,cut);
    case 0x90: return jump(0xdb,!zero,cut);
    case 0x93: return jump(0xaf,true,cut);

    // Setup reads the player's source offset, byte count and delay. The
    // last setup runs straight into playback, with no intervening jump.
    case 0x99:case 0xa4:case 0xaf:case 0xba:case 0xc5:case 0xd0:case 0xdb:
    case 0xe6: return pair(source,cut);
    case 0x9c:case 0xa7:case 0xb2:case 0xbd:case 0xc8:case 0xd3:case 0xde:
    case 0xe9: return pair(remaining,cut);
    case 0x9f:case 0xaa:case 0xb5:case 0xc0:case 0xcb:case 0xd6:case 0xe1:
    case 0xec: return immediate(Result::Amplitude,cut);
    case 0xa1:case 0xac:case 0xb7:case 0xc2:case 0xcd:case 0xd8:case 0xe3:
        return jump(0xee,true,cut);

    // Latch the rate and clear the command. The exchange preserves the
    // rate while the other accumulator produces one sample at a time.
    case 0xee:case 0xf2: return absolute(true,cut);
    case 0xf5: return absolute(false,cut);
    case 0xf8: pending=Result::Rate;result=a;return finish(cut);
    case 0xf9: return relative(0xf9,delay!=0,cut);
    case 0xfb:case 0x111: pending=Result::Swap;return finish(cut);
    case 0xfc:
        if(part==1) {
            point(Word(source+1),2,2);
            return transfer(Cycle::Read,source);
        }
        if(!cut) a=sampled;
        return finish(cut);
    case 0xfd:
        if(!second) {q=0;return fetch(true);}
        return logic(a>>1,a,cut,true);
    case 0x104:
        if(part==1) return wait(Word(source+1),2);
        ++source;
        return finish(cut);
    case 0x105:
        if(part==1) return wait(Word(remaining-1),2);
        --remaining;
        return finish(cut);
    case 0x106: pending=Result::Amplitude;result=Byte(remaining);return finish(cut);
    case 0x107: return logic(Byte(a|(remaining>>8)),Byte(remaining>>8),cut);
    case 0x108: return relative(0x115,zero,cut);
    case 0x10a: return absolute(false,cut);
    case 0x10d: return logic(a,a,cut);
    case 0x10e: return jump(0x68,!zero,cut);
    case 0x112: return jump(0xf8,true,cut);
    default: throw std::logic_error("Unmapped drum entry");
    }
}

} // namespace psii
