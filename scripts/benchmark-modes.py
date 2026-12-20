#!/usr/bin/env python3
"""Build and measure the four simulator configurations with a common workload."""

import argparse
import csv
from math import isfinite
import os
from pathlib import Path
import platform
import re
from statistics import median
import subprocess

MODES = ("sequential", "simd", "openmp", "openmp-simd")
CONTROL = ("prosj_x", "prosj_y", "kineticka_energija")
PHASES = (("p2g", "P2G+mreza"), ("gravity", "Gravitacija"), ("pressure", "Pritisak"),
          ("g2p", "G2P"), ("advection", "Advekcija"))
ROOT = Path(__file__).resolve().parents[1]


def run(command, cwd, env, log):
    result = subprocess.run(command, cwd=cwd, env=env, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
    log.write_text(result.stdout, encoding="utf-8")
    if result.returncode:
        raise RuntimeError(f"{command[0]} exited with {result.returncode}. See {log}")
    return result.stdout


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()


def write_csv(path, rows):
    with path.open("w", encoding="utf-8", newline="") as file:
        writer = csv.DictWriter(file, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)


def summarize(rows):
    summary = []
    for size in dict.fromkeys(row["mreza"] for row in rows):
        grid_rows = [row for row in rows if row["mreza"] == size]
        by_case = {}
        for row in grid_rows:
            key = (row["verzija"], row["broj_niti"])
            by_case.setdefault(key, []).append(float(row["ukupno_ms"]) / int(row["koraka"]))
        serial = median(by_case["sequential", "1"])
        for (mode, threads), values in by_case.items():
            middle = median(values)
            mode_one = median(by_case[mode, "1"])
            base = grid_rows[0]
            summary.append(dict(
                racunar=base["racunar"], commit=base["commit"], mreza=size, varijanta=mode,
                niti=threads, medijan_ms_po_koraku=f"{middle:.6f}",
                min_medijan_serije=f"{min(values):.6f}", max_medijan_serije=f"{max(values):.6f}",
                ubrzanje_prema_sekvencijalnom=f"{serial/middle:.4f}",
                skaliranje_prema_istoj_varijanti_1t=f"{mode_one/middle:.4f}",
                efikasnost_prema_istoj_varijanti_1t=f"{mode_one/middle/int(threads):.4f}",
            ))
    return summary


def summarize_phases(repeats, summary):
    by_series = {}
    for row in repeats:
        key = (row["mreza"], row["varijanta"], row["niti"])
        by_series.setdefault(key, {}).setdefault(row["serija"], []).append(row)

    timings = {}
    for key, series in by_series.items():
        timings[key] = {}
        for phase, _ in PHASES:
            field = f"{phase}_ms_po_koraku"
            timings[key][phase] = median(
                median(float(row[field]) for row in group) for group in series.values()
            )

    result = []
    for mode in summary:
        key = (mode["mreza"], mode["varijanta"], mode["niti"])
        values = {field: mode[field] for field in ("racunar", "commit", "mreza", "varijanta", "niti")}
        baseline = timings[mode["mreza"], "sequential", "1"]
        for phase, _ in PHASES:
            elapsed = timings[key][phase]
            values[f"{phase}_ms_po_koraku"] = f"{elapsed:.6f}"
            speedup = baseline[phase] / elapsed if elapsed > 0 else 0.0
            values[f"{phase}_ubrzanje_prema_sekvencijalnom"] = f"{speedup:.4f}"
        result.append(values)
    return result


def print_phase_summary(phase_summary):
    print("\nVRIJEME PO FAZAMA (ms/korak, ubrzanje prema istoj fazi sekvencijalnog rezima)")
    for grid in dict.fromkeys(row["mreza"] for row in phase_summary):
        print(f"\nMreza {grid}")
        headers = " ".join(f"{label:>13}" for _, label in PHASES)
        print(f'{"Rezim":<13} {"Niti":>4} {headers}')
        for row in phase_summary:
            if row["mreza"] != grid:
                continue
            cells = []
            for phase, _ in PHASES:
                elapsed = float(row[f"{phase}_ms_po_koraku"])
                speedup = float(row[f"{phase}_ubrzanje_prema_sekvencijalnom"])
                cells.append(f"{elapsed:.3f}/{speedup:.2f}x")
            formatted = " ".join(f"{cell:>13}" for cell in cells)
            print(f'{row["varijanta"]:<13} {row["niti"]:>4} {formatted}')
    print("P2G+mreza ukljucuje oznacavanje celija, ekstrapolaciju i snimanje brzina.")
    print("Faze su mjerene u odvojenim prolazima s istim ulazom i provjerenim kontrolama.")


def print_summary(summary, rows):
    first = rows[0]
    revision = first["commit"][:7] + ("+dirty" if first["lokalne_izmjene"] else "")
    print(f'\nZAVRSNI PREGLED | {first["racunar"]} | {first["cpu"]} | {revision}')
    print(f'{first["kompajler"]} | {first["build_type"]}')
    print(f'{first["koraka"]} koraka, seed {first["seed"]}, '
          f'{max(row["serija"] for row in rows)} serija po {first["ponavljanja"]} ponavljanja')

    for grid in dict.fromkeys(row["mreza"] for row in summary):
        reference = next(row for row in rows if row["mreza"] == grid)
        print(f'\nMreza {grid} | {reference["broj_cestica"]} cestica')
        print(f'{"Rezim":<13} {"Niti":>4} {"Medijan (ms/korak)":>18} '
              f'{"Raspon (ms/korak)":>18} {"Ubrzanje":>14}')
        for row in summary:
            if row["mreza"] != grid:
                continue
            middle = float(row["medijan_ms_po_koraku"])
            minimum = float(row["min_medijan_serije"])
            maximum = float(row["max_medijan_serije"])
            speedup = float(row["ubrzanje_prema_sekvencijalnom"])
            spread = f"{minimum:.3f}-{maximum:.3f}"
            print(f'{row["varijanta"]:<13} {row["niti"]:>4} {middle:18.3f} '
                  f'{spread:>18} {speedup:13.2f}x')
        print("Ubrzanje je u odnosu na sekvencijalni rezim na istoj mrezi.")
        print('Kontrole identicne u svim serijama: '
              + ', '.join(f'{key}={reference[key]}' for key in CONTROL))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--machine", required=True, help="Machine label for CSV results, e.g. R2")
    parser.add_argument("--cpu", default=platform.processor(), help="CPU model to record")
    parser.add_argument("--compiler", default="g++", help="C++ compiler executable")
    parser.add_argument("--generator", default="Ninja", help="Single-configuration CMake generator")
    parser.add_argument("--openmp-root", type=Path, help="Matching MSYS2 UCRT64 libgomp package root")
    parser.add_argument("--output", type=Path, help="New directory for local build and measurement files")
    parser.add_argument("--sizes", type=int, nargs="+", default=[64, 128, 256])
    parser.add_argument("--threads", type=int, nargs="+", default=[1, 2, 4, 8])
    parser.add_argument("--series", type=int, default=3)
    parser.add_argument("--repeats", type=int, default=5)
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    if (args.series < 1 or args.repeats < 1 or args.jobs < 1
            or any(size < 4 for size in args.sizes)
            or len(set(args.sizes)) != len(args.sizes)
            or 1 not in args.threads or any(n < 1 for n in args.threads)
            or len(set(args.threads)) != len(args.threads)):
        parser.error("Use unique grid sizes >= 4 and positive thread counts including 1.")

    output = (args.output or ROOT / "output" / f"bench-{args.machine}").resolve()
    output.mkdir(parents=True, exist_ok=True)
    revision = git("rev-parse", "HEAD")
    dirty = bool(git("status", "--porcelain", "--untracked-files=no"))
    env = {key: value for key, value in os.environ.items() if not key.startswith(("OMP_", "GOMP_"))}
    env["OMP_DYNAMIC"] = "FALSE"
    if args.openmp_root:
        args.openmp_root = args.openmp_root.resolve()
        env["PATH"] = str(args.openmp_root / "bin") + os.pathsep + env["PATH"]
    compiler = run([args.compiler, "--version"], ROOT, env, output / "compiler.txt").splitlines()[0]
    versions = {
        "sequential": "no OpenMP, auto-vectorization off",
        "simd": "OpenMP SIMD directives, AVX2 P2G normalization, auto-vectorization off, no OpenMP runtime",
        "openmp": "OpenMP threading, explicit SIMD and auto-vectorization off",
        "openmp-simd": "OpenMP threading, SIMD directives, AVX2 P2G normalization, auto-vectorization off",
    }

    executables = {}
    for mode in MODES:
        build = output / f"build-{mode}"
        flags = ["-DCMAKE_CXX_FLAGS=-fopt-info-vec-optimized" if "g++" in compiler
                 or "GCC" in compiler else "-DCMAKE_CXX_FLAGS=-Rpass=loop-vectorize"]
        if args.openmp_root and mode.startswith("openmp"):
            lib = args.openmp_root / "lib"
            flags += [f"-DCMAKE_EXE_LINKER_FLAGS=-L{lib.as_posix()}",
                      f"-DOpenMP_gomp_LIBRARY={lib.as_posix()}/libgomp.dll.a"]
        run(["cmake", "-S", str(ROOT), "-B", str(build), "-G", args.generator,
             f"-DCMAKE_CXX_COMPILER={args.compiler}", "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
             f"-DFLUID_BENCHMARK_MODE={mode}", "-DBUILD_SFML_VIEWER=OFF", *flags],
            ROOT, env, output / f"configure-{mode}.txt")
        run(["cmake", "--build", str(build), "--parallel", str(args.jobs)],
            ROOT, env, output / f"build-{mode}.txt")
        suffix = ".exe" if os.name == "nt" else ""
        executables[mode] = build / f"fluid_sim{suffix}"
        for threads in args.threads if mode.startswith("openmp") else [1]:
            run([executables[mode], "--test"], output, {**env, "OMP_NUM_THREADS": str(threads)},
                output / f"test-{mode}-{threads}t.txt")
        print(f"Build i testovi: {mode}", flush=True)

    serial = executables["sequential"]
    run([serial, "--pressure-study", output / "pressure-study.csv"], output,
        {**env, "OMP_NUM_THREADS": "1"}, output / "pressure-study.txt")

    rows = []
    repeat_rows = []
    cases = [(mode, n) for mode in MODES
             for n in (args.threads if mode.startswith("openmp") else [1])]
    for size in args.sizes:
        expected = None
        for series in range(1, args.series + 1):
            # Measure the scalar reference first so every variant can be checked against it.
            order = cases if series == 1 else cases[::-1] if series % 2 == 0 else cases[3:] + cases[:3]
            for mode, requested in order:
                stem = f"{size}x{size}-{mode}-{requested}t-{series}"
                path = output / f"{stem}.csv"
                detail_path = output / f"{stem}-ponavljanja.csv"
                log = run([executables[mode], "--reference", "--nx", str(size), "--ny", str(size),
                           "--version", mode, "--repeats", str(args.repeats), "--reference-csv", path,
                           "--reference-details", detail_path],
                          output, {**env, "OMP_NUM_THREADS": str(requested)}, output / f"{stem}.txt")
                with path.open(encoding="utf-8", newline="") as file:
                    row, = csv.DictReader(file)
                if row["broj_niti"] != str(requested):
                    raise RuntimeError(f"{stem} requested {requested} threads, observed {row['broj_niti']}")
                if (row["mreza"], row["koraka"], row["ponavljanja"]) != (
                        f"{size}x{size}", "200", str(args.repeats)) or not re.search(r"Seed:\s+42\b", log):
                    raise RuntimeError(f"{stem} produced an unexpected workload")
                controls = tuple(row[key] for key in (*CONTROL, "broj_cestica"))
                if expected is None:
                    expected = controls
                if controls != expected or "Control stable across repeats: YES" not in log:
                    raise RuntimeError(f"{stem} has different control values: {controls} vs {expected}")
                times = re.search(r"Total \(median\):\s+[\d.]+ ms\s+\(min ([\d.]+), max ([\d.]+)\)", log)
                if not times:
                    raise RuntimeError(f"Missing repeat range in {stem}")
                context = dict(racunar=args.machine, cpu=args.cpu, os=platform.platform(),
                               kompajler=compiler, commit=revision, lokalne_izmjene=dirty,
                               build_type="RelWithDebInfo", build_opcije=versions[mode],
                               seed=42, serija=series, trazene_niti=requested)
                rows.append(dict(**context, **row,
                                 min_ukupno_ms=times[1], max_ukupno_ms=times[2]))
                with detail_path.open(encoding="utf-8", newline="") as file:
                    details = list(csv.DictReader(file))
                if [int(detail["ponavljanje"]) for detail in details] != list(range(1, args.repeats + 1)):
                    raise RuntimeError(f"{stem} did not report all repeat times")
                for detail in details:
                    measurements = (float(detail[field]) for field in (
                        "ukupno_ms", "ms_po_koraku", *(f"{phase}_ms_po_koraku" for phase, _ in PHASES),
                    ))
                    if any(not isfinite(value) or value < 0 for value in measurements):
                        raise RuntimeError(f"{stem} reported an invalid timing")
                    repeat_rows.append(dict(**context, mreza=row["mreza"], varijanta=mode,
                                            niti=row["broj_niti"], koraka=row["koraka"], **detail))
                repeat_times = ", ".join(f'P{detail["ponavljanje"]}={float(detail["ms_po_koraku"]):.3f}'
                                         for detail in details)
                minimum = float(times[1]) / int(row["koraka"])
                maximum = float(times[2]) / int(row["koraka"])
                print(f"{stem}: {repeat_times} | medijan {row['ms_po_koraku']} | "
                      f"min-max {minimum:.3f}-{maximum:.3f} ms/korak", flush=True)
    summary = summarize(rows)
    phase_summary = summarize_phases(repeat_rows, summary)
    write_csv(output / "reference-all.csv", rows)
    write_csv(output / "summary.csv", summary)
    write_csv(output / "ponavljanja.csv", repeat_rows)
    write_csv(output / "faze.csv", phase_summary)
    print_summary(summary, rows)
    print_phase_summary(phase_summary)
    print(f'\nPojedinacne serije: {output / "reference-all.csv"}')
    print(f'Pojedinacna ponavljanja: {output / "ponavljanja.csv"}')
    print(f'Sazetak: {output / "summary.csv"}')
    print(f'Poredjenje faza: {output / "faze.csv"}')


if __name__ == "__main__":
    main()
