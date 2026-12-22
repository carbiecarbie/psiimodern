// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "frame.h"
#include "../original.h"
#include <set>
#include <tuple>

namespace verification {

struct EdgeSet {
    static constexpr std::uint64_t empty=~std::uint64_t(0);
    std::vector<std::uint64_t> table;
    std::size_t count{};
    EdgeSet() : table(4096,empty) {}
    void insert(unsigned from,unsigned to) {
        const std::uint64_t key=(std::uint64_t(from)<<32)|to;
        if(count*2>=table.size()) grow();
        std::size_t mask=table.size()-1;
        std::size_t i=static_cast<std::size_t>((key^(key>>23))*11400714819323198485ull)&mask;
        for(;;i=(i+1)&mask) {
            if(table[i]==key) return;
            if(table[i]==empty) { table[i]=key; ++count; return; }
        }
    }
    void grow() {
        std::vector<std::uint64_t> next(table.size()*2,empty);
        std::size_t mask=next.size()-1;
        for(auto key:table) if(key!=empty) {
            std::size_t i=static_cast<std::size_t>((key^(key>>23))*11400714819323198485ull)&mask;
            while(next[i]!=empty) i=(i+1)&mask;
            next[i]=key;
        }
        table.swap(next);
    }
    std::vector<std::pair<unsigned,unsigned>> sorted() const {
        std::vector<std::pair<unsigned,unsigned>> out;
        out.reserve(count);
        for(auto key:table) if(key!=empty)
            out.emplace_back(static_cast<unsigned>(key>>32),static_cast<unsigned>(key));
        std::sort(out.begin(),out.end());
        return out;
    }
    bool operator==(const EdgeSet& other) const { return count==other.count && sorted()==other.sorted(); }
};

// Every counter that accumulates from power-on. A branched route copies this
// whole. Put a new running counter here, and in differs() below, never
// directly in Pass. The ledger does not contain these values.
struct Observed {
    EdgeSet edges;
    // Separate observer counts. A set of edges alone loses a repeated
    // return to the same reader, including the rare fifth caller.
    std::array<Time,owner_count> retired{};
    std::map<std::pair<unsigned,unsigned>,Time> transfers;
    std::map<std::pair<unsigned,unsigned>,Time> interrupts;
    std::map<unsigned,Time> destinations;
    // Data actually read by the producer of each frame selector. A
    // level-six update can run between that read and the transfer.
    struct SelectedTable {
        std::unique_ptr<std::array<int,65536>> slots;
        SelectedTable() : slots(std::make_unique<std::array<int,65536>>()) { slots->fill(-1); }
        SelectedTable(const SelectedTable& other)
            : slots(std::make_unique<std::array<int,65536>>(*other.slots)) {}
        SelectedTable& operator=(const SelectedTable& other) { *slots=*other.slots; return *this; }
        void set(unsigned pc,unsigned value) { (*slots)[pc&65535]=static_cast<int>(value); }
        bool contains(unsigned pc) const { return pc<65536 && (*slots)[pc]>=0; }
        unsigned at(unsigned pc) const { CHECK(contains(pc)); return static_cast<unsigned>((*slots)[pc]); }
        bool operator==(const SelectedTable& other) const { return *slots==*other.slots; }
    } selected;
    std::map<std::tuple<unsigned,unsigned,unsigned>,Time> choices;
    std::map<std::pair<unsigned,unsigned>,Time> requests;
    Progress at_latch;
    // Name the first difference. The structured binding fails to compile
    // when a member is added without being compared here.
    const char* differs(const Observed& other) const {
        const auto& [a,b,c,d,e,f,g,h,i]=*this;
        const auto& [a2,b2,c2,d2,e2,f2,g2,h2,i2]=other;
        return !(a==a2) ? "edges" : b!=b2 ? "retirements" : c!=c2 ? "transfers" :
               d!=d2 ? "interrupts" : e!=e2 ? "destinations" : !(f==f2) ? "selector values" :
               g!=g2 ? "choices" : h!=h2 ? "requests" : i!=i2 ? "latch position" : nullptr;
    }
};

// Each instance owns its own processor, save store and event buffers.
// The third instance has no bus observer. Keep its sample stream too.
struct Pass final : Output, Observer, BoardObserver, Observed {
    const Cartridge& rom;
    SaveStore store;
    const Replay& pad;
    bool trace,reference;
    std::vector<Retired> history;
    void completed(const Machine& m,unsigned pc,Routine actual,bool irq) override {
        const Site* body=region(pc);
        if(actual!=(!reference && !irq && body ? body->owner : Routine::None))
            throw std::logic_error("Missing or unexpected converted step");
        if(irq && !reference) {
            CHECK(m.main().getPC()==vertical_entry);
            ++interrupts[{pc,vertical_entry}];
            ++destinations[vertical_entry];
        }
        // Each detailed machine observes its own retirements and selector
        // reads. The original has no registered counts to copy.
        if(!irq && body) {
            ++retired[unsigned(body->owner)];
            if(body->slots && pc<0x10000) {
                // Battle selectors come from many reads and constants.
                // A jump or call leaves its index register unchanged.
                if(body->owner>=Routine::Lineup && body->owner<=Routine::Turns) {
                    const unsigned ext=rom.word(pc+2),reg=(ext>>12)&7;
                    selected.set(pc,(ext&0x8000 ? m.main().getA(reg) : m.main().getD(reg))&0xffff);
                }
                CHECK(selected.contains(pc));
                ++choices[{pc,selected.at(pc),m.main().getPC()}];
            }
        }
        if(!irq && !reference) {
            const auto dest=m.main().getPC();
            const Site* dest_body=region(dest);
            // Validate the real caller's mask on recordings as well
            // as the forced interrupt and foreground test setups.
            if(dest==0x937a && pc!=vertical_return) {
                CHECK(pc==0x86a6 || pc==0x5ba0 || pc==0x5baa || pc==0x5c0a);
                CHECK((m.main().getSR()&0x700)==(pc==0x86a6 ? 0x700 : 0x600));
            }
            if(body || dest_body) {
                edges.insert(pc,dest);
                if(!dest_body) ++destinations[dest];
                if(!body || body->flow==Flow::Call || body->flow==Flow::Tail ||
                   (body->flow==Flow::ConditionalTail && dest==body->target) ||
                   body->flow==Flow::Return || body->flow==Flow::InterruptReturn ||
                   body->flow==Flow::Restart || body->flow==Flow::Discard) ++transfers[{pc,dest}];
            } else if(auto gate=entrance(pc);gate && gate->kind==Flow::ConditionalTail) {
                CHECK(gate->falls(dest));
                edges.insert(pc,dest); // observed, without an entry or an exit
            }
        }
        history.push_back({m.time(),m.main().boundary(),pc,irq});
    }
    Machine machine;
    std::unique_ptr<FrameProof> pf{std::make_unique<FrameProof>()};
    std::vector<Event> events, deferred;
    std::vector<Stereo> stereo;
    std::size_t begin{};
    std::uint64_t total{};
    static constexpr unsigned capacity=524288;

    Pass(const Cartridge& cart, const Replay& recording, const fs::path& dir, bool detailed,
         bool control, WorkerConfig config,bool referee,bool crossSound=false)
        :rom(cart),store(dir),pad(recording),trace(detailed),reference(referee),
         machine(cart,store.image(),*this,detailed?this:nullptr,control) {
        CHECK(!store.used_backup());
        if(reference) Original::main_only(machine);
        if(reference!=crossSound) Original::reference_drums(machine);
        if(!control) machine.pipeline(detailed?this:nullptr,config);
        else Original::audit_single(machine,config.audit);
        machine.buttons(pad.at(0));
        if(trace) {
            events.reserve(65536);
            deferred.reserve(16384);
            history.reserve(32768);
        }
        stereo.reserve(1024);
    }

    void record(Event::Kind kind, unsigned a=0, unsigned b=0, unsigned c=0, unsigned d=0, Time phase=0) {
        CHECK(events.size()<capacity);
        events.push_back({kind,machine.instruction(),machine.time(),phase,a,b,c,d});
    }
    void dispatch(const Machine& m,unsigned) override {
        record(Event::Dispatch,m.main().status_register(),m.main().sampled_level());
    }
    static const std::array<std::uint8_t,65536>& selector_read_table() {
        static const auto table=[] {
            std::array<std::uint8_t,65536> t{};
            for(unsigned pc:{0x29eu,0x318u,0x14eeu,0x15d6u,0x1780u,0x58b2u,0x5928u,0x5966u,0x59fau,
                             0x99eau,0x9a20u,0x9aaau,0x9b02u,0xa342u,0xa3ceu,0xa44cu,0xa614u,
                             0xf5d2u,0xaef6u,0xaf1au,0xb0ecu,0xd864u,0xd890u,0xe988u,
                             0x5aecu,0x60ccu,0xd15au,0xd14cu,0xd1c2u})
                t[pc]=1;
            for(unsigned pc=0x36ccu;pc<0x58b2u;pc+=2)
                if(map_object_code(pc))
                    if(auto call=region(pc+6);call && call->slots) t[pc]=2;
            return t;
        }();
        return table;
    }
    void access(const Machine&,const MainCycle& op) override {
        if(!op.write && op.function==5) {
            const auto pc=machine.instruction();
            if(pc<65536) {
                const auto kind=selector_read_table()[pc];
                if(kind) [[unlikely]] {
                    if(kind==2) {
                        selected.set(pc+6,op.value);
                    } else switch(pc) {
                    case 0x29e: selected.set(0x2a8,op.value);break;
                    case 0x318: selected.set(0x326,op.value);break;
                    case 0x14ee: case 0x15d6: case 0x1780:
                    case 0x58b2: case 0x5928: case 0x5966: case 0x59fa:
                        selected.set(pc+6,op.value);break;
                    case 0x99ea: case 0x9a20: case 0x9aaa: case 0x9b02:
                    case 0xa342: case 0xa3ce: case 0xa44c: case 0xa614:
                        for(auto t:field_tables) if(t.read==pc) selected.set(t.pc,op.value);
                        break;
                    case 0xf5d2: selected.set(0xf5dc,op.value);break;
                    case 0xaef6: case 0xaf1a: case 0xb0ec: case 0xd864: case 0xd890: case 0xe988:
                        for(auto t:town_tables) if(t.read()==pc) selected.set(t.pc,op.value);
                        break;
                    case 0x5aec: selected.set(0x5af4,op.value);break;
                    case 0x60cc: selected.set(0x6136,op.value);break;
                    case 0xd15a: selected.set(0xd164,op.value);break;
                    case 0xd14c: selected.set(0xd176,op.value);selected.set(0xd4fe,op.value);break;
                    case 0xd1c2: selected.set(0xd1cc,op.value);break;
                    }
                }
            }
        }
        if(!reference && op.write && op.width==1 &&
           (op.address==0xffd004 || op.address==0xffd005 || op.address==0xffd006)) [[unlikely]]
            ++requests[{machine.instruction(),op.value}];
        record(Event::Main,op.address,op.value,op.width,op.function|(unsigned(op.write)<<8));
    }
    void sound(const Machine&,const SoundAccess& op) override {
        record(Event::Sound,op.address,op.value,op.write,op.main);
    }
    void grant(const Machine&,bool held) override { record(Event::Grant,held); }
    void video(const Machine&,VideoEvent e) override {
        record(Event::VideoBus,e.kind,(e.row<<16)|e.slot,e.address,e.value,e.phase);
    }
    void interrupt(const Machine&,unsigned level,bool ack) override { record(Event::Irq,level,ack); }
    void exception(const Machine&,unsigned vector) override { record(Event::Exception,vector); }
    void sample(Stereo v) override {
        if(trace) record(Event::Sample,std::uint16_t(v.left),std::uint16_t(v.right),0,0,pf->samples);
        stereo.push_back(v);
        ++pf->samples;
    }
    void save(const Image& value) override {
        if(trace) record(Event::Save,pf->count);
        store.store(value);
        ++pf->writes;
    }

    void defer(Event::Kind kind,Time at,unsigned a,unsigned b=0,unsigned c=0,unsigned d=0,Time phase=0) {
        CHECK(deferred.size()<capacity);
        deferred.push_back({kind,0,at,phase,a,b,c,d});
    }
    void grant_at(Time t,bool held) override { defer(Event::Grant,t,held); }
    void sound_at(Time t,const SoundAccess& op) override {
        defer(Event::Sound,t,op.address,op.value,op.write,op.main);
    }
    void sample_at(Time at,Stereo v) override {
        if(trace) defer(Event::Sample,at,std::uint16_t(v.left),std::uint16_t(v.right),0,0,pf->samples);
        stereo.push_back(v);
        ++pf->samples;
    }

    // The two producers are ordered separately. At an equal tick VDP
    // activity precedes the board. Main strobes and CPU grants follow it.
    // A pad latch cuts the merge, including for a straddling instruction.
    void merge() {
        if(deferred.empty()) return;
        std::size_t i=events.size(),j=deferred.size();
        CHECK(i>=begin && i+j<=capacity);
        events.resize(i+j);
        while(j) {
            if(i>begin) {
                const auto& next=events[i-1];
                const Time t=deferred[j-1].at;
                bool video=next.kind==Event::VideoBus && next.a!=VideoEvent::BusGrant;
                if(next.at>t || (next.at==t && !video)) {
                    events[i+j-1]=next;
                    --i;
                    continue;
                }
            }
            CHECK(i>0 && events[i-1].at<=deferred[j-1].at);
            auto e=deferred[--j];
            e.pc=events[i-1].pc;
            events[i+j]=e;
        }
        deferred.clear();
    }

    std::uint8_t frame(const Machine& m,unsigned index) override {
        auto& p=*pf;
        CHECK(index==p.count && m.state().ports.buttons==pad.at(index));
        merge();
        at_latch=m.continuation();
        p.boundary=m.state();
        p.working=m.main().boundary();
        p.registers=p.working;
        p.level=m.main().sampled_level();
        p.instruction=m.instruction();
        p.at_boundary=p.samples;
        CHECK(p.at_boundary==m.time()*Mixer::rate/Mixer::frequency);
        ++p.count;
        Byte next=p.count<pad.limit ? pad.at(p.count) : 0;
        if(trace) record(Event::Pad,index,p.boundary.ports.buttons,next);
        begin=events.size();
        return next;
    }
    void advance(unsigned f) {advance(f,[](Machine&){});}
    template<class Hook> void advance(unsigned f,Hook before) {
        auto& p=*pf;
        CHECK(p.count+1==f && events.empty() && deferred.empty());
        history.clear();
        stereo.clear();
        begin=0;
        while(p.count<f) {
            before(machine);
            machine.step();
            CHECK(machine.time()<(Time(f)+2)*steady_frame);
        }
        machine.checkpoint(p.after);
        merge();
        CHECK(p.count==f && !machine.failed() && p.after.state.video.frames==f);
        CHECK(p.after.state.ports.buttons==(f<pad.limit ? pad.at(f) : 0));
        CHECK(!stereo.empty() && trace==!events.empty());
    }
};

} // namespace verification
