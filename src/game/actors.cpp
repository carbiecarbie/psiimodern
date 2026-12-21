// SPDX-License-Identifier: GPL-3.0-or-later
// Leader movement, followers, people and vehicles.
#include "game/exploration.h"

namespace psii::timing {

Step Exploration::actors() {
    if(r.pc<0x3aee) return leader();
    if(r.pc<0x3bba) return followers();
    if(r.pc<0x3d7e) return pace(0x3bba,0);
    if(r.pc<0x3f42) return pace(0x3d7e,2);
    if(r.pc<0x3fda) return pace(r.pc<0x3f8e?0x3f42:0x3f8e,0);
    if(r.pc<0x47ca) return wander();
    if(r.pc<0x48fa) return pace(r.pc-(r.pc-0x47ca)%0x4c,0);
    if(r.pc<0x4b28) return vehicle();
    return scenery();
}

// A four-position cycle can show the same pose twice. Read the old
// phase before advancing, then add the facing direction to the pose.
Step Exploration::walk_frame(unsigned start) {
    const auto& d=r.d;
    switch(r.pc-start) {
    case 0: return move(0,load(field(0),2));
    case 4: return adjust_word(field(0),false);
    case 8: return mask_word(false);
    case 14: return point(1);
    case 20: return offset(1,d[0]);
    case 22: return move(0,load(r.a[1],1),8);
    case 24: return add(0,load(field(0),2));
    case 28: return write_field(d[0],0,false,2);
    default: throw std::logic_error("Unknown walk animation step");
    }
}

Step Exploration::leader() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,positive=!(r.sr&Negative);
    if(r.pc>=0x3936 && r.pc<0x3956) return walk_frame(0x3936);
    if(r.pc>=0x3956 && r.pc<0x39d0) return center_view(r.pc);
    switch(r.pc) {
    // Hide the party while the world vehicle is active. Otherwise
    // center the leader and fill the entire trail with the arrival point.
    case 0x36cc: case 0x36d2: return test(load(address(),2));
    case 0x36d0: case 0x36d6: case 0x370a: return branch(!zero);
    case 0x36d8: return move(0,load(field(0),2));
    case 0x36dc: return behavior_index();
    case 0x36de: return dispatch_offset(d[0],true);
    case 0x36e2: case 0x36ea: case 0x3752: return finish();
    case 0x36e4: return field_literal(1);
    case 0x36ec: case 0x36f0: return relative();
    case 0x36f4: case 0x36f8: {
        const U pos=field(0);
        return write_back(pos,sum(load(pos,2),8,16),false);
    }
    case 0x36fc: case 0x3724: return field_literal(4);
    case 0x3704: case 0x3754: return compare_local();
    case 0x370c: return move(4,0,32);
    case 0x370e: return move(5,0,32);
    case 0x3710: return local_point(1);
    case 0x3714: return call();
    case 0x3718: case 0x371e: return compare(d[3],literal(),16);
    case 0x371c: return branch(r.sr&Carry);
    case 0x3722: return branch(!(r.sr&(Carry|Zero)));
    case 0x372c: return copy_object();
    case 0x3732: case 0x3738: return field_literal(2);
    case 0x373e: case 0x390e: return local_point(2);
    case 0x3742: return move(0,literal());
    case 0x3746: case 0x374a: case 0x3920: return append(2,load(field(0),2),2);
    case 0x374e: return repeat(0);

    // The prison alternates the leader's appearance. Finish a step
    // already under way before considering another direction.
    case 0x375a: return branch(!zero);
    case 0x375c: return move(0,load(field(0),4),32);
    case 0x3760: case 0x3770: return field_literal(4);
    case 0x3768: {
        const U against=immediate();
        sum(d[0],against,32,true,true);
        next(true);clocks(2);
        return {};
    }
    case 0x376e: case 0x377c: return branch(zero);
    case 0x3778: return test(load(field(0),2));
    case 0x377e: case 0x3928: return adjust_word(field(0));
    case 0x3782: case 0x392c: return relative(positive);
    case 0x3786: return test(load(address(),1),8);
    case 0x378a: case 0x3792: case 0x379a: return relative(!zero);
    case 0x378e: case 0x3796: return test(load(address(),2));

    // A scripted route supplies directions in place of the pad.
    // Separate markers enter a room, advance the event or open a door.
    case 0x379e: case 0x37ac: case 0x37b6: case 0x37cc: case 0x37d8: return move(0,load(address(),2));
    case 0x37a2: return relative(zero);
    case 0x37a6: return point(1);
    case 0x37b0: return logical_shift(0,2);
    case 0x37b2: case 0x37ba: return offset(1,d[0]);
    case 0x37b4: return cursor(1,load(r.a[1],4));
    case 0x37bc: return move(0,load(r.a[1],1),8);
    case 0x37be: return branch(positive);
    case 0x37c0: case 0x37ec: case 0x37fe: return compare(d[0],literal());
    case 0x37c4: case 0x37f0: case 0x3802: return branch(!zero);
    case 0x37c6: case 0x3804: return publish(literal(),1);
    case 0x37d0: case 0x37dc: return filter(0);
    case 0x37d4: case 0x37e0: case 0x381c: case 0x382a: return publish(d[0],2);
    case 0x37e4: case 0x37f6: case 0x380a: case 0x3810: return publish(literal(),2);
    case 0x37ea: case 0x37fc: case 0x3816: case 0x3818: return finish();
    case 0x37f2: case 0x3826: return increment(1);
    case 0x381a: return logical_shift(0,8);
    case 0x3820: case 0x391a: return mask_word(true);

    // Test directions in pad order. A rejected direction can leave
    // another eligible. A particular contact on the left posts a press.
    case 0x382e: case 0x3860: case 0x3886: case 0x38aa: case 0x38e6: return call();
    case 0x3832: case 0x3838: case 0x3850: case 0x3866: case 0x3876: case 0x388c:
    case 0x389a: case 0x38c6: case 0x38d6: case 0x38ec: case 0x38fc: case 0x3908:
    case 0x3930: case 0x39d6: case 0x39dc: return field_literal(2);
    case 0x383e: return local_point(3);
    case 0x3842: return move(3,load(field(0),2));
    case 0x3846: return move(1,load(field(0),2));
    case 0x384a: case 0x3870: case 0x3894: case 0x38d0: return flag(r.a[3],literal());
    case 0x384e: case 0x3874: case 0x3898: case 0x38ae: case 0x38d4: return branch(zero);
    case 0x3856: case 0x387c: case 0x38a0: case 0x38dc: return move(4,literal());
    case 0x385a: case 0x3880: case 0x38a4: case 0x38e0: return move(5,literal());
    case 0x385e: return move(6,0,32);
    case 0x3884: return move(6,1,32);
    case 0x38a8: return move(6,2,32);
    case 0x38e4: return move(6,3,32);
    case 0x3864: case 0x388a: case 0x38b4: case 0x38bc: case 0x38ea: return branch(!zero);
    case 0x386c: case 0x38cc: return relative();
    case 0x3892: case 0x38c4: case 0x38f2: return branch(true);
    case 0x38b0: return compare(d[4],literal());
    case 0x38b6: return compare_field(1,1);
    case 0x38be: case 0x3902: return publish(literal(),2);
    case 0x38f4: case 0x39d0: return copy_object();
    case 0x38fa: case 0x39e2: return finish();
    // Store the pre-movement position in a 64-pair ring.
    case 0x3912: return offset(2,load(address(),2));
    case 0x3916: return increment(4);
    case 0x3924: return write_word(2,load(field(0),2));
    default: throw std::logic_error("Unknown leader step");
    }
}

Step Exploration::followers() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    if(r.pc>=0x3b90 && r.pc<0x3bb0) return walk_frame(0x3b90);
    switch(r.pc) {
    case 0x3aee: case 0x3af4: case 0x3b70: case 0x3b76: case 0x3b7c: return test(load(address(),2));
    case 0x3af2: case 0x3af8: case 0x3b74: return branch(!zero);
    case 0x3afa: return move(0,load(field(0),2));
    case 0x3afe: return behavior_index();
    case 0x3b00: return dispatch_offset(d[0],true);
    case 0x3b04: case 0x3b0c: case 0x3bb0: case 0x3bb8: return finish();
    case 0x3b06: return field_literal(1);
    case 0x3b0e: case 0x3b12: case 0x3b16: return relative();
    case 0x3b1a: case 0x3b20: case 0x3b8a: return field_literal(2);
    // Copy the preceding figure's pattern reference, then read the
    // leader's trail. Every 64 bytes of record distance is 16 samples.
    case 0x3b26: {
        const U pattern=load(field(0),4);
        r.output=W(pattern>>16);
        flags(pattern,32);
        store(field(0),pattern,4);
        return next();
    }
    case 0x3b2c: return move(1,load(address(),4),32);
    case 0x3b30: {
        next(true);
        const U value=sum(d[1],r.a[0],32,true);
        clocks(4);
        r.d[1]=value;
        return {};
    }
    case 0x3b32: return local_point(2);
    case 0x3b36: return move(0,load(address(),2));
    case 0x3b3a: return add(0,d[1]);
    case 0x3b3c: return filter(0);
    case 0x3b40: return offset(2,d[0]);
    case 0x3b42: return move(0,take(2,2));
    case 0x3b44: return move(1,load(r.a[2],2));
    case 0x3b46: return move(2,3,32);
    case 0x3b48: return compare(d[1],load(field(0),2),16);
    case 0x3b4c: case 0x3b5c: case 0x3b7a: case 0x3b80: return branch(zero);
    case 0x3b4e: case 0x3b5e: return branch(!(r.sr&(Carry|Zero)));
    case 0x3b50: case 0x3b60: return move(2,literal());
    case 0x3b54: return branch(true);
    case 0x3b56: return move(2,9,32);
    case 0x3b58: return compare(d[0],load(field(0),2),16);
    case 0x3b64: return write_field(d[2],0,false,2);
    case 0x3b68: return write_field(d[0],0,false,2);
    case 0x3b6c: return write_field(d[1],0,false,2);
    case 0x3b82: return adjust_word(field(0));
    case 0x3b86: return relative(!(r.sr&Negative));
    case 0x3bb2: return copy_object();
    default: throw std::logic_error("Unknown follower step");
    }
}

// A walker can be restricted to one axis. Several types have their
// own setup but share either the vertical or horizontal decision path.
Step Exploration::pace(unsigned entry,unsigned direction) {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    const unsigned stage=0x3bba+r.pc-entry;
    if(stage>=0x3d56 && stage<0x3d76) return walk_frame(entry+(0x3d56-0x3bba));
    switch(stage) {
    case 0x3bba: return test(load(field(0),1),8);
    case 0x3bbe: return branch(!zero);
    case 0x3bc0: return move(0,load(field(0),2));
    case 0x3bc4: return behavior_index();
    case 0x3bc6: return dispatch_offset(d[0],true);
    case 0x3bca: case 0x3c04: return finish();
    case 0x3bcc: case 0x3bd0: case 0x3bd4: return relative();
    case 0x3bd8: case 0x3bec: case 0x3bf2: case 0x3bfe: return field_literal(2);
    case 0x3bde: return field_literal(4);
    case 0x3be6: return copy_object();
    case 0x3bf8: return field_literal(1);

    // At the end of a pause one draw determines whether to turn,
    // try a step, or stay put. Compare the old direction first.
    case 0x3c06: case 0x3d30: case 0x3d50: return adjust_word(field(0));
    case 0x3c0a: return relative(!(r.sr&Negative));
    case 0x3c0e: return call();
    case 0x3c12: return move(5,d[0],32);
    case 0x3c14: return keep(5);
    case 0x3c18: case 0x3c30: case 0x3c48: case 0x3c60: case 0x3c84: case 0x3cd2:
        return compare_field();
    case 0x3c1e: case 0x3c36: case 0x3c4e: case 0x3c66: case 0x3c7c: case 0x3c8a:
    case 0x3c98: case 0x3cca: case 0x3cd8: case 0x3ce6: return branch(zero);
    case 0x3c20: case 0x3c38: case 0x3c50: case 0x3c68: case 0x3c78: case 0x3c7e:
    case 0x3cc6: case 0x3ccc: return compare(d[5],literal());
    case 0x3c24: case 0x3c3c: case 0x3c54: case 0x3c6c: case 0x3c82:
    case 0x3ca8: case 0x3cd0: case 0x3cf6: return branch(!zero);
    case 0x3c26: case 0x3c3e: case 0x3c56: case 0x3c6e: case 0x3c8c: case 0x3cda: return field_literal(2);
    case 0x3c2c: case 0x3c44: case 0x3c5c: case 0x3c74: case 0x3cc2: case 0x3d0e: return relative();
    // Check the displacement from home before terrain and contact.
    case 0x3c92: case 0x3ce0: return compare_field(0,1);
    case 0x3c9a: case 0x3ce8: return move(4,literal());
    case 0x3c9e: case 0x3cec: return move(5,literal());
    case 0x3ca2: return move(6,direction,32);
    case 0x3cf0: return move(6,direction+1,32);
    case 0x3ca4: case 0x3cf2: return call();
    case 0x3caa: case 0x3cb0: case 0x3cb6: case 0x3cf8: case 0x3cfe: case 0x3d04:
    case 0x3d18: case 0x3d26: case 0x3d36: case 0x3d3c: case 0x3d48: case 0x3d76:
        return field_literal(2);
    case 0x3cbc: return add_object_byte();
    case 0x3d0a: return adjust(field(0),1,false,true);
    case 0x3d12: case 0x3d20: case 0x3d42: return copy_object();
    case 0x3d1e: case 0x3d2c: case 0x3d2e: case 0x3d4e: case 0x3d7c: return finish();
    case 0x3d34: case 0x3d54: return branch(!(r.sr&Negative));
    default: throw std::logic_error("Unknown pacing step");
    }
}

// The camera follows the leader or vehicle only outside a central
// rectangle. Scripted motion can also request a scroll directly.
Step Exploration::center_view(unsigned stage) {
    switch(stage) {
    case 0x3956: case 0x395c: case 0x397a: case 0x3990: case 0x39ae: case 0x39c4:
    case 0x4a7a: case 0x4a80: case 0x4a96: case 0x4aac: case 0x4ac2: case 0x4ad8:
        return publish(literal(),2);
    case 0x3962: case 0x3996: return local_flag();
    case 0x3968: case 0x3978: case 0x398e: case 0x399c: case 0x39ac: case 0x39c2:
    case 0x4a94: case 0x4aaa: case 0x4ac0: case 0x4ad6: return branch(!(r.sr&Zero));
    case 0x396a: case 0x3972: case 0x3980: case 0x3988: case 0x399e: case 0x39a6:
    case 0x39b4: case 0x39bc: case 0x4a86: case 0x4a8e: case 0x4a9c: case 0x4aa4:
    case 0x4ab2: case 0x4aba: case 0x4ac8: case 0x4ad0: return compare_field();
    case 0x3970: case 0x39a4: case 0x4a8c: case 0x4ab8: return branch(!(r.sr&(Carry|Zero)));
    case 0x3986: case 0x39ba: case 0x4aa2: case 0x4ace: return branch(r.sr&Carry);
    case 0x39ca: case 0x4ade: return call();
    case 0x39ce: return finish();
    default: throw std::logic_error("Unknown follow camera step");
    }
}

Step Exploration::vehicle() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    if(r.pc>=0x4a7a && r.pc<0x4ae2) return center_view(r.pc);
    switch(r.pc) {
    case 0x48fa: return test(load(field(0),1),8);
    case 0x48fe: case 0x493e: return branch(!zero);
    case 0x4900: case 0x4af4: return move(0,load(field(0),2));
    case 0x4904: return behavior_index();
    case 0x4906: return dispatch_offset(d[0],true);
    case 0x490a: case 0x4968: case 0x4b16: case 0x4b26: return finish();
    case 0x490c: case 0x4910: return relative();
    // A parked vehicle has a contact box. Boarding replaces the
    // terrain rules, removes the box and requests a sound.
    case 0x4914: return field_literal(4);
    case 0x491c: case 0x4928: case 0x4934: case 0x4956: case 0x495c: return field_literal(2);
    case 0x4922: case 0x4940: return field_literal(1);
    case 0x492e: case 0x4a74: return publish(literal(),2);
    case 0x493a: return test(load(address(),1),8);
    case 0x4946: case 0x4978: case 0x4980: return test(load(address(),2));
    case 0x494a: case 0x496e: return branch(zero);
    case 0x494c: return point(1);
    case 0x4952: return publish(r.a[1],4);
    case 0x4962: return publish(literal(),1);
    case 0x496a: return test(load(field(0),2));
    case 0x4970: case 0x4af8: return adjust_word(field(0));
    case 0x4974: case 0x4afc: return relative(!(r.sr&Negative));
    case 0x497c: case 0x4984: return relative(!zero);

    // Check both corners of the new edge before advancing two pixels.
    case 0x4988: case 0x498e: case 0x49a6: case 0x49c8: case 0x49d8: case 0x49fa:
    case 0x4a08: case 0x4a2a: case 0x4a3a: case 0x4a5c: case 0x4a6e: return field_literal(2);
    case 0x4994: return local_point(3);
    case 0x4998: return move(3,load(field(0),2));
    case 0x499c: return move(1,load(field(0),2));
    case 0x49a0: case 0x49d2: case 0x4a02: case 0x4a34: return flag(r.a[3],literal());
    case 0x49a4: case 0x49d6: case 0x4a06: case 0x4a38: return branch(zero);
    case 0x49ac: case 0x49ba: case 0x49de: case 0x49ec: case 0x4a0e: case 0x4a1c:
    case 0x4a40: case 0x4a4e: return move(4,literal());
    case 0x49b0: case 0x49be: case 0x49e2: case 0x49f0: case 0x4a12: case 0x4a20:
    case 0x4a44: case 0x4a52: return move(5,literal());
    case 0x49b4: case 0x49c2: case 0x49e6: case 0x49f4: case 0x4a16: case 0x4a24:
    case 0x4a48: case 0x4a56: return call();
    case 0x49b8: case 0x49c6: case 0x49ea: case 0x49f8: case 0x4a1a: case 0x4a28:
    case 0x4a4c: case 0x4a5a: return branch(!zero);
    case 0x49ce: case 0x4a30: case 0x4a6a: return relative();
    case 0x4a00: case 0x4a62: return branch(true);
    case 0x4a64: return copy_object();

    // Mirror the vehicle position into the leader for encounters and
    // exits. When a panel is open only the animation keeps running.
    case 0x4ae2: case 0x4ae8: case 0x4aee: return copy_local();
    case 0x4b00: case 0x4b1a: case 0x4b20: return field_literal(2);
    case 0x4b06: return adjust_word(field(0),false);
    case 0x4b0a: return filter(0);
    case 0x4b0e: return add(0,load(field(0),2));
    case 0x4b12: return write_field(d[0],0,false,2);
    case 0x4b18: return local_call();
    default: throw std::logic_error("Unknown vehicle step");
    }
}

Step Exploration::scenery() {
    const auto& d=r.d;
    // Three delayed motions share a sequence with separate timings.
    const U stage=r.pc<0x4cc0 ? 0x4b28+(r.pc-0x4b28)%0x88 : r.pc;
    switch(stage) {
    case 0x4b28: case 0x4cc0: return move(0,load(field(0),2));
    case 0x4b2c: case 0x4cc4: return behavior_index();
    case 0x4b2e: case 0x4cc6: return dispatch_offset(d[0],true);
    case 0x4b32: case 0x4b76: case 0x4ba4: case 0x4bac: case 0x4bae:
    case 0x4cca: case 0x4cfa: return finish();
    case 0x4b34: case 0x4b38: case 0x4b3c: case 0x4ccc: return relative();
    case 0x4b40: case 0x4b4e: case 0x4b5a: case 0x4b60: case 0x4b70: case 0x4b84:
    case 0x4b8a: case 0x4b98: case 0x4b9e: case 0x4ba6: case 0x4cd0: case 0x4ce4:
    case 0x4cf4: return field_literal(2);
    case 0x4b46: case 0x4cd6: return field_literal(4);
    case 0x4b54: case 0x4cde: return copy_object();
    case 0x4b66: case 0x4cea: return move(0,load(address(),1),8);
    case 0x4b6a: case 0x4cee: return compare(d[0],literal());
    case 0x4b6e: case 0x4b96: case 0x4cf2: return branch(!(r.sr&Zero));
    case 0x4b78: case 0x4b7e: return adjust_word(field(0));
    case 0x4b7c: case 0x4b82: return branch(!(r.sr&Negative));
    case 0x4b90: return compare_field();
    default: throw std::logic_error("Unknown moving scenery step");
    }
}

// Three two-axis behaviors use the same kind of record. They have
// different turn choices, reach, home limits and pauses. In particular
// one tests the farther block first, before checking the next step.
Step Exploration::wander() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    if(r.pc>=0x4260 && r.pc<0x4280) return walk_frame(0x4260);
    if(r.pc>=0x4522 && r.pc<0x4542) return walk_frame(0x4522);
    if(r.pc>=0x47a2 && r.pc<0x47c2) return walk_frame(0x47a2);
    switch(r.pc) {
    // Visibility, phase dispatch and initial record fields.
    case 0x3fda: case 0x4288: case 0x454e: return test(load(field(0),1),8);
    case 0x3fde: case 0x428c: case 0x4552: return branch(!zero);
    case 0x3fe0: case 0x428e: case 0x42d8: case 0x4554: return move(0,load(field(0),2));
    case 0x3fe4: case 0x4292: case 0x4558: return behavior_index();
    case 0x3fe6: case 0x4294: case 0x455a: return dispatch_offset(d[0],true);
    case 0x3fec: case 0x3ff0: case 0x3ff4: case 0x429a: case 0x429e:
    case 0x42a2: case 0x4560: case 0x4564: case 0x4568: return relative();
    case 0x3ffe: case 0x42ac: case 0x4572: return field_literal(4);
    case 0x4018: case 0x401e: case 0x42c6: case 0x42cc: case 0x42f0:
    case 0x458c: case 0x4592: return field_literal(1);
    case 0x3ff8: case 0x400c: case 0x4012: case 0x4024: case 0x42a6: case 0x42ba:
    case 0x42c0: case 0x42d2: case 0x456c: case 0x4580: case 0x4586: case 0x4598:
        return field_literal(2);
    case 0x42dc: case 0x42e2: return compare(d[0],literal(),16);
    case 0x42e8: return compare_panel_key();

    // A draw is made only after the pause runs out. Keep the low
    // selection bits and the old facing until the appropriate test.
    case 0x402c: case 0x4234: case 0x425a: case 0x42f8: case 0x44f6: case 0x451c:
    case 0x45a0: case 0x475c: case 0x4784: case 0x4796: return adjust_word(field(0));
    case 0x4030: case 0x42fc: case 0x45a4: return relative(!(r.sr&Negative));
    case 0x4034: case 0x4300: case 0x45a8: return call();
    case 0x4038: case 0x4304: case 0x45ac: return move(5,d[0],32);
    case 0x403a: case 0x4306: case 0x45ae: return keep(5);
    case 0x4046: case 0x405e: case 0x4078: case 0x4090: case 0x40a0: case 0x40a6:
    case 0x4104: case 0x410a: case 0x4158: case 0x415e: case 0x41bc: case 0x41c2:
    case 0x431a: case 0x433a: case 0x4354: case 0x436c: case 0x437c: case 0x4382:
    case 0x43da: case 0x43e0: case 0x4438: case 0x443e: case 0x448c: case 0x4492:
    case 0x45ba: case 0x45d2: case 0x45ec: case 0x4604: case 0x461c: case 0x4668:
    case 0x46b4: case 0x4700: return compare(d[5],literal());
    case 0x403e: case 0x4056: case 0x4070: case 0x4088: case 0x40ac: case 0x4112:
    case 0x4164: case 0x41c8: case 0x430a: case 0x4312: case 0x432a: case 0x4332:
    case 0x434c: case 0x4364: case 0x4388: case 0x4392: case 0x43e8: case 0x43f2:
    case 0x4444: case 0x4498: case 0x45b2: case 0x45ca: case 0x45e4: case 0x45fc:
    case 0x4614: case 0x4660: case 0x46ac: case 0x46f8: case 0x4774: case 0x477c:
        return compare_field();
    case 0x404c: case 0x4066: case 0x407e: case 0x4096: case 0x40b6: case 0x411c:
    case 0x4190: case 0x41ee: case 0x4320: case 0x4342: case 0x435a: case 0x4372:
    case 0x439c: case 0x43fc: case 0x444e: case 0x44a0: case 0x45c0: case 0x45da:
    case 0x45f2: case 0x460a: return field_literal(2);

    // Displacement limits and contact tests, with independent counters
    // for the two directions of each axis.
    case 0x40bc: case 0x4122: case 0x4196: case 0x41f4: case 0x43a2: case 0x4402:
    case 0x4454: case 0x44a6: case 0x4622: case 0x4670: case 0x46ba: case 0x4706:
        return compare_field(0,1);
    case 0x40c6: case 0x40d6: case 0x412c: case 0x416e: case 0x417e: case 0x41d0:
    case 0x41de: case 0x43ac: case 0x440c: case 0x445e: case 0x44ae: case 0x462c:
    case 0x467a: case 0x46c4: case 0x470e: return move(4,literal());
    case 0x40ca: case 0x40da: case 0x4130: case 0x4172: case 0x4182: case 0x41d4:
    case 0x41e2: case 0x43b0: case 0x4410: case 0x4462: case 0x44b2: case 0x4630:
    case 0x467e: case 0x46c8: case 0x4712: return move(5,literal());
    case 0x40de: case 0x43b4: case 0x4634: return move(6,0,32);
    case 0x4134: case 0x4414: case 0x4682: return move(6,1,32);
    case 0x4186: case 0x4466: case 0x46cc: return move(6,2,32);
    case 0x41e6: case 0x44b6: case 0x4716: return move(6,3,32);
    case 0x40ce: case 0x40e0: case 0x4136: case 0x4176: case 0x4188: case 0x41d8:
    case 0x41e8: case 0x43b6: case 0x4416: case 0x4468: case 0x44b8: case 0x4636:
    case 0x4684: case 0x46ce: case 0x4718: return call();
    case 0x40fa: case 0x41b2: case 0x43d0: case 0x4482: case 0x4656: case 0x46ee:
        return add_object_byte();
    case 0x4150: case 0x420e: case 0x4430: case 0x44d0: case 0x46a4: case 0x4736:
        return adjust(field(0),1,false,true);

    // Set speed and animation, then switch back to the waiting
    // state when the last pixel has been covered.
    case 0x40e8: case 0x40ee: case 0x40f4: case 0x413e: case 0x4144: case 0x414a:
    case 0x41a0: case 0x41a6: case 0x41ac: case 0x41fc: case 0x4202: case 0x4208:
    case 0x421c: case 0x422a: case 0x423a: case 0x4240: case 0x4246: case 0x4252:
    case 0x4280: case 0x43be: case 0x43c4: case 0x43ca: case 0x441e: case 0x4424:
    case 0x442a: case 0x4470: case 0x4476: case 0x447c: case 0x44be: case 0x44c4:
    case 0x44ca: case 0x44de: case 0x44ec: case 0x44fc: case 0x4502: case 0x4508:
    case 0x4514: case 0x4542: case 0x463e: case 0x4644: case 0x464a: case 0x4650:
    case 0x468c: case 0x4692: case 0x4698: case 0x469e: case 0x46d6: case 0x46dc:
    case 0x46e2: case 0x46e8: case 0x471e: case 0x4724: case 0x472a: case 0x4730:
    case 0x4744: case 0x4752: case 0x4762: case 0x4768: case 0x476e: case 0x478e:
    case 0x479c: return field_literal(2);
    case 0x4006: case 0x4216: case 0x4224: case 0x424c: case 0x42b4: case 0x44d8:
    case 0x44e6: case 0x450e: case 0x457a: case 0x473e: case 0x474c: case 0x4788:
        return copy_object();

    // The short and long branches have distinct fetch boundaries.
    case 0x4044: case 0x405c: case 0x4076: case 0x408e: case 0x40a4: case 0x4108:
    case 0x415c: case 0x41c0: case 0x41ce: case 0x41fa: case 0x42e0: case 0x4310:
    case 0x4318: case 0x4330: case 0x4338: case 0x4352: case 0x436a: case 0x4380:
    case 0x43de: case 0x443c: case 0x4490: case 0x449e: case 0x44ac: case 0x45b8:
    case 0x45d0: case 0x45ea: case 0x4602: case 0x461a: case 0x4666: case 0x46b2:
    case 0x46fe: case 0x470c: case 0x477a: return branch(zero);
    case 0x40b2: case 0x40c2: case 0x4118: case 0x4128: case 0x416a: case 0x419c:
    case 0x438e: case 0x4398: case 0x43a8: case 0x43ee: case 0x43f8: case 0x4408:
    case 0x444a: case 0x445a: case 0x4628: case 0x4676: case 0x46c0: return relative(zero);
    case 0x404a: case 0x407c: case 0x4094: case 0x40aa: case 0x4162: case 0x41c6:
    case 0x41dc: case 0x41ec: case 0x42e6: case 0x42ee: case 0x431e: case 0x4358:
    case 0x4370: case 0x4386: case 0x4442: case 0x4496: case 0x44bc: case 0x45be:
    case 0x45f0: case 0x4608: case 0x4620: case 0x46b8: case 0x4704: case 0x471c:
    case 0x4782: return branch(!zero);
    case 0x4062: case 0x40d2: case 0x40e4: case 0x410e: case 0x413a: case 0x417a:
    case 0x418c: case 0x433e: case 0x43ba: case 0x43e4: case 0x441a: case 0x446c:
    case 0x45d6: case 0x463a: case 0x466c: case 0x4688: case 0x46d2: return relative(!zero);
    case 0x4238: case 0x425e: case 0x44fa: case 0x4520: case 0x4760: case 0x479a:
        return branch(!(r.sr&Negative));
    case 0x4052: case 0x406c: case 0x4084: case 0x409c: case 0x4100: case 0x4154:
    case 0x41b8: case 0x4212: case 0x4326: case 0x4348: case 0x4360: case 0x4378:
    case 0x43d6: case 0x4434: case 0x4488: case 0x44d4: case 0x45c6: case 0x45e0:
    case 0x45f8: case 0x4610: case 0x465c: case 0x46a8: case 0x46f4: case 0x473a: return relative();
    case 0x3fea: case 0x402a: case 0x4222: case 0x4230: case 0x4232: case 0x4258:
    case 0x4286: case 0x4298: case 0x42f6: case 0x44e4: case 0x44f2: case 0x44f4:
    case 0x451a: case 0x4548: case 0x455e: case 0x459e: case 0x474a: case 0x4758:
    case 0x475a: case 0x4794: case 0x47c2: case 0x47c4: return finish();
    default: throw std::logic_error("Unknown wandering character step");
    }
}
} // namespace psii::timing
