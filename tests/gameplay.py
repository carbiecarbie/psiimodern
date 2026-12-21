"""Supply both releases to the actual registry, probes and independent walk."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

exe, rev, first, nm, isolated, control, probes, native, original = sys.argv[1:]
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/"tools"))
import coverage as cov
import frame_walk


def verify(folder):
    if folder.resolve().is_relative_to(root):
        raise ValueError("Keep probe evidence outside Git")
    # The full suite orders both kinds of proof first. For a focused
    # run, generate absent inputs. Never reuse partial or stale outputs.
    def run(*args):
        subprocess.run([sys.executable, "-B", "-I", "-S", *args, rev, first], check=True,
                       env=dict(os.environ, PSII_TEST_OUTPUT=str(folder.parent)))

    releases = [name.replace(" ", "-") for name in cov.RELEASES]
    files = [folder.parent / (prefix + label + ".edges")
             for label in releases for prefix in ("isolated-", "loader-")]
    present = [p.exists() for path in files for p in (path, path.with_suffix(".json"))]
    if not any(present):
        run(root/"tests/bounded.py", nm, isolated, control)
    elif not all(present):
        raise ValueError("Incomplete isolated proof. Run both comparisons in a fresh output folder.")
    for path in files:
        cov.check_edges(path, root/"tests/bounded.py", isolated, control)
    driver = root/"tests/frame/check.py"
    for lot in frame_walk.GROUPS:
        group = folder.parent/("frame-"+lot)
        if not group.exists():
            run(driver, lot, nm, native, original)
        for label, image in zip(releases, (rev, first), strict=True):
            cov.check_frame(group/label/"visits.edges", driver, frame_walk.__file__, cov.__file__,
                            image, nm, native, original)
    for mode in cov.SOUND_PROBES:
        group = folder.parent / ("sound-" + mode)
        if not group.exists():
            run(root/"tests/music.py", probes, mode)
        for label in releases:
            cov.check_edges(group/label/"edges.txt", root/"tests/music.py", probes)
    folder.mkdir()
    for tag, image in (("rev", rev), ("first", first)):
        subprocess.run([exe, image, folder/tag, folder/(tag+".registry")], check=True)
    registry = folder/"rev.registry"
    if any((folder/("rev.registry"+suffix)).read_bytes() != (folder/("first.registry"+suffix)).read_bytes()
           for suffix in ("", ".sites")):
        raise ValueError("Registry changed between releases")
    report = subprocess.check_output([sys.executable, "-B", "-I", "-S", root/"tools/coverage.py",
                                      rev, first, registry, folder/"rev", folder/"first"])
    (folder/"coverage.md").write_bytes(report)
    if report.decode().splitlines() != (root/"docs/coverage.md").read_text(encoding="utf-8").splitlines():
        raise ValueError("Regenerate docs/coverage.md from the checked visits")
    print(report.decode())


if "PSII_TEST_OUTPUT" in os.environ:
    verify(Path(os.environ["PSII_TEST_OUTPUT"])/"gameplay")
else:
    with tempfile.TemporaryDirectory() as d:
        verify(Path(d)/"proof")
