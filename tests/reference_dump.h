// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/machine.h"
#include "drum_view.h"
#include "reference_layout.h"
#include "check.h"
#include <cstring>
#include <filesystem>
#include <fstream>

namespace reference {
class Dump {
    std::vector<char> out_buf;
    std::filesystem::path name;
    std::ofstream file;
    Memory previous{}, image{};
    std::vector<Row> main_rows, board_rows;
    void flush_buf() {
        if(!out_buf.empty()) {
            file.write(out_buf.data(),static_cast<std::streamsize>(out_buf.size()));
            out_buf.clear();
        }
    }
    void put_bytes(const void* data,std::size_t n) {
        if(out_buf.size()+n>out_buf.capacity()) flush_buf();
        if(n>out_buf.capacity()) {
            file.write(static_cast<const char*>(data),static_cast<std::streamsize>(n));
            return;
        }
        const auto* p=static_cast<const char*>(data);
        out_buf.insert(out_buf.end(),p,p+n);
    }
    template<class T> void put(const T& x) {
        put_bytes(&x,sizeof x);
    }
    void flush_rows() {
        std::size_t i=0,j=0;
        while(i<main_rows.size() && j<board_rows.size()) {
            const auto& a=main_rows[i];
            const auto& b=board_rows[j];
            const bool video=a.tag=='V' || a.tag=='D';
            if(a.time<b.time || (a.time==b.time && video)) put(main_rows[i++]);
            else put(board_rows[j++]);
        }
        while(i<main_rows.size()) put(main_rows[i++]);
        while(j<board_rows.size()) put(board_rows[j++]);
        main_rows.clear();
        board_rows.clear();
    }
    template<class T> void store(unsigned at,const T& x) {
        std::memcpy(image.data()+at,x.data(),sizeof x);
    }
    void state(const psii::Machine& m,unsigned id,bool boot) {
        flush_rows();
        const auto& s=m.state();
        const auto& v=s.video;
        // A latch can fall inside converted work. Moira's own registers
        // remain at entry until that instruction commits. The public
        // snapshot follows the active registers on either execution path.
        const auto cpu=m.main().registers();
        const auto& pins=s.sound.pins;
        put(Row{m.time(),U32(boot?'S':'F'),id,
                boot?0u:v.columns(),boot?0u:v.lines(),s.ports.buttons,cpu.pc});
        // Architectural observations only. During active execution these
        // can be partway through an instruction on either processor.
        Vector words{};
        for(unsigned i=0;i<8;++i) words[i]=cpu.d[i];
        for(unsigned i=0;i<7;++i) words[8+i]=cpu.a[i];
        words[15]=(cpu.sr&0x2000) ? cpu.ssp : cpu.usp;
        words[16]=cpu.pc; words[17]=cpu.sr;
        words[18]=cpu.usp; words[19]=cpu.ssp;
        const unsigned pairs[]{RFP_PC,RFP_SP,RFP_AF,RFP_BC,RFP_DE,RFP_HL,RFP_IX,
            RFP_IY,RFP_WZ,RFP_AF2,RFP_BC2,RFP_DE2,RFP_HL2};
        auto storeDrums=[&](const auto& z) {
            for(unsigned i=0;i<13;++i) words[20+i]=z.rf[pairs[i]];
            words[33]=z.reg_i; words[34]=z.reg_r; words[35]=z.im;
            words[36]=z.iff1; words[37]=z.iff2; words[38]=z.halted;
        };
        if(s.sound.native) storeDrums(drum_test::registers(s.sound.drums));
        else storeDrums(s.sound.cpu.checkpoint().core);
        // No corresponding local bank or native batched counters at 39..41.
        words[42]=v.row; words[43]=v.slot;
        words[44]=pins.reset; words[45]=pins.request; words[46]=pins.grant;
        words[47]=s.ports.read(0);
        put(words);
        store(wram,s.ram); store(zram,s.sound.ram); store(vram,v.ram);
        store(cram,v.palette); store(vsram,v.scroll); store(registers,v.reg);
        store(save,s.image); store(sat,v.sprite_cache); store(picture,v.image);
        for(unsigned i=0;i<image.size();i+=page) {
            if(std::memcmp(image.data()+i,previous.data()+i,page)==0) continue;
            put(Word(i/page));
            put_bytes(image.data()+i,page);
            std::memcpy(previous.data()+i,image.data()+i,page);
        }
        put(no_page);
    }
    static U32 beam(const psii::Video& v) {
        return (v.row<<16)|(v.reg[1]<<8)|v.slot;
    }
public:
    Dump(const std::filesystem::path& path,const psii::Machine& m) {
        CHECK(!std::filesystem::exists(path));
        out_buf.reserve(1<<20);
        main_rows.reserve(4096);
        board_rows.reserve(4096);
        file.exceptions(std::ios::failbit | std::ios::badbit);
        file.open(path,std::ios::binary);
        name=path;
        put(magic);
        state(m,0,true);
    }
    // Continue a copy of another stream after its last whole instruction.
    // Rows still waiting for the next frame and the last written pages come
    // along. The startup record is already in the copied bytes.
    Dump(const std::filesystem::path& path,Dump& donor)
        :previous(donor.previous),image(donor.image),main_rows(donor.main_rows),board_rows(donor.board_rows) {
        CHECK(!std::filesystem::exists(path));
        donor.flush_buf();
        donor.file.flush();
        CHECK(std::filesystem::copy_file(donor.name,path));
        out_buf.reserve(1<<20);
        main_rows.reserve(4096);
        board_rows.reserve(4096);
        file.exceptions(std::ios::failbit | std::ios::badbit);
        file.open(path,std::ios::binary | std::ios::app);
        name=path;
    }
    // The pending work of a new copy must equal its donor's.
    bool pending(const Dump& donor) const {
        auto equal=[](const std::vector<Row>& a,const std::vector<Row>& b) {
            return a.size()==b.size() && (a.empty() || !std::memcmp(a.data(),b.data(),a.size()*sizeof(Row)));
        };
        return previous==donor.previous && image==donor.image && out_buf.empty() && donor.out_buf.empty() &&
               equal(main_rows,donor.main_rows) && equal(board_rows,donor.board_rows) &&
               std::filesystem::file_size(name)==std::filesystem::file_size(donor.name);
    }
    void close() { flush_rows(); flush_buf(); file.close(); }
    void frame(const psii::Machine& m,unsigned index) { state(m,index,false); }
    void entry(const psii::Machine& m) {
        const auto cpu=m.main().registers();
        const auto& s=m.state();
        main_rows.push_back(Row{m.time(),'K',m.instruction(),cpu.ssp,cpu.sr,
                s.byte(0xf600),s.word(0xf63a)});
    }
    void access(const psii::Machine& m,const psii::MainCycle& op) {
        // Same visibility as trace.h, implemented against the local bus.
        unsigned a=op.address&0xffffff;
        if(a>=0xe00000) {
            a|=0xff0000;
            if(!op.write || a<0xfff5fd || a>0xfff63b) return;
        } else if(a<0xc0000 && !op.write && (a<8 || a>=256 || op.width==1)) return;
        else if(a>=0xa00000 && a<0xa04000 && (a&8191)+op.width<=6830) return;
        else if(a>=0xc00020) return;
        const_cast<psii::Machine&>(m).synchronize();
        main_rows.push_back(Row{m.time(),U32(op.write?'W':'R'),m.instruction(),a,op.width,
                U32(op.value)&(op.width==1?255u:65535u),beam(m.live_video())});
    }
    void sound(const psii::Machine& m,const psii::SoundAccess& op) {
        if(op.main || (op.address<0x4000 && (op.address&8191)<6830)) return;
        auto& board=m.live_sound();
        U32 pc=board.native?board.drums.pc:board.cpu.checkpoint().core.rf[RFP_PC];
        board_rows.push_back(Row{m.time(),U32(op.write?'Z':'z'),pc,
                op.address,1,op.value,0});
    }
    void sound_at(psii::Time t,const psii::SoundAccess& op,U32 pc) {
        if(op.main || (op.address<0x4000 && (op.address&8191)<6830)) return;
        board_rows.push_back(Row{t,U32(op.write?'Z':'z'),pc,
                op.address,1,op.value,0});
    }
    void grant(const psii::Machine& m,bool held) {
        const auto& p=m.live_sound().pins;
        board_rows.push_back(Row{m.time(),'G',0,p.request,p.reset,held,m.instruction()});
    }
    void grant_at(const psii::Machine& m,psii::Time t,bool held) {
        const auto& p=m.live_sound().pins;
        board_rows.push_back(Row{t,'G',0,p.request,p.reset,held,m.instruction()});
    }
    void video(const psii::Machine& m,psii::VideoEvent e) {
        const auto& v=m.live_video();
        if(e.kind==psii::VideoEvent::Interrupt)
            main_rows.push_back(Row{m.time(),'V',m.instruction(),0,m.main().registers().sr,0,beam(v)});
        if(e.kind==psii::VideoEvent::BusRequest || e.kind==psii::VideoEvent::Fill) {
            const unsigned source=v.reg[21]+(v.reg[22]<<8)+(v.reg[23]<<16);
            main_rows.push_back(Row{m.time(),'D',m.instruction(),source,v.address,
                    v.length()|(v.command<<16),beam(v)});
        }
    }
};
} // namespace reference
