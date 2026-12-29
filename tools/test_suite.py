"""Serialize the Windows suite and account for each executable test by name."""
import argparse
import ctypes
from ctypes import wintypes
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import time
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import coverage as cov

PORTABLE = set("""
player_link battle_tests field_view_tests drum_synthetic
control_tests reference_probe reference_checks group_tests replay_faults save_tests platform_tests video_trial
reference_tools clock_tests bus_tests video_tests processor_tests sound_tests
main_vectors sound_vectors nmos_signals refresh_signals video_pins sound_signals
ownership offline_psg_audio offline_audio
""".split())
PRIVATE = set("""
native_board native_wait native_wait_reset
frame_lineup frame_lineup_timing frame_choices frame_choices_timing
frame_fighters frame_fighters_timing frame_strikes frame_strikes_timing
frame_enemies frame_enemies_timing frame_cast frame_cast_timing
frame_ending frame_ending_timing frame_combat frame_combat_timing
frame_turns frame_turns_timing frame_levels frame_levels_timing
frame_room frame_room_timing
frame_party_desk frame_party_desk_timing
frame_treatment frame_treatment_timing
frame_shops frame_shops_timing
frame_storage frame_storage_timing
frame_travel frame_travel_timing
frame_departures frame_departures_timing
frame_transactions frame_transactions_timing
frame_interaction frame_interaction_timing
frame_story frame_story_timing
frame_contents frame_contents_timing
frame_population frame_population_timing
frame_actors frame_actors_timing
frame_obstacles frame_obstacles_timing
frame_movement frame_movement_timing
frame_exploration frame_exploration_timing
frame_triggers frame_triggers_timing
frame_terrain frame_terrain_timing
frame_party_graphics frame_party_graphics_timing
field_exchange frame_inventory frame_techniques frame_equipment frame_inventory_timing frame_techniques_timing frame_equipment_timing
frame_layout frame_fields frame_dialogs frame_layout_timing frame_fields_timing frame_dialogs_timing
frame_window frame_window_timing frame_text frame_text_timing
frame_wait frame_wait_timing frame_copies frame_copies_timing frame_interrupt frame_interrupt_timing
frame_transfers frame_tiles frame_fade frame_palette frame_display_timing frame_boot frame_objects frame_startup_timing
frame_opening frame_opening_timing frame_disk frame_naming frame_selection frame_menu_timing
drum_walk drum_trial drum_observer drum_paths
sound_dispatch sound_returns sound_restore sound_faults sound_requests sound_board sound_systems sound_prefix forced_first
later_battles gameplay cross_release bounded manifest_tests recorded_routes replay_matrix replay_modes integration_tests forced_tests
cartridge_tests video_chunks live_opening live_battle
""".split())


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


@contextmanager
def exclusive():
    # A named object outlives neither its handles nor a crashed runner.
    api = ctypes.WinDLL("kernel32", use_last_error=True)
    create = api.CreateMutexW
    create.argtypes = (wintypes.LPVOID, wintypes.BOOL, wintypes.LPCWSTR)
    create.restype = wintypes.HANDLE
    close = api.CloseHandle
    close.argtypes = (wintypes.HANDLE,)
    close.restype = wintypes.BOOL
    ctypes.set_last_error(0)
    handle = create(None, False, r"Local\PSIIModern-CTest")
    error = ctypes.get_last_error()
    if not handle:
        raise ctypes.WinError(error)
    try:
        require(error != 183, "Another complete PSIIModern test run is active")
        yield
    finally:
        if not close(handle):
            raise ctypes.WinError(ctypes.get_last_error())


def sha(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def inventory(root):
    return {p.relative_to(root).as_posix(): sha(p) for p in root.iterdir()
            if p.is_file() and p.suffix.lower() in (".exe", ".dll", ".a")}


def outside_git(path):
    path = path.resolve()
    return not path.is_relative_to(ROOT) and not any(
        (p / ".git").exists() for p in (path, *path.parents))


def validate(names, mode):
    want = PORTABLE if mode == "ci" else PORTABLE | PRIVATE
    require(len(names) == len(set(names)) and set(names) == want,
            f"Test inventory differs. Missing {sorted(want-set(names))}, extra {sorted(set(names)-want)}")


def check_inventory(tests, mode):
    validate([t["name"] for t in tests], mode)
    for item in tests:
        props = {p["name"]: p["value"] for p in item["properties"]}
        require(not props.get("DISABLED") and not props.get("WILL_FAIL") and item.get("command"),
                f"Inactive or inverted test {item['name']}")
        require(("rom" in props.get("LABELS", [])) == (item["name"] in PRIVATE),
                f"Wrong cartridge classification for {item['name']}")
        if item["name"] == "gameplay":
            required = {"bounded", *("sound_" + group for group in cov.SOUND_PROBES),
                        *("frame_" + group for group in cov.frame.GROUPS)}
            missing = required.difference(props.get("DEPENDS", ()))
            require(not missing, f"Missing gameplay prerequisites: {sorted(missing)}")


def proof_commands(build):
    """Derive the whole proof command from the configured inputs, not the test listing."""
    cache = {}
    for line in (build / "CMakeCache.txt").read_text(encoding="utf-8").splitlines():
        name, sep, value = line.partition("=")
        if sep and ":" in name and not line.startswith(("#", "//")):
            cache[name.partition(":")[0]] = value

    def binary(name):
        return (build / (name + ".exe")).as_posix()

    python = cache["Python3_EXECUTABLE"]
    isolated = [python, "-B", "-I", "-S"]
    nm = cache["CMAKE_NM"]
    images = [cache["PSII_ROM"], cache["PSII_FIRST"]]
    tests = (ROOT / "tests").as_posix()
    probes = [binary("frame_isolated"), binary("frame_original")]
    bounds = [binary("bounded"), binary("bounded_control")]
    music = binary("music_checks")
    expected = {
        "gameplay": [*isolated, tests+"/gameplay.py", binary("gameplay"), *images, nm, *bounds, music, *probes],
        "bounded": [python, "-I", "-S", "-B", tests+"/bounded.py", nm, *bounds, *images],
        "field_exchange": [*isolated, tests+"/frame/exchange.py", binary("verify_route"),
                           cache["PSII_SHORT"], *images],
    }
    for group in cov.SOUND_PROBES:
        expected["sound_"+group] = [*isolated, tests+"/music.py", music, group, *images]
    for group in cov.frame.GROUPS:
        expected["frame_"+group] = [*isolated, tests+"/frame/check.py", group, nm, *probes, *images]
    for case in PRIVATE:
        if case.startswith("frame_") and case.endswith("_timing"):
            expected[case] = [binary("frame_directed"), case[6:-7], *images]
    return expected, list(map(Path, images)), Path(nm)


def check_commands(build, tests):
    commands = {item["name"]: item["command"] for item in tests}
    expected, images, nm = proof_commands(build.resolve())
    for name, command in expected.items():
        require(commands.get(name) == command, f"Wrong proof command for {name}")
    return images, nm


def frame_evidence(build, work, tests):
    """Re-read the proof files, even when rechecking after CTest has exited."""
    build = build.resolve()
    images, nm = check_commands(build, tests)
    driver = ROOT / "tests/frame/check.py"
    native, control = (build / name for name in ("frame_isolated.exe", "frame_original.exe"))
    for label, image in zip(cov.RELEASES, images, strict=True):
        cov.read_rom(image, label)
    evidence = {}
    for group in cov.frame.GROUPS:
        for label, image in zip(cov.RELEASES, images, strict=True):
            key = "frame-" + group + "/" + label.replace(" ", "-")
            edges = work / key / "visits.edges"
            files = cov.check_frame(edges, driver, ROOT / "tools/frame_walk.py", ROOT / "tools/coverage.py",
                                    image, nm, native, control)
            evidence[key] = {"receipt": sha(edges.with_suffix(".json")),
                             **{suffix: files["reference."+suffix] for suffix in ("bin", "path", "txt")}}
    return evidence


def check_report(report, mode):
    root = ET.parse(report).getroot()
    results = root.findall(".//testcase")
    validate([r.attrib["name"] for r in results], mode)
    require(root.tag == "testsuite" and int(root.attrib["tests"]) == len(results)
            and not any(int(root.get(field, 0)) for field in ("errors", "failures", "skipped", "disabled")),
            "Inconsistent test totals")
    for result in results:
        require(result.attrib.get("status") == "run"
                and all(result.find(tag) is None for tag in ("skipped", "failure", "error")),
                f"Test did not pass {result.attrib['name']}")
    return len(results)


def check_links(work, files):
    path = work / "player-link.json"
    links = json.loads(path.read_bytes())
    for target, proof in (("psiimodern", links), ("audit_header", links["header"]),
                          ("audit_link", links["library"]),
                          ("audit_main_header", links["main_header"]),
                          ("audit_main_link", links["main_library"])):
        require(proof["binary"] == files[target + ".exe"], f"Unmatched link audit for {target}")
    return sha(path)


def recheck(build, work, mode):
    """Bind an on-disk report to its inventory, link controls and actual build."""
    info = json.loads((work / "passed.json").read_bytes())
    report, listing = work / "results.xml", work / "inventory.json"
    require(info["mode"] == mode and info["report"] == sha(report)
            and info["inventory"] == sha(listing), "Run identity changed")
    tests = json.loads(listing.read_bytes())["tests"]
    check_inventory(tests, mode)
    require(info["passed"] == check_report(report, mode), "Test total changed")
    require(info["binaries"] == inventory(build), "Build identity changed")
    require(info["links"] == check_links(work, info["binaries"]), "Changed link audit")
    if mode == "local":
        require(frame_evidence(build, work, tests) == info["frames"], "Changed isolated frame evidence")
    return info


def run(args, log=None):
    build = args.build.resolve(strict=True)
    work = args.output.resolve()
    require(not work.exists() and outside_git(work), "Use a fresh output folder outside Git")
    work.mkdir()
    temp = work / "temp"
    temp.mkdir()
    env = dict(os.environ, TMP=str(temp), TEMP=str(temp), TMPDIR=str(temp),
               PSII_TEST_OUTPUT=str(work), PYTHONDONTWRITEBYTECODE="1")
    ctest = ["ctest", "--test-dir", build]
    raw = subprocess.check_output([*ctest, "--show-only=json-v1"], env=env)
    tests = json.loads(raw)["tests"]
    check_inventory(tests, args.mode)
    if args.mode == "local":
        check_commands(build, tests)
    listing = work / "inventory.json"
    listing.write_bytes(raw)
    before = inventory(build)
    require({"psiimodern.exe", "verify_route.exe"} <= before.keys(), "Missing player or verifier")
    begin = time.monotonic()
    report = work / "results.xml"
    subprocess.run([*ctest, "--output-junit", report, "--output-on-failure", "--no-tests=error",
                    "--test-output-size-passed", "1048576", "--test-output-size-failed", "1048576",
                    "-j", str(args.jobs)], env=env, check=True, stdout=log,
                   stderr=subprocess.STDOUT if log is not None else None)
    count = check_report(report, args.mode)
    require(listing.read_bytes() == raw, "Test inventory changed during validation")
    require(inventory(build) == before, "Build changed during validation")
    info = dict(mode=args.mode, binaries=before, passed=count, inventory=sha(listing),
                links=check_links(work, before),
                seconds=round(time.monotonic()-begin, 3), report=sha(report), jobs=args.jobs)
    if args.mode == "local":
        info["frames"] = frame_evidence(build, work, json.loads(raw)["tests"])
    with (work / "passed.json").open("x", encoding="utf-8") as f:
        json.dump(info, f, indent=2, sort_keys=True)
    print(args.mode, info["passed"], "tests, no skipped or failed checks,", info["seconds"], "seconds", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("ci", "local"))
    parser.add_argument("build", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--jobs", type=int, choices=range(1, 17), default=6)
    with exclusive():
        run(parser.parse_args())
