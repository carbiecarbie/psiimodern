// SPDX-License-Identifier: GPL-3.0-or-later
#include "original.h"
#include "game/strike_rules.h"
#include "app/save_store.h"
#include "app/replay.h"
#include <fstream>
#include <iostream>
#include <set>
using namespace psii;
namespace fs=std::filesystem;
namespace {
using U=std::uint32_t;
constexpr unsigned done=0xff8000;
struct TechniqueInput {
    U power=100,limit=0x545da99;
};
struct Inputs {
    Snapshot start;
    TechniqueInput technique;
    U argument=0x12346a85,group=0;
    void put(unsigned a,U v,unsigned n=2) {
        for(unsigned i=n;i;--i) {start.state.ram[(a+i-1)&65535]=v;v>>=8;}
    }
    Inputs() {
        auto& s=start.state;
        s.clock.video=0;
        s.image=blank_save();
        put(0xfa00,done,4);
    }
    void walk(U seed,unsigned area,unsigned risk=80) {
        put(0xc640,area);put(0xcb0a,1);put(0xcb0c,risk);
        put(0xe40a,8);put(0xe40e,8);put(0xf636,seed,4);
        put(0xcb06,1);put(0xcb08,2);
        put(0xf600,12,1);
    }
    void victory(unsigned size,unsigned living,U xp,U money) {
        put(0xc600,size-1);
        for(unsigned i=0;i<size;++i) {
            auto id=2*i;
            put(0xc608+2*i,id);
            put(0xc002+64*id,(living>>i&1)?10:0);
            put(0xc00c+64*id,i==2?9999998:100,4);
        }
        put(0xf600,20,1);put(0xde58,6);
        put(0xcb30,xp,4);put(0xcb34,money,4);
        put(0xc620,200,4);
    }
};
struct Lane : Output,Observer {
    const Cartridge& rom;
    Machine m;
    MainCpu source;
    unsigned discarded{},saved{};
    SaveStore* disk{};
    bool is_original;
    std::vector<std::pair<Time,MainCycle>> transfers;
    std::set<std::pair<unsigned,unsigned>> visits;
    Lane(const Cartridge& c,bool ref):rom(c),m(c,blank_save(),*this,this),source(m),is_original(ref) {
        if(ref) Original::main_only(m);
    }
    void access(const Machine& game,const MainCycle& op) override {
        transfers.emplace_back(game.time(),op);
    }
    void discard() override {++discarded;}
    void save(const Image& value) override {++saved;if(disk) disk->store(value);}
    void completed(const Machine&,unsigned pc,Routine code,bool irq) override {
        if(irq) return;
        auto body=region(pc);
        CHECK(code==(!is_original && body?body->owner:Routine::None));
    }
    void enter(Snapshot& image,U pc,unsigned d0=0x12346a85,U a1=0,U a3=0,U fighter=0,
               TechniqueInput technique={},U group=0) {
        MainRegisters r;
        r.d={d0,0x87656abc,0x545da99};
        if(pc==0x27aa || pc==0x27c8) r.d[2]=technique.limit;
        if(pc==0x27aa || pc==0x27c8 || pc==0x2836 || pc==0x284c) r.d[6]=technique.power;
        r.a[1]=a1;r.a[2]=fighter;r.a[3]=a3;
        if(pc==0x1d34) r.a[0]=0xffffe500;
        if(pc==0x270c || pc==0x2736) r.a[5]=0xffffcc14;
        if(pc==0x2862 || pc==0x288e) r.d[5]=group;
        r.ssp=0xfffa00;r.pc=pc;r.sr=0x2719;
        r.opcode=rom.word(pc);r.prefetch=rom.word(pc+2);
        source.initialize(r);
        source.setClock(image.state.clock.now/m68k_cycle);
        Original::begin_case(image,source,m);
        m.restore(image);
        // Battle outcomes and the shared cleanup start inside an owner.
        bool interior=false;
        for(U inside:{0xd71e,0x8212,0xf0c0,0xf1f6,0xf266,0xf328,0xf48a,0xf4be,0x1d34,
                      0x26ec,0x270c,0x2736,0x2762,0x27aa,0x27c8,0x27d4,0x2836,0x284c,
                      0x2862,0x288e,0x2aa8})
            interior=interior || pc==inside;
        Original::directed_entry(m,interior);
    }
    void step() {
        transfers.clear();
        m.step();
    }
    void run(unsigned stop=done,unsigned limit=1000) {
        for(unsigned i=0;i<limit;++i) {
            step();
            if(m.main().getPC()==stop) {
                CHECK(!m.continuation().depth);
                return;
            }
        }
        throw std::runtime_error("Missing routine exit");
    }
};
struct Pair {
    Lane a,b;
    Snapshot x,y;
    explicit Pair(const Cartridge& c):a(c,true),b(c,false){}
    const ConsoleState& prove(Inputs& start,U entry,unsigned stop=done,U a1=0,U a3=0,U fighter=0) {
        a.enter(start.start,entry,start.argument,a1,a3,fighter,start.technique,start.group);
        b.enter(start.start,entry,start.argument,a1,a3,fighter,start.technique,start.group);
        for(unsigned i=0;i<1000;++i) {
            auto pc=a.m.main().getPC();
            a.step();b.step();
            // A trap is not an edge of the walk.
            if(b.m.main().getPC()!=0x200) b.visits.emplace(pc,b.m.main().getPC());
            if(a.transfers!=b.transfers || a.m.time()!=b.m.time() ||
               a.m.main().boundary()!=b.m.main().boundary()) {
                std::cerr<<"Directed step "<<i<<" at $"<<std::hex<<pc<<" ticks "
                         <<std::dec<<a.m.time()<<" / "<<b.m.time()<<'\n';
                throw std::runtime_error("Original and converted steps differ");
            }
            if(a.m.main().getPC()==stop) {
                a.m.checkpoint(x);b.m.checkpoint(y);
                CHECK(x.cpu==y.cpu && x.state==y.state);
                // A division exception restarts from one root at $0200.
                if(stop==0x200) CHECK(y.progress.depth==1 && y.progress.stack[0].kind==FrameKind::Root &&
                                      y.progress.stack[0].entry==0x200);
                else if(entry==0x1d34) CHECK(y.progress.depth==1 && y.progress.top().pc==stop);
                else CHECK(!y.progress.depth);
                CHECK(a.m.executions()==Counts{});
                return b.m.state();
            }
        }
        throw std::runtime_error("Missing paired exit");
    }
};

// Keep these constructed calls separate from the four original routine receipts.
void strike_paths(const Cartridge& cart) {
    static_assert(!strike::accuracy(40,0,false));
    static_assert(!strike::physical_damage(40,0xffec,0,41));
    static_assert(strike::accuracy(30,20,true)==127);
    static_assert(strike::physical_damage(40,0,0,41)==2);
    auto pair=std::make_unique<Pair>(cart);
    auto run=[&](Inputs& in,U entry) -> const ConsoleState& {
        return pair->prove(in,entry,done,0xffffc200,0xffffc000,0xffffe400);
    };
    // With agility 20, the two thresholds are exactly 10 and 30.
    // These small seeds give a first draw of 41 * seed, before masking.
    struct Hit {U dexterity,penalty,limit,seed;};
    for(auto hit:{Hit{9,0,204,236},Hit{9,0,204,5},Hit{10,0,229,93},Hit{29,0,229,118},
                  Hit{30,0,255,231},Hit{9,16,102,246},Hit{9,16,102,15},Hit{30,16,127,128},
                  Hit{266,0,229,93}}) { // The high byte of dexterity shifts out.
        auto in=std::make_unique<Inputs>();
        in->put(0xc018,hit.dexterity);in->put(0xc214,20);in->put(0xc000,hit.penalty,1);
        in->put(0xf636,hit.seed,4);
        const auto& s=run(*in,0x2762);
        const U draw=41*hit.seed;
        CHECK(strike::accuracy(hit.dexterity,20,hit.penalty!=0)==hit.limit);
        CHECK(s.longword(0xf636)==(draw<<16|draw));
        CHECK((pair->b.m.main().getD(2)&65535)==hit.limit);
        CHECK(s.byte(0xe403)==((draw&255)>hit.limit ? 16 : 0));
    }
    // A refused technique enters the same hit decision with limit zero.
    // It must miss without consuming even one random number.
    auto refused=std::make_unique<Inputs>();
    refused->technique.power=0;
    refused->put(0xf636,123,4);
    const auto& miss=run(*refused,0x27aa);
    CHECK(miss.longword(0xf636)==123 && miss.byte(0xe403)==16);
    CHECK(pair->b.visits.contains({0x278c,0x278e}) && pair->b.visits.contains({0x2792,0x27a0}));

    // Compare the arithmetic with both machines at attack wrap, divisor
    // wrap and quotient overflow. Keep the independent fixed answers below.
    for(U attack:{0,40,65535}) for(U defense:{0,200,52409,65535}) {
        auto in=std::make_unique<Inputs>();
        in->put(0xf636,1,4);in->put(0xc01a,attack);in->put(0xc21e,defense);in->put(0xc202,1000);
        const auto& s=run(*in,0x27d4);
        CHECK(strike::physical_damage(attack,defense,0,41)==1000-s.word(0xc202));
    }

    // Seed 1, attack 40, defense 0 and weapon 0 produce exactly two damage.
    // Exercise survival, exact defeat and overkill, then both technique entries.
    struct Blow {U entry,damage;};
    constexpr Blow blows[]{{0x27d4,2},{0x2836,93},{0x284c,101}};
    for(auto [entry,damage]:blows) for(U hp:{damage-1,damage,damage+1}) {
        auto in=std::make_unique<Inputs>();
        in->put(0xf636,1,4);in->put(0xc01a,40);in->put(0xc202,hp);
        in->put(0xc20c,7);in->put(0xc20a,11);
        in->put(0xcb30,100,4);in->put(0xcb34,200,4);
        const auto& s=run(*in,entry);
        const bool defeated=damage>=hp;
        CHECK(s.word(0xc202)==(defeated ? 0 : hp-damage));
        CHECK(s.byte(0xe403)==(defeated ? 32 : 0));
        CHECK(s.longword(0xcb30)==(defeated ? 107 : 100));
        CHECK(s.longword(0xcb34)==(defeated ? 211 : 200));
    }
    std::set<U> sites;
    for(auto [pc,dest]:pair->b.visits)
        if((pc>=0x2762 && pc<0x27aa) || (pc>=0x27d4 && pc<0x2836)) sites.insert(pc);
    CHECK(sites.size()==52);
    std::cout<<"Matched 52 hit and damage sites, reduced accuracy, refusal and rewards\n";

    // Power 100 exposes every percentage directly. These seeds cover all
    // low five bits once and distinguish a second draw from the first.
    auto technique=[&](U entry,U seed,U power,U expected) {
        auto in=std::make_unique<Inputs>();
        in->technique.power=power;
        in->put(0xf636,seed,4);in->put(0xc202,65535);
        const auto& s=run(*in,entry);
        const U draw=41*seed;
        const auto scale=entry==0x2836 ? strike::wide : strike::steady;
        CHECK(s.longword(0xf636)==(draw<<16|draw));
        CHECK(scale.damage(power,draw)==expected);
        CHECK(s.word(0xc202)==65535-expected);
        CHECK(pair->b.m.main().getD(6)==power);
    };
    for(U seed=1;seed<=32;++seed) {
        technique(0x2836,seed,100,84+(41*seed&31));
        technique(0x284c,seed,100,92+(41*seed&15));
    }
    // Drop fractions. At each maximum, compare the last fitting quotient
    // and the next power, where the original leaves the product in place.
    technique(0x2836,32,1,0);
    technique(0x284c,32,25,23);
    technique(0x2836,7,56987,65535);
    technique(0x2836,7,56988,20);
    technique(0x284c,7,61248,65535);
    technique(0x284c,7,61249,43);
    CHECK(pair->b.visits.contains({0x284a,0x2810}) && pair->b.visits.contains({0x2860,0x2810}));
    std::cout<<"Matched both technique ranges, rounding and overflow\n";
}

void technique_targets(const Cartridge& cart) {
    auto pair=std::make_unique<Pair>(cart);
    // Seed 1 gives a draw of 41. A refusal changes the message and
    // clears all of D2. A limit halved to zero does neither.
    struct Case {
        U entry,escape,power,types,target,status,limit;
        bool refused;
        U final_limit;
    };
    constexpr Case cases[]{
        {0x27aa,0,499,0x81,0x80,0,41,false,41},
        {0x27aa,0,500,0x81,0x80,0,41,true,0},
        {0x27aa,0,501,0x81,0x80,0,41,false,41},
        {0x27aa,1,500,0x81,0x80,8,83,false,41},
        {0x27aa,1,500,0x81,0x02,8,83,true,0},
        {0x27aa,0,499,0,0xff,0,41,true,0},
        {0x27aa,1,499,1,1,8,81,false,40},
        {0x27aa,1,499,1,1,8,1,false,0},
        {0x27aa,1,499,1,1,16,41,false,41},
        {0x27c8,0,500,0,0,8,82,false,41},
        {0x27c8,0,500,0,0,0,0,false,0},
        {0x27c8,0,500,0,0,8,65535,false,32767}
    };
    for(auto t:cases) {
        auto in=std::make_unique<Inputs>();
        in->technique={0xcafe0000|t.power,0x98760000|t.limit};
        in->put(0xcb18,t.escape);in->put(0xf73a,t.types,1);in->put(0xc201,t.target,1);
        in->put(0xc000,t.status,1);in->put(0xcc0c,0x4321);in->put(0xf636,1,4);
        const auto& s=pair->prove(*in,t.entry,done,0xffffc200,0xffffc000,0xffffe400);
        CHECK(s.word(0xcc0c)==(t.refused?0x1204:0x4321));
        CHECK(pair->b.m.main().getD(2)==(t.refused?0u:0x98760000|t.final_limit));
        CHECK(s.longword(0xf636)==(t.final_limit?0x00290029u:1u));
        CHECK(s.byte(0xe403)==(t.final_limit<41?16:0));
    }
    for(auto pc:{0x27ae,0x27b4,0x27be,0x27ce}) {
        unsigned outcomes=0;
        for(auto [from,to]:pair->b.visits) if(from==U(pc)) ++outcomes;
        CHECK(outcomes==2);
    }
    CHECK(pair->b.visits.contains({0x27d2,0x2790}));
    std::cout<<"Matched technique eligibility, all eight branch outcomes and skipped draws\n";
}

void target_selection(const Cartridge& cart) {
    auto pair=std::make_unique<Pair>(cart);
    for(U member:{0,2,7}) for(U life:{0,1}) {
        auto in=std::make_unique<Inputs>();
        in->argument=member;
        in->put(0xc002+64*member,life);
        in->put(0xe403+128*member,5,1);
        const auto& state=pair->prove(*in,0x26ec);
        const auto cpu=pair->b.m.main().boundary();
        CHECK(cpu.a[1]==0xffffc000+member*64 && cpu.a[2]==0xffffe400+member*128);
        CHECK((cpu.d[1]&65535)==member);
        CHECK(state.byte(0xe403+member*128)==(life?0x85:5));
    }
    // Count zero still means one enemy. A negative count switches once,
    // even with two empty groups. Stop before the draw in that case.
    struct Choice {U command,first,second,expected;};
    constexpr Choice choices[]{{0,0,1,0},{2,1,0,2},{0,65535,0,2},{2,0,65535,0},
                               {0,65535,65535,2},{2,65535,65535,0}};
    for(auto t:choices) {
        auto in=std::make_unique<Inputs>();
        in->put(0xcc14,t.command);in->put(0xcb02,2);
        in->put(0xcb10,t.first);in->put(0xcb14,t.second);
        in->put(0xcb12,17);in->put(0xcb16,39);in->put(0xf636,1,4);
        const auto& state=pair->prove(*in,0x2736);
        CHECK(pair->b.m.main().getD(5)==t.expected);
        CHECK(state.word(0xde64)==(t.expected?39:17) && state.longword(0xf636)==1);
    }
    // Seed 1 selects slots 1, 2 and 4. Leave slot 1 dead and put slot
    // 2 in the wrong group. Only slot 4 can end the search.
    auto in=std::make_unique<Inputs>();
    in->put(0xf636,1,4);in->put(0xcb02,2);in->put(0xcb10,65535);in->put(0xcb16,39);
    in->put(0xc202+2*64,1);in->put(0xc202+4*64,1);in->put(0xe836+4*128,2);
    const auto& s=pair->prove(*in,0x270c);
    const auto cpu=pair->b.m.main().boundary();
    CHECK(s.longword(0xf636)==0x27ac0d39 && s.word(0xde64)==39);
    CHECK(cpu.a[1]==0xffffc300 && cpu.a[2]==0xffffea00 && (cpu.d[1]&65535)==4);
    std::set<U> visited;
    for(auto [pc,dest]:pair->b.visits) if(pc>=0x26ec && pc<0x2762) visited.insert(pc);
    CHECK(visited.size()==41);
    CHECK(pair->b.visits.contains({0x2724,0x270e}) && pair->b.visits.contains({0x2732,0x270e}));
    std::cout<<"Matched 41 target selection sites, group fallback and two redraws\n";
}

void repeat_and_totals(const Cartridge& cart) {
    auto pair=std::make_unique<Pair>(cart);
    for(U group:{0,2}) for(U first=0;first<=5;++first) {
        auto in=std::make_unique<Inputs>();
        in->group=group;
        in->put(0xf636,123,4);
        // The sixth position looks valid but is outside the five checks.
        // Earlier positions are dead or belong to the other group.
        for(U i=0;i<=5;++i) {
            in->put(0xc202+i*64,i>=first || (i&1));
            in->put(0xe836+i*128,i>=first?group:group^2);
        }
        const auto& s=pair->prove(*in,0x2862,done,0xffffc280,0,0xffffe900);
        const auto cpu=pair->b.m.main().boundary();
        CHECK(cpu.a[1]==0xffffc280 && cpu.a[2]==0xffffe900 && cpu.ssp==0xfffa04);
        CHECK(cpu.d[1]==(first==5?~U{}:4-first));
        CHECK(bool(cpu.sr&4)==(first!=5) && s.longword(0xf636)==123);
    }
    for(U group:{0,2}) for(U amount:{0,7,0x4014,0xffff}) {
        auto in=std::make_unique<Inputs>();
        in->group=0x12340000|group;
        in->argument=0xabcd0000|amount;
        in->put(0xcb20,65533);in->put(0xcb22,30);
        const auto& s=pair->prove(*in,0x288e);
        CHECK(s.word(0xcb20)==(group?65533:(65533+amount)&65535));
        CHECK(s.word(0xcb22)==(group?(30+amount)&65535:30));
    }
    std::set<U> sites;
    for(auto [pc,dest]:pair->b.visits) if(pc>=0x2862 && pc<0x289e) sites.insert(pc);
    CHECK(sites.size()==22);
    std::cout<<"Matched 22 repeat and total sites, pointer restores and recovery amounts\n";
}

// Run until the actual command destination, attack presentation or
// cancellation. These are interior stops in the member's action.
void member_attacks(const Cartridge& cart) {
    auto pair=std::make_unique<Pair>(cart);
    auto setup=[](U command,U hand,U right,U left,U seed) {
        auto in=std::make_unique<Inputs>();
        in->put(0xe536,2);in->put(0xcc30,command);in->put(0xcc32,hand);
        in->put(0xc0a1,right,1);in->put(0xc0a2,left,1);in->put(0xe556,1234);
        in->put(0xe521,0xfefe); // The sprite must never supply the equipment.
        in->put(0xc080,1,1);in->put(0xc098,9);in->put(0xc09a,40);
        in->put(0xf636,seed,4);in->put(0xcb02,2);
        // Positions 3 and 1 belong to the chosen group. Position 2
        // belongs to the other group. Both outer positions are dead.
        for(U i:{1,2,3}) {
            in->put(0xc202+64*i,1000);in->put(0xc214+64*i,20);
            in->put(0xe836+128*i,i==2?2:0);in->put(0xe80a+128*i,50+i);
        }
        return in;
    };
    constexpr U destinations[]{0x1d60,0x1f70,0x2570,0x2694};
    for(U i=0;i<4;++i) {
        auto in=setup(0xfffc+i,3,86,0,1);
        const auto& s=pair->prove(*in,0x1d34,destinations[i]);
        CHECK(s.word(0xcc0e)==0xfffc+i && s.word(0xcc32)==3);
        CHECK(s.byte(0xc080)==1 && s.longword(0xf636)==1);
    }
    // The counter changes even on cancellation. Item 92 is rejected
    // in the left hand only. The inclusive range ends at item 152.
    struct Choice {U hand,right,left,selected,stop;};
    for(auto t:{Choice{0,0,86,0,0x1f62},Choice{2,85,86,85,0x1f62},
                Choice{1,86,92,92,0x1f62},Choice{0,153,86,153,0x1f62},
                Choice{0,152,86,152,0x1e54},Choice{65535,92,110,110,0x1f62},
                Choice{65535,92,111,111,0x1e54}}) {
        auto in=setup(0,t.hand,t.right,t.left,1);
        const auto& s=pair->prove(*in,0x1d34,t.stop);
        CHECK(s.word(0xcc32)==((t.hand+1)&1) && !s.byte(0xc080));
        CHECK(pair->b.m.main().getD(3)==t.selected && s.longword(0xf636)==1);
        CHECK(s.word(0xe556)==(t.stop==0x1f62?1234:t.selected-86));
    }
    // Seed 89 picks position 1 and misses. The group weapon makes
    // separate rolls for 3 and 1, without drawing a target position.
    struct Swing {U hand,item,seed,next;};
    for(auto t:{Swing{0,86,1,0x27ac0d39},Swing{0,92,1,0x27ac0d39},
                Swing{1,90,89,0x90d44869},Swing{0,91,1,0x78af1e21},
                Swing{0,91,5,0xc65c421d}}) {
        auto in=setup(0,t.hand,t.hand?0:t.item,t.hand?t.item:0,t.seed);
        const auto& s=pair->prove(*in,0x1d34,0x1f30);
        CHECK(s.longword(0xf636)==t.next && s.word(0xcb22)==0);
        CHECK(s.word(0xe516)==(t.item==90 || t.item==91?9:2));
        CHECK(s.word(0xe52c)==9 && s.word(0xe50a)==51);
        CHECK(s.byte(0xe883)==(t.seed==89?0x90:0x80));
        CHECK(s.byte(0xe903)==0 && s.word(0xc282)==1000);
        CHECK(s.byte(0xe983)==(t.item==91?(t.seed==5?0x90:0x80):0));
    }
    std::set<U> sites;
    for(auto [pc,dest]:pair->b.visits) if(pc>=0x1d34 && pc<0x1e54) sites.insert(pc);
    CHECK(sites.size()==85);
    std::cout<<"Matched 85 command and weapon sites, hand changes, cancellation and ordinary attacks\n";
}

void unchanged(Pair& pair) {
    auto in=std::make_unique<Inputs>();
    auto clear=[&] {in=std::make_unique<Inputs>();};
    for(unsigned seed:{0u,1u,0xffffffffu}) {
        clear();in->put(0xf636,seed,4);pair.prove(*in,0x6b98);
    }
    for(auto guard:{0xde70,0xde10,0xde04,0xcb0a,0xf750,0xe40e,0xe40a}) {
        clear();in->walk(17,0);in->put(guard,guard==0xcb0a?0:1);
        CHECK(pair.prove(*in,0x116ba).longword(0xf636)==17);
    }
    for(unsigned x:{0,8}) for(unsigned y:{0,8}) {
        clear();in->walk(17,0);in->put(0xc652,1);
        in->put(0xe40e,y);in->put(0xe40a,x);
        CHECK((pair.prove(*in,0x116ba).longword(0xf636)!=17)==(!x&&!y));
    }
    for(unsigned area:{0,2,3}) for(unsigned alternate:{0,1}) for(unsigned reduced:{0,1}) {
        for(unsigned risk:{0,12,246,254,65535}) for(unsigned seed:{1u,25u,0x6524137u}) {
            clear();in->walk(seed,area,risk);
            in->put(0xc737,alternate,1);in->put(0xcb0e,reduced);
            pair.prove(*in,0x116ba);
        }
    }
    clear();in->walk(17,4);in->put(0xcb06,0);
    CHECK(pair.prove(*in,0x116ba).longword(0xf636)==17);
    for(unsigned size=1;size<=4;++size) for(unsigned live:{0u,1u,5u,15u}) {
        for(unsigned pool:{0u,1u,12u,17u,65535u,65536u,0xfffffffeu}) {
            clear();in->victory(size,live,pool,pool);
            pair.prove(*in,0xf270);
            CHECK(pair.prove(*in,0xf308).longword(0xc620)==200+pool);
        }
    }
    // A zero divisor traps on both processors. The conversion stacks the
    // status and the next address and starts over at $0200.
    for(auto [entry,next,field,value]:{std::tuple{0x2762u,0x276eu,0xc214u,0u},
                                      {0x27d4u,0x27f6u,0xc21eu,0xffecu},
                                      {0x2aa8u,0x2acau,0xc21eu,0xffecu}}) {
        clear();in->put(0xc018,40);in->put(0xc01a,30);in->put(0xc01c,30);in->put(field,value);
        const auto sp=0xfffa00u;
        pair.prove(*in,entry,0x200,0xffffc200,0xffffc000);
        const auto after=pair.b.m.main().getISP();
        CHECK(pair.b.m.state().longword(after+2)==next && after<sp);
    }
    clear();in->put(0xc018,40);in->put(0xc214,1);
    pair.prove(*in,0x2762,done,0xffffc200,0xffffc000);
    for(unsigned wait:{1,2}) {
        clear();in->victory(3,7,75,20);in->put(0xcc94,wait);
        CHECK(pair.prove(*in,0xf270).word(0xcc94)==wait-1);
    }
    auto& counts=pair.b.m.executions();
    // The party search and the shared cleanup are converted. The payout
    // reaches both without a transfer to original code.
    CHECK(!counts.transfers.contains(0xddb0) && !counts.transfers.contains(0xf4be));
    const unsigned living=unsigned(Routine::Living);
    CHECK(counts.entries[living]>0 && counts.entries[living]==counts.exits[living]);
    for(auto owner:original_conversions) {
        const unsigned i=unsigned(owner);
        CHECK(counts.entries[i]>0 && counts.steps[i]>counts.entries[i]);
        CHECK(counts.entries[i]==counts.exits[i] && !counts.abandoned[i] && !counts.cancelled[i]);
    }
}
void options(Lane& lane) {
    auto in=std::make_unique<Inputs>();
    auto saved=std::make_unique<Snapshot>();
    auto& game=lane.m;
    auto run=[&](U entry,unsigned exit=done) {
        lane.enter(in->start,entry);
        lane.run(exit);
        game.checkpoint(*saved);
    };
    for(unsigned rate:{0,1,2,3,4}) for(unsigned xp:{1,2,4}) for(unsigned money:{1,2,4}) {
        Options choice{rate,xp,money};
        // A small seed gives a product below 65536 and thus a known
        // low byte. Invert 41 modulo 256 to reach each threshold neighbor.
        unsigned hits=0;
        for(unsigned roll:{0,1,2,3,4,5,8,9,10,17,18,19,255}) {
            in=std::make_unique<Inputs>();
            in->start.progress.selected=choice;
            unsigned seed=roll?(roll*25)%256:256;
            in->walk(seed,2,71);
            lane.enter(in->start,0x116ba);
            while(game.main().getPC()!=0x117cc) lane.step();
            game.checkpoint(*saved);
            saved->progress.selected={}; // Later changes wait for the next eligible check.
            game.restore(*saved);
            lane.run();
            const auto& s=game.state();
            unsigned limit=rate==0?0:rate==1?9:rate==2?4:rate==3?18:2;
            bool hit=roll<limit;
            CHECK((s.byte(0xf600)==20)==hit && s.word(0xcb0c)==(hit?0:73));
            CHECK(s.longword(0xf636)==seed*41*65537u);
            if(hit) {
                ++hits;
                CHECK(s.word(0xcb00)==lane.rom.byte(0x23dfa+8+((seed>>16)&7)));
            }
        }
        CHECK(bool(hits)==bool(rate));
        // Change both multipliers during the initial wait. A second
        // change between the two messages must not split the payout.
        in=std::make_unique<Inputs>();
        in->victory(4,13,12,17);
        in->start.progress.selected=choice;
        in->put(0xde58,2);
        run(0xf0c0);
        CHECK(saved->progress.victory==choice && saved->state.word(0xcc94)==30);
        in->start=*saved;
        in->start.progress.selected={};
        in->put(0xcc94,2);
        run(0xf270);
        CHECK(saved->progress.victory==choice && saved->state.longword(0xc00c)==100);
        in->start=*saved;
        in->start.progress.selected={rate,4,2};
        run(0xf270);
        CHECK(saved->state.longword(0xde6a)==5*xp);
        CHECK(saved->state.longword(0xc00c)==100+5*xp);
        CHECK(saved->state.longword(0xc08c)==100);
        CHECK(saved->state.longword(0xc10c)==9999999);
        CHECK(saved->state.longword(0xc18c)==100+5*xp);
        in->start=*saved;
        in->start.progress.selected={};
        run(0xf308);
        CHECK(!saved->progress.victory);
        CHECK(saved->state.longword(0xc620)==200+money*17);
        CHECK(saved->state.longword(0xde6a)==money*17);
        in->start=*saved;
        run(0xf270);
        CHECK(saved->state.longword(0xc00c)==105+5*xp);
        in->start=*saved;
        run(0xf308);
        CHECK(saved->state.longword(0xc620)==217+money*17);
    }
    for(unsigned risk:{0,6,14,22,30,71,246,254}) {
        const unsigned counter=(risk+2)&255,limit=counter/32;
        for(unsigned roll:{0u,limit,limit?limit-1:0u,limit+1}) {
            in=std::make_unique<Inputs>();
            const unsigned seed=roll?(roll*25)%256:256;
            in->walk(seed,2,risk);
            in->start.progress.selected.encounters=Options::quarter;
            run(0x116ba);
            const auto& s=saved->state;
            CHECK((s.byte(0xf600)==20)==(roll<limit));
            CHECK(s.word(0xcb0c)==(roll<limit?0:counter));
            CHECK(s.longword(0xf636)==seed*41*65537u);
        }
    }
    std::cout<<"All 45 encounter and award combinations, quarter boundaries and wrap passed\n";
    for(U balance:{0u,99999997u,99999999u,100000001u,0xffffffffu}) {
        in=std::make_unique<Inputs>();
        in->victory(1,1,0,0x80000001);
        in->start.progress.selected={1,4,4};
        in->put(0xc620,balance,4);
        run(0xf308);
        U award=balance==0?999999:balance==99999997?2:0;
        CHECK(saved->state.longword(0xc620)==balance+award && saved->state.longword(0xde6a)==award);
    }
    // Reach every formation column under the changed comparison. Each
    // seed folds to 12 in the low byte, outside the normal threshold of 9.
    for(unsigned column=0;column<8;++column) {
        in=std::make_unique<Inputs>();
        unsigned low=(25*12-column)&255;
        unsigned seed=(column<<16)|low;
        in->walk(seed,2,71);
        in->start.progress.selected={Options::twice,2,2};
        run(0x116ba);
        CHECK(saved->state.word(0xcb00)==lane.rom.byte(0x23dfa+8+column));
        CHECK(saved->state.byte(0xf600)==20 && !saved->state.word(0xcb0c));
    }
    // Carry a large payout through repeated level checks and
    // through the cartridge's own two-copy write and readback.
    in=std::make_unique<Inputs>();
    in->victory(1,1,15000,25);
    in->put(0xc00a,1);in->put(0xc69c,1,1);
    in->start.progress.selected={0,4,2};
    run(0xf270);
    in->start=*saved;
    run(0xf308);
    CHECK(saved->state.longword(0xc00c)==60104 && saved->state.longword(0xc620)==250);
    for(unsigned n=1;n<=2;++n) {
        in->start=*saved;
        run(0xf328);
        CHECK(saved->state.word(0xc00a)==n+1);
    }
    in->start=*saved;
    in->start.progress.selected={};
    in->start.state.image={};
    lane.enter(in->start,0xd610);
    lane.run(done,30000);
    CHECK(consistent(game.state().image));
    auto image=game.state().image;
    in=std::make_unique<Inputs>();
    in->start.state.image=image;
    lane.enter(in->start,0xd71e,0);
    lane.run(done,10000);
    CHECK(game.state().longword(0xc00c)==60104 && game.state().longword(0xc620)==250);
    CHECK(game.state().word(0xc00a)==3 && game.continuation().selected==Options{});

    // An ordinary scripted fight, a successful escape and two defeat
    // outcomes, with random battles off. None of them pays.
    for(U entry:{0x8212,0xf48a,0xf1f6,0xf266,0xf0c0}) {
        in=std::make_unique<Inputs>();
        in->victory(1,0,200,100);
        in->start.progress.selected={0,4,4};
        if(entry==0x8212) in->put(0xf600,12,1);
        if(entry==0xf48a) in->start.progress.victory=Options{0,4,4};
        auto counts=game.executions().entries;
        run(entry);
        // Escape and defeat reach the money owner only at its cleanup.
        for(auto owner:original_conversions)
            if(owner!=Routine::Money)
                CHECK(counts[unsigned(owner)]==game.executions().entries[unsigned(owner)]);
        CHECK(!saved->progress.victory);
        const auto& s=saved->state;
        CHECK(s.longword(0xc620)==200 && s.longword(0xc00c)==100);
        if(entry==0x8212) CHECK(s.word(0xcb00)==0x101 && s.byte(0xf600)==20);
        if(entry==0xf48a) CHECK(s.byte(0xf600)==12);
        if(entry==0xf266) CHECK(!s.byte(0xf600));
        if(entry==0xf0c0) CHECK(s.word(0xde58)==9);
    }
    // A special formation restores an earlier list on the defeat branch.
    in=std::make_unique<Inputs>();
    in->victory(1,0,200,100);
    in->put(0xcb00,0x100);in->put(0xc618,2);in->put(0xc082,45);
    in->start.progress.selected={0,4,4};
    run(0xf1f6);
    CHECK(saved->state.word(0xc608)==2 && saved->state.byte(0xf600)==12);
    CHECK(!saved->progress.victory && saved->state.longword(0xc620)==200);
    // The shared cleanup at $F4BE pays nothing and neither latches nor
    // clears the settings. Enter it directly while a victory is pending.
    in=std::make_unique<Inputs>();
    in->victory(1,1,200,100);
    in->start.progress.selected={0,2,2};
    in->start.progress.victory=Options{1,4,2};
    run(0xf4be);
    CHECK(saved->progress.victory==(Options{1,4,2}) && saved->progress.selected==(Options{0,2,2}));
    CHECK(saved->state.longword(0xc620)==200 && saved->state.byte(0xf600)==20);
}

void save_failures(const Cartridge& cart,const fs::path& root) {
    for(unsigned fault=0;fault<=7;++fault) {
        auto dir=root/std::to_string(fault);
        SaveStore disk(dir);
        Image last{},next{};
        disk.store(last);
        next[0]=next[4096]=next[0x39f]=next[4096+0x39f]=1;
        auto lane=std::make_unique<Lane>(cart,false);
        lane->disk=&disk;
        auto in=std::make_unique<Inputs>();
        auto& m=lane->m;
        in->victory(1,1,20,40);
        lane->enter(in->start,fault==7?0xf270:fault==6?0xf308:0x6b98);
        lane->step();
        if(fault==7) while(m.main().getPC()!=0xddb0) lane->step();
        if(fault==6) while(m.main().getPC()!=0xf324) lane->step();
        m.checkpoint(in->start);
        auto& p=in->start.progress;
        auto& top=p.stack[0];
        if(fault==1) ++top.depth;
        if(fault==2 || fault==7) p.depth=0;
        if(fault==3) top.owner=Routine::Money;
        if(fault==4) top.pc+=2;
        if(fault==5) in->put(top.sp+2,0x8004);
        if(fault==6) {
            lane->source.restore(in->start.cpu);
            auto state=lane->source.registers();
            state.prefetch+=2;
            lane->source.initialize(state);
            lane->source.setClock(in->start.state.clock.now/m68k_cycle);
            in->start.cpu=lane->source.checkpoint();
        }
        m.restore(in->start);
        Original::awaiting_publication(m,next);
        try {m.step();CHECK(!fault);}
        catch(const std::runtime_error& err) {
            CHECK(fault && std::string_view(err.what()).find("half tick")!=std::string_view::npos);
            CHECK(m.failed() && lane->discarded && !lane->saved);
            bool stopped=false;
            try {m.step();} catch(const std::logic_error&) {stopped=true;}
            CHECK(stopped);
        }
        auto expected=fault?last:next;
        CHECK(disk.image()==expected);
        CHECK(Replay::initial(dir/"psii.sav")==expected);
    }
}
}
int main(int argc,char** argv) try {
    CHECK(argc==4);
    auto cart=Cartridge::load(argv[1]);
    strike_paths(cart);
    technique_targets(cart);
    target_selection(cart);
    repeat_and_totals(cart);
    member_attacks(cart);
    auto pair=std::make_unique<Pair>(cart);
    unchanged(*pair);
    options(pair->b);
    save_failures(cart,fs::path(argv[2]).concat(".saves"));
    std::ofstream edges(argv[2]),regions(argv[3]);
    for(auto [a,b]:pair->b.visits) edges<<std::hex<<a<<' '<<b<<'\n';
    for(auto r:registry) regions<<std::hex<<r.entry<<' '<<r.end<<'\n';
    std::ofstream map(fs::path(argv[3]).concat(".sites"));
    map<<std::hex;
    map<<"resume "<<vertical_entry<<' '<<vertical_return<<'\n';
    map<<"resume "<<party_entry<<' '<<party_return<<'\n';
    for(auto j:helper_joins())
        map<<"join "<<j.source<<' '<<j.helper<<' '<<j.resume<<'\n';
    for(auto e:window_transfers()) {
        map<<"window "<<e.source<<' '<<e.destination<<' '<<unsigned(e.kind)<<' '<<e.fallthrough;
        for(unsigned addr=0;addr<0x1197a;addr+=2)
            if(e.accepts(addr)) map<<' '<<addr;
        map<<'\n';
    }
    std::set<unsigned> helpers;
    for(unsigned pc=0;pc<0xc0000;pc+=2) {
        for(unsigned addr:{pc,pc+1}) {
            if(blocked(addr)) map<<"blocked "<<addr<<'\n';
            for(unsigned high:{0x01000000u,0xff000000u}) {
                CHECK(!region(addr|high) && !entrance(addr|high));
                CHECK(blocked(addr|high)==bool(blocked(addr) || region(addr) || entrance(addr) || window_transfer(addr)));
            }
        }
        CHECK(!region(pc+1) && !entrance(pc+1));
        if(auto s=region(pc)) {
            map<<"site "<<pc<<' '<<identity(s->owner)<<' '<<+s->size<<' '<<unsigned(s->flow)
               <<' '<<s->target<<' '<<+s->slots<<' '<<unsigned(std::uint8_t(s->stack_change));
            for(unsigned i=0;i<s->slots;++i) map<<' '<<s->slot(i);
            map<<'\n';
            if((s->flow==Flow::Call || s->leaves(s->target)) && !region(s->target))
                helpers.insert(s->target);
        }
        if(auto e=entrance(pc)) {
            map<<"entry "<<pc<<' '<<e->destination<<' '<<unsigned(e->kind);
            if(e->kind==Flow::ConditionalTail) map<<' '<<e->fallthrough;
            CHECK(e->source==pc && e->accepts(e->expected_return)==(e->kind!=Flow::Restart));
            for(unsigned addr=0;addr<0xc0000;addr+=2)
                if(e->accepts(addr)) map<<' '<<addr;
            map<<'\n';
        }
    }
    for(auto pc:helpers) {
        map<<"helper "<<pc;
        for(unsigned addr=0;addr<0xc0000;addr+=2)
            if(helper_return(pc,addr)) map<<' '<<addr;
        map<<'\n';
    }
    map.close();
    CHECK(map);
    edges.close();regions.close();CHECK(edges && regions);
    std::cout<<"Verified paired paths and "<<pair->b.visits.size()<<" distinct edges\n";
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
