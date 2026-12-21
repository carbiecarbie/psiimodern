"""Replay one case from power-on in a new private directory on Windows."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import time

from recording import ROM, BLANK, sha, expand, parse, packed, unpacked

HERE = Path(__file__).resolve().parent
ZIP_HASH = "dd7cbd5e205b09c5bce6afabc4f8aa525acc0bbeb9753b198a8db3fe6a5e5717"
CORE = "BizHawk.Emulation.Cores.Consoles.Sega.gpgx.GPGX"
SAVE_NAME = "Phantasy Star II (UE) (REV02) [!].SaveRAM"
BINARY = "psii-m1-084e05/primary/blastem"
WSL = ["wsl.exe","-d","Ubuntu","--exec"]
CONFIG = dict(
    LastWrittenFrom="2.11.1", LastWrittenFromDetailed="Version 2.11.1",
    StartPaused=True, ClockThrottle=False, SoundEnabled=False, BackupSaveram=False,
    AutosaveSaveRAM=False, UpdateAutoCheckEnabled=False, RunInBackground=True,
    CoreSyncSettings={CORE:{
        "$type": CORE+"+GPGXSyncSettings, BizHawk.Emulation.Cores",
        "UseSixButton":False, "ControlTypeLeft":1,"ControlTypeRight":0,
        "Region":1,"ForceVDP":1,"LoadBIOS":False,"Overscan":0,"GenesisFMSoundChip":3,
    }}
)


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def write_json(path, data):
    path.write_text(json.dumps(data, indent=2, sort_keys=True)+"\n",newline="\n")


def swap_file(source, dest):
    with source.open("rb") as inp, dest.open("xb") as out:
        while block := bytearray(inp.read(1<<20)):
            if len(block)%32:
                raise ValueError("Partial event")
            block[0::2], block[1::2] = block[1::2], block[0::2]
            out.write(block)


def run_one(evidence, rom, recording, case, tool, light=False, save=BLANK, shots=()):
    raw = recording.read_bytes()
    total, changes = parse(raw,save)
    if hashlib.sha1(rom.read_bytes()).hexdigest()!=ROM:
        raise ValueError("Unexpected cartridge")
    if not case or not case.isascii() or not all(c.isalnum() or c in "-_" for c in case):
        raise ValueError("Use a new simple case name")
    if tool not in ("blastem","hawk"):
        raise ValueError("Invalid reference")
    if not evidence.is_dir() or any((p/".git").exists() for p in (evidence,*evidence.parents)):
        raise ValueError("The evidence directory must exist outside Git")
    hawk = tool=="hawk"
    out = evidence/"captures"/case
    out.mkdir(parents=True)
    host = out/"host" if hawk else out
    identity = dict(rom=ROM,save=sha(save),recording=sha(raw),frames=total,
                    full=not light,reference=tool,format=1)
    for name in ("reference.py","reference.lua","recording.py"):
        identity[name]=digest(HERE/name)
    if hawk:
        archive=evidence/"downloads/BizHawk-2.11.1-win-x64.zip"
        if digest(archive)!=ZIP_HASH:
            raise ValueError("Unexpected host archive")
        host.mkdir()
        subprocess.run(["tar.exe","-xf",str(archive),"-C",str(host)],check=True)
        core=host/"dll/gpgx.wbx.zst"
        subprocess.run([r"C:\msys64\usr\bin\zstd.exe","-qf",str(evidence/"builds/gpgx.wbx"),
                        "-o",str(core)],check=True)
        identity.update(core=digest(core),exe=digest(host/"EmuHawk.exe"),zip=ZIP_HASH)
        shutil.copyfile(HERE/"reference.lua",host/"reference.lua")
        write_json(host/"private.ini",CONFIG)
        identity["config"]=digest(host/"private.ini")
        shutil.copyfile(host/"private.ini",out/"start.ini")
        (host/"pass.txt").write_text(str(int(not light))+"\n"+"".join(f"{i}\n" for i in shots),newline="\n")
        container=host/"Genesis/SaveRAM"/SAVE_NAME
        cmd=[str(host/"EmuHawk.exe"),"--gdi","--config=private.ini","--lua=reference.lua","m1.gen"]
    else:
        home=subprocess.check_output(WSL+["printenv","HOME"],text=True).strip()
        exe=home+"/"+BINARY
        identity["exe"]=subprocess.check_output(WSL+["sha256sum",exe],text=True).split()[0]
        config=(evidence/"builds/blastem-2b2a182f4522/default.cfg").read_bytes()
        config=config.replace(b"1 gamepad6.1",b"1 gamepad3.1",1).replace(b"2 gamepad6.2",b"2 none",1)
        cfg=host/".config/blastem/blastem.cfg"
        cfg.parent.mkdir(parents=True)
        cfg.write_bytes(config)
        identity["config"]=sha(config)
        container=host/".local/share/blastem/m1/save.sram"
        cmd=WSL+["/bin/bash","-c",
                 'ulimit -c 0; export HOME="$PWD"; unset M1_FULL; '
                 +("" if light else "export M1_FULL=1; ")+
                 'exec "$1" -b 0 -r U -m gen m1.gen',"run",exe]
    shutil.copyfile(rom,host/"m1.gen")
    container.parent.mkdir(exist_ok=True,parents=True)
    container.write_bytes(packed(save,hawk))
    with (host/"pad.raw").open("xb") as f:
        f.writelines(expand(total,changes))
    write_json(out/"start.json",identity)
    t=time.monotonic()
    info=subprocess.STARTUPINFO()
    info.dwFlags|=subprocess.STARTF_USESHOWWINDOW
    info.wShowWindow=subprocess.SW_HIDE
    with (out/"host.log").open("wb") as log:
        subprocess.run(cmd,cwd=host,stdout=log,stderr=subprocess.STDOUT,check=True,
                       startupinfo=info,timeout=max(60,total/5))
    if hawk:
        if (host/"driver.log").read_text().splitlines()[-1]!="ok":
            raise ValueError("Lua driver did not finish")
        swap_file(host/"pairs.raw",out/"events.raw")
    with (out/"events.raw").open("rb") as stream:
        stream.seek(-32,2)
        end=struct.unpack("<Q6I",stream.read(32))
        if end[1:3]!=(ord("#"),11) or end[5]!=total-1:
            raise ValueError(f"Missing final frame {total-1}")
    logical=unpacked(container.read_bytes(),hawk)
    if hawk and not light and logical!=unpacked((host/"endpoint.raw").read_bytes(),True):
        raise ValueError("Exit save differs from endpoint")
    if not light:
        (out/"logical.raw").write_bytes(logical)
    duration=time.monotonic()-t
    result=dict(seconds=duration,events=digest(out/"events.raw"))
    if not light:
        result["save"]=sha(logical)
        if not hawk:
            result["snapshots"]=digest(out/"frames.raw")
    write_json(out/"result.json",result)
    print(case,round(duration,2),result["events"],flush=True)
    return out


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("evidence",type=Path)
    p.add_argument("rom",type=Path)
    p.add_argument("recording",type=Path)
    p.add_argument("case")
    p.add_argument("tool",choices=["blastem","hawk"])
    p.add_argument("--light",action="store_true")
    p.add_argument("--save",type=Path)
    p.add_argument("--shots",type=int,nargs="*",default=[])
    args=p.parse_args()
    run_one(args.evidence.resolve(),args.rom.resolve(),args.recording,args.case,args.tool,
            args.light,args.save.read_bytes() if args.save else BLANK,args.shots)
