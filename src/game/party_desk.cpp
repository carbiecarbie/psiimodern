// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/town.h"

namespace psii::timing {
Step Town::desk() {
    if(r.pc>=0xb3ea) return saving();
    if(r.pc>=0xb018) return party_changes();
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // A pending panel, an active panel or unfinished text holds the
    // desk. Phase zero goes back outside. Phase one is the greeting.
    case 0xaee4: case 0xaeea: case 0xaef0: return pending();
    case 0xaee8: case 0xaeee: case 0xaef4: case 0xaefa: case 0xaf06: return branch(!zero);
    case 0xaef6: return word_to(1);
    case 0xaefc: return record_byte();
    case 0xaf04: return change(1,1,true,16);
    case 0xaf08: case 0xaf1a: return word_to(0);
    case 0xaf0c: return add(0,literal());
    case 0xaf10: return publish(d[0],2);
    case 0xaf14: case 0xaf9e: case 0xafbc: case 0xafe0: return increment(1);

    // An early visit prepares a portrait, several lines and the
    // initial party order before returning control to the field.
    case 0xaf92: case 0xaf98: case 0xafa4: case 0xafaa: case 0xafc2:
    case 0xafe6: case 0xafec: case 0xaff2: case 0xaff8: case 0xaffe: return request();
    case 0xafb0: case 0xafb8: return interrupt_mask();
    case 0xafc8: case 0xafd0: case 0xafd8: case 0xb004: case 0xb00c: return notice();
    default: throw std::logic_error("Unknown service selection");
    }
}

Step Town::party_changes() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Visitors can arrive on their own. Distinguish the number already
    // available at home from the number travelling. New names and
    // portraits come before the question about taking someone along.
    case 0xb04e: case 0xb06a: case 0xb0ba: case 0xb0ec: case 0xb122:
    case 0xb14c: return word_to(0);
    case 0xb052: return compare(d[0],load(address(),2),16);
    case 0xb056: case 0xb0de: case 0xb10a: case 0xb11a: case 0xb14a:
    case 0xb16e: case 0xb182: case 0xb1a2: return branch(!zero);
    case 0xb058: case 0xb05e: case 0xb064: case 0xb076: case 0xb082: case 0xb088:
    case 0xb09a: case 0xb0a6: case 0xb0ce: case 0xb0e0: case 0xb10c: case 0xb11c:
    case 0xb158: case 0xb15e: case 0xb184: return request();
    case 0xb06e: case 0xb12e: case 0xb150: case 0xb290: return add(0,literal());
    case 0xb072: case 0xb126: case 0xb12a: case 0xb132: case 0xb154: return publish(d[0],2);
    case 0xb07c: case 0xb096: case 0xb0ac: case 0xb0c8: case 0xb0d4:
    case 0xb0e6: case 0xb112: case 0xb142: case 0xb164: case 0xb19a: return increment(1);
    case 0xb08e: case 0xb18a: case 0xb1a4: return compare_local();
    case 0xb094: case 0xb0be: case 0xb190: case 0xb1aa: return branch(zero);
    case 0xb0a0: return increment(5);
    case 0xb0b2: case 0xb0da: return pending();
    case 0xb0b6: case 0xb2f6: return relative(!zero);
    case 0xb0c0: case 0xb192: return notice();
    case 0xb106: case 0xb17e: case 0xb326: return word_to(1);
    case 0xb118: case 0xb148: case 0xb1a0: case 0xb1ec: case 0xb232: return change(1,1,true,16);
    case 0xb136: case 0xb13e: case 0xb298: case 0xb2a0: return interrupt_mask();
    case 0xb172: case 0xb274: return increment(-2);
    case 0xb176: return move(1,literal());

    // Rebuild the active order from the panel's choices. A story
    // flag decides whether a second member already has a place.
    case 0xb1b0: case 0xb1b8: case 0xb1d8: case 0xb314: case 0xb342: case 0xb35e: return notice();
    case 0xb1c0: case 0xb1cc: case 0xb1d2: case 0xb204: case 0xb20a: case 0xb218:
    case 0xb22a: case 0xb250: case 0xb26e: case 0xb282: case 0xb2e0: case 0xb2fa:
    case 0xb350: case 0xb398: return request();
    case 0xb1c6: return test(load(address(),1),8);
    case 0xb1ca: case 0xb1ee: case 0xb216: case 0xb228: case 0xb234: case 0xb23a:
    case 0xb2f0: case 0xb340: case 0xb37a: return branch(!zero);
    case 0xb1e0: case 0xb1f0: case 0xb21e: case 0xb256: case 0xb2a4: case 0xb2cc:
    case 0xb2e6: case 0xb300: case 0xb322: case 0xb356: case 0xb366: return increment(1);
    case 0xb1e6: case 0xb3b4: return move(1,0,32);
    case 0xb1f4: case 0xb36c: return local_point(0);
    case 0xb1f8: case 0xb25c: case 0xb288: case 0xb2b0: case 0xb2d4:
    case 0xb306: case 0xb30e: case 0xb388: return word_to(0);
    case 0xb1fc: case 0xb2d8: return add(0,d[0]);
    case 0xb1fe: case 0xb2ba: return offset(0,d[0]);
    case 0xb200: return write_word(0,load(address(),2));
    case 0xb210: case 0xb222: case 0xb23c: case 0xb246: case 0xb2a8: return compare_local();
    case 0xb236: case 0xb2ec: case 0xb2f2: return pending();
    case 0xb242: case 0xb24c: return relative(zero);
    case 0xb260: case 0xb2ae: case 0xb312: case 0xb374: return branch(zero);
    case 0xb262: case 0xb27a: return increment(-2);
    case 0xb266: return increment(-4);
    case 0xb28c: case 0xb294: case 0xb2c2: case 0xb30a: case 0xb338: return publish(d[0],2);
    case 0xb2b4: case 0xb32a: return point(0);
    case 0xb2bc: case 0xb332: return move(0,literal());
    case 0xb2c0: case 0xb336: return move(0,load(r.a[0],1),8);
    case 0xb2c8: return increment(-1);
    case 0xb2d0: case 0xb3b0: return local_point(1);
    case 0xb2da: return indexed_word(literal(),1,0);
    case 0xb31c: return increment(3);
    case 0xb330: return offset(0,d[1]);
    case 0xb33c: return compare(d[1],literal(),16);
    case 0xb34a: return increment(2);

    // Keep the old four-place name if the input is entirely blank.
    // Rebuild both stored rows for all eight names, four symbols each.
    case 0xb370: return move(1,3,32);
    case 0xb372: return test(load(r.a[0],1),8);
    case 0xb376: return compare_byte_at(0);
    case 0xb37c: return quick_advance(0,1);
    case 0xb37e: return repeat(1);
    case 0xb3cc: return repeat(0);
    case 0xb384: case 0xb3ba: return local_point(2);
    case 0xb38c: return logical_shift(0,2);
    case 0xb38e: return offset(2,d[0]);
    case 0xb390: return transfer_pair(load(address(),4),2,false);
    case 0xb39e: return increment(-7);
    case 0xb3b6: return move(0,7,32);
    case 0xb3b8: return move(2,d[1]);
    case 0xb3be: return logical_shift(2,6);
    case 0xb3c0: return offset(2,d[2]);
    case 0xb3ca: return change(1,1,false,16);
    case 0xb3d2: return move(2,0,32);
    case 0xb3d4: return move(2,take(1),8);
    case 0xb3d6: return add(2,d[2]);
    case 0xb3d8: return point(4);
    case 0xb3de: return offset(4,d[2]);
    case 0xb3e0: return store_byte(r.a[2],take(4));
    case 0xb3e2: return quick_advance(2,4);
    case 0xb3e4: return store_byte(r.a[2],load(r.a[4],1));
    case 0xb3e6: return quick_advance(2,-3);
    default: throw std::logic_error("Unknown party desk step");
    }
}

Step Town::saving() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Check access and show the experience each member needs.
    // At the last level skip the table lookup and subtraction.
    case 0xb3ea: case 0xb450: case 0xb46e: case 0xb4ee: case 0xb628: return pending();
    case 0xb3ee: case 0xb402: return relative(!zero);
    case 0xb3fc: return compare_local();
    case 0xb406: case 0xb44a: case 0xb45c: case 0xb468: case 0xb478: case 0xb47e:
    case 0xb4b8: case 0xb4d8: case 0xb4f4: case 0xb500: case 0xb50c:
    case 0xb524: case 0xb530: return request();
    case 0xb40c: case 0xb484: case 0xb4de: case 0xb4e8: case 0xb506: case 0xb512:
    case 0xb51e: case 0xb52a: case 0xb536: return increment(1);
    case 0xb454: case 0xb4e6: case 0xb5d6: case 0xb62c: return branch(!zero);
    case 0xb45a: case 0xb472: case 0xb4c2: case 0xb4f2: case 0xb51c:
    case 0xb54e: case 0xb578: case 0xb5d0: case 0xb640: return branch(zero);
    case 0xb462: case 0xb4fa: case 0xb562: return increment(2);
    case 0xb48a: case 0xb518: case 0xb53c: case 0xb574: case 0xb5de: case 0xb63c: return word_to(0);
    case 0xb48e: return move(2,d[0]);
    case 0xb490: case 0xb49e: case 0xb5c8: return local_point(0);
    case 0xb494: return add(0,d[0]);
    case 0xb496: case 0xb4a6: case 0xb54a: case 0xb5ec: return offset(0,d[0]);
    case 0xb498: return move(0,load(r.a[0],2));
    case 0xb49a: return publish(d[0],2);
    case 0xb4a2: return move(1,d[0]);
    case 0xb4a4: return logical_shift(0,6);
    case 0xb4a8: return point(2);
    case 0xb4ae: return move(0,d[1]);
    case 0xb4b0: return logical_shift(0,2);
    case 0xb4b2: case 0xb4c8: return offset(2,d[0]);
    case 0xb4b4: return cursor(2,load(r.a[2],4));
    case 0xb4b6: return move(0,take(0,2));
    case 0xb4be: return compare(d[0],literal(),16);
    case 0xb4c4: return product(0,literal());
    case 0xb4ca: return move(0,load(r.a[2],4),32);
    case 0xb4cc: return keep(0,32);
    case 0xb4d2: {
        U left=sum(d[0],load(r.a[0],4),32,true);
        next(true);clocks(2);r.d[0]=left;
        return {};
    }
    case 0xb4d4: return publish(d[0],4);
    case 0xb4e2: return compare(d[2],load(address(),2),16);

    // A used slot needs permission. A blank replacement name
    // keeps the old one, read from the cartridge's odd byte lane.
    case 0xb540: case 0xb5e2: case 0xb658: return point(0);
    case 0xb546: case 0xb5e8: return logical_shift(0,8);
    case 0xb548: case 0xb5ea: return logical_shift(0,3);
    case 0xb54c: case 0xb5ce: return test(load(r.a[0],1),8);
    case 0xb550: case 0xb55c: case 0xb568: case 0xb57a: case 0xb580:
    case 0xb58c: case 0xb598: case 0xb606: case 0xb614: case 0xb642: return request();
    case 0xb556: case 0xb56e: case 0xb592: case 0xb59e: case 0xb622: case 0xb636:
    case 0xb648: case 0xb64e: return increment(1);
    case 0xb586: return increment(-4);
    case 0xb5a4: case 0xb5aa: case 0xb5b0: case 0xb5b6: case 0xb5bc: case 0xb5c2:
        return copy_local();
    case 0xb5cc: return move(1,3,32);
    case 0xb5d2: return compare_byte_at(0);
    case 0xb5d8: return quick_advance(0,1);
    case 0xb5da: return repeat(1);
    case 0xb5ee: return local_point(1);
    case 0xb5f2: case 0xb5f6: case 0xb5fa: case 0xb5fe: return append(1,load(r.a[0],1),1);
    case 0xb5f4: case 0xb5f8: case 0xb5fc: return quick_advance(0,2);
    case 0xb600: return copy_local(4);
    case 0xb60c: return word_to(5);
    case 0xb61a: case 0xb62e: return notice();

    // Declining to continue leaves the supervisor stack untouched.
    // Only the user pointer is reset before the jump back to startup.
    case 0xb654: return interrupt_mask();
    case 0xb65e: r.usp=r.a[0];return next();
    case 0xb660: {
        const U high=operand();
        const U target=(high<<16)|r.prefetch;
        r.input=r.prefetch;
        r.pc+=2;
        clocks(0);
        jump(target);
        return {Exit::Restart};
    }
    default: throw std::logic_error("Unknown save desk step");
    }
}
} // namespace psii::timing
