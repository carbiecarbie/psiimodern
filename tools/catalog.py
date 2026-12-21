"""Verify artifact SHA-256s against the retained private files and public catalog."""
import argparse
import json
from pathlib import Path
from reference import digest
from evidence import require, check_family
from recording import BLANK, sha, encode
from checks import ROOT, ROUTES, CONTROLS, corrupt
from qualify import CONTROLS as POLLS, pattern, check_mapping


def cases():
    for key in ("qualify",*("poll-"+k for k in POLLS),*ROUTES,*CONTROLS,"save-revised"):
        prefix={"qualify":"q3",**{"poll-"+n:"s3"+n for n in POLLS}}.get(key,key)
        yield key,prefix


def mapping(base,pin):
    """Single two-frame container round trip per tool, outside the replay cases."""
    before=pattern()
    case=dict(input=sha(encode(2,[],before)),initial=sha(before))
    for ref in "bh":
        folder=base/"captures"/f"map3-{ref}"
        check_mapping(folder,pin)
        case[ref]=dict(events=digest(folder/"events.raw"),save=digest(folder/"logical.raw"))
        if ref=="b":
            case[ref]["snapshots"]=digest(folder/"frames.raw")
    return case


def catalog(base,verify=True):
    pin=json.loads((ROOT/"tools/v3.json").read_text())
    table={"mapping":mapping(base,pin)}
    for key,prefix in cases():
        rec=ROOT/"recordings"/(key+".rec")
        case=table[key]={"input":digest(rec)}
        for ref in "bh":
            p=base/"captures"/(prefix+"-"+ref)
            before=BLANK
            if key=="cold2":
                before=(base/f"captures/cold1-{ref}/logical.raw").read_bytes()
            if key in ("load","primary","mirror"):
                before=(base/f"captures/save-revised-{ref}/logical.raw").read_bytes()
                if key!="load":
                    before=corrupt(before,key=="mirror")
            require(case.setdefault("initial",sha(before))==sha(before),"Different starting saves")
            total=int(rec.read_text().splitlines()[-1].split()[1])
            passes=[]
            for suffix in ("","2","3"):
                run=Path(str(p)+suffix)
                check_family(run,pin,before,total,rec.read_bytes(),suffix=="3")
                result=json.loads((run/"result.json").read_text())
                del result["seconds"]
                if verify:
                    for field,path in (("events","events.raw"),("snapshots","frames.raw"),("save","logical.raw")):
                        if field=="snapshots" and ref=="h" or suffix=="3" and field!="events":
                            continue
                        require(result[field]==digest(run/path),f"Digest mismatch: {run}/{path}")
                passes.append(result)
            require(passes[0]==passes[1],f"Full passes differ: {prefix}-{ref}")
            case[ref]={**passes[0],"reduced":passes[2]["events"]}
    return table


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("base",type=Path)
    args=parser.parse_args()
    expected=json.loads((ROOT/"tools/reference-hashes.json").read_text())
    require(catalog(args.base)==expected,"Unexpected reference artifacts")
    print("All reference artifact digests match")
