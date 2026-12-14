"""Run from the repository root with a Release FLUID_SCHEDULING build."""
import argparse
import csv
import math
import os
from pathlib import Path
import random
import re
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
CONTROL = ("prosj_x", "prosj_y", "kineticka_energija")


def single_row(path):
    with path.open(newline="") as stream:
        row, = csv.DictReader(stream)
    return row


def measure(args, env, strategy, chunk):
    schedule = strategy + (f",{chunk}" if chunk else "")
    with TemporaryDirectory() as tmp:
        summary = Path(tmp) / "summary.csv"
        details = Path(tmp) / "details.csv"
        cmd = [args.exe, "--reference", "--version", "openmp-scheduling",
               "--nx", str(args.grid), "--ny", str(args.grid), "--repeats", "1",
               "--reference-csv", summary, "--reference-details", details]
        log = subprocess.check_output(cmd, env=dict(env, OMP_SCHEDULE=schedule), text=True)
        checks = re.findall(r"Schedule: (\w+) (\d+) dynamic=(\d+)", log)
        if len(checks) != 2 or any(policy != strategy or dynamic != "0" or
                                   (strategy != "auto" and int(size) != (chunk or 0))
                                   for policy, size, dynamic in checks):
            raise RuntimeError(f"Unexpected runtime for {schedule}: {log}")
        row = single_row(summary)
        if (int(row["broj_niti"]) != args.threads or row["mreza"] != f"{args.grid}x{args.grid}"
                or row["koraka"] != "200" or "Control stable across repeats: YES" not in log):
            raise RuntimeError(log)
        return {**row, **single_row(details)}


def collect(args, configs):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("OMP_", "GOMP_"))}
    env.update(OMP_DYNAMIC="FALSE", OMP_NUM_THREADS=str(args.threads))
    rng = random.Random(42)
    baseline = None
    args.output.mkdir(parents=True, exist_ok=True)
    with (args.output / "raw.csv").open("x", newline="") as stream:
        for repeat in range(1, args.repeats + 1):
            order = configs.copy()
            rng.shuffle(order)
            if repeat == 1:
                order.insert(0, order.pop(order.index(("static", ""))))
            for strategy, chunk in order:
                row = measure(args, env, strategy, chunk)
                row.update(strategy=strategy, chunk=chunk, ponavljanje=repeat)
                if baseline is None:
                    baseline = row
                    writer = csv.DictWriter(stream, fieldnames=list(row))
                    writer.writeheader()
                valid = row["broj_cestica"] == baseline["broj_cestica"] and all(
                    math.isfinite(float(row[k])) and math.isclose(
                        float(row[k]), float(baseline[k]), rel_tol=1e-9, abs_tol=1e-9)
                    for k in CONTROL)
                writer.writerow(row)
                stream.flush()
                if not valid:
                    raise RuntimeError(f"Control mismatch: {row} vs {baseline}")
            print(f"Round {repeat}/{args.repeats}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--threads", type=int, default=4)
    parser.add_argument("--grid", type=int, default=128)
    parser.add_argument("--repeats", type=int, default=10)
    parser.add_argument("--chunks", nargs="+", type=int, default=[2**i for i in range(9)])
    parser.add_argument("--exe", type=Path, default=ROOT / "build-scheduling/fluid_sim.exe")
    parser.add_argument("--output", type=Path, default=ROOT / "benchmarks/scheduling")
    parser.add_argument("--plot-only", action="store_true")
    args = parser.parse_args()
    if args.grid < 4 or min(args.threads, args.repeats, *args.chunks) < 1 or len(set(args.chunks)) != len(args.chunks):
        parser.error("Use grid >= 4, positive parameters and unique chunks.")
    args.chunks.sort()
    configs = [("static", ""), ("auto", "")] + [
        (s, c) for s in ("static", "dynamic", "guided") for c in args.chunks]
    if not args.plot_only:
        collect(args, configs)
    from scheduling_report import report
    report(args, configs)


if __name__ == "__main__":
    main()
