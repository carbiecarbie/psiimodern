import csv
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from checks import corrupt, verify_save, valid_slot, endpoint, common, interrupt_outcomes, diagnostics
from evidence import EVENT, first_difference, boundary
from measure import overlap, DRAW, cpu_read, match_interrupts, analyze, ENTRY_HEADER
from timing import classify, census


class TraceTests(unittest.TestCase):
    def draw(self,hawk,pc=0x6b9c,seed=1,missing=False,reverse=False,changed=False):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)
            (folder/"start.json").write_text(json.dumps(dict(
                reference="hawk" if hawk else "blastem",frames=1)))
            rows=[]
            def add(kind,pc=0,a=0,b=0,c=0,d=0):
                rows.append(EVENT.pack(101+len(rows)-int(kind=="K"),ord(kind),pc,a,b,c,d))
            def write(value):
                if hawk:
                    add("W",0x6bb8,0xfff636,4,value)
                else:
                    for i in ((1,0) if reverse else (0,1)):
                        add("W",0x6bb8,0xfff636+2*i,2,value&65535 if i else value>>16)
            add("I",0x6b98)
            add("V")
            add("A",0,6,pc)
            add("H",0x5a90,pc,0x2500,0,seed)
            add("K",0x5a90)
            add("I",0x6b98)
            write(0x12345678)
            add("T",0x5b1a,pc)
            write(0x12345678+changed)
            if missing:
                rows.pop()
            for key in "LMNXY":
                add(key)
            rows.append(EVENT.pack(boundary(0,hawk),70,0,320,224,0,0))
            (folder/"events.raw").write_bytes(b"".join(rows))
            result,entries,frames=analyze(folder)
            self.assertEqual((len(entries),len(frames),result["totals"]["foreground_draws"]),(1,1,1))
            return result["draws"][0][2]

    def test_interrupted_draw_and_resumed_store(self):
        for hawk in (True,False):
            hit=self.draw(hawk)
            self.assertEqual(hit["outcome"],"same value stored twice")
            self.assertEqual(hit["handler_store"],0x12345678)
            self.assertEqual(len(hit["writes"]),2 if hawk else 4)
            self.assertEqual(self.draw(hawk,changed=True)["outcome"],"different resumed value")
            self.assertEqual(self.draw(hawk,missing=True)["outcome"],"Unknown")
            self.assertEqual(self.draw(hawk,0x6b9e)["outcome"],"Unknown")
            self.assertEqual(self.draw(hawk,0x6b9e,0)["resumed_store"],0x12345678)
        self.assertEqual(self.draw(False,reverse=True)["outcome"],"Unknown")

    def test_ordinal_diagnostic(self):
        left=dict(pc=0x118c6,selector=0,seed=1,mode=12,pause=0,frame=9,
                  assertion=100,prev_pc=0,next_pc=0x7d4e,next_tick=107)
        right=dict(left,pc=0x6b90,selector=16,prev_pc=0x7d4e,prev_tick=95,next_pc=0)
        result=diagnostics(([left,left],[left,right]))
        self.assertEqual(result["selector"][0],1)
        self.assertEqual([v["load_minus_assert"] for v in result["selector"][1]],[7,-5])
        self.assertIsNone(result["seed"])
        self.assertEqual(classify(dict(left,next_value=16),None,None),"before field setup write")

    def test_command_memory_and_sample_extension(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            (p/"entries.csv").write_text("frame,tick\n")
            stream=p/"events.raw"
            def raw(k,addr,width,value):
                return EVENT.pack(1,ord(k),0,addr,width,value,0)
            data=(raw("z",8191,1,0)+raw("W",0xa01ffe,2,0x1234)
                  +raw("z",8191,1,0x34)+raw("Z",6830,1,6)+raw("z",6830,1,6))
            stream.write_bytes(data)
            stats=census(p)
            self.assertEqual(stats["command_before_first_write"],1)
            self.assertEqual(stats["sample_extension_reads"],1)
            self.assertEqual(stats["other_tail_addresses"],[6830])
            stream.write_bytes(data+raw("z",6830,1,7))
            with self.assertRaisesRegex(ValueError,"last write"):
                census(p)

    def test_batched_assertion(self):
        self.assertEqual(match_interrupts([(7123,"A"),(6880,"V"),(7777,"V")]),
                         ([6880],0,1))
        self.assertEqual(match_interrupts([(2,"V"),(5,"V"),(5,"A")]),([5],1,0))
        with self.assertRaises(ValueError):
            match_interrupts([(5,"A"),(5,"V")])

    def test_late_evidence(self):
        row=dict(pc=0x30e,mode=20,pause=0,sr=0x2504,selector=0,assertion=100,
                 ack=110,tick=120,prev_pc=0x874c,prev_tick=1,prev_value=24,
                 next_pc=0x874c,next_tick=300,next_value=24)
        self.assertEqual(classify(row,50,150),"object loop")
        self.assertEqual(classify(dict(row,pc=0x55e),50,150),"sprite loop")
        self.assertEqual(classify(dict(row,pc=0x6c06,prev_pc=0x86de),50,150),"entry effect")
        for key,bad in dict(pc=0x6b90,mode=12,pause=1,sr=0x2700,selector=24,
                            assertion=None,ack=99,tick=109,prev_pc=1,next_pc=1,
                            prev_tick=51,next_tick=1000000,prev_value=20,next_value=20).items():
            self.assertNotEqual(classify({**row,key:bad},50,150),"object loop",key)
        self.assertEqual(classify(row,50,301),"unclassified")
        self.assertEqual(classify(row,None,150),"unclassified")

    def test_local_deadline_and_pcs_do_not_change_reference_classification(self):
        row=dict(pc=0x31a,mode=20,pause=0,sr=0x2504,selector=0,assertion=100,
                 ack=110,tick=120,prev_pc=0x874c,prev_tick=1,prev_value=24,
                 next_pc=0x874c,next_tick=300,next_value=24)
        local=dict(period=1792080,object_pcs=(0x31a,),sprite_pcs=(0x516,))
        self.assertEqual(classify(row,50,150),"unclassified")
        self.assertEqual(classify(dict(row,pc=0x30e),50,150,**local),"unclassified")
        self.assertEqual(classify(dict(row,pc=0x516),50,150,**local),"sprite loop")
        deadline=row["assertion"]+local["period"]
        self.assertEqual(classify(dict(row,next_tick=deadline-1),50,150,**local),"object loop")
        self.assertEqual(classify(dict(row,next_tick=deadline),50,150,**local),"unclassified")

    def test_physical_queue_writes_and_resume(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            with (p/"entries.csv").open("w",newline="") as f:
                out=csv.DictWriter(f,fieldnames=ENTRY_HEADER.split(","))
                out.writeheader()
                out.writerow(dict(frame=0,tick=30,pc=0x6b90,selector=24))
                out.writerow(dict(frame=1,tick=120,pc=0x30e,selector=0,mode=20,
                                  pause=0,sr=0x2500,assertion=100,ack=110,
                                  prev_pc=0x874c,prev_tick=1,prev_value=24,
                                  next_pc=0x874c,next_tick=300,next_value=24))
            def stream(resume=0x30e,queue=24):
                rows=[(1,87,0x874c,0xfff62a,1,24,0),(50,84,0,0x6b90,0,0,0),
                      (150,84,0,resume,0,0,0),(300,87,0x874c,0xfff62a,1,queue,0)]
                (p/"events.raw").write_bytes(b"".join(EVENT.pack(*row) for row in rows))
                return census(p)
            self.assertEqual(stream()["combat"],[dict(frame=1,pc="0x30e",work="object loop",
                                                       queue_delay=200)])
            with self.assertRaisesRegex(ValueError,"resumption"):
                stream(resume=0x5a90)
            with self.assertRaisesRegex(ValueError,"physical queue"):
                stream(queue=0)

    def test_map_word_changes_before_destination_step(self):
        blank=dict(mode=12,map=4,x=24,y=40,demo=0,script=0,event=0,
                   window_1=0,window_2=0,remaining=0,buttons=0)
        frames=[blank]*3852+[dict(blank,map=0,buttons=8),dict(blank,map=0,y=56),
                             dict(blank,map=0,buttons=2,y=57),dict(blank,map=0,y=72)]
        self.assertEqual(endpoint("transition",{"control":[3852,3854]},frames),(3854,3855))
        with self.assertRaises(ValueError):
            endpoint("transition",{"control":[3852]},frames)

    def test_overlapping_seed_writes(self):
        self.assertEqual([overlap(0xfff634,4,0x12345678,i)
                          for i in range(0xfff636,0xfff63a)],[0x56,0x78,None,None])
        self.assertEqual([overlap(0xfff638,2,0xabcd,i)
                          for i in range(0xfff636,0xfff63a)],[None,None,0xab,0xcd])
        self.assertEqual(overlap(0xfff62a,1,0x24,0xfff62a),0x24)
        self.assertEqual(cpu_read(0x0100,2),1)
        self.assertEqual(cpu_read(0x10,1),0x10)

    def test_draw_both_edges_and_exclusions(self):
        self.assertEqual(len(DRAW),13)
        for pc in (0x6b9c,0x6b9e,0x6ba4,0x6bb8):
            self.assertIn(pc,DRAW)
        for pc in (0x6b98,0x6ba0,0x6ba2,0x6ba5,0x6bba,0x6bbc):
            self.assertNotIn(pc,DRAW)
        with self.assertRaises(ValueError):
            interrupt_outcomes([dict(pc=0x6b9c)],dict(draws=[]))

    def test_entry_keys(self):
        row=dict(pc=0x6b94,sr=0x2500,selector=4,seed=1,mode=0,pause=0)
        for k,v in row.items():
            changed={**row,k:v+1}
            self.assertEqual(first_difference(common([row,row]),common([row,changed]))[0],1)

    def test_step_requires_control_and_distance(self):
        empty=dict(mode=12,map=4,x=712,y=296,demo=0,script=0,event=0,
                   window_1=0,window_2=0,remaining=0,buttons=0)
        frames=[dict(empty) for _ in range(3866)]
        frames[3849]["x"]=728
        frames[3850]["buttons"]=4
        result=dict(control=[3850])
        self.assertEqual(endpoint("new-game",result,frames),(3850,3865))
        for index,k in ((3865,"x"),(3865,"y"),(3865,"remaining"),(3849,"script"),
                        (3849,"window_2"),(3849,"event"),(3849,"demo")):
            frames[index][k]+=1
            with self.subTest(key=k),self.assertRaises(ValueError):
                endpoint("new-game",result,frames)
            frames[index][k]-=1


class RecoveryTests(unittest.TestCase):
    def setUp(self):
        self.image=bytearray(8192)
        for i in (0,0x1000):
            self.image[i+0x39c]=1
            self.image[i+0x39f]=1

    def test_checksum(self):
        data=self.image[:1024]
        self.assertTrue(valid_slot(data))
        data[0]^=1
        self.assertFalse(valid_slot(data))
        self.assertFalse(valid_slot(data[:-1]))

    def test_separate_cases(self):
        for mirror in (False,True):
            before=corrupt(self.image,mirror)
            differences=[i for i,(a,b) in enumerate(zip(before,self.image)) if a!=b]
            self.assertEqual(differences,[0x139e if mirror else 0x39e])
            for i in (0,0x1000):
                self.assertEqual(valid_slot(before[i:i+1024]),bool(i)!=mirror)
            name="mirror" if mirror else "primary"
            result=dict(marker_counts={"d700":1,"8a92":1},
                        save_and_battle=[[1,2,0xd280 if mirror else 0xd288],
                                         [2,3,0xd28c,4 if mirror else 0]])
            verify_save(name,before,self.image,result,[])
            with self.assertRaises(ValueError):
                verify_save(name,before,before,result,[])
            result["save_and_battle"][1][3]^=4
            with self.assertRaises(ValueError):
                verify_save(name,before,self.image,result,[])
