"""Summarize a full pass, keeping the per-entry and per-frame evidence private."""
from collections import Counter
import argparse
import bisect
import csv
import json
from pathlib import Path

from evidence import records, require, identity, boundary, PERIOD

DRAW = {0x6b9c,0x6b9e,*range(0x6ba4,0x6bb9,2)}


def overlap(address,width,value,at):
    """Extract a byte from an overlapping big-endian write, including long stores."""
    if address<=at<address+width:
        return value >> (8*(address+width-at-1)) & 255
    return None


def span(values):
    return [len(values),min(values),max(values)] if values else [0,None,None]


def cpu_read(data,width):
    return data >> (8*(width-1))


def match_interrupts(events):
    """Use source clocks. Stable sorting retains emission order only for ties."""
    pending=None
    repeated=0
    assertions=[]
    for tick,kind in sorted(events,key=lambda event:event[0]):
        if kind=="V":
            repeated+=int(pending is not None)
            pending=tick
        else:
            require(pending is not None,"Acceptance without a timed assertion")
            assertions.append(pending)
            pending=None
    return assertions,repeated,int(pending is not None)


def seed_store(writes,hawk):
    """A complete store, in observed bus order. Ambiguous sequences stay unknown."""
    shape=[(pc,addr,width) for _,pc,addr,width,_ in writes]
    if hawk and shape==[(0x6bb8,0xfff636,4)]:
        return writes[0][4]
    if (not hawk and shape==[(0x6bb8,0xfff636,2),(0x6bb8,0xfff638,2)]
            and writes[0][0]<writes[1][0]):
        return (writes[0][4]<<16)|writes[1][4]
    return None


def draw_outcome(row,returned,loads,writes,hawk):
    tick,pc,seed=row[1],row[2],row[5]
    end,resumed=returned
    start=bisect.bisect_left(loads,tick)
    result={"outcome":"Unknown","return":end,"resumed_pc":resumed}
    if not start or pc!=resumed or (pc==0x6b9e and seed!=0):
        return result
    foreground=loads[start-1]
    # Only consider the first resumed draw and stop at the next invocation.
    after=bisect.bisect_right(loads,end)
    if after-start!=1:
        return result
    stop=min(end+PERIOD,loads[after] if after<len(loads) else end+PERIOD)
    relevant=[w for w in writes if foreground<=w[0]<stop]
    result["writes"]=relevant
    if any(w[0]<loads[start] for w in relevant):
        return result
    during=seed_store([w for w in relevant if w[0]<end],hawk)
    following=seed_store([w for w in relevant if w[0]>=end],hawk)
    if during is not None and following is not None:
        result.update(handler_store=during,resumed_store=following,
                      outcome="same value stored twice" if during==following else "different resumed value")
    return result


def analyze(folder):
    meta=identity(folder)
    hawk=meta["reference"]=="hawk"
    n=meta["frames"]
    summary=Counter()
    entries=[]
    frames=[]
    interrupts=[]
    markers=Counter()
    modes=Counter()
    zeros=Counter()
    queue=[]
    writes=[]
    draw_hits=[]
    draw_loads=[]
    returns=[]
    main_ports=Counter()
    z_ports=Counter()
    stack_returns=[]
    status=Counter()
    written=set()
    unread=set()
    gaps=[]
    last_sample=None
    last_port=None
    poll_times=[]
    first_poll=False
    requests=[]
    grant_times=[]
    poll_delays=[]
    release_times=[]
    accepted=[]
    adjustments=[]
    dma=None
    overflows=set()
    lengths=[]
    durations=[]
    busy_count=[0,0]
    bursts=[[],[]]
    last_h=None
    last_a=None
    last_end=0
    local=0
    h_count=0
    state={}
    commands=Counter()
    retry_pc=Counter()
    examples={}
    for t,k,pc,a,b,c,d in records(folder/"events.raw"):
        # The idle command loop accounts for millions of reads. Keep a count
        # by value and leave all individual reads in the source stream.
        if k==122 and a==8191:
            commands[c]+=1
            continue
        if k==70:  # F
            require(pc==local and t==boundary(local,hawk),"Unexpected frame interval")
            require(last_end<t,"Backwards video time")
            last_end=t
            frames.append([local,t,h_count,c,*state["L"],*state["M"],*state["N"],*state["X"],*state["Y"]])
            local+=1
            h_count=0
            continue
        if k in (35,67,118,83):
            continue
        kind=chr(k)
        if kind in "LMNXY":
            require(pc==local,"Frame key out of sequence")
            state[kind]=(a,b,c,d)
        elif kind=="J":
            adjustments.append((local,t,a,b))
        elif kind=="V":
            summary["assert"]+=1
            interrupts.append((t,"V"))
            if not hawk and (b>>8)&7>=6:
                summary["mask_at_vdp_observation"]+=1
        elif kind=="A":
            if a==6:
                last_a=(t,b)
                summary["ack"]+=1
                interrupts.append((t,"A"))
            else:
                summary[f"other_irq_{a}"]+=1
        elif kind=="H":
            require(pc==0x5a90 and last_a and last_a[1]==a and last_a[0]<=t,
                    f"Entry/ack mismatch at {local}")
            require(not entries or t>=entries[-1][1],"Backwards handler time")
            h_count+=1
            if not c:summary["zeros"]+=1
            last_h=t
            entries.append([local,t,a,b,c,d,None,last_a[0]])
            last_a=None
            if a in DRAW:draw_hits.append(len(entries)-1)
        elif kind=="K":
            require(entries and len(entries[-1])==8 and t==last_h,"Missing entry context")
            entries[-1].extend([a,b,c,d])
            modes[f"{c:02x}/{entries[-1][4]:02x}"]+=1
            if not entries[-1][4]:
                zeros[f"{c:02x}/{entries[-1][2]:06x}/{(entries[-1][3]>>8)&7}"]+=1
        elif kind=="T":
            require(last_h is not None and t>=last_h,"Orphan return")
            returns.append((t,a))
            summary["return"]+=1
            durations.append(t-last_h)
            if a!=entries[-1][2]:
                summary["redispatch_irq" if a==0x5a90 else "other_dispatch_after_rte"]+=1
            last_h=None
        elif kind=="I":
            markers[f"{pc:x}"]+=1
            if pc==0x6b98:
                draw_loads.append(t)
            if pc in (0x200,0xd610,0xd700,0xd712,0xd71e,0xd75c,0x8a92,0xd280,
                      0xd288,0xd28c,0xd6d4,0xd6fe,0xf428,0xf48a,0xf266,0x11800):
                stack_returns.append([local,t,pc,a,b,c,d])
            if pc==0x38fc and (b&65535)==0xe400:
                accepted.append(local)
        elif kind=="G":
            summary["grants"]+=1
            grant_times.append(t)
        elif kind=="D":
            if hawk:
                ty=a&255
                length=a>>8
                src=c
            else:
                ty=2 if a>>22==2 else 3 if a>>22==3 else int((c>>16)&15==1)
                length=(c&65535) or 65536
                src=a
                require(dma is None,"Overlapping BlastEm transfers")
                dma=t
            label=["palette_or_scroll","vram","fill","copy"][ty]
            summary["dma_"+label]+=1
            if d&0x4000:summary["dma_display_on"]+=1
            if ty<2:
                addr=(src&0x7fffff)*2
                if addr==0xfffb00 and b==0:summary["palette"]+=1
                if addr==0xfff800 and b==0xb800:summary["sprites"]+=1
                if 0xc0000<=addr<0x200000:summary["dma_after_rom"]+=1
            examples.setdefault("dma_"+label,[t,pc,src,b,length,d])
        elif kind=="d":
            if not hawk:
                require(dma is not None and t>=dma,"Unpaired DMA end")
                lengths.append(t-dma)
                dma=None
            elif a<2:
                summary["dma_stall_ticks"]+=c
        elif kind=="P":
            summary["stall_ticks"]+=a
            if b:summary["dma_stall_ticks"]+=a
        elif kind=="O":
            overflows.add((local,d>>16))
        elif kind in "RWzZ":
            z=kind in "zZ"
            write=kind in "WZ"
            if not z and a>=0xff0000:
                val=overlap(a,b,c,0xfff62a)
                if val is not None:
                    if pc!=0x5b10:
                        queue.append((t,pc,val))
                    elif val==0:summary["clear"]+=1
                if a<=0xfff639 and a+b>0xfff636:
                    writes.append([t,pc,a,b,c])
                continue
            if not z and 0x200000<=a<0x204000:
                summary["cart_write" if write else "cart_read"]+=1
                continue
            if not z and a==0xa11100:
                high=cpu_read(c,b)
                if write:
                    if high&1:
                        summary["requests"]+=1
                        requests.append(t)
                        first_poll=False
                    else:
                        summary["releases"]+=1
                        if not first_poll:summary["release_no_poll"]+=1
                        release_times.append(t)
                else:
                    summary["poll"]+=1
                    if not (high&1) and not first_poll:
                        first_poll=True
                        summary["first_success"]+=1
                        if requests:
                            poll_delays.append(t-requests[-1])
                            poll_times.append((len(requests)-1,t))
                continue
            if (z and a<0x4000) or (not z and 0xa00000<=a<0xa04000):
                off=a&8191
                if write:
                    for i in range(b):
                        written.add(off+i)
                    if off<=8191<off+b:summary["command_write"]+=1
                elif z:
                    summary["other_tail_reads"]+=1
                    if off not in written:
                        unread.add(off)
                        summary["reads_before_write"]+=1
                elif off==0x1ffd and c&128:
                    summary["retry_bit"]+=1
                    retry_pc[f"{pc:x}"]+=1
                continue
            if (z and 0x4000<=a<=0x4003) or (not z and 0xa04000<=a<=0xa04003):
                idx=int(z)
                who="z" if z else "main"
                port=a&3
                if write:
                    (z_ports if z else main_ports)[port]+=1
                    if port==0:
                        last_port=c
                    elif port==1 and last_port==0x2a:
                        summary[who+"_dac"]+=1
                        if last_sample is not None:
                            gaps.append(t-last_sample)
                        last_sample=t
                else:
                    status[f"{who}/{port}/{c:02x}"]+=1
                    summary[who+"_status"]+=1
                    if c&128:
                        summary[who+"_busy"]+=1
                        busy_count[idx]+=1
                    elif busy_count[idx]:
                        bursts[idx].append(busy_count[idx])
                        busy_count[idx]=0
                continue
            if write and ((z and 0x7f10<=a<0x7f18) or (not z and 0xc00010<=a<0xc00018)):
                who="z" if z else "main"
                summary[who+"_psg"]+=1
                if c&159==159:summary[who+"_mute_latch"]+=1
                continue
            if not z and 0xc00000<=a<0xc00004:
                if d&0x4000 and (d>>16)<224:
                    prefix="enabled_line_" if hawk or not 12<=(d&255)<172 else "visible_slot_"
                    summary[prefix+("write" if write else "read")]+=1
                continue
            if not z and not write and 0xc0000<=a<0x200000:
                summary["reads_past_rom"]+=1
    require(local==n and not h_count,"Incomplete route")
    assertions,repeated,pending=match_interrupts(interrupts)
    require(len(assertions)==len(entries),"Missing handler")
    for row,assertion in zip(entries,assertions):
        require(assertion<=row[7]<=row[1],"Invalid interrupt timing")
        row[6]=assertion
    summary["assert_again_before_ack"]=repeated
    # A grant can be emitted from inside a request before the enclosing
    # CPU write returns. Pair *source clocks*, never adjacent file rows.
    grants=[]
    by_request={}
    for tick in grant_times:
        index=bisect.bisect_right(requests,tick)-1
        if index<0 or index in by_request:
            summary["grant_ordinal_ambiguous"]+=1
            continue
        by_request[index]=tick
        grants.append(tick-requests[index])
        if index<len(release_times) and tick>release_times[index]:
            summary["grant_stamp_after_release"]+=1
    if not hawk:
        summary["release_no_visible_grant"]=sum(i not in by_request for i in range(len(release_times)))
        summary["poll_before_grant_stamp"]=sum(by_request.get(i,t)>t for i,t in poll_times)
    summary["pending_at_end"]=pending
    summary["overflow_lines"]=len(overflows)
    summary["unpaired_dma_start"]=int(dma is not None)
    summary["command_reads"]=sum(commands.values())
    summary["command_nonzero"]=sum(commands.values())-commands[0]
    summary["frames_without_entry"]=sum(not f[2] for f in frames)
    summary["frames_multiple_entries"]=sum(f[2]>1 for f in frames)
    summary["entries"]=len(entries)
    summary["frames"]=n
    summary["draw_candidates"]=len(draw_hits)
    summary["foreground_draws"]=len(draw_loads)-len(entries)
    summary["seed_bus_writes"]=len(writes)
    summary["queue_writes"]=len(queue)
    ticks=[x[0] for x in queue]
    draws=[]
    for ix in draw_hits:
        row=entries[ix]
        outcome=(draw_outcome(row,returns[ix],draw_loads,writes,hawk)
                 if ix<len(returns) else {"outcome":"Unknown"})
        draws.append((ix,row,outcome))
    for row in entries:
        idx=bisect.bisect_right(ticks,row[1])
        row.extend(queue[idx-1] if idx else (None,)*3)
        row.extend(queue[idx] if idx<len(queue) else (None,)*3)
    result=dict(totals=summary,marker_counts=markers,control=accepted,
                mode_selector=modes,zero_pc_mask=zeros,draws=draws,
                ports_main=main_ports,ports_z=z_ports,status=status,commands=commands,
                command_tail_unwritten=sorted(unread),retry_pcs=retry_pc,
                main_busy_runs=span(bursts[0]),z_busy_runs=span(bursts[1]),
                request_to_grant=span(grants),request_to_poll=span(poll_delays),
                sample_gaps=span(gaps),dma_elapsed=span(lengths),handler_ticks=span(durations),
                save_and_battle=stack_returns,adjustments=adjustments,examples=examples)
    return result,entries,frames


ENTRY_HEADER="frame,tick,pc,sr,selector,seed,assertion,ack,sp,live_sr,mode,pause,prev_tick,prev_pc,prev_value,next_tick,next_pc,next_value"
FRAME_HEADER="frame,tick,entries,buttons,mode,map,x,y,window,cursor,message,scene,pad,remaining,demo,script,battle,battle_message,slot,event,window_1,window_2,choice,title"


def write_tables(folder):
    result,entries,frames=analyze(folder)
    for name,header,rows in (("entries",ENTRY_HEADER,entries),("video",FRAME_HEADER,frames)):
        with (folder/(name+".csv")).open("w",newline="") as f:
            out=csv.writer(f,lineterminator="\n")
            out.writerow(header.split(","))
            out.writerows(rows)
    (folder/"summary.json").write_text(json.dumps(result,indent=2)+"\n")
    print(folder.name,result["totals"],flush=True)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders",type=Path,nargs="+")
    for path in parser.parse_args().folders:
        write_tables(path)
