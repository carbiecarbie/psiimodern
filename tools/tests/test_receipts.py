"""Controls for fresh Windows runs and the read-only packaging check."""
from contextlib import chdir
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import test_suite as suite
import verify_builds as builds


class ReceiptTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.build = self.root / "bin"
        self.build.mkdir()
        tests = [{"name": name, "command": [name], "properties": []} for name in sorted(suite.PORTABLE)]
        self.listing = self.root / "inventory.json"
        builds.save(self.listing, {"tests": tests})
        self.tests = tests
        self.report = self.root / "results.xml"
        self.xml = ET.Element("testsuite", tests=str(len(tests)))
        for test in tests:
            ET.SubElement(self.xml, "testcase", name=test["name"], status="run")
        ET.ElementTree(self.xml).write(self.report)
        for name in ("psiimodern", "audit_header", "audit_link", "audit_main_header",
                     "audit_main_link", "verify_route"):
            (self.build / (name + ".exe")).write_bytes(name.encode())
        files = suite.inventory(self.build)
        self.info = dict(mode="ci", binaries=files, report=suite.sha(self.report),
                         inventory=suite.sha(self.listing), passed=len(tests))
        self.links = self.root / "player-link.json"
        builds.save(self.links, dict(binary=files["psiimodern.exe"],
                                    header=dict(binary=files["audit_header.exe"]),
                                    main_header=dict(binary=files["audit_main_header.exe"]),
                                    main_library=dict(binary=files["audit_main_link.exe"]),
                                    library=dict(binary=files["audit_link.exe"])))
        self.info["links"] = suite.sha(self.links)
        builds.save(self.root / "passed.json", self.info)

    def check(self):
        return suite.recheck(self.build, self.root, "ci")

    def test_clean_then_stale(self):
        self.assertEqual(self.check(), self.info)
        for path in (self.report, self.listing, self.links, self.build / "psiimodern.exe"):
            raw = path.read_bytes()
            path.write_bytes(raw + b" ")
            with self.assertRaises(RuntimeError):
                self.check()
            path.write_bytes(raw)
        raw = self.links.read_bytes()
        proof = builds.read(self.links)
        for name in ("header", "library", "main_header", "main_library", None):
            altered = proof.copy()
            if name:
                altered[name] = dict(binary="other")
            else:
                altered["binary"] = "other"
            self.links.write_text(json.dumps(altered))
            with self.assertRaisesRegex(RuntimeError, "link audit"):
                self.check()
        self.links.write_bytes(raw)
        self.assertEqual(self.check(), self.info)

    def test_inventory(self):
        for field, value in (("WILL_FAIL", True), ("DISABLED", True), ("LABELS", ["rom"])):
            altered = dict(self.tests[0], properties=[dict(name=field, value=value)])
            with self.assertRaises(RuntimeError):
                suite.check_inventory([altered, *self.tests[1:]], "ci")
        for tests in (self.tests[:-1], self.tests + self.tests[:1],
                      [dict(self.tests[0], command=[]), *self.tests[1:]]):
            with self.assertRaises(RuntimeError):
                suite.check_inventory(tests, "ci")
        with self.assertRaises(RuntimeError):
            suite.check_inventory(self.tests, "local")

    def local_listing(self):
        tests = self.tests + [dict(name=k, command=[k], properties=[dict(name="LABELS", value=["rom"])])
                              for k in sorted(suite.PRIVATE)]
        gameplay = next(t for t in tests if t["name"] == "gameplay")
        deps = ["bounded", *("sound_" + g for g in suite.cov.SOUND_PROBES),
                *("frame_" + g for g in suite.cov.frame.GROUPS)]
        gameplay["properties"].append(dict(name="DEPENDS", value=deps))
        return tests, deps

    def test_prerequisites(self):
        tests, deps = self.local_listing()
        suite.check_inventory(tests, "local")
        for index in range(len(deps)):
            name = deps.pop(index)
            with self.subTest(name=name), self.assertRaisesRegex(RuntimeError, name):
                suite.check_inventory(tests, "local")
            deps.insert(index, name)

    def test_frame_evidence(self):
        # Synthetic proof files with independently sealed contents. Exercise
        # collection before the first suite receipt and after it exists.
        driver = suite.ROOT / "tests/frame/check.py"
        native, control = [self.build / ("frame_" + f + ".exe") for f in ("isolated", "original")]
        nm, image, other = (self.root / k for k in ("nm", "rev", "other"))
        for path in (native, control, nm, image, other):
            path.write_bytes(path.name.encode())
        cache = dict(CMAKE_NM=nm, Python3_EXECUTABLE=Path(sys.executable), PSII_SHORT=self.root,
                     PSII_ROM=image, PSII_FIRST=other)
        (self.build / "CMakeCache.txt").write_text("".join(
            f"{k}:FILEPATH={v.as_posix()}\n" for k, v in cache.items()), encoding="utf-8")
        pins = {name: hashlib.sha1(path.read_bytes()).hexdigest()
                for name, path in (("Rev A", image), ("First", other))}
        folders = [self.root / "frame-text" / label for label in ("Rev-A", "First")]
        for folder, rom in zip(folders, (image, other)):
            folder.mkdir(parents=True)
            edges = folder / "visits.edges"
            edges.write_bytes(b"1 2")
            files = suite.cov.frame_streams(folder)
            data = [f.suffix.encode() for f in files]
            for file, contents in zip(files, data):
                file.write_bytes(contents)
            inputs = (driver, suite.cov.frame.__file__, suite.cov.__file__, rom, nm, native, control)
            files[0].write_bytes(b"x")
            with self.assertRaisesRegex(ValueError, "Changed frame output"):
                suite.cov.record_frame(edges, data, *inputs)
            self.assertFalse(edges.with_suffix(".json").exists())
            files[0].write_bytes(data[0])
            suite.cov.record_frame(edges, data, *inputs)

        with patch.object(suite.cov, "RELEASES", pins), patch.object(suite.cov.frame, "GROUPS", {"text": {}}):
            commands, _, _ = suite.proof_commands(self.build)
            tests = [dict(name=k, command=list(v)) for k, v in commands.items()]
            def collect():
                return suite.frame_evidence(self.build, self.root, tests)
            clean = collect()
            self.assertEqual(len(clean), 2)
            local, _ = self.local_listing()
            for item in local:
                if item["name"] in commands:
                    item["command"] = commands[item["name"]]
                if item["name"] in suite.PRIVATE:
                    ET.SubElement(self.xml, "testcase", name=item["name"], status="run")
            self.xml.set("tests", str(len(local)))
            ET.ElementTree(self.xml).write(self.report)
            self.listing.write_text(json.dumps({"tests": local}))
            info = dict(self.info, mode="local", frames=clean, passed=len(local), binaries=suite.inventory(self.build),
                        inventory=suite.sha(self.listing), report=suite.sha(self.report))
            (self.root / "passed.json").write_text(json.dumps(info))

            def recheck():
                return suite.recheck(self.build, self.root, "local")
            self.assertEqual(recheck(), info)
            with chdir(self.root):
                self.assertEqual(clean, suite.frame_evidence(Path("bin"), Path("."), tests))
            for test in tests:
                cmd = test["command"]
                for i, value in enumerate(cmd):
                    with self.subTest(case=test["name"], index=i):
                        cmd[i] = "wrong"
                        with self.assertRaisesRegex(RuntimeError, "command"):
                            suite.check_commands(self.build, tests)
                        with self.assertRaisesRegex(RuntimeError, "command"):
                            collect()
                        if i == 0:
                            # The retained listing itself has a separate seal.
                            altered = json.loads(self.listing.read_bytes())
                            next(t for t in altered["tests"] if t["name"] == test["name"])["command"][0] = "wrong"
                            self.listing.write_text(json.dumps(altered))
                            with self.assertRaisesRegex(RuntimeError, "identity"):
                                recheck()
                            self.listing.write_text(json.dumps({"tests": local}))
                        cmd[i] = value
            for file in (image, other, nm, native, control, *[p for f in folders for p in f.iterdir()]):
                before = file.read_bytes()
                file.write_bytes(before + b"!")
                with self.subTest(file=file), self.assertRaises(ValueError):
                    collect()
                file.write_bytes(before)
            for folder in folders:
                for suffix in ("path", "bin", "txt"):
                    pair = [folder/(lane+"."+suffix) for lane in ("reference", "native")]
                    data = pair[0].read_bytes()
                    for file in pair:
                        file.write_bytes(data[:1])
                    for verify in (collect, recheck):
                        with self.assertRaisesRegex(ValueError, "Stale edge"):
                            verify()
                    for file in pair:
                        file.write_bytes(data)
            self.assertEqual(clean, collect())
            self.assertEqual(recheck(), info)
            for file in folders[0].iterdir():
                before = file.read_bytes()
                file.unlink()
                with self.subTest(file=file), self.assertRaises(FileNotFoundError):
                    collect()
                file.write_bytes(before)

    def test_individual_and_aggregate_failures(self):
        def reject():
            ET.ElementTree(self.xml).write(self.report)
            with self.assertRaises(RuntimeError):
                suite.check_report(self.report, "ci")

        for field in ("skipped", "failures", "disabled", "errors"):
            self.xml.set(field, "1")
            reject()
            del self.xml.attrib[field]
        for tag in ("skipped", "failure", "error"):
            fault = ET.SubElement(self.xml[0], tag)
            reject()
            self.xml[0].remove(fault)
        self.xml[0].set("status", "notrun")
        reject()
        self.xml[0].set("status", "run")
        self.xml[1].set("name", self.xml[0].get("name"))
        reject()

    def test_no_cartridge_configuration(self):
        paths = {key: key for key in builds.COMMON + builds.LOCAL}
        ci = builds.options("ci", paths, True)
        local = builds.options("local", paths, True)
        for key in builds.LOCAL:
            self.assertNotIn(f"-D{key}={key}", ci)
            self.assertIn(f"-D{key}={key}", local)
        self.assertFalse(any("-march" in s for s in ci))
        self.assertFalse(any("NDEBUG" in s for s in ci+local))
        self.assertEqual(sum("-march=native" in s for s in local), 2)

    def test_input_paths(self):
        path = self.root / "inputs.json"
        config = {key: str(self.root if key in ("PSII_INPUTS", "PSII_BLAST", "PSII_SHORT",
                                               "PSII_CAPTURES") else self.listing)
                  for key in builds.COMMON + builds.LOCAL}
        builds.save(path, config)
        self.assertEqual(set(builds.paths(path)), set(config))
        for bad in ([], dict(config, PSII_ROM="relative"), dict(config, PSII_BLAST=str(self.report)),
                    dict(config, PSII_SHORT=str(suite.ROOT)), dict(config, OTHER="unknown")):
            path.write_text(json.dumps(bad))
            with self.assertRaises(RuntimeError):
                builds.paths(path)
        path.write_text(json.dumps(config))
        (self.root / ".git").touch()
        with self.assertRaisesRegex(RuntimeError, "outside Git"):
            builds.paths(path)

    def test_census_identity(self):
        with patch.object(builds, "ROOT", self.root):
            path = self.root / "docs/coverage.md"
            path.parent.mkdir()
            path.write_bytes(b"original")
            before = builds.sources()
            self.assertEqual(before, {"docs/coverage.md": suite.sha(path)})
            path.write_bytes(b"changed")
            self.assertNotEqual(builds.sources(), before)

    def test_build_order_and_failures(self):
        # Fake commands only. Each job must wait for its own clean dry run.
        # Both suites must succeed before a combined receipt can appear.
        def trial(label, workers=4, fault=None):
            folder = self.root / label
            stages, suites = [], []
            ci, local = builds.JOBS

            def listing(cmd, **kw):
                self.assertIn("--show-only=json-v1", cmd)
                tests = self.tests.copy()
                if cmd[2].name == local[1]:
                    tests, _ = self.local_listing()
                if fault == "inventory":
                    tests.pop()
                return json.dumps(dict(tests=tests)).encode()

            def command(cmd, **kw):
                if cmd[0] == "ctest":
                    check(cmd, Path(kw["env"]["PSII_TEST_OUTPUT"]))
                elif "--build" in cmd:
                    build = cmd[2]
                    self.assertIn((build.name, "config"), stages)
                    if fault == build.name:
                        raise subprocess.CalledProcessError(1, cmd)
                    for binary in self.build.iterdir():
                        (build / binary.name).write_bytes(binary.read_bytes())
                    stages.append((build.name, "build"))
                elif cmd[0] == "ninja":
                    build = kw["cwd"]
                    self.assertIn((build.name, "build"), stages)
                    if fault == "warning":
                        kw["stdout"].write(b"ninja: warning: bad input\n")
                    if fault != "dry":
                        kw["stdout"].write(b"ninja: no work to do.\n")
                    stages.append((build.name, "dry"))
                else:
                    build = cmd[4]
                    build.mkdir()
                    stages.append((build.name, "config"))

            def check(cmd, work):
                self.assertIn((cmd[2].name, "dry"), stages)
                mode = "ci" if cmd[2].name == ci[1] else "local"
                if fault == mode:
                    raise subprocess.CalledProcessError(2, "ctest")
                if mode == "local":
                    self.assertEqual(suites, ["ci"])
                    if fault == "late":
                        (folder / "ci-tests/passed.json").write_bytes(b"{}")
                suites.append(mode)
                tests = builds.read(work / "inventory.json")["tests"]
                root = ET.Element("testsuite", tests=str(len(tests)))
                for test in tests:
                    ET.SubElement(root, "testcase", name=test["name"], status="run")
                ET.ElementTree(root).write(cmd[cmd.index("--output-junit")+1])
                (work / "player-link.json").write_bytes(self.links.read_bytes())

            args = SimpleNamespace(output=folder, config=None, build_jobs=workers, jobs=3, native=True)
            inputs = dict.fromkeys(builds.COMMON + builds.LOCAL, "input")
            with patch.object(builds, "paths", return_value=inputs), \
                    patch.object(builds, "sources", return_value={"file": "original"}), \
                    patch.object(subprocess, "run", command), patch.object(subprocess, "check_output", listing), \
                    patch.object(suite, "check_commands"), patch.object(suite, "frame_evidence", return_value={}), \
                    patch("builtins.print"):
                if fault:
                    with self.assertRaises((RuntimeError, subprocess.CalledProcessError)):
                        builds.execute(args)
                    self.assertFalse((folder / "both.json").exists())
                    if fault == "inventory":
                        failed = builds.read(folder / "logs/ci-tests.json")
                        self.assertEqual(failed["rc"], -1)
                        self.assertIn("Test inventory differs", failed["error"])
                    return
                result = builds.execute(args)
                self.assertEqual(suites, [ci[0], local[0]])
                self.assertEqual(builds.verify(folder), result)
                with self.assertRaises(RuntimeError):
                    builds.execute(args)
                with patch.object(builds, "sources", return_value={"file": "new"}):
                    with self.assertRaisesRegex(RuntimeError, "source"):
                        builds.verify(folder)
                for name in ("logs/ci-final-build.log", "logs/suite.json", "ci-tests/passed.json"):
                    file = folder / name
                    raw = file.read_bytes()
                    file.write_bytes(raw + b" ")
                    with self.assertRaises(RuntimeError):
                        builds.verify(folder)
                    file.write_bytes(raw)

        trial("serial", 1)
        trial("parallel")
        for name in ("ci-final", "final", "ci", "local", "dry", "warning", "inventory", "late"):
            trial("failed-" + name, fault=name)
