"""Validate a measured route or save control using both references and all passes."""
import argparse
import csv
import json
from pathlib import Path

from recording import BLANK, sha
from evidence import first_difference, repeatability, require
from measure import write_tables, DRAW

ROOT=Path(__file__).resolve().parents[1]
ROUTES=("opening","new-game","town","transition","battle")
CONTROLS=("cold1","cold2","save","load","primary","mirror")


def corrupt(save,mirror):
    require(len(save)==8192,"Wrong logical image size")
    data=bytearray(save)
    data[(0x1000 if mirror else 0)+0x39e]^=1
    return bytes(data)


def valid_slot(slot):
    return len(slot)==1024 and sum(slot[:0x39e])&65535==int.from_bytes(slot[0x39e:0x3a0],"big")


def verify_save(name,before,after,result,frames):
    require(len(before)==len(after)==8192,"Invalid image size")
    visits=result["save_and_battle"]
    counts=result["marker_counts"]
    require(counts.get("d700") and counts.get("8a92"),"Missing entry to slot checks")
    require(all(valid_slot(after[i:i+1024]) for i in range(0,8192,1024)),"Bad final sum")
    require(after[:4096]==after[4096:],"Different final mirrors")
    if name in ("cold1","cold2"):
        require(frames[-1]["window"]==0x37,"Title menu not reached")
        require(not any(after[i+0x39c] for i in range(0,4096,1024)),"Unexpected used slot")
        if name=="cold1":
            require(before==BLANK and after!=before and counts.get("d712")==4,"Cold init missing")
        else:
            require(before==after and not counts.get("d712"),"Second cold boot reinitialized")
    elif name=="save":
        require(before==BLANK and after[0x39c] and after!=before,"No new slot zero")
        require(not any(after[i+0x39c] for i in range(1024,4096,1024)),"Extra occupied slot")
        require(any(row[2]==0xd610 and row[0]>4000 for row in visits),"Missing in-game save")
    elif name=="load":
        require(before[0x39c] and counts.get("d71e") and counts.get("d75c"),"Missing restore path")
        require(before==after,"Load changed save data")
        require(any(r["mode"]==12 and r["map"]==4 and r["x"] and not r["script"]
                    and not r["window_2"] for r in frames),"No restored field")
    else:
        require(name in ("primary","mirror"),"Wrong control name")
        require(before==corrupt(after,name=="mirror"),"Repair changed the good copy")
        pc=0xd288 if name=="primary" else 0xd280
        require(any(row[2]==pc for row in visits),"Missing recovery branch")
        require(any(row[2]==0xd28c and row[3]&7==(4 if name=="mirror" else 0)
                    for row in visits),"Wrong repair destination")
    return sha(after)


def live(row,map_id):
    return (row["mode"]==12 and row["map"]==map_id and row["x"] and
            not any(row[k] for k in ("demo","script","event","window_1","window_2")))


def endpoint(name,result,frames):
    steps=set(result["control"])
    if name=="opening":
        require(len(frames)==18000 and all(not row["buttons"] for row in frames),
                "Wrong opening extent")
        require({0,4,12}<=set(row["mode"] for row in frames),"Missing opening sequence")
        return "18000"
    if name in ("new-game","town"):
        first=next(i for i in sorted(steps) if live(frames[i],4) and frames[i]["buttons"]&15)
        require(first==3850 and live(frames[first-1],4),"First step missed")
        initial=frames[first-1]
        last=frames[first+15]
        require(last["x"]==initial["x"]-16 and last["y"]==initial["y"]
                and not last["remaining"] and live(last,4),"Tile not completed")
        if name=="town":
            end=first+3600
            require(len(frames)>=end,"Town walk cut short")
            require(all(live(row,4) and row["buttons"]&15 for row in frames[first:end]),
                    "Town walk interrupted")
            moving=sum(abs(a["x"]-b["x"])+abs(a["y"]-b["y"])==1
                       for a,b in zip(frames[first-1:end-1],frames[first:end]))
            require(moving==3600,"Walk contained a stationary frame")
            return first,end-1,moving
        return first,first+15
    if name=="transition":
        require(any(live(row,4) for row in frames),"Town missing")
        # The map word changes on the step *out* of town. Require the
        # destination to be playable before the new Down press as well.
        post=[i for i in steps if i>3850 and live(frames[i-1],0)
              and live(frames[i],0) and frames[i]["buttons"]==2
              and not frames[i-1]["buttons"] and not frames[i-1]["remaining"]]
        require(post and live(frames[-1],0) and not frames[-1]["remaining"],"Destination incomplete")
        require(frames[-1]["y"]==frames[min(post)-1]["y"]+16 and
                frames[-1]["x"]==frames[min(post)-1]["x"],"Destination step missing")
        return min(post),len(frames)-1
    if name=="battle":
        rows=[row for row in frames if row["mode"]==20]
        require(rows and any(row["message"] for row in rows if row["frame"]>6130),
                "Missing fight message at $FFCD00")
        require(frames[9450]["mode"]==20 and frames[9450]["window_2"]
                and not frames[9450]["message"],"Missing final reward window")
        require(result["marker_counts"].get("f428") and live(frames[-1],0)
                and not frames[-1]["message"],"Missing field return after battle")
        return rows[0]["frame"],max(r["frame"] for r in rows if r["message"]),rows[-1]["frame"]
    raise ValueError(name)


def load_csv(p):
    with p.open(newline="") as f:
        return [{k:int(v) if v else None for k,v in row.items()} for row in csv.DictReader(f)]


def common(entries):
    for row in entries:
        yield tuple(row[k] for k in ("pc","sr","selector","seed","mode","pause"))


def diagnostics(histories):
    """By ordinal after strict comparison has stopped. Never resume paired claims."""
    result={}
    for field in ("selector","seed","mode","pause"):
        left,right=histories
        delta=first_difference((row[field] for row in left),(row[field] for row in right))
        if delta is None:
            result[field]=None
            continue
        i=delta[0]
        details=[]
        for rows in (left,right):
            if i>=len(rows):
                details.append(None)
                continue
            row=rows[i]
            item={"frame":row["frame"],"pc":hex(row["pc"])}
            if field=="selector":
                for side in ("prev","next"):
                    if row[side+"_pc"]==0x7d4e:
                        item["load_minus_assert"]=row[side+"_tick"]-row["assertion"]
            details.append(item)
        result[field]=(i,details)
    return result


def interrupt_outcomes(entries,result):
    candidates=[i for i,row in enumerate(entries) if row["pc"] in DRAW]
    require(candidates==[x[0] for x in result["draws"]],"Interrupted draw census mismatch")
    return len(candidates)


def check_first_save(base,pin):
    """Preserve the recorded miss without counting it as a successful control."""
    rec=(ROOT/"recordings/save.rec").read_bytes()
    for ref in "bh":
        folder=base/"captures"/f"save-{ref}"
        total=repeatability(folder,pin,rec,BLANK)
        require(total==5150,"First save attempt limit changed")
        cold=(base/"captures"/f"cold1-{ref}"/"logical.raw").read_bytes()
        require(cold==(folder/"logical.raw").read_bytes() and
                not any(cold[i+0x39c] for i in range(0,4096,1024)),
                "First save attempt no longer leaves the empty image")
        print(folder.name,"EXPECTED MISS, empty image",sha(cold),flush=True)


def check(base,name,version=3,case=None):
    tag=case or ("save-revised" if name=="save" else name)
    pin=json.loads((base/f"pins/v{version}.json").read_text())
    if name=="save" and version==3 and case is None:
        check_first_save(base,pin)
    histories=[]
    endpoints=[]
    for ref in "bh":
        folder=base/"captures"/f"{tag}-{ref}"
        before=BLANK
        if name=="cold2":
            before=(base/f"captures/cold1-{ref}/logical.raw").read_bytes()
        if name in ("load","primary","mirror"):
            before=(base/f"captures/save-revised-{ref}/logical.raw").read_bytes()
            if name!="load":
                before=corrupt(before,name=="mirror")
        rec=(ROOT/"recordings"/(tag+".rec")).read_bytes()
        total=repeatability(folder,pin,rec,before)
        write_tables(folder)
        result=json.loads((folder/"summary.json").read_text())
        frames=load_csv(folder/"video.csv")
        entries=load_csv(folder/"entries.csv")
        counts=result["totals"]
        require(len(frames)==total and len(entries)==sum(row["entries"] for row in frames)
                and len(entries)==counts["entries"]>0,"Missing handler history")
        require(all(row["sp"] is not None and row["sr"] is not None
                    and row["seed"] is not None for row in entries),"Missing stack context")
        require(sum(not row["selector"] for row in entries)==counts.get("zeros",0),"Zero census mismatch")
        require(all(row["tick"]>=0 for row in frames),"Invalid frame timestamp")
        interrupt_outcomes(entries,result)
        if name in ROUTES:
            histories.append(entries)
            end=endpoint(name,result,frames)
            endpoints.append(end)
            if name=="town":
                require(not any(row["selector"]==0 for row in entries if 3850<=row["frame"]<7450),
                        "Observed zero during measured walking interval")
        else:
            end=verify_save(name,before,(folder/"logical.raw").read_bytes(),result,frames)
            endpoints.append(end)
        print(folder.name,"PASS",end,flush=True)
    if histories:
        print("First comparable entry difference",first_difference(*map(common,histories)),flush=True)
        print("Diagnostic only, zero-based ordinals",diagnostics(histories),flush=True)
        print("Same endpoint frames",endpoints[0]==endpoints[1],flush=True)
        if version==3 and case is None:
            require(endpoints[0]==endpoints[1],"Published v3 endpoint timing changed")
    elif version==3 and case is None:
        require(endpoints[0]==endpoints[1],"Published v3 save images diverged")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("base",type=Path)
    parser.add_argument("names",choices=ROUTES+CONTROLS,nargs="+")
    parser.add_argument("--version",type=int,default=3)
    args=parser.parse_args()
    for name in args.names:
        check(args.base.resolve(),name,args.version)
