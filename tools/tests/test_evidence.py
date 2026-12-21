import hashlib
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import recording as rec
import evidence as ev
from qualify import pattern, check_poll
from reference import swap_file


class RecordingTests(unittest.TestCase):
    def test_hold_power_and_release(self):
        raw=rec.encode(10,[(1,"UB"),(6,"-"),(9,"S")])
        count,inputs=rec.parse(raw,rec.BLANK)
        self.assertEqual(b"".join(rec.expand(count,inputs)),bytes([0]+[33]*5+[0]*3+[128]))

    def test_invalid_cases(self):
        raw=rec.encode(4,[(0,"L"),(1,"-")])
        for data in [raw[:-1],raw.replace(b"\n",b"\r\n"),raw+b"\n",
                     raw.replace(b"power",b"reset"),raw.replace(b"ntsc-v1",b"ntsc-v2"),
                     raw.replace(rec.ROM.encode(),b"0"*40),raw.replace(b"end 4",b"end 1"),
                     raw.replace(b"pad 1",b"pad 0"),raw.replace(b"pad 1",b"pad 01"),
                     raw.replace(b"0 L",b"0 LR"),raw.replace(b"0 L",b"0 UD"),
                     raw.replace(b"0 L",b"0 -"),raw.replace(b"0 L",b"0 LL"),
                     raw.replace(b"0 L",b"0 RL"),raw.replace(b"0 L",b"0 X")]:
            with self.subTest(data=data),self.assertRaises(ValueError):
                rec.parse(data,rec.BLANK)
        for save in [b"",bytes(8192)]:
            with self.assertRaises(ValueError):
                rec.parse(raw,save)

    def test_catalog(self):
        folder=Path(__file__).resolve().parents[2]/"recordings"
        for p in folder.glob("*.rec"):
            if rec.sha(rec.BLANK).encode() in p.read_bytes():
                with self.subTest(p=p):
                    rec.parse(p.read_bytes(),rec.BLANK)

    def test_odd_lane(self):
        data=pattern()
        self.assertEqual(hashlib.sha256(data).hexdigest(),
                         "28228937e55af53c1517329fdbfd33d2d43200d0be86f765eae4dfae6f07f5b1")
        for hawk in (True,False):
            raw=rec.packed(data,hawk)
            self.assertEqual(rec.unpacked(raw,hawk),data)
            with self.assertRaises(ValueError):
                rec.unpacked(raw[:-1],hawk)
            self.assertNotEqual(rec.unpacked(raw[::-1],hawk),data)
        self.assertEqual(rec.packed(data,True)[::2],rec.BLANK)


class ComparatorTests(unittest.TestCase):
    def setUp(self):
        self.rows=[(100,1),(199,2),(200,3),(210,4)]

    def diff(self, index, other):
        result=ev.first_difference(self.rows,other)
        self.assertEqual(result,(index,self.rows[index] if index<4 else None,
                                other[index] if index<len(other) else None))

    def test_clean(self):
        self.assertIsNone(ev.first_difference(self.rows,self.rows.copy()))

    def test_omissions(self):
        for i in range(4):
            self.diff(i,self.rows[:i]+self.rows[i+1:])
        self.diff(4,self.rows+[(211,5)])

    def test_wrong_value(self):
        self.diff(1,[self.rows[0],(199,23),*self.rows[2:]])

    def test_reordering(self):
        self.diff(1,[self.rows[0],self.rows[2],self.rows[1],self.rows[3]])

    def test_one_tick(self):
        self.diff(3,[*self.rows[:3],(211,4)])

    def test_crossing(self):
        self.diff(1,[self.rows[0],(201,2),*self.rows[2:]])

    def test_counter_adjustment(self):
        rows=[(100,70,0,320,224,0,0),(210,67,40,217,222,0,0),
              (210,67,56,0,0,210,0),(212,82,3,4,1,7,0)]
        for hawk in (True,False):
            raw=list(ev.local_copy(rows,1,100,hawk))
            self.assertEqual(raw[1],(210,74,0,210,100,210,210))
            self.assertEqual(raw[2][0],110)
            self.assertEqual(raw[2][3:5],(217,222) if hawk else (117,122))
            self.assertEqual(raw[3][5],210 if hawk else 110)
            self.assertEqual(list(ev.recover_copy(raw,hawk)),rows)
            self.assertEqual(ev.first_difference(rows,ev.recover_copy(raw[:1]+raw[2:],hawk))[0],1)
            wrong=raw[:1]+[(210,74,0,210,99,210,210)]+raw[2:]
            self.assertEqual(ev.first_difference(rows,ev.recover_copy(wrong,hawk))[0],1)
        raw[3]=(110,67,56,0,0,111,0)
        with self.assertRaisesRegex(ValueError,"VDP"):
            list(ev.recover_copy(raw,False))
        clock=ev.SourceClock()
        for marker in [(210,74,0,210,211,210,210),(211,74,0,210,100,210,210),
                       (210,74,0,210,100,209,210)]:
            with self.assertRaises(ValueError):
                clock.adjust(marker)
        clock.adjust((4294967200,74,0,4294967200,4290000000,4294967200,4294967200))
        self.assertEqual(clock.stamp(6000000),4296000000)
        with self.assertRaises(ValueError):
            clock.stamp(2**32)
        with self.assertRaises(ValueError):
            list(ev.local_copy(rows,1,210,False))
        with self.assertRaises(ValueError):
            ev.restore(2**64-1,1)

    def test_stream_and_pair_order(self):
        with tempfile.TemporaryDirectory() as folder:
            inp=Path(folder)/"host"
            out=Path(folder)/"events"
            data=ev.EVENT.pack(2**35+1,82,3,4,5,6,7)
            swapped=bytearray(data)
            swapped[::2],swapped[1::2]=data[1::2],data[::2]
            inp.write_bytes(swapped)
            swap_file(inp,out)
            self.assertEqual(list(ev.records(out)),[(2**35+1,82,3,4,5,6,7)])
            self.assertEqual(out.read_bytes(),data)
            inp.write_bytes(data)
            ev.same_file(inp,out)
            inp.write_bytes(data[:-1])
            with self.assertRaisesRegex(ValueError,"byte 31"):
                ev.same_file(inp,out)
            with self.assertRaises(ValueError):
                list(ev.records(inp))

    def test_native_frame_intervals(self):
        for hawk in (True,False):
            for i in (1,76,77,78,4790,4791,10000,17999):
                ticks=ev.boundary(i,hawk)-ev.boundary(i-1,hawk)
                self.assertEqual(ticks,1004960 if i==77 and not hawk else 896040)
        self.assertEqual(ev.boundary(0,False),893220)
        self.assertEqual(ev.boundary(0,True),896040)

    def boot(self):
        cpu=[0]*64
        for i,v in {15:0xfffe00,16:518,17:9988,19:0xfffe00,22:64,42:192,
                    43:133,44:1,47:160,49:3,50:112,51:2,54:8192,55:24,
                    59:0xffffffff,60:255}.items():
            cpu[i]=v
        regs=bytes(10)+b"\xff"+bytes(13)
        rows=[(0,83,0,0,0,0,518)]
        rows.extend((0,67,i,*cpu[i:i+4]) for i in range(0,64,4))
        for i,data in enumerate([struct.pack("<64I",*cpu),bytes(65536),bytes(8192),
                                 bytes(65536),bytes(128),bytes(80),regs,rec.BLANK]+[b""]*4):
            h=ev.mix(data)
            rows.append((0,35,i,h&0xffffffff,h>>32,0,0))
        rows.extend((0,118,i,*regs[i:i+4]) for i in range(0,24,4))
        return cpu,rows

    def test_start_verification(self):
        cpu,rows=self.boot()
        self.assertEqual(ev.start(iter(rows),False,rec.BLANK),cpu)
        for i in [0,*range(1,17),*range(17,25),*range(29,35)]:
            index=3 if i<29 else 4
            bad=list(rows[i])
            bad[index]^=1
            with self.subTest(row=i),self.assertRaises(ValueError):
                ev.start(iter(rows[:i]+[tuple(bad)]+rows[i+1:]),False,rec.BLANK)

    def test_full_frame_and_persisted_save(self):
        cpu,rows=self.boot()
        t=ev.boundary(0,False)
        rows.extend([(84,82,0x206,0xa10001,1,160,0),(t,70,0,256,192,0,0x244)])
        cpu[58]=t
        rows.extend((t,67,i,*cpu[i:i+4]) for i in range(0,64,4))
        for i in range(12):
            h=ev.mix(rec.BLANK) if i==7 else 0
            rows.append((t,35,i,h&0xffffffff,h>>32,0,0))
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)
            (folder/"events.raw").write_bytes(b"".join(ev.EVENT.pack(*row) for row in rows))
            (folder/"logical.raw").write_bytes(rec.BLANK)
            (folder/"frames.raw").write_bytes(bytes(ev.SNAP_HEADER+ev.SNAP_RAM+4*256*192))
            def read():
                return list(ev.summary_stream(folder,False,1,rec.BLANK,b"\0",False))
            self.assertEqual(len(read()),14)
            (folder/"logical.raw").write_bytes(bytes(8192))
            with self.assertRaisesRegex(ValueError,"persisted save"):
                read()

    def test_poll_uses_physical_edge_and_game_read(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)/"case-b"
            folder.mkdir()
            rows=[]
            for i in range(725):
                t=ev.boundary(i-1,False)
                down=720<=i<724
                if i in (720,724):
                    rows.append((t,66,0,0 if down else 32,32 if down else 0,224,165))
                if i in (445,466,467,468,719,720,723,724):
                    rows.append((t+40,82,0x5ca8,0xa10003,1,111 if down else 127,0))
                    rows.append((t+41,78,i,0x1000 if down else 0,0,0,0))
                rows.append((ev.boundary(i,False),70,i,320,224,0,0))
            def check():
                (folder/"events.raw").write_bytes(b"".join(ev.EVENT.pack(*row) for row in rows))
                return check_poll(folder)
            self.assertEqual(check()[720][1],111)
            i=next(i for i,row in enumerate(rows) if row[1]==82 and row[5]==111)
            rows[i]=(*rows[i][:5],127,0)
            with self.assertRaisesRegex(ValueError,"Wrong B read"):
                check()
