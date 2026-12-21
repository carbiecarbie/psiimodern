"""Check a complete private qualification directory. No emulator launches."""
from pathlib import Path
import argparse
import hashlib
import json
import tempfile

from evidence import (EVENT, boundary, first_difference, local_copy, recover_copy, records,
                      repeatability, require, start, check_family)
from recording import BLANK, encode, sha

ROOT = Path(__file__).resolve().parents[1]
CONTROLS = dict(before=(445,468),on=(446,468),after=(447,468),
                pulse=(446,447),resume=(466,468))
BUTTON = [(720,"B"),(724,"-")]


def pattern():
    return b"".join(hashlib.sha256(i.to_bytes(2,"big")).digest() for i in range(256))


def check_mapping(folder, pin):
    data=pattern()
    check_family(folder,pin,data,2,encode(2,[],data),False)
    start(records(folder/"events.raw"),folder.name.endswith("-h"),data)
    require((folder/"logical.raw").read_bytes()==data,"SRAM mapping round trip failed")


def check_poll(folder,control=None):
    hawk=folder.name.endswith("-h")
    frames=0
    reads={}
    changes=[]
    decoded={}
    for tick,k,pc,a,b,c,d in records(folder/"events.raw"):
        if k==70:
            frames+=1
        elif k==66:
            require(tick==boundary(frames-1,hawk) and (c,d)==(224,165),
                    f"Wrong physical input boundary {frames}")
            changes.append((frames,a,b))
        elif k==82 and a==0xa10003 and pc==0x5ca8:
            require(boundary(frames-1,hawk)<=tick<boundary(frames,hawk),
                    f"Read crossed frame {frames}")
            reads.setdefault(frames,[]).append((tick,c))
        elif k==78:
            decoded[pc]=a
    pairs=([CONTROLS[control]] if control else [])+[(720,724)]
    expected=[x for i,j in pairs for x in [(i,0,32),(j,32,0)]]
    require(changes==expected,"Missing or reordered physical change")
    require(445 in reads and 466 in reads and not set(range(446,466)).intersection(reads),
            "Expected observed poll gap")
    require(all(i in reads for i in (719,720,723,724)),"Missing qualification poll")
    for i,values in reads.items():
        down=any(lo<=i<hi for lo,hi in pairs)
        require(all((not (val&16))==down for t,val in values),f"Wrong B read at {i}")
    for i in (445,466,467,468,719,720,723,724):
        down=any(lo<=i<hi for lo,hi in pairs)
        require(bool(decoded[i]&0x1000)==down,f"Held state mismatch at {i}")
    if control=="pulse":
        require(not any(decoded[i]&0x1010 for i in range(445,468)),"Between-poll pulse was seen")
    return {i:reads[i][0] for i in (445,466,720,724)}


def check_events(folder):
    hawk=folder.name.endswith("-h")
    events=folder/"events.raw"
    counts={}
    frame=0
    entries=[]
    ack=None
    previous_write=None
    samples={}
    dma=None
    pairs=0
    for t,k,pc,a,b,c,d in records(events):
        if k==122:
            continue
        kind=chr(k)
        counts[kind]=counts.get(kind,0)+1
        if kind=="F":
            frame+=1
        elif kind=="A" and a==6:
            ack=(t,b,c)
        elif kind=="H":
            require(pc==0x5a90 and ack is not None and ack[0]<=t and ack[1]==a,
                    f"Missing interrupted PC at handler {len(entries)}")
            require(boundary(frame-1,hawk)<=t<boundary(frame,hawk),"Handler outside frame")
            entries.append((frame,a,b,c,d))
        elif kind=="K":
            require(ack is not None and (hawk or a==ack[2]),"Stack moved before observation")
            ack=None
        elif kind=="Z" and 0x4000<=a<=0x4003:
            samples.setdefault("z80_fm",t)
        elif kind=="W":
            if 0xa04000<=a<=0xa04003:
                samples.setdefault("68k_fm",t)
            if a==0xa11100:
                samples.setdefault("request" if c else "release",t)
            if a==0xfff62a:
                samples.setdefault("selector",t)
            if hawk and pc==0x6bb8:
                require(a==0xfff636 and b==4,"GPGX seed store not observed as a long")
                pairs+=1
            elif pc==0x6bb8:
                require(b==2 and a in (0xfff636,0xfff638),"Wrong seed bus width")
                if a==0xfff636:
                    require(previous_write is None,"Missing low word")
                    previous_write=(t,c)
                else:
                    require(previous_write and t>previous_write[0],"Unpaired low word")
                    pairs+=1
                    previous_write=None
        elif not hawk and kind=="D":
            require(dma is None,"Overlapping DMA starts")
            dma=(t,d)
        elif not hawk and kind=="d":
            require(dma and t>=dma[0],"DMA end without start")
            samples.setdefault("dma",(dma[0],t,dma[1],d))
            dma=None
    require(frame==2400 and entries and counts["K"]==len(entries),"Incomplete short recording")
    require(pairs>=len(entries) and previous_write is None,"Incomplete RNG writes")
    if not hawk:
        require(all(counts.get(k) for k in "BVGAPDT"),"Missing required hardware event")
        require(all(key in samples for key in ("z80_fm","68k_fm","request","release","selector","dma")),
                "Missing source access")
    n=events.stat().st_size//EVENT.size
    split=n//2
    # Choose an adjustment smaller than the earliest time in the second half.
    with events.open("rb") as f:
        f.seek(split*EVENT.size)
        deduction=EVENT.unpack(f.read(EVENT.size))[0]//2
    require(deduction>0,"No counter adjustment")
    with tempfile.TemporaryDirectory(dir=folder) as temp:
        raw=Path(temp)/"simulated.raw"
        with raw.open("wb") as stream:
            for row in local_copy(records(events),split,deduction,hawk):
                stream.write(EVENT.pack(*row))
        difference=first_difference(records(events),recover_copy(records(raw),hawk))
    require(difference is None,f"Rebased order changed at {difference}")
    return counts,entries,pairs,samples


def main(base,version):
    pin=json.loads((base/f"pins/v{version}.json").read_text())
    for path,expected in pin["files"].items():
        require(sha((base/path).read_bytes())==expected,f"Pinned file changed: {path}")
    common=[]
    for ref in "bh":
        check_mapping(base/f"captures/map{version}-{ref}",pin)
        for name in (None,*CONTROLS):
            prefix=f"s{version}{name}" if name else f"q{version}"
            folder=base/"captures"/f"{prefix}-{ref}"
            rec=ROOT/"recordings"/(f"poll-{name}.rec" if name else "qualify.rec")
            changes=[]
            if name:
                i,j=CONTROLS[name]
                changes=[(i,"B"),(j,"-")]
            require(rec.read_bytes()==encode(2400,changes+BUTTON),"Unexpected short inputs")
            repeatability(folder,pin,rec.read_bytes(),BLANK)
            print(folder.name,check_poll(folder,name),flush=True)
            if not name:
                counts,entries,pairs,samples=check_events(folder)
                common.append(entries)
                print(counts, "seed stores",pairs,"examples",samples,flush=True)
    print("First entry difference",first_difference(*common))


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("base",type=Path)
    p.add_argument("--version",type=int,default=3)
    args=p.parse_args()
    main(args.base.resolve(),args.version)
