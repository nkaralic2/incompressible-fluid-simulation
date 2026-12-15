#!/usr/bin/env python3
"""Run the existing dam-break reference workload for the Amdahl experiment."""
import argparse
from collections import defaultdict
import csv
from math import isclose
import os
from pathlib import Path
import platform
import random
import runpy
from tempfile import TemporaryDirectory


SCRIPT = Path(__file__).resolve().parent
REFERENCE = runpy.run_path(str(SCRIPT / "benchmark-modes.py"))
run = REFERENCE["run"]
write_csv = REFERENCE["write_csv"]
CONTROL = REFERENCE["CONTROL"]
REVISIONS = {
    "before": "42b858c21009fc800420ffe0bf6575b4f780e6e2",
    "after": "a0e7adec7b3cbf1695cda61db817fe77f944cd49",
}


def read_csv(path):
    with path.open(newline="", encoding="utf-8") as stream:
        return list(csv.DictReader(stream))


def runtime_env(omp_root):
    env = {key: value for key, value in os.environ.items()
           if not key.upper().startswith(("OMP_", "GOMP_"))}
    env["OMP_DYNAMIC"] = "FALSE"
    if omp_root:
        env["PATH"] = str(omp_root.resolve() / "bin") + os.pathsep + env.get("PATH", "")
    return env


def reference(args, tmp, log, variant, mode, threads, size):
    suffix = ".exe" if os.name == "nt" else ""
    executable = args.build_root / f"{variant}-{mode}" / f"fluid_sim{suffix}"
    detail = tmp / "phase.csv"
    timing = tmp / "timing.csv"
    timing.unlink(missing_ok=True)
    detail.unlink(missing_ok=True)
    cmd = [str(executable), "--reference", "--version", mode, "--nx", str(size), "--ny", str(size),
           "--repeats", "1", "--reference-csv", str(timing)]
    if mode == "profile":
        cmd += ["--amdahl-profile", str(detail)]
    elif args.kind == "phases":
        cmd += ["--reference-details", str(detail)]
    env = {**runtime_env(args.openmp_root), "OMP_NUM_THREADS": str(threads)}
    stdout = run(cmd, tmp, env, log)
    row, = read_csv(timing)
    if ((row["mreza"], row["broj_niti"], row["koraka"]) != (f"{size}x{size}", str(threads), "200")
            or "Seed:               42" not in stdout
            or "Control stable across repeats: YES" not in stdout):
        raise ValueError(f"Unexpected reference configuration in {log}")
    return row, read_csv(detail) if detail.exists() else []


def check_control(row, first, log):
    if row["broj_cestica"] != first["broj_cestica"] or not all(
        isclose(float(row[key]), float(first[key]), rel_tol=1e-9, abs_tol=1e-9) for key in CONTROL
    ):
        raise ValueError(f"Reference trajectory mismatch in {log}")


def measure(args):
    args.output.mkdir(parents=True, exist_ok=True)
    csv_path = args.output / f"raw-{args.kind}.csv"
    log_folder = args.output / f"logs-{args.kind}"
    log_folder.mkdir()
    control_by_grid = {}
    if args.kind == "profile":
        modes = [("profile", 1)]
    elif args.kind == "phases":
        modes = [("openmp", max(args.threads))]
    else:
        modes = [("sequential", 1), *(("openmp", n) for n in args.threads)]
    cases = [(revision, mode, threads) for revision in REVISIONS for mode, threads in modes]
    rng = random.Random(724)
    transfer = defaultdict(list)
    with TemporaryDirectory() as tmp_path, csv_path.open("x", newline="", encoding="utf-8") as stream:
        tmp = Path(tmp_path)
        writer = None
        for size in args.sizes:
            for revision in REVISIONS:
                mode, threads = modes[0] if args.kind != "scaling" else ("openmp", min(4, max(args.threads)))
                log = log_folder / f"{size}-{revision}-warmup.txt"
                row, _ = reference(args, tmp, log, revision, mode, threads, size)
                check_control(row, control_by_grid.setdefault(size, row), log)
            for repeat in range(1, args.samples + 1):
                order = rng.sample(cases, k=len(cases))
                for position, (revision, mode, threads) in enumerate(order, 1):
                    log = log_folder / f"{size}-{repeat:02d}-{position:02d}-{revision}-{mode}-{threads}.txt"
                    row, profile = reference(args, tmp, log, revision, mode, threads, size)
                    check_control(row, control_by_grid[size], log)
                    header = dict(revision=revision, base_commit=REVISIONS[revision], mode=mode,
                                  grid=size, threads=threads, repeat=repeat, position=position,
                                  machine=args.machine, os=platform.platform(), seed=42,
                                  **row)
                    for detail in profile or [{}]:
                        result = {**header, **detail}
                        if writer is None:
                            writer = csv.DictWriter(stream, fieldnames=result)
                            writer.writeheader()
                        writer.writerow(result)
                    stream.flush()
                    transfer[revision, size, mode, threads].append(float(row["ukupno_ms"]))
                print(f"{args.kind}: {size}x{size} round {repeat}/{args.samples}", flush=True)
    if (len(transfer) != len(cases) * len(args.sizes) or
            any(len(times) != args.samples for times in transfer.values())):
        raise ValueError("Incomplete experiment")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kind", choices=("scaling", "profile", "phases"))
    parser.add_argument("--build-root", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--openmp-root", type=Path)
    parser.add_argument("--machine", required=True)
    parser.add_argument("--sizes", nargs="+", type=int, default=[128, 256, 399])
    parser.add_argument("--threads", nargs="+", type=int, default=[1, 2, 4, 8])
    parser.add_argument("--samples", type=int, default=5)
    args = parser.parse_args()
    if (args.samples < 2 or len(set(args.sizes)) != len(args.sizes)
            or 1 not in args.threads or len(set(args.threads)) != len(args.threads)
            or min(args.threads) < 1 or min(args.sizes) < 4 or max(args.sizes) > 399):
        parser.error("Use distinct sizes 4–399, positive thread counts including 1 and at least two samples.")
    args.build_root = args.build_root.resolve()
    args.output = args.output.resolve()
    measure(args)
