// SPDX-License-Identifier: GPL-3.0-or-later
// Stream the pinned full capture and, if supplied, the local sidecar.
// Keep v3 records in emission order. A frame block is a sample window,
// not a checkpoint: a batched device can already be ahead of the VDP.
#include "reference_layout.h"
#include "check.h"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>

namespace {
using namespace reference;
using Bytes = std::span<const Byte>;

// Hash the exact bytes fetched for the primary comparison. No file is
// reopened between hashing and decoding. The driver independently checks
// these SHA-256 values, the repeat pass and the reduced streams.
class SourceBuffer final : public std::streambuf {
    HANDLE input{INVALID_HANDLE_VALUE};
    bool at_eof{};
    std::vector<char> block{std::vector<char>(4<<20)};
    BCRYPT_ALG_HANDLE provider{};
    BCRYPT_HASH_HANDLE hash{};
    int_type underflow() override {
        DWORD n=0;
        CHECK(ReadFile(input,block.data(),DWORD(block.size()),&n,nullptr));
        if(!n) { at_eof=true; return traits_type::eof(); }
        CHECK(!BCryptHashData(hash,reinterpret_cast<PUCHAR>(block.data()),n,0));
        setg(block.data(),block.data(),block.data()+n);
        return traits_type::to_int_type(*gptr());
    }
public:
    void open(const std::filesystem::path& path) {
        input=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                          FILE_ATTRIBUTE_NORMAL|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
        CHECK(input!=INVALID_HANDLE_VALUE);
        CHECK(!BCryptOpenAlgorithmProvider(&provider,BCRYPT_SHA256_ALGORITHM,nullptr,0));
        CHECK(!BCryptCreateHash(provider,&hash,nullptr,0,nullptr,0,0));
    }
    ~SourceBuffer() override {
        if(input!=INVALID_HANDLE_VALUE) CloseHandle(input);
        if(hash) BCryptDestroyHash(hash);
        if(provider) BCryptCloseAlgorithmProvider(provider,0);
    }
    std::string finish() {
        CHECK(at_eof && gptr()==egptr());
        unsigned char digest[32];
        CHECK(!BCryptFinishHash(hash,digest,sizeof digest,0));
        constexpr char hex[]="0123456789abcdef";
        std::string text;
        for(auto b:digest) {
            text+=hex[b>>4];
            text+=hex[b&15];
        }
        return text;
    }
};

template<class T> void read(std::istream& f,T& object) {
    CHECK(f.read(reinterpret_cast<char*>(&object),sizeof object));
}

struct Observation {
    unsigned frame;
    Row row;
};
std::ostream& operator<<(std::ostream& out,const std::optional<Observation>& point) {
    if(!point) return out<<" -";
    const auto& [i,r]=*point;
    return out<<' '<<i<<' '<<r.time<<' '<<r.tag<<' '<<r.pc<<' '<<r.a<<' '<<r.b<<' '<<r.c<<' '<<r.d;
}

// One prefix per projection. Never discard an observation to regain a match.
struct Track {
    const char* name;
    bool timed;
    U64 local{},external{},matched{};
    std::optional<Observation> previous[2]{}, first[2]{};
    bool different() const { return first[0] || first[1]; }
    void compare(unsigned frame,const Row* a,const Row* b) {
        local+=a!=nullptr;
        external+=b!=nullptr;
        if(different()) return;
        if(a && b && (!timed || a->time==b->time) && a->tag==b->tag && a->pc==b->pc &&
           a->a==b->a && a->b==b->b && a->c==b->c && a->d==b->d) {
            ++matched;
            previous[0]=Observation{frame,*a}; previous[1]=Observation{frame,*b};
        } else {
            if(a) first[0]=Observation{frame,*a};
            if(b) first[1]=Observation{frame,*b};
        }
    }
    void print() const {
        std::cout<<"P "<<name<<' '<<timed<<' '<<local<<' '<<external<<' '<<matched
                 <<previous[0]<<previous[1]<<first[0]<<first[1]<<'\n';
    }
};

enum Channel { mainBus, soundBus, rng, cartridge, chip, vertical, grant, dma, timeline, handler, channels };
struct Events {
    std::array<std::vector<Row>,channels> seq;
    void add(Row r,bool hawk,bool source) {
        const auto a=r.a;
        switch(r.tag) {
        case 'K':
            CHECK(r.pc==0x5a90);
            seq[handler].push_back(r);
            break;
        case 'R': case 'W':
            CHECK(r.b==1 || r.b==2 || (hawk && source && r.b==4));
            // The secondary reports some logical longwords as a single
            // transaction. Expand values high word first, never invent a
            // completion tick for either half. Retain the source PC.
            if(r.b==4) {
                add(Row{r.time,r.tag,r.pc,a,2,r.c>>16,r.d},hawk,source);
                r.a+=2; r.b=2; r.c&=65535;
            }
            if(hawk) r.d=0; // packed GPGX beam has R12 instead of H slot
            seq[mainBus].push_back(r);
            if(!hawk) seq[timeline].push_back(r);
            if(r.tag=='W' && r.pc==0x6bb8) seq[rng].push_back(r);
            if(r.a>=0x200000 && r.a<0x204000) seq[cartridge].push_back(r);
            if((r.a>=0xa04000 && r.a<0xa04004) || (r.a>=0xc00010 && r.a<0xc00018))
                seq[chip].push_back(r);
            break;
        case 'z': case 'Z':
            // Neither v3 core exposes the same fetch PC as the pin model.
            r.pc=0;
            seq[soundBus].push_back(r);
            if(!hawk) seq[timeline].push_back(r);
            break;
        case 'V':
            // Compare source time of the request. A mask read in a device
            // batch is not an observation of the local CPU's live SR.
            seq[vertical].push_back({r.time,'V',0,0,0,0,hawk?0u:r.d});
            seq[timeline].push_back(seq[vertical].back());
            break;
        case 'G':
            if(!hawk && (source || r.c)) {
                // BlastEm emits only rising grants, just before setting BUSACK.
                if(source) CHECK(!r.c);
                seq[grant].push_back({r.time,'G',0,r.a,r.b,1,0});
                seq[timeline].push_back(seq[grant].back());
            }
            break;
        case 'D':
            // GPGX schedules chunks, not whole starts. BlastEm's start
            // flag is not the local request edge: compare setup values.
            if(!hawk) seq[dma].push_back({r.time,'D',0,r.a,r.b,r.c,0});
            break;
        default: CHECK(source);
        }
    }
    void boundary(const Row& r) {
        // Pending work may run ahead of this boundary in either v3 core.
        // Retain its emission window and order equal times by record index.
        auto& rows=seq[timeline];
        rows.push_back({r.time,r.tag,r.pc,r.a,r.b,r.c,0});
        std::stable_sort(rows.begin(),rows.end(),[](const Row& a,const Row& b) {
            return a.time<b.time;
        });
    }
    void clear() { for(auto& v:seq) v.clear(); }
};

struct Bus {
    Track tracks[channels]{{"main",false},{"sound",false},{"seedWords",false},
        {"cartridge",false},{"chip",false},{"vertical",true},{"grant",true},{"dmaSetup",false},
        {"sourceWindow",true},{"entryContext",false}};
    Track completed{"completed",true}, ztime{"soundTime",true};
    void compare(unsigned i,const Events& mine,const Events& ref,bool hawk) {
        for(unsigned channel=0;channel<channels;++channel) {
            const auto& a=mine.seq[channel];
            const auto& b=ref.seq[channel];
            for(size_t j=0;j<std::max(a.size(),b.size());++j) {
                const auto* x=j<a.size()?&a[j]:nullptr;
                const auto* y=j<b.size()?&b[j]:nullptr;
                if(!hawk && channel==mainBus) completed.compare(i,x,y);
                if(!hawk && channel==soundBus) ztime.compare(i,x,y);
                // Keep the beam for completed primary accesses. Value-only
                // projections use no time or beam as a proxy for bus data.
                if(channel==mainBus || channel==rng || channel==cartridge || channel==chip) {
                    Row a0=x?*x:Row{},b0=y?*y:Row{};
                    a0.d=b0.d=0;
                    tracks[channel].compare(i,x?&a0:nullptr,y?&b0:nullptr);
                } else tracks[channel].compare(i,x,y);
            }
        }
    }
    void print(bool hawk,bool legacy) const {
        for(unsigned j=0;j<channels;++j)
            if((!hawk || (j!=grant && j!=dma)) && (!legacy || j!=handler)) tracks[j].print();
        if(!hawk) { completed.print(); ztime.print(); }
    }
};

struct Local {
    std::array<char,1<<20> buffer;
    std::ifstream file;
    Events events;
    Row sample{};
    Vector cpu{};
    Memory image{};
    U64 last{};
    void open(const char* path,bool legacy) {
        file.rdbuf()->pubsetbuf(buffer.data(),buffer.size());
        file.open(path,std::ios::binary);
        auto id=magic;
        read(file,id);
        auto wanted=magic;
        if(legacy) wanted[5]=1;
        CHECK(id==wanted);
    }
    void next(unsigned frame,bool boot,bool hawk) {
        events.clear();
        for(;;) {
            read(file,sample);
            CHECK(sample.time>=last);
            last=sample.time;
            if(sample.tag=='S' || sample.tag=='F') break;
            CHECK(!boot);
            events.add(sample,hawk,false);
        }
        CHECK(sample.tag==U32(boot?'S':'F') && sample.pc==frame);
        CHECK(boot ? !sample.time && !sample.a && !sample.b :
              (sample.a==256 || sample.a==320) && (sample.b==192 || sample.b==224));
        read(file,cpu);
        CHECK(cpu[16]==sample.d);
        unsigned next_page=0;
        for(;;) {
            Word block{};
            read(file,block);
            if(block==no_page) break;
            CHECK(block>=next_page && block<image.size()/page);
            CHECK(file.read(reinterpret_cast<char*>(image.data()+block*page),page));
            next_page=block+1;
        }
    }
};

// Independent implementation for the byte sequences in trace.h. Its
// little-endian hash is only a comparable fingerprint on GPGX.
U64 fingerprint(Bytes data,U64 h=0) {
    h^=data.size();
    while(data.size()>=8) {
        U64 word;
        std::memcpy(&word,data.data(),8);
        h=std::rotl((h^word)*0x9e3779b185ebca87ULL,29);
        data=data.subspan(8);
    }
    for(auto value:data) h=(h^value)*1099511628211ULL;
    return h;
}

void project(const Row& r) {
    std::cout<<"E "<<r.time<<' '<<r.tag<<' '<<r.pc<<' '<<r.a<<' '<<r.b<<' '<<r.c<<' '<<r.d<<'\n';
}

bool selected(const Row& r) {
    switch(r.tag) {
    case 'F': case 'L': case 'M': case 'N': case 'X': case 'Y':
    case 'H': case 'K': case 'T': case 'V': case 'A': case 'B': case 'J': return true;
    case 'R': return r.a==0xa10003 || r.a==0xa10005;
    case 'W':
        return (r.a>=0x200000 && r.a<0x204000) ||
               (r.a<=0xfff62a && r.a+r.b>0xfff62a && r.pc!=0x5b10);
    case 'I': return r.pc==0x38fc || r.pc==0x8a92 || r.pc==0xf428 ||
                     (r.pc>=0xd280 && r.pc<=0xd75c);
    default: return false;
    }
}

struct Capture {
    SourceBuffer eventsBuffer, framesBuffer;
    std::istream file{&eventsBuffer}, frames{&framesBuffer};
    Events events;
    Row sample{};
    std::array<U32,64> cpu{};
    std::array<U64,12> hashes{};
    std::array<Byte,700+sat+pixels*4> raw{};
    void next(unsigned frame,bool boot,bool hawk) {
        events.clear();
        for(;;) {
            read(file,sample);
            if(selected(sample)) project(sample);
            CHECK(sample.time<=std::numeric_limits<U64>::max()/2);
            sample.time*=2;
            if(sample.tag=='S' || sample.tag=='F') break;
            CHECK(!boot);
            events.add(sample,hawk,true);
        }
        CHECK(sample.tag==U32(boot?'S':'F') && sample.pc==frame);
        CHECK(boot ? !sample.time && !sample.a && !sample.b :
              (sample.a==256 || sample.a==320) && (sample.b==192 || sample.b==224));
        auto block=[this](U32 tag,unsigned code) {
            Row r;
            read(file,r);
            CHECK(r.tag==tag && r.pc==code && r.time==sample.time/2);
            return r;
        };
        for(unsigned i=0;i<64;i+=4) {
            auto r=block('C',i);
            cpu[i]=r.a; cpu[i+1]=r.b; cpu[i+2]=r.c; cpu[i+3]=r.d;
        }
        CHECK(cpu[16]==sample.d);
        for(unsigned i=0;i<12;++i) {
            auto r=block('#',i);
            CHECK(r.c==frame && !r.d);
            hashes[i]=r.a|(U64(r.b)<<32);
        }
        CHECK(hashes[0]==fingerprint({reinterpret_cast<const Byte*>(cpu.data()),256}));
        if(boot) {
            for(unsigned i=0;i<24;i+=4) block('v',i);
        } else if(!hawk) {
            CHECK(frames.read(reinterpret_cast<char*>(raw.data()),700+sat+4*sample.a*sample.b));
            CHECK(!std::memcmp(raw.data(),cpu.data(),256));
        }
    }
};

// Compare whole byte arrays for the primary. The secondary supplies only
// hashes. Keep frame timestamps even in these value-only diagnostics.
struct Components {
    Track shape{"geometry",false}, reset{"startup",false}, cpu{"cpuView",false},
          beam{"beam",false}, pins{"ownership",false}, cache{"spriteCache",false};
    Track parts[8]{{"workRam",false},{"z80Ram",false},{"videoRam",false},{"palette",false},
        {"verticalScroll",false},{"videoRegisters",false},{"logicalSave",false},{"pixels",false}};
    std::array<Byte,4*pixels> rgba{};
    std::array<Byte,65536> swapped_wram{},swapped_vram{};
    std::array<Byte,128> packed_cram{};
    void compare(Local& l,const Capture& r,bool hawk,bool boot) {
        const auto i=l.sample.pc;
        auto point=[&](Track& t, unsigned index,U64 a,U64 b,U32 kind='=') {
            Row x{l.sample.time,kind,index,U32(a),U32(a>>32),0,0};
            Row y{r.sample.time,kind,index,U32(b),U32(b>>32),0,0};
            t.compare(i,&x,&y);
        };
        for(unsigned j=0;j<48;++j) {
            if(j>=39 && j<=41) continue;
            point(boot?reset:j<39?cpu:j<44?beam:pins,j,l.cpu[j],r.cpu[j]);
        }
        // The private local dump has bus-ordered 68K and video RAM. Both
        // references use host words for 68K RAM. GPGX also uses host words
        // for video RAM and packed 9-bit palette indices.
        auto swap_copy=[](Byte* dst,const Byte* src) {
            for(unsigned n=0;n<65536;n+=2) { dst[n]=src[n+1]; dst[n+1]=src[n]; }
        };
        auto compare_bytes=[&](Track& t,Bytes x,Bytes y,bool color=false) {
            CHECK(x.size()==y.size());
            if(!t.different() && std::memcmp(x.data(),y.data(),x.size())) {
                for(unsigned n=0;n<x.size();++n) {
                    if(color && n%4==3) continue; // alpha is a host surface property
                    if(x[n]!=y[n]) {
                        point(t,n,x[n],y[n]);
                        return;
                    }
                }
            }
            point(t,color?x.size()/4*3:x.size(),0,0,'~');
        };
        constexpr unsigned offsets[]{wram,zram,vram,cram,vsram,registers,save,sat};
        for(unsigned k=0;k<7;++k) {
            if(parts[k].different()) {
                point(parts[k],0,0,0,'~');
                continue;
            }
            Bytes data=Bytes(l.image).subspan(offsets[k],offsets[k+1]-offsets[k]);
            if(k==0) {
                swap_copy(swapped_wram.data(),l.image.data()+wram);
                data=swapped_wram;
            } else if(hawk && k==2) {
                swap_copy(swapped_vram.data(),l.image.data()+vram);
                data=swapped_vram;
            } else if(hawk && k==3) {
                for(unsigned n=0;n<128;n+=2) {
                    const unsigned w=l.image[cram+n]+(l.image[cram+n+1]<<8);
                    const unsigned packed=((w>>1)&7)|((w>>2)&56)|((w>>3)&448);
                    packed_cram[n]=Byte(packed);
                    packed_cram[n+1]=Byte(packed>>8);
                }
                data=packed_cram;
            }
            if(boot || hawk) {
                point(parts[k],0,fingerprint(data),r.hashes[k+1]);
            } else {
                compare_bytes(parts[k],data,Bytes(r.raw).subspan(700+offsets[k],data.size()));
            }
        }
        if(boot) return;
        if(!hawk) compare_bytes(cache,Bytes(l.image).subspan(sat,320),Bytes(r.raw).subspan(380,320));
        const unsigned width=l.sample.a,height=l.sample.b;
        point(shape,0,(width<<16)|height,(r.sample.a<<16)|r.sample.b);
        if(width!=r.sample.a || height!=r.sample.b) {
            // No pixel correspondence, even if the visible intersection is black.
            point(parts[7],U32(-1),(width<<16)|height,(r.sample.a<<16)|r.sample.b);
        } else if(parts[7].different()) {
            point(parts[7],0,0,0);
        } else {
            // Local mode 5 has no shadow or highlight. Compare against
            // GLES RGBA bytes in BlastEm and GPGX's ARGB word bitmap.
            constexpr Byte level[]{0,49,87,119,146,174,206,255};
            U64 hash=0;
            for(unsigned y=0;y<height;++y) {
                for(unsigned x=0;x<width;++x) {
                    auto src=picture+2*(y*320+x);
                    const unsigned w=l.image[src]+(l.image[src+1]<<8);
                    unsigned red=(w>>1)&7,green=(w>>5)&7,blue=(w>>9)&7;
                    auto dst=4*(y*width+x);
                    rgba[dst]=hawk?34*blue:level[red];
                    rgba[dst+1]=hawk?34*green:level[green];
                    rgba[dst+2]=hawk?34*red:level[blue];
                    rgba[dst+3]=255;
                }
                if(hawk) hash=fingerprint(Bytes(rgba).subspan(4*width*y,4*width),hash);
            }
            if(hawk) point(parts[7],0,hash,r.hashes[8]);
            else compare_bytes(parts[7],Bytes(rgba).first(4*width*height),
                               Bytes(r.raw).subspan(700+sat,4*width*height),true);
        }
    }
    void print(bool hawk) const {
        shape.print(); reset.print(); cpu.print(); beam.print(); pins.print();
        if(!hawk) cache.print();
        for(const auto& t:parts) t.print();
    }
};

// Cross-check the common frame projection against the actual sampled
// arrays. No C observer code or host readback is used to derive it.
void frame_keys(unsigned i,U64 t,unsigned pad,Bytes data,bool swapped) {
    auto byte=[&](unsigned a) { return unsigned(data[a^unsigned(swapped)]); };
    auto word=[&](unsigned a) { return (byte(a)<<8)|byte(a+1); };
    std::cout<<(swapped?"B ":"L ")<<i<<' '<<t<<' '<<pad<<' '<<byte(0xf600)<<' '
             <<word(0xc640)<<' '<<word(0xe40a)<<' '<<word(0xe40e)<<' '
             <<word(0xde54)<<' '<<word(0xde50)<<' '<<((word(0xcd00)<<16)|word(0xcd02))
             <<' '<<word(0xf602)<<' '<<word(0xe428)<<' '<<word(0xfff0)<<' '
             <<word(0xf750)<<' '<<byte(0xc710)<<' '<<word(0xde10)<<' '<<word(0xde04)<<'\n';
}

struct Scan {
    Local l;
    Capture r;
    Components state;
    Bus bus;
    void run(const char* tag,const std::filesystem::path& folder,const char* local,bool legacy) {
        const bool hawk=std::string_view(tag)=="h";
        CHECK(hawk || std::string_view(tag)=="b");
        r.eventsBuffer.open(folder/"events.raw");
        if(!hawk) r.framesBuffer.open(folder/"frames.raw");
        if(local) l.open(local,legacy);
        unsigned i=0;
        bool boot=true;
        do {
            r.next(i,boot,hawk);
            if(!boot && !hawk)
                frame_keys(i,r.sample.time,r.sample.c,Bytes(r.raw).subspan(700),true);
            if(local) {
                l.next(i,boot,hawk);
                l.events.boundary(l.sample);
                r.events.boundary(r.sample);
                bus.compare(i,l.events,r.events,hawk);
                if(!boot) {
                    frame_keys(i,l.sample.time,l.sample.c,l.image,false);
                }
                state.compare(l,r,hawk,boot);
            }
            if(!boot) ++i;
            boot=false;
        } while(r.file.peek()!=EOF);
        CHECK(i && r.file.eof() && !r.file.bad());
        if(!hawk) CHECK(r.frames.peek()==EOF && r.frames.eof() && !r.frames.bad());
        if(local) {
            CHECK(l.file.peek()==EOF && l.file.eof() && !l.file.bad());
            state.print(hawk);
            bus.print(hawk,legacy);
        }
        std::cout<<"SHA256 "<<r.eventsBuffer.finish();
        if(!hawk) std::cout<<' '<<r.framesBuffer.finish();
        std::cout<<"\nEND "<<tag<<' '<<i<<'\n';
        CHECK(std::cout.flush());
    }
};
} // namespace

int main(int argc,char** argv) try {
    const bool legacy=argc==5 && std::string_view(argv[4])=="--preliminary-v1";
    CHECK(argc==3 || argc==4 || legacy);
    std::ios::sync_with_stdio(false);
    std::make_unique<Scan>()->run(argv[1],argv[2],argc>=4?argv[3]:nullptr,legacy);
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
