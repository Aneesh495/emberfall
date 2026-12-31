#!/usr/bin/env python3
"""Check campaign source coverage and replay a sealed diagnostic bundle."""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
TRACE = re.compile(r"level=([a-z0-9-]+) ticks=(\d+) final_hash=(\d+)")
NATIVE = re.compile(r"completed_map=([a-z0-9-]+) ticks=(\d+) final_hash=(\d+)")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def revision():
    return subprocess.check_output(["git", "-C", ROOT, "rev-parse", "HEAD"], text=True, timeout=5).strip()


def index(source):
    records = source.read_text().splitlines()
    require(records.pop(0) == "ember-campaign 1", "Wrong campaign version")
    rows = [shlex.split(line) for line in records if line and not line.startswith("#")]
    require(len(rows) == 36 and [int(row[2]) for row in rows] == [n for n in range(1, 7) for _ in range(6)],
            "Expected six districts of six maps")
    require(len({row[0] for row in rows}) == len({row[1] for row in rows}) == len(rows),
            "Campaign map IDs or filenames are repeated")
    return rows


def lint(levels):
    source = ROOT / "assets/levels/campaign.index"
    require(sha(levels / "campaign.index") == sha(source), "Cooked index differs from checked-in source")
    rows = index(source)
    cooked = json.loads((levels / "manifest.json").read_text())
    require(cooked["campaign"]["index_sha256"] == sha(source), "Cooker index digest mismatch")
    require(cooked["campaign"]["levels"] == {row[0]: row[1] for row in rows}, "Cooked manifest coverage mismatch")
    require({path.name for path in levels.glob("*.scene")} == {row[1] for row in rows}, "Cooked scenes differ from index")
    logic_geometry = set()
    for position, (stable_id, file, _, title, _) in enumerate(rows):
        cooked_file = levels / file
        require(sha(cooked_file) == cooked["outputs"][file]["sha256"], f"{stable_id}: cooked digest mismatch")
        require(sha(ROOT / "assets/levels" / file) == cooked["sources"][file]["sha256"],
                f"{stable_id}: source digest mismatch")
        require((ROOT / "tests/campaign-routes" / (stable_id + ".route")).is_file(), f"{title}: missing route")
        if position < 3:
            continue
        nodes = [shlex.split(line) for line in cooked_file.read_text().splitlines() if line.startswith("node ")]
        kinds = [node[3] for node in nodes]
        require(kinds.count("spawn") == 2 and kinds.count("exit") == 1 and kinds.count("checkpoint") == 1
                and kinds.count("latch") >= 3, f"{title}: missing paired exit or stage circuit")
        # Compare the geometry and electrical structure after dropping names, IDs and color.
        signature = tuple((node[3], *node[5:12], *node[15:]) for node in nodes if node[3] != "decor")
        require(signature not in logic_geometry, f"{title}: duplicate puzzle geometry and logic")
        logic_geometry.add(signature)
    return [row[0] for row in rows]


def inventory(bundle):
    files = {}
    for path in sorted(bundle.rglob("*")):
        require(not path.is_symlink(), "Unexpected symbolic link in bundle")
        if path.is_file() and path.name != "CAMPAIGN_EVIDENCE.json":
            require(path.stat().st_size <= 20_000_000, f"Evidence file exceeds budget: {path.name}")
            files[path.relative_to(bundle).as_posix()] = sha(path)
            require(len(files) <= 200, "Evidence file count exceeds budget")
    return files


def exact_reports(pattern, value):
    return [pattern.fullmatch(line).groups() for line in value.splitlines() if pattern.fullmatch(line)]


def verify(levels, tool, bundle):
    ids = lint(levels)
    meta = json.loads((bundle / "CAMPAIGN_EVIDENCE.json").read_text())
    require(meta["source"] == revision(), "Evidence source commit mismatch")
    require(meta["files"] == inventory(bundle), "Campaign evidence inventory mismatch")
    require(meta["profile"] in ("core", "native"), "Unknown campaign evidence profile")
    require(meta["cook_sha256"] == sha(levels / "manifest.json"), "Cooked inputs differ from the recorded package")
    tape_dir = bundle / "traces"
    require({p.name for p in tape_dir.iterdir()} == {name + ".replay" for name in ids}, "Replay inventory mismatch")
    check = subprocess.run([tool, "campaign-check", levels, tape_dir], text=True,
                           capture_output=True, timeout=45)
    require(check.returncode == 0, check.stderr.strip())
    observed = exact_reports(TRACE, check.stdout)
    require([sample[0] for sample in observed] == ids, "Independent replay did not finish all maps")
    report = re.compile(r"(level=[a-z0-9-]+ ticks=\d+) falls=\d+ (final_hash=\d+)")
    producer = [" ".join(match.groups()) for line in (bundle / "routes.log").read_text().splitlines()
                if (match := report.fullmatch(line))]
    require(exact_reports(TRACE, "\n".join(producer)) == observed, "Route log disagrees with replay")
    if "network.log" in meta["files"]:
        pattern = re.compile(r"level=([a-z0-9-]+) ticks=(\d+) falls=(\d+) final_hash=(\d+)"
                             r" reconnects=(\d+) network_inputs=(\d+) host_reload=(\d+)")
        net = exact_reports(pattern, (bundle / "network.log").read_text())
        require([row[0] for row in net] == ids and all(int(row[5]) >= int(row[1]) for row in net)
                and net[-1][4] == "2" and net[-1][6] == "1", "Loopback completion or restore witness missing")
    if meta["profile"] == "native":
        raw = (bundle / "native.log").read_text()
        credits = re.findall(r"^credits=1 cycle=(\d+)$", raw, re.MULTILINE)
        cycles = len(credits)
        require(1 <= cycles <= 8 and credits == [str(i) for i in range(1, cycles+1)],
                "Packaged credits missing")
        require(exact_reports(NATIVE, raw) == observed * cycles and "validation_errors=0" in raw,
                "Packaged playback disagrees with the verified traces")
        require({p.stem for p in (bundle / "views").glob("*.ppm")} == set(ids) | {"credits"},
                "Missing actual viewport captures")
        for view in (bundle / "views").glob("*.ppm"):
            with view.open("rb") as stream:
                require(stream.readline().strip() == b"P6", f"Invalid viewport capture: {view.name}")
                width, height = map(int,stream.readline().split())
                require(stream.readline().strip() == b"255" and width > 0 and height > 0
                        and view.stat().st_size - stream.tell() == width * height * 3,
                        f"Truncated viewport capture: {view.name}")
        with (bundle / "performance.csv").open() as stream:
            timing = list(csv.DictReader(stream))
        require(0 < len(timing) <= 90_000, "Frame timings outside bounds")
        measured = {(int(row["cycle"]), row["map"]) for row in timing}
        require(measured == {(cycle, name) for cycle in range(1, cycles+1) for name in ids},
                "Frame timings missing map or cycle")
        for line in timing:
            require(all(math.isfinite(float(line[field])) and float(line[field]) >= 0 for field in
                        ("frame_ms", "simulate_ms", "gpu_ms", "gpu_owned_bytes", "peak_rss_bytes")),
                    "Invalid native performance observation")
    print(f"verified={len(observed)} profile={meta['profile']} source={meta['source']}")
    return meta


def seal(levels, bundle, profile):
    identity = {"source": revision(), "profile": profile, "files": inventory(bundle),
                "cook_sha256": sha(levels / "manifest.json")}
    (bundle / "CAMPAIGN_EVIDENCE.json").write_text(json.dumps(identity, indent=2, sort_keys=True) + "\n")


def controls(levels, tool, bundle):
    meta = verify(levels, tool, bundle)
    with tempfile.TemporaryDirectory(prefix="campaign-controls-", dir=bundle.parent) as directory:
        sample = Path(directory) / "copy"
        counter = bundle / "traces/counterbalance.replay"
        original = counter.read_text().splitlines()
        header = original[0].split()
        shortened = header.copy()
        shortened[-1] = str(int(header[-1]) - 1)
        wrong_entry = header.copy()
        wrong_entry[3] = "twin-iris"
        state = original[1].split()
        state[-1] = str(int(state[-1]) ^ 1)
        silent = [row.split() for row in original[1:]]
        for row in silent:
            row[5:10] = ["0"] * 5
        mutants = [
            ("wrong-entry", [" ".join(wrong_entry), *original[1:]], "Wrong campaign entry"),
            ("missed-exit", [" ".join(shortened), *original[1:-1]], "Replay ended before completion"),
            ("changed-state", [original[0], " ".join(state), *original[2:]], "Replay divergence"),
            ("absent-explorer", [original[0], *[" ".join(row) for row in silent]], "Both explorers must contribute"),
        ]
        def copy_file(source, target):
            # Copy the single changing tape and manifest. Link immutable evidence on the same volume.
            if Path(source).name in (counter.name, "CAMPAIGN_EVIDENCE.json"):
                return shutil.copy2(source, target)
            Path(target).hardlink_to(source)
            return target
        shutil.copytree(bundle, sample, copy_function=copy_file)
        for name, rows, expected in mutants:
            (sample / "traces" / counter.name).write_text("\n".join(rows) + "\n")
            seal(levels, sample, meta["profile"])
            result = subprocess.run([sys.executable, __file__, "verify", levels, tool, sample],
                                    text=True, capture_output=True, timeout=60)
            require(result.returncode != 0 and expected in result.stderr, f"Control {name} was not rejected as expected")
            print(f"rejected={name} reason={expected}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("lint", "verify", "seal", "controls"))
    parser.add_argument("levels", type=Path)
    parser.add_argument("tool", type=Path, nargs="?")
    parser.add_argument("bundle", type=Path, nargs="?")
    parser.add_argument("--profile", default="core", choices=("core", "native"))
    args = parser.parse_args()
    try:
        if args.mode == "lint":
            print(f"validated={len(lint(args.levels))}")
        elif args.mode == "seal":
            seal(args.levels, args.bundle, args.profile)
        elif args.mode == "verify":
            verify(args.levels, args.tool, args.bundle)
        else:
            controls(args.levels, args.tool, args.bundle)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        sys.exit(f"Campaign verification rejected: {error}")


if __name__ == "__main__":
    main()
