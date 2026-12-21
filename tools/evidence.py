"""Binary reference capture checks. All clocks are integer master ticks."""
from itertools import zip_longest
from pathlib import Path
import json
import struct

from recording import ROM, sha

EVENT = struct.Struct("<Q6I")
ANY = object()
PERIOD = 262 * 3420
BLOCK = 1 << 20
SNAP_HEADER = 256 + 76 + 48 + 320
SNAP_RAM = 65536 + 8192 + 65536 + 128 + 80 + 24 + 8192


def require(condition, message):
    if not condition:
        raise ValueError(message)


def records(path):
    with path.open("rb") as stream:
        while data := stream.read(BLOCK):
            if len(data)%EVENT.size:
                raise ValueError("Partial record")
            yield from EVENT.iter_unpack(data)


def first_difference(left, right):
    for i,(a,b) in enumerate(zip_longest(left,right,fillvalue=ANY)):
        if a!=b:
            return i,None if a is ANY else a,None if b is ANY else b
    return None


def same_file(left,right):
    with left.open("rb") as a, right.open("rb") as b:
        offset=0
        while True:
            x,y=a.read(BLOCK),b.read(BLOCK)
            if x!=y:
                index=first_difference(x,y)[0]
                raise ValueError(f"{left.name}: first different byte {offset+index}")
            if not x:
                return
            offset+=len(x)


def restore(local,offset):
    if local<0 or offset<0 or local+offset >= 1<<64:
        raise ValueError("Invalid adjusted clock")
    return local+offset


class SourceClock:
    """Recover absolute time from the adjustments actually present in the stream."""
    def __init__(self):
        self.epoch=0

    def stamp(self,raw):
        require(0<=raw<1<<32,"Source counter out of range")
        return restore(raw,self.epoch)

    def adjust(self,row):
        tick,kind,_,raw,amount,cpu,_=row
        require(kind==74 and tick==self.stamp(raw) and 0<amount<raw and raw==cpu,
                "Invalid counter adjustment")
        self.epoch+=amount


def local_copy(rows,at,deduction,hawk):
    """Encode one short trace with a J marker and raw 32-bit event clocks.

    GPGX's CPU counters are per-frame, independent of the stream epoch.
    BlastEm's running CPU and VDP counters share the deduction.
    """
    active=False
    for i,row in enumerate(rows):
        t,k,p,a,b,c,d=row
        require(k!=74,"Use an unadjusted short trace")
        if i==at:
            require(0<deduction<t<1<<32,"Invalid simulation point")
            yield (t,74,0,t,deduction,t,t)
            active=True
        if active:
            t-=deduction
            if k==67 and not hawk:
                if p==40:
                    a-=deduction
                    b-=deduction
                elif p==56:
                    c-=deduction
            require(min(t,a,b,c)>=0,"Underflow in simulated trace")
        yield (t,k,p,a,b,c,d)
    require(active,"Missing simulation point")


def recover_copy(rows,hawk):
    """Decode without knowledge of the insertion index or the chosen amount."""
    clock=SourceClock()
    for row in rows:
        raw,k,p,a,b,c,d=row
        if k==74:
            clock.adjust(row)
            continue
        tick=clock.stamp(raw)
        if k==67 and not hawk:
            if p==40:
                a,b=clock.stamp(a),clock.stamp(b)
            elif p==56:
                c=clock.stamp(c)
                require(c==tick,"VDP counter rebase mismatch")
        yield (tick,k,p,a,b,c,d)


def mix(data):
    """Independent little-endian implementation of the probes' state fingerprint."""
    mask=(1<<64)-1
    h=len(data)
    end=len(data)&~7
    for x, in struct.iter_unpack("<Q",data[:end]):
        h=((h^x)*0x9e3779b185ebca87)&mask
        h=((h<<29)|(h>>35))&mask
    for x in data[end:]:
        h=((h^x)*1099511628211)&mask
    return h


def start(rows, hawk, save):
    first=next(rows)
    require(first==(0,83,0,0,0,0,0x206),"Expected first instruction at the reset PC")
    cpu=[]
    for i in range(0,64,4):
        r=next(rows)
        require(r[:3]==(0,67,i),"Missing startup register block")
        cpu.extend(r[3:])
    expected=[0]*48
    for i,v in {15:0xfffe00,16:0x206,17:0x2704,19:0xfffe00,22:64,
                42:192,43:133,44:1,47:160}.items():
        expected[i]=v
    require(cpu[:48]==expected,f"Startup CPU, beam or bus mismatch {first_difference(expected,cpu[:48])}")
    native = [0,1,1,0,255,0,0x200001,0x203fff] if hawk else [0,3,112,2,0,0,8192,24]
    require(cpu[48:56]==native,"Boot ROM, FM, controller, region or SRAM mismatch")
    if hawk:
        require(cpu[56:]==[0,0,0,8,896,0,0,0],"GPGX startup pending state or refresh deadline")
    else:
        require(cpu[56:61]==[0,0,0,0xffffffff,255] and cpu[62:]==[0,0],
                "BlastEm startup pending state")
    regs=bytes(10)+b"\xff"+bytes(13)
    for i,data in enumerate([struct.pack("<64I",*cpu),bytes(65536),bytes(8192),
                             bytes(65536),bytes(128),bytes(80),regs,save,None,None,None,None]):
        r=next(rows)
        require(r[:3]==(0,35,i),"Missing startup hash")
        if data is not None:
            require(mix(data)==r[3]+(r[4]<<32),f"Startup component {i} mismatch")
    for i in range(0,24,4):
        require(next(rows)==(0,118,i,*regs[i:i+4]),"Initial video registers mismatch")
    return cpu


def boundary(index,hawk):
    # H32 power-on at slot 133. BlastEm first advances the line at
    # slot 248 after 600 ticks, then switches the inactive line from
    # 192 to 224 and crosses to H40 during frame 77.
    delta = 0 if hawk else (-2820 if index<77 else 106100)
    return PERIOD*(index+1)+delta


def identity(folder):
    return json.loads((folder/"start.json").read_text())


def check_family(folder,pin,save,total,recording,light):
    meta=identity(folder)
    ref=meta["reference"]
    require(ref in ("blastem","hawk"),"Invalid reference name")
    required = dict(pin[ref[0]])
    required.update(rom=ROM,save=sha(save),frames=total,recording=sha(recording),full=not light)
    require(required==meta,f"Capture provenance mismatch in {folder}")


def summary_stream(folder,hawk,total,save,pads,light):
    """Validate all frame blocks, returning just the startup, replay and hashes."""
    rows=records(folder/"events.raw")
    cpu=start(rows,hawk,save)
    yield tuple(cpu)
    count=0
    expected_hash=12
    size=0
    clock=SourceClock()
    state_time=0
    next_cpu=64
    seen_version=False
    for row in rows:
        t,k,p,a,b,c,d=row
        if k==70:  # F
            require(expected_hash==12 and next_cpu==64,"Incomplete state block")
            require(count<total and p==count and t==boundary(p,hawk),f"Video gap or drift at {count}: {row}")
            require((a,b) in ((256,192),(320,224),(320,192),(256,224)),"Unexpected active geometry")
            require(c==pads[p],f"Physical replay mismatch at frame {p}")
            size+=SNAP_HEADER+SNAP_RAM+4*a*b
            state_time=t
            expected_hash=0
            next_cpu=64 if light else 0
            count+=1
            yield row
        elif k==35:  # #
            require(t==state_time and next_cpu==64 and p==expected_hash<12 and c==count-1,
                    "Missing, reordered or mistimed component hash")
            if p==7 and count==total and not light:
                save_out=(folder/"logical.raw").read_bytes()
                require(len(save_out)==8192 and mix(save_out)==a+(b<<32),
                        "Last in-memory cartridge differs from persisted save")
            expected_hash+=1
            yield row
        elif k==67 and not light:
            require(t==state_time and p==next_cpu<64,"CPU block mismatch")
            if p==56 and not hawk:
                require(clock.stamp(c)==t,"VDP counter rebase mismatch")
            if p==60 and hawk:
                require(d==PERIOD,"GPGX frame length changed")
            next_cpu+=4
        else:
            require(not light and next_cpu==64 and expected_hash==12,"Unexpected event")
            if k==74:  # J
                clock.adjust(row)
            if k==82 and a==0xa10001 and p==0x206:
                require(b==1 and c==0xa0,"Wrong version read")
                seen_version=True
    require(count==total and expected_hash==12 and next_cpu==64,"Missing end of recording")
    if not light:
        require(seen_version,"Missing actual cartridge version read")
        if not hawk:
            require((folder/"frames.raw").stat().st_size==size,"Missing snapshot data")


def repeatability(folder,pin,rec,save):
    from recording import expand, parse
    total,changes=parse(rec,save)
    pads=b"".join(expand(total,changes))
    first,second,light=folder,Path(str(folder)+"2"),Path(str(folder)+"3")
    hawk=identity(first)["reference"]=="hawk"
    for p in (first,second,light):
        check_family(p,pin,save,total,rec,p==light)
        require(identity(p)["reference"]==identity(first)["reference"],"Wrong tool")
    for name in ("events.raw","logical.raw","pad.raw" if not hawk else "host/pad.raw"):
        same_file(first/name,second/name)
    if not hawk:
        same_file(first/"frames.raw",second/"frames.raw")
    else:
        for shot in (first/"host").glob("shot-*.png"):
            same_file(shot,second/"host"/shot.name)
    difference=first_difference(summary_stream(first,hawk,total,save,pads,False),
                                summary_stream(light,hawk,total,save,pads,True))
    require(difference is None,f"Reduced pass differs at {difference}")
    return total


def snapshot(folder,index):
    """Read an observer snapshot at a VDP boundary, not a resumable checkpoint."""
    offset=0
    for t,k,p,w,h,buttons,pc in records(folder/"events.raw"):
        if k!=70:
            continue
        size=SNAP_HEADER+SNAP_RAM+4*w*h
        if p==index:
            with (folder/"frames.raw").open("rb") as f:
                f.seek(offset)
                data=f.read(size)
            require(len(data)==size,"Truncated snapshot")
            return t,w,h,data
        offset+=size
    raise IndexError(index)
