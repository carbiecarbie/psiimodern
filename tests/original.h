// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/machine.h"
#include "check.h"

namespace psii {
// No player switch can select the reference lane.
struct Original {
    // A zero-filled synthetic bus with only the reset vectors supplied.
    // No cartridge program or accepted identity is needed for stack tests.
    static Cartridge empty_cartridge() {
        Bytes data(0x12000);
        auto vector=[&](unsigned at,unsigned value) {
            for(unsigned i=0;i<4;++i) data[at+i]=value>>(24-8*i);
        };
        vector(0,0xfffe00);
        vector(4,0x206);
        return Cartridge(std::move(data),{});
    }
    // Test structural guards independently of the snapshot identity
    // check. Only a test can make deliberately bad frames agree
    // with the saved copy. Leave CPU and sound captures untouched.
    static void match_frames(Snapshot& s) {
        s.captured_stack=s.progress.stack;
        s.captured_depth=s.progress.depth;
    }
    // A synthetic CPU cannot inherit the suspended wait or interrupt
    // from a live frame used as its peripheral starting condition.
    // Only use this when supplying a new CPU, never on a restore test.
    static void replace_main(Snapshot& image,MainCpu& source) {
        image.cpu=source.checkpoint();
        image.captured_cpu=image.cpu;
        image.progress.stack={};
        image.progress.depth=0;
        image.captured_stack={};
        image.captured_depth=0;
        image.nested.clear();
        // The replacement CPU has executed none of the donor's calls.
        image.counts={};
        image.reset_entry=false;
    }
    // Start a new directed case while accumulating coverage over the
    // series. A real rewind must retain the checkpoint's own counts.
    static void begin_case(Snapshot& image,MainCpu& source,const Machine& lane) {
        replace_main(image,source);
        image.counts=lane.executions();
    }
    // How a lane executes. A checkpoint does not contain any of it, so a
    // lane rebuilt with the wrong mode can still agree with the others.
    struct Mode {
        bool original,single,reference,watched,worker,synchronous;
        bool operator==(const Mode&) const = default;
    };
    static Mode mode(const Machine& m) {
        return {m.original,m.single_phase,!m.s.sound.native,m.watch!=nullptr,
                m.board!=nullptr,m.config.synchronous};
    }
    // All of a checkpoint, with the private copies that guard a restore.
    static bool same(const Snapshot& a,const Snapshot& b) {
        return a.progress==b.progress && a.state==b.state && a.cpu==b.cpu &&
               a.captured_stack==b.captured_stack && a.captured_depth==b.captured_depth &&
               a.nested==b.nested && a.counts==b.counts && a.reset_entry==b.reset_entry &&
               a.captured_cpu==b.captured_cpu && a.capturedDrums==b.capturedDrums &&
               a.capturedProgram==b.capturedProgram &&
               a.capturedSoundStack==b.capturedSoundStack && a.nativeDrums==b.nativeDrums;
    }
    static void audit_single(Machine& m,DrumAudit* audit) {
        CHECK(!m.time() && !m.board);
        m.config.audit=audit;
    }
    static void disturb_upload(Machine& m,unsigned byte) {
        CHECK(m.main().getPC()==0x5dde && m.main().getA(1)==0xa00000+byte);
        m.sync_board(m.time());
        CHECK(m.s.sound.pins.grant && byte<6830);
        m.s.sound.ram[byte]^=1;
    }
    static void damage_worker(Machine& m,unsigned fault) {
        CHECK(m.board && m.s.sound.native);
        m.sync_board(m.time());
        auto& d=m.s.sound.drums;
        d={};
        d.elapsed=1;
        if(fault<2) {
            d.tick=4;
            d.falling=true;
            if(fault==0) d.site=42;
            else d.pc=9;
        } else {
            CHECK(fault==2);
            d.address=0x2000;
            d.cycle=Drums::Cycle::Write;
            d.length=3;
            d.tick=2;
            d.out=1;
        }
        m.s.sound.pins.reset=false;
    }
    static void corrupt_loader_byte(Machine& m) {
        CHECK(m.main().getPC()==0x5ddc && m.main().getA(1)==0xa00000);
        m.cpu.setD(1,m.main().getD(1)^1);
    }
    static void unapproved_write(Machine& m) {
        CHECK(m.instruction()==0x5dde && m.s.sound.pins.grant);
        m.devices({0xa02000,m.cartridge.byte(0xbdc2a),1,5,true});
    }
    static void reference_drums(Machine& m) {
        CHECK(!m.time() && !m.board);
        m.s.sound.native=false;
    }
    // Directed music probes supply the main processor at a routine
    // entry, without a boot sequence. Install only the real upload from
    // this machine's cartridge and retain its own power-on state.
    static void prepare_upload(Machine& m,Snapshot& snap,const Cartridge& cart,bool reference) {
        auto& b=snap.state.sound;
        if(b.drums.elapsed || b.cpu.checkpoint().core.cycle) {
            // Some selectors chain a second directed 68000 call after
            // the first. Keep the board's own unmodified continuation.
            auto previous=std::make_unique<Snapshot>();
            m.checkpoint(*previous);
            CHECK(b.native==!reference && b==previous->state.sound);
            snap.nativeDrums=previous->nativeDrums;
            snap.capturedProgram=previous->capturedProgram;
            snap.capturedSoundStack=previous->capturedSoundStack;
            snap.capturedDrums=previous->capturedDrums;
            return;
        }
        CHECK(b.drums==Drums{} && !b.cpu.checkpoint().core.cycle);
        snap.nativeDrums=b.native=!reference;
        for(unsigned i=0;i<6830;++i) {
            b.ram[i]=cart.byte(0xbdc2a+i);
            if(i<snap.capturedProgram.size()) snap.capturedProgram[i]=b.ram[i];
        }
    }
    // Construct a CPU whose low byte is wrong, without tripping the
    // independent check for changes to the serialized processor.
    static void selection_byte(Snapshot& s,MainCpu& source,unsigned reg,unsigned value) {
        source.restore(s.cpu);
        source.setD(reg,(source.getD(reg)&0xffffff00)|value);
        s.cpu=source.checkpoint();
        s.captured_cpu=s.cpu;
    }
    static void object_register(Snapshot& s,MainCpu& source,bool address,unsigned value) {
        source.restore(s.cpu);
        if(address) source.setA(0,value);
        else source.setD(0,value);
        s.cpu=source.checkpoint();
        s.captured_cpu=s.cpu;
    }
    // For directed town fixtures. Keep the recorded call stack so
    // the test reaches the register and selector checks.
    static void desk_registers(Snapshot& s,MainCpu& source) {
        s.cpu=source.checkpoint();
        s.captured_cpu=s.cpu;
    }
    static void change_wait_byte(Machine& m) {
        m.s.ram[0xf62a]^=1;
    }
    static void awaiting_publication(Machine& m,const Image& pending) {
        CHECK(consistent(pending));
        m.pending=pending;
    }
    // A directed fixture can start at a real routine entry without
    // executing a caller. The player has no source for these entries.
    static void directed_entry(Machine& m,bool interior=false) {
        auto pc=m.main().getPC();
        if(m.original || !region(pc)) return;
        CHECK(!m.progress.depth && (interior || identity(region(pc)->owner)==pc));
        m.directed=true;
        unsigned sp=m.main().getISP();
        m.start_frame(0,pc,sp,m.state().longword(sp),FrameKind::Converted);
    }
    static void permit_directed_restore(Machine& m) { m.directed=true; }
    // A probe inside a called routine whose return is itself native
    // needs both physical slots, including the enclosing caller.
    static void directed_child(Machine& m,unsigned caller) {
        if(m.original) return;
        if(caller==field_exit.caller) {
            const auto sp=m.main().getISP(),pc=m.main().getPC();
            CHECK(!m.progress.depth && field_exit.in_mode(pc));
            m.directed=true;
            m.progress.push({FrameKind::Root,Routine::Boot,{},0,0x206,0x2ac,0,sp+4,0,sp+4});
            ++m.counts.entries[unsigned(Routine::Boot)];
            m.start_frame(caller,field_exit.slot,sp,0x2ac,FrameKind::Converted);
            m.progress.top().pc=pc;
            m.check_destination(true);
            return;
        }
        const auto link=region(caller);
        CHECK(!m.progress.depth && link && link->flow==Flow::Call && !link->slots);
        m.directed=true;
        unsigned sp=m.main().getISP(),resume=m.state().longword(sp);
        CHECK(resume==caller+link->size && region(resume)->owner==link->owner);
        m.start_frame(0,resume,sp+4,m.state().longword(sp+4),FrameKind::Converted);
        m.progress.top().next_sp=sp+4;
        auto kind=region(link->target)?FrameKind::Converted:FrameKind::Helper;
        m.start_frame(caller,link->target,sp,resume,kind);
        m.progress.top().pc=m.main().getPC();
        m.check_destination(true);
    }
    static void draw_caller(Machine& m,unsigned pc) {
        CHECK(pc>=0xff8000 && pc<0xff8100);
        m.work_call=Entry{pc,0x6b98,pc+6,Flow::Call};
    }
    static void main_only(Machine& m) {
        CHECK(!m.time());
        m.original=true;
    }
    static void select(Machine& m) {
        main_only(m);
        reference_drums(m);
    }
};
} // namespace psii
