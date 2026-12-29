"""Build, sign and check the Android package.

build OUTPUT --version 1.2.0-beta.1 --sdl ARCHIVE --inputs FOLDER
    Exports the committed source to a new folder, builds the unsigned package and checks it.
sign OUTPUT --key KEYSTORE
    Signs that package and checks the result. Android's own tool asks for the password on
    the terminal. This script never sees it.
check OUTPUT
    Repeats every check on the signed package. Needs no key.

ANDROID_HOME names the Android SDK. Nothing is written outside OUTPUT.
"""
import argparse
from collections import Counter
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tarfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.append(str(ROOT / "tests"))
from player_link import NATIVE, references

APP = "org.psiimodern.game"
ACTIVITY = APP + ".PlayerActivity"
SDL = "SDL2-2.32.10"
SDL_DIGEST = "5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165"
NDK, BUILD_TOOLS, CMAKE = "28.2.13676358", "36.0.0", "3.22.1"
LIBRARIES = {f"lib/arm64-v8a/lib{name}.so" for name in ("main", "SDL2", "c++_shared")}
SYSTEM = set("libc.so libdl.so libm.so liblog.so libandroid.so libGLESv1_CM.so libGLESv2.so libOpenSLES.so".split())
FACES = ("jersey-20", "cinzel-decorative", "cinzel", "ibm-plex-mono")
LICENCES = {"licenses/" + name for name in ("Nuked-OPN2-LGPL.txt", "SDL2.txt", "Android-NDK.txt",
                                            *(face + "-LICENSE.txt" for face in FACES))}
ENTRIES = LIBRARIES | {"assets/" + name for name in LICENCES | {"LICENSE.txt", "NOTICES.txt"}} | {
    "AndroidManifest.xml", "classes.dex", "resources.arsc",
    "META-INF/com/android/build/gradle/app-metadata.properties", "META-INF/version-control-info.textproto"}
# The whole manifest. A permission, service or test entry would be one more element.
ELEMENTS = Counter({"manifest": 1, "uses-sdk": 1, "uses-feature": 2, "application": 1, "meta-data": 1,
                    "activity": 1, "intent-filter": 1, "action": 1, "category": 1})
CERTIFICATE = ROOT / "android/certificate.sha256"
PIECE = 32
# Android 7 and later read v2, and v3 can change the key on Android 9. The older
# kind adds files to the package, and v4 a second file beside it.
SCHEMES = [f"--v{n}-signing-enabled={'true' if n in (2, 3) else 'false'}" for n in (1, 2, 3, 4)]


def require(ok, error):
    if not ok:
        raise ValueError(error)


def digest(data):
    return sha256(data).hexdigest()


def only(found, what):
    found = list(found)
    require(len(found) == 1, f"Expected one {what}, found {len(found)}")
    return found[0]


def run(*command, given="", **options):
    done = subprocess.run([str(c) for c in command], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          input=given.encode(), **options)
    text = done.stdout.decode("utf-8", "replace").replace("\r", "")
    require(done.returncode == 0, f"{Path(str(command[0])).name} ended with {done.returncode}\n{text[-3000:]}")
    return text


def number(version):
    """The number that Android compares. A beta counts below its final version."""
    parts = re.fullmatch(r"(\d+)\.(\d\d?)\.(\d\d?)(?:-beta\.([1-9]\d?))?", version)
    require(parts, "A version is like 1.2.0 or 1.2.0-beta.1")
    major, minor, patch = map(int, parts.groups()[:3])
    return major * 1000000 + minor * 10000 + patch * 100 + int(parts[4] or 99)


class Sdk:
    def __init__(self):
        self.home = Path(os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT") or "")
        require((self.home / "build-tools").is_dir(), "Set ANDROID_HOME to the Android SDK")
        exe, bat = (".exe", ".bat") if os.name == "nt" else ("", "")
        build, llvm = self.home / "build-tools" / BUILD_TOOLS, only(
            (self.home / "ndk" / NDK / "toolchains/llvm/prebuilt").glob("*/bin"), "compiler of NDK " + NDK)
        self.notice = llvm.parent / "NOTICE"
        self.aapt, self.align, self.sign = build / f"aapt2{exe}", build / f"zipalign{exe}", build / f"apksigner{bat}"
        self.nm, self.readelf = llvm / f"llvm-nm{exe}", llvm / f"llvm-readelf{exe}"
        self.dwarf, self.demangle = llvm / f"llvm-dwarfdump{exe}", llvm / f"llvm-cxxfilt{exe}"
        self.ninja = self.home / "cmake" / CMAKE / f"bin/ninja{exe}"
        for tool in (self.aapt, self.align, self.sign, self.nm, self.readelf, self.dwarf,
                     self.demangle, self.ninja, self.notice):
            require(tool.is_file(), f"Missing {tool}")


def export(folder, working_tree):
    """The committed source, or the files as they are now. Returns the revision and one digest of it all."""
    git = ["git", "-C", ROOT]
    revision = run(*git, "rev-parse", "HEAD").strip()
    changed = run(*git, "status", "--porcelain").strip()
    require(working_tree or not changed, "Commit first, or use --working-tree for a trial")
    folder.mkdir()
    if working_tree:
        for name in sorted(set(run(*git, "ls-files", "-z", "-co", "--exclude-standard").split("\0")) - {""}):
            if (ROOT / name).is_file():     # not one that was deleted and not committed yet
                (folder / name).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(ROOT / name, folder / name)
    else:
        archive = folder.parent / "source.tar"
        run(*git, "archive", "--format=tar", "-o", archive, "HEAD")
        with tarfile.open(archive) as files:
            files.extractall(folder)
        archive.unlink()
    files = sorted(p for p in folder.rglob("*") if p.is_file())
    listing = "".join(f"{digest(p.read_bytes())}  {p.relative_to(folder).as_posix()}\n" for p in files)
    (folder.parent / "source.sha256").write_text(listing, encoding="utf-8", newline="\n")
    return dict(revision=revision, committed=not changed, source=digest(listing.encode()))


def unpack_sdl(archive, output):
    require(digest(archive.read_bytes()) == SDL_DIGEST, f"{archive.name} is not the original {SDL}.tar.gz")
    with tarfile.open(archive) as files:
        # The rest is for other systems and has links, which Windows may refuse.
        kept = [m for m in files if re.match(rf"{SDL}/(?:src|include|cmake|android-project|[^/]+$)", m.name)
                and "android-project-ant" not in m.name]
        files.extractall(output, kept)
    return output / SDL


def names(entries):
    """Exactly the expected files. A cartridge, save or key would be one more."""
    pictures = {n for n in entries if re.fullmatch(r"res/[\w-]+\.(?:png|xml)", n)}
    require(len(entries) == len(set(entries)), "Repeated file in the package")
    require(len(pictures) == 4, f"Expected the four files of the icon, found {sorted(pictures)}")
    wrong = set(entries) - pictures ^ ENTRIES
    require(not wrong, f"Missing or unexpected in the package: {sorted(wrong)}")


def manifest(text, version):
    elements = Counter(re.findall(r"^ *E: (\S+)", text, re.M))
    require(elements == ELEMENTS, f"Unexpected elements in the manifest: {dict((elements - ELEMENTS) | (ELEMENTS - elements))}")
    values = {}
    for name, quoted, plain in re.findall(r'^ *A: (?:\S+/)?([\w:.]+?)(?:\(0x\w+\))?=(?:"([^"]*)".*|(\S+))$', text, re.M):
        values.setdefault(name.split(":")[-1], []).append(quoted or plain)
    for name, expected in dict(package=[APP], versionCode=[str(number(version))], versionName=[version],
                               minSdkVersion=["24"], targetSdkVersion=["35"], allowBackup=["false"],
                               extractNativeLibs=["false"], exported=["true"]).items():
        require(values.get(name) == expected, f"Unexpected {name}: {values.get(name)}")
    require(ACTIVITY in values["name"], "Missing activity")
    for name in ("debuggable", "testOnly", "sharedUserId", "usesCleartextTraffic", "taskAffinity"):
        require(name not in values, f"Unexpected {name}")


def counts(piece):
    """Whether bytes or 16-bit words only count up or down, as in any program's tables."""
    words = [int.from_bytes(piece[i:i + 2], "big") for i in range(0, len(piece), 2)]
    return len({b - a & 65535 for a, b in zip(words, words[1:])}) == 1 or \
        len({b - a & 255 for a, b in zip(piece, piece[1:])}) == 1


def pieces(cartridge):
    """Every distinct stretch of a cartridge that says something about it."""
    cut = (cartridge[i:i + PIECE] for i in range(0, len(cartridge) - PIECE + 1, PIECE))
    return {p for p in cut if len(set(p)) > 8 and not counts(p)}


def holds(data, wanted):
    return any(data[i:i + PIECE] in wanted for i in range(len(data) - PIECE + 1))


def private_paths(output, sdk):
    """Folders of this computer, in both spellings. The shortest ones cover the rest."""
    for path in {output, ROOT, sdk.home, Path.home()}:
        for text in {str(path), path.as_posix(), str(path).replace("\\", "\\\\")}:
            yield text.encode()


INLINED = re.compile(r'''DW_TAG_inlined_subroutine\s+DW_AT_abstract_origin\s+\(0x\w+\s"(\w+)"\)\s+
    DW_AT_(?:low_pc\s+\((0x\w+)\)\s+DW_AT_high_pc\s+\((0x\w+)\) | ranges\s+\(0x\w+((?:\s+\[0x\w+,\s0x\w+\))*)\))''', re.X)


def inlined(debug, start, end):
    """Functions that the compiler placed inside others, with at least one address in the program's code."""
    found = set()
    for name, low, high, ranges in INLINED.findall(debug):
        places = [(low, high)] if low else re.findall(r"\[(0x\w+), (0x\w+)\)", ranges)
        if any(start <= int(a, 16) < int(b, 16) <= end for a, b in places):
            found.add(name)
    return found


def player(sdk, library, deps, commands):
    """Every function in the library, with a symbol or inside another one. Refuses a reference
    processor and the absence of a part that took the place of one."""
    symbols = run(sdk.nm, "-C", library)
    start, size = (int(x, 16) for x in only(
        re.findall(r" \.text +PROGBITS +(\w+) \w+ (\w+) ", run(sdk.readelf, "-SW", library)), "code section"))
    names = inlined(run(sdk.dwarf, "--debug-info", library), start, start + size)
    symbols += run(sdk.demangle, given="\n".join(sorted(names)) + "\n")
    found = references(deps, commands, symbols)
    require(not found, f"A reference processor is in the player: {sorted(found)}")
    for marker in (*NATIVE, "SDL_main", "PlayerActivity_setAway"):
        require(marker in symbols, f"Missing {marker}")
    return symbols


def libraries(sdk, apk, folder, native, built):
    """Page size, wanted libraries and the link between what is packed and what was compiled."""
    folder.mkdir(exist_ok=True)
    with zipfile.ZipFile(apk) as package:
        for name in sorted(LIBRARIES):
            require(package.getinfo(name).compress_type == zipfile.ZIP_STORED, f"{name} is compressed")
            (folder / Path(name).name).write_bytes(package.read(name))
    identity = {}
    for file in (folder / Path(name).name for name in LIBRARIES):
        text = run(sdk.readelf, "-hldnW", file)
        require("AArch64" in text, f"{file.name} is not for 64-bit ARM")
        loads = [int(x, 16) for x in re.findall(r"^ *LOAD .*?(0x[0-9a-f]+)$", text, re.M)]
        require(loads and min(loads) >= 16384, f"{file.name} does not fit pages of 16 KiB")
        needed = set(re.findall(r"\(NEEDED\).*\[(.+)]", text))
        require(needed <= SYSTEM | {Path(n).name for n in LIBRARIES}, f"{file.name} needs {sorted(needed)}")
        identity[file.name] = re.findall(r"Build ID: (\w+)", text)
    for name in ("libmain.so", "libSDL2.so"):
        same = re.findall(r"Build ID: (\w+)", run(sdk.readelf, "-n", built / name))
        require(len(same) == 1 and identity[name] == same, f"{name} did not come from this build")
    commands = run(sdk.ninja, "-C", native, "-t", "commands", "main").replace("\\", "/")
    objects = set(re.findall(r" -o (\S+\.o) -c ", commands))
    deps = run(sdk.ninja, "-C", native, "-t", "deps", *sorted(o for o in objects if "sdl2/" not in o)).replace("\\", "/")
    require(len(objects) > 90 and deps.count("(VALID)") > 80 and "(STALE)" not in deps, "Missing compilation records")
    symbols = player(sdk, built / "libmain.so", deps, commands)
    require("rial" not in "".join(re.findall(r"Java_\S+|PSII_TRIAL", symbols + commands)), "The entry for recordings is in the player")
    return dict(build=identity["libmain.so"][0], units=len(objects))


def certificate(sdk, apk):
    text = run(sdk.sign, "verify", "--verbose", "--print-certs", "--min-sdk-version", "24", apk)
    require("Android Debug" not in text, "Signed with the key for trials")
    require(re.search(r"^Verified using v2 scheme.*: true$", text, re.M), "Android 7 needs a v2 signature")
    require("Number of signers: 1\n" in text, "Expected one signer")
    found = only(set(re.findall(r"certificate SHA-256 digest: ([0-9a-f]{64})", text)), "certificate")
    if CERTIFICATE.is_file():
        require(CERTIFICATE.read_text().strip() == found, "Another key than the one of the earlier versions")
    else:
        print(f"First use of this key. Keep its certificate in {CERTIFICATE.relative_to(ROOT).as_posix()}: {found}")
    return found


def check(sdk, output, apk, facts, cartridges, signed):
    source, sdl, inputs = output / "source", output / SDL, Path(facts["inputs"])
    with zipfile.ZipFile(apk) as package:
        require(package.testzip() is None, "Damaged package")
        entries = [i.filename for i in package.infolist()]
        names(entries)
        data = {name: package.read(name) for name in entries}
    texts = {"LICENSE.txt": source / "LICENSE", "NOTICES.txt": source / "android/notices/NOTICES.txt",
             "licenses/Nuked-OPN2-LGPL.txt": inputs / "Nuked-OPN2/LICENSE", "licenses/SDL2.txt": sdl / "LICENSE.txt",
             "licenses/Android-NDK.txt": sdk.notice,
             **{f"licenses/{face}-LICENSE.txt": source / f"artwork/fonts/{face}-LICENSE.txt" for face in FACES}}
    for name, file in texts.items():
        require(data["assets/" + name] == file.read_bytes(), f"Different licence text: {name}")
    listed = set(re.findall(r"licenses/[\w.+-]+\.txt", data["assets/NOTICES.txt"].decode()))
    require(listed == LICENCES, f"The notices do not match the licences: {sorted(listed ^ LICENCES)}")
    manifest(run(sdk.aapt, "dump", "xmltree", apk, "--file", "AndroidManifest.xml"), facts["version"])
    run(sdk.align, "-c", "-P", "16", "4", apk)
    for name, content in data.items():
        for path in private_paths(output, sdk):
            require(path.lower() not in content.lower(), f"A folder of this computer is in {name}")
        require(b"PRIVATE KEY-----" not in content, f"A key is in {name}")
        require(b"TrialActivity" not in content and b"SaveTests" not in content, f"The entry for trials is in {name}")
    for file in cartridges:
        wanted = pieces(file.read_bytes())
        require(len(wanted) > 10000, f"{file.name} is not a complete cartridge")
        for name, content in data.items():
            require(not holds(content, wanted), f"Data of {file.name} is in {name}")
    result = libraries(sdk, apk, output / "libraries", output / facts["native"], output / facts["built"])
    result["entries"] = {name: digest(content) for name, content in sorted(data.items())}
    if signed:
        require(result["entries"] == facts["entries"], "Signing changed the contents")
        result["certificate"] = certificate(sdk, apk)
    result |= dict(bytes=apk.stat().st_size, sha256=digest(apk.read_bytes()))
    print(f"{apk.name}: {result['bytes']} bytes, {len(entries)} files, {result['units']} compiled units, Build ID {result['build']}")
    print(f"SHA-256 {result['sha256']}" + (f"\nCertificate {result['certificate']}" if signed else ""))
    print("All checks passed" + (f", {len(cartridges)} cartridges compared" if cartridges else ". No cartridge was compared"))
    return result


def build(sdk, args):
    output, version = args.output.resolve(), args.version
    code = number(version)
    require(not output.exists(), f"{output} already exists")
    require(not any((p / ".git").exists() for p in output.parents), "Build outside Git")
    output.mkdir(parents=True)
    facts = dict(version=version, number=code, inputs=str(args.inputs.resolve()),
                 **export(output / "source", args.working_tree))
    sdl = unpack_sdl(args.sdl, output)
    (output / "tmp").mkdir()
    env = dict(os.environ, ANDROID_HOME=str(sdk.home), PSII_SDL=str(sdl), PSII_INPUTS=facts["inputs"],
               PSII_ANDROID_BUILD=str(output / "build"), **dict.fromkeys(("TMP", "TEMP", "TMPDIR"), str(output / "tmp")))
    android = output / "source/android"
    command = [android / "gradlew.bat"] if os.name == "nt" else ["bash", android / "gradlew"]
    kinds = ["assembleRelease"] + (["assembleTrial"] if args.trial else [])
    print(f"Building {version}, number {code}, from {facts['revision'][:12]}{'' if facts['committed'] else ' with local changes'}", flush=True)
    text = run(*command, *kinds, "--no-daemon", "--console=plain", "--project-cache-dir", output / "gradle",
               f"-PPSII_VERSION={version}", *(["--offline"] if args.offline else []), cwd=android, env=env)
    (output / "build.log").write_text(text, encoding="utf-8")
    packed = output / "build/outputs/apk"
    apk = output / f"PSIIModern-{version}-Android-arm64-unsigned.apk"
    shutil.copyfile(packed / "release/PSIIModern-release-unsigned.apk", apk)
    if args.trial:
        shutil.copyfile(packed / "trial/PSIIModern-trial.apk", output / f"PSIIModern-{version}-trial.apk")
    # Both kinds have a folder of their own. Only one of them has the trial entry.
    native = only((p.parent for p in (output / "build/cxx").glob("*/*/arm64-v8a/build.ninja")
                   if "PSII_TRIAL:BOOL=ON" not in (p.parent / "CMakeCache.txt").read_text(errors="replace")), "native build")
    kind, key = native.parts[-3:-1]
    facts |= dict(native=native.relative_to(output).as_posix(), built=f"build/intermediates/cxx/{kind}/{key}/obj/arm64-v8a")
    facts |= check(sdk, output, apk, facts, args.cartridge, False)
    (output / "package.json").write_text(json.dumps(facts, indent=2) + "\n", encoding="utf-8")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parts = p.add_subparsers(dest="action", required=True)
    b, s, c = (parts.add_parser(name) for name in ("build", "sign", "check"))
    for part in (b, s, c):
        part.add_argument("output", type=Path)
        part.add_argument("--cartridge", type=Path, action="append", default=[], help="Prove that none of its data is inside")
    b.add_argument("--version", required=True)
    b.add_argument("--sdl", type=Path, required=True, help=f"The original {SDL}.tar.gz")
    b.add_argument("--inputs", type=Path, required=True, help="Folder made by components.py")
    b.add_argument("--working-tree", action="store_true", help="Use the files as they are now, committed or not")
    b.add_argument("--trial", action="store_true", help="Also build the app that plays recordings")
    b.add_argument("--offline", action="store_true", help="Use only what Gradle already downloaded")
    s.add_argument("--key", type=Path, required=True)
    args = p.parse_args()
    sdk = Sdk()
    if args.action == "build":
        return build(sdk, args)
    output = args.output.resolve()
    facts = json.loads((output / "package.json").read_text(encoding="utf-8"))
    signed = output / f"PSIIModern-{facts['version']}-Android-arm64.apk"
    unsigned = output / f"PSIIModern-{facts['version']}-Android-arm64-unsigned.apk"
    if args.action == "sign":
        require(args.key.is_file(), f"Missing {args.key}")
        require(not signed.exists(), f"{signed.name} already exists")
        require(digest(unsigned.read_bytes()) == facts["sha256"], "The unsigned package changed after its checks")
        partial = signed.with_suffix(".partial")
        done = subprocess.run([str(x) for x in (sdk.sign, "sign", "--ks", args.key.resolve(), "--min-sdk-version", "24",
                                                *SCHEMES, "--out", partial, unsigned)])
        if done.returncode or not partial.is_file():
            partial.unlink(missing_ok=True)
            sys.exit("Nothing was signed")
        partial.rename(signed)
    result = check(sdk, output, signed, facts, args.cartridge, True)
    (output / f"{signed.name}.sha256").write_text(f"{result['sha256']}  {signed.name}\n", encoding="ascii", newline="\n")


if __name__ == "__main__":
    try:
        main()
    except ValueError as error:
        sys.exit(f"FAILED: {error}")
