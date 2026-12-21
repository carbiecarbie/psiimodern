"""Find positive evidence of a missed queue deadline in an observed battle loop."""
import argparse
from collections import Counter
from pathlib import Path

from checks import load_csv
from evidence import records, require, PERIOD


def classify(row, prior_return, resumed, *, period=PERIOD,
             object_pcs=(0x30e,0x312), sprite_pcs=(0x554,0x55e)):
    """Do not label an arbitrary absent or delayed write as a late update."""
    if row["selector"]:
        return "queued"
    if row["pc"] in (0x6b90,0x6b94):
        return "wait"
    if row["mode"]==12 and row["next_pc"]==0x7d4e and row["next_value"]==16:
        return "before field setup write"
    if row["mode"]!=20 or row["pause"] or row["sr"]&0x700!=0x500:
        return "unclassified"
    if None in (prior_return,resumed,row["assertion"],row["ack"],row["next_tick"],row["prev_tick"]):
        return "unclassified"
    if not (row["prev_tick"]<prior_return<row["assertion"]<=row["ack"]<=row["tick"]
            <resumed<row["next_tick"]<row["assertion"]+period):
        return "unclassified"
    if row["prev_value"]!=24 or row["next_value"]!=24:
        return "unclassified"
    if row["prev_pc"]==0x86de and row["next_pc"] in (0x86de,0x874c):
        if row["pc"] in (0x6bf8,0x6c02,0x6c06,0x6c0a):
            return "entry effect"
    if row["prev_pc"]==row["next_pc"]==0x874c:
        if row["pc"] in object_pcs:
            return "object loop"
        if row["pc"] in sprite_pcs:
            return "sprite loop"
    return "unclassified"


def census(folder):
    entries=load_csv(folder/"entries.csv")
    returns=[]
    writes=[]
    # Initial Z80 RAM is verified clear. Only replay trace writes into a
    # private analysis buffer, never into either running emulator.
    tail=bytearray(8192)
    touched=set()
    read=set()
    before_command=0
    sample_extension=0
    for t,k,pc,a,b,c,d in records(folder/"events.raw"):
        if k==122 and a<0x4000:
            off=a&8191
            require(tail[off]==c,f"Z80 read disagrees with last write at {off:#x}")
            if off==8191:
                before_command+=int(off not in touched)
            else:
                read.add(off)
                sample_extension+=int(6830<=off<6830+495)
        elif (k==90 and a<0x4000) or (k==87 and 0xa00000<=a<0xa04000):
            for i in range(b):
                off=(a+i)&8191
                tail[off]=(c>>(8*(b-1-i)))&255
                touched.add(off)
        elif k==84:
            returns.append((t,a))
        elif k==87 and a==0xfff62a and b==1 and c==24:
            writes.append((t,pc))
    require(len(returns)==len(entries),"Unmatched dispatch count")
    writes=set(writes)
    counts=Counter()
    combat=[]
    effect_writers=Counter()
    for i,row in enumerate(entries):
        end,resume_pc=returns[i]
        require(end>row["tick"],"Return before entry")
        category=classify(row,returns[i-1][0] if i else None,end)
        if category in ("entry effect","object loop","sprite loop"):
            require(resume_pc==row["pc"],"No direct evidence of resumption")
            require((row["next_tick"],row["next_pc"]) in writes,"Missing physical queue write")
            require((row["prev_tick"],row["prev_pc"]) in writes,"Missing earlier queue write")
            if category=="entry effect":
                effect_writers[hex(row["next_pc"])]+=1
            else:
                combat.append(dict(frame=row["frame"],pc=hex(row["pc"]),work=category,
                                   queue_delay=row["next_tick"]-row["assertion"]))
        counts[category]+=1
    return dict(entries=dict(counts),combat=combat,effect_writers=dict(effect_writers),
                command_before_first_write=before_command,
                other_tail_addresses=sorted(read),sample_extension_reads=sample_extension)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders",type=Path,nargs="+")
    for folder in parser.parse_args().folders:
        print(folder.name,census(folder),flush=True)
