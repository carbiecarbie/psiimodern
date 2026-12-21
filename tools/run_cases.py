"""Reproduce v3 from pinned builds, in a new private evidence tree."""
from pathlib import Path
import argparse
import json

from checks import ROUTES, CONTROLS, corrupt, check
from evidence import require
from qualify import ROOT, CONTROLS as POLLS, pattern, main as qualify
from recording import BLANK, encode, sha
from reference import run_one, write_json

SHOTS={
    "q3":[719,1000,2399],
    "opening":[719,2399,6000,12000,17999],
    "new-game":[1669,3600,3849,3859,3899],
    "transition":[3913,4170,4300,4399],
    "town":[3849,3929,4775,5708,6708,7449],
    "battle":[5349,5860,6129,7200,9300,9450,9600,9949],
    "cold1":[1649], "cold2":[1649],
    "save":[4457,4578,4650,4690,4740,4820,4950,5149],
    "save-revised":[4457,4740,4820,4868,4950,5149],
    "load":[1598,1610,1694,1980,2400,2800,2999],
    "primary":[1519,1799], "mirror":[1519,1799],
}


def run_case(base,rom,name,recording,save=BLANK,passes=3):
    for tool in ("blastem","hawk"):
        for i in range(1,passes+1):
            folder=name+"-"+tool[0]+(str(i) if i>1 else "")
            run_one(base,rom,recording,folder,tool,i==3,save,SHOTS.get(name,()))


def agreed(base,name):
    a,b=[(base/f"captures/{name}-{ref}/logical.raw").read_bytes() for ref in "bh"]
    require(a==b,"Starting images differ. Keep the cases separate.")
    return a


def prepare(base):
    pin=json.loads((ROOT/"tools/v3.json").read_text())
    for rel,digest in pin["files"].items():
        require(sha((ROOT/rel).read_bytes())==digest,f"Pinned source mismatch: {rel}")
    pin["files"]={str(ROOT/rel):digest for rel,digest in pin["files"].items()}
    dest=base/"pins/v3.json"
    require(not dest.exists(),"Use an empty private evidence directory")
    dest.parent.mkdir(exist_ok=True)
    write_json(dest,pin)


def main(base,rom):
    require(base.is_dir() and not any((p/".git").exists() for p in (base,*base.parents)),
            "Choose an evidence directory outside Git")
    rec=ROOT/"recordings"
    prepare(base)
    data=pattern()
    mapping=base/"pattern.rec"
    mapping.write_bytes(encode(2,[],data))
    run_case(base,rom,"map3",mapping,data,1)
    run_case(base,rom,"q3",rec/"qualify.rec")
    for key in POLLS:
        run_case(base,rom,"s3"+key,rec/f"poll-{key}.rec")
    qualify(base,3)
    for name in ROUTES+CONTROLS:
        data=BLANK
        if name=="cold2":
            data=agreed(base,"cold1")
        if name=="save":
            # Keep the missed first attempt separate.
            run_case(base,rom,"save",rec/"save.rec")
            require(agreed(base,"save")==agreed(base,"cold1"),"First save attempt changed")
        if name in ("load","primary","mirror"):
            data=agreed(base,"save-revised")
            if name!="load":
                data=corrupt(data,name=="mirror")
        tag="save-revised" if name=="save" else name
        run_case(base,rom,tag,rec/f"{tag}.rec",data)
        check(base,name)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("evidence",type=Path)
    parser.add_argument("rom",type=Path)
    args=parser.parse_args()
    main(args.evidence.resolve(),args.rom.resolve())
