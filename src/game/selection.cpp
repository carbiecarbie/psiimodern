// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
Step Display::selection() {
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    if(r.pc>=0xd502) return start_story();
    if((r.pc>=0xd17a && r.pc<0xd1c2) || (r.pc>=0xd1d0 && r.pc<0xd1e0))
        return relative();
    switch(r.pc) {
    // Wait for text, selection and window activity to finish. A
    // zero step goes back to the title without indexing a table.
    case 0xd13a: case 0xd140: case 0xd146: case 0xd1e0: case 0xd2c2:
    case 0xd3b6: case 0xd3f2: case 0xd3f8: case 0xd458: return test(load(address(),2));
    case 0xd13e: case 0xd144: case 0xd14a: case 0xd150: case 0xd1e4:
    case 0xd22c: case 0xd23e: case 0xd24a: case 0xd25c: case 0xd2d4: case 0xd334:
    case 0xd3c2: case 0xd3f6: case 0xd464: return branch(!zero);
    case 0xd14c: case 0xd1c2: case 0xd330: case 0xd3be: case 0xd460: return move(1,load(address(),2));
    case 0xd152: case 0xd2ea: case 0xd40a: return publish(literal(),1);
    case 0xd15a: case 0xd20e: case 0xd240: case 0xd264: case 0xd280: case 0xd288: case 0xd2d0:
    case 0xd336: case 0xd3c4: case 0xd3d8: case 0xd466: case 0xd4c4: return move(0,load(address(),2));
    case 0xd15e: return logical_shift(0,2);
    case 0xd160: return filter(0);
    case 0xd164: return dispatch_offset(d[0],false);
    case 0xd168: case 0xd16c: return relative();
    case 0xd170: case 0xd4f8:
        if(!W(d[1]) || W(d[1])>region(r.pc+6)->slots) throw std::logic_error("Invalid menu step");
        return logical_shift(1,2);
    case 0xd1c6: return logical_shift(1,2);
    case 0xd172: case 0xd1c8: case 0xd4fa: return filter(1);
    case 0xd176: case 0xd1cc: case 0xd4fe: return dispatch_offset(d[1],false);

    // First visit checks the signatures. The subsequent scan skips
    // unused slots, compares both checksums and repairs at most the
    // failing copy. If both fail it writes a fresh pair instead.
    case 0xd1e6: case 0xd23a: case 0xd246: case 0xd26a: case 0xd27a: case 0xd28c:
    case 0xd374: case 0xd3dc: case 0xd4e0: return call();
    case 0xd1ea: case 0xd1f0: case 0xd1f6: case 0xd1fc: case 0xd234: case 0xd24c:
    case 0xd270: case 0xd290: case 0xd298: case 0xd2a4: case 0xd2ae: case 0xd2b6:
    case 0xd2ca: case 0xd2f2: case 0xd30c: case 0xd318: case 0xd324: case 0xd33c:
    case 0xd348: case 0xd354: case 0xd362: case 0xd36e: case 0xd378: case 0xd384:
    case 0xd38a: case 0xd392: case 0xd398: case 0xd39e: case 0xd3aa: case 0xd3e0:
    case 0xd3e6: case 0xd3fe: case 0xd404: case 0xd412: case 0xd41e: case 0xd424:
    case 0xd43a: case 0xd440: case 0xd44c: case 0xd484: case 0xd490: case 0xd49c:
    case 0xd4a2: case 0xd4b8: case 0xd4ca: case 0xd4d6: return publish(literal(),2);
    case 0xd202: case 0xd208: case 0xd252: case 0xd25e: case 0xd29e: case 0xd2aa:
    case 0xd2bc: case 0xd2d6: case 0xd312: case 0xd32a: case 0xd342: case 0xd34e:
    case 0xd368: case 0xd37e: case 0xd3a4: case 0xd3b0: case 0xd418: case 0xd446:
    case 0xd452: case 0xd48a: case 0xd496: case 0xd4be: case 0xd4d0: case 0xd4e4:
        return increment(1);
    case 0xd212: case 0xd46a: return move(0,std::int16_t(d[0]),32);
    case 0xd214: case 0xd46c: return publish(d[0],4);
    case 0xd218: case 0xd470: {
        U dest=address();
        return write_back(dest,sum(load(dest,4),1,32),true,false,true);
    }
    case 0xd21c: return move(1,d[0]);
    case 0xd21e: case 0xd2f8: case 0xd3c8: case 0xd474: return point(0);
    case 0xd224: return logical_shift(1,8);
    case 0xd226: return logical_shift(1,3);
    case 0xd228: return offset(0,d[1]);
    case 0xd22a: case 0xd300: case 0xd3d4: case 0xd480: return test(load(r.a[0],1),8);
    case 0xd22e: return test(load(field(0),1),8);
    case 0xd232: case 0xd26e: case 0xd2de: case 0xd302: case 0xd33a: case 0xd3d6:
    case 0xd3fc: case 0xd482: case 0xd4c8: return branch(zero);
    case 0xd244: case 0xd268: case 0xd284: return change(0,4,false,16);
    case 0xd256: return compare_local();
    case 0xd276: case 0xd4dc: return move(5,load(address(),2));
    case 0xd27e: case 0xd286: case 0xd296: return branch(true);

    // New, load and clear each advance through their own questions.
    // Cancel hands control back to the original window closer with
    // the menu's return address still on the stack.
    case 0xd2c6: case 0xd3ba: case 0xd45c: return relative(!zero);
    case 0xd2dc: return change(0,1,true,16);
    case 0xd2e0: case 0xd31e: return increment(3);
    case 0xd2e4: return increment(7);
    case 0xd2fe: return move(0,3,32);
    case 0xd304: return offset(0,literal());
    case 0xd308: return repeat(0);
    case 0xd35a: return increment(-2);
    case 0xd35e: case 0xd436: case 0xd4b4: case 0xd4f4: return relative(true,Exit::Tail);
    case 0xd3ce: case 0xd47a: return logical_shift(0,8);
    case 0xd3d0: case 0xd47c: return logical_shift(0,3);
    case 0xd3d2: case 0xd47e: return offset(0,d[0]);
    case 0xd3ec: return publish(load(address(),2),2);
    case 0xd42c: case 0xd4aa: case 0xd4ea: {
        W rewind=literal();
        U dest=address();
        return write_back(dest,sum(load(dest,2),rewind,16,true),false,true);
    }
    case 0xd432: case 0xd4b0: case 0xd4f0: return move(1,literal());
    case 0xd158: case 0xd206: case 0xd20c: case 0xd262: case 0xd2a2: case 0xd2b4:
    case 0xd2c0: case 0xd2da: case 0xd2e8: case 0xd2f0: case 0xd316: case 0xd322:
    case 0xd32e: case 0xd346: case 0xd352: case 0xd36c: case 0xd382: case 0xd390:
    case 0xd3a8: case 0xd3b4: case 0xd410: case 0xd41c: case 0xd42a: case 0xd44a:
    case 0xd456: case 0xd48e: case 0xd49a: case 0xd4a8: case 0xd4c2: case 0xd4d4:
    case 0xd4e8: return finish();
    default: throw std::logic_error("Unknown file selection continuation");
    }
}

Step Display::start_story() {
    // The name is settled. Present the two pictures, clear just the
    // affected colors and pass the scene state to field initialization.
    if(r.pc>=0xd502 && r.pc<0xd516) return relative();
    switch(r.pc) {
    case 0xd516: case 0xd51c: case 0xd522: case 0xd566: case 0xd590: case 0xd5de:
    case 0xd5ea: case 0xd5f0: case 0xd5f6: case 0xd5fc: case 0xd602:
    case 0xd608: return publish(literal(),2);
    case 0xd528: case 0xd56c: case 0xd596: case 0xd5e4: return increment(1);
    case 0xd52c: return move(0,literal(),8);
    case 0xd530: return relative(true,Exit::Tail);
    case 0xd534: case 0xd5a0: return point(1);
    case 0xd53a: case 0xd558: case 0xd572: case 0xd5a6: return move(0,immediate(),32);
    case 0xd540: case 0xd5ac: return move(1,27,32);
    case 0xd542: case 0xd5ae: return move(2,13,32);
    case 0xd544: case 0xd554: case 0xd562: case 0xd57c: case 0xd5b0:
    case 0xd5c4: case 0xd5ce: case 0xd5da: return call();
    case 0xd548: return point(4);
    case 0xd54e: case 0xd5be: return point(0);
    case 0xd55e: case 0xd578: return move(7,literal());
    case 0xd580: return local_point(0);
    case 0xd584: return move(0,0,32);
    case 0xd586: return move(1,literal());
    case 0xd58a: return append(0,r.d[0],2);
    case 0xd58c: return repeat(1);
    case 0xd59c: case 0xd5c8: return interrupt_mask();
    case 0xd5b4: return send(immediate(),4);
    case 0xd5cc: return move(0,48,32);
    case 0xd5d2: return publish(immediate(),4);
    case 0xd570: case 0xd59a: case 0xd5e8: case 0xd60e: return finish();
    default: throw std::logic_error("Unknown story transition");
    }
}
} // namespace psii::timing
