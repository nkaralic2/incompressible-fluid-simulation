#!/usr/bin/env python3
"""Validate measured timings and generate the Amdahl tables and figures."""
import argparse
from collections import defaultdict
from math import isclose
from pathlib import Path
import runpy
from statistics import mean, median, quantiles

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt


BENCHMARK = runpy.run_path(str(Path(__file__).with_name("benchmark-amdahl.py")))
read_csv = BENCHMARK["read_csv"]
write_csv = BENCHMARK["write_csv"]
REVISIONS = BENCHMARK["REVISIONS"]
CONTROL = (*BENCHMARK["CONTROL"], "broj_cestica")
PHASE = {
    "step": "Trošak koraka",
    "p2g": "P2G",
    "cells": "Označavanje ćelija",
    "extrapolation": "Ekstrapolacija brzina",
    "velocity": "Kopiranje brzina",
    "gravity": "Gravitacija",
    "boundary": "Granični uslovi",
    "pressure": "Pressure Solver",
    "g2p": "G2P",
    "advection": "Advekcija",
    "fused": "G2P + advekcija",
}
LABELS = {"before": "Prije", "after": "Poslije"}
COLORS = {"before": "#a54616", "after": "#006b9c"}


def group(rows, *columns):
    groups = defaultdict(list)
    for row in rows:
        groups[tuple(row[column] for column in columns)].append(row)
    return groups


def stats(values):
    q1, mid, q3 = quantiles(values, method="inclusive")
    return mid, q1, q3


def time_per_step(row):
    return float(row["ukupno_ms"]) / int(row["koraka"])


def check_repeats(rows):
    if sorted(int(row["repeat"]) for row in rows) != list(range(1, len(rows) + 1)):
        raise ValueError("Missing or duplicate repeats")


def validate(scaling, profile):
    for (grid,), rows in group(scaling + profile, "grid").items():
        first = rows[0]
        for row in rows:
            same_controls = all(isclose(float(row[key]), float(first[key]), rel_tol=1e-9, abs_tol=1e-9)
                                for key in CONTROL)
            config = (row["mreza"], row["koraka"], row["seed"], row["broj_niti"])
            expected = (f"{grid}x{grid}", "200", "42", row["threads"])
            if (not same_controls or config != expected or
                    REVISIONS[row["revision"]] != row["base_commit"] or time_per_step(row) <= 0):
                raise ValueError(f"Inconsistent input or simulation result: {row}")


def profile_tables(profile):
    fractions, phase_rows, region_rows, jacobi_rows, profile_runs = [], [], [], [], []
    for (revision, grid), measurements in group(profile, "revision", "grid").items():
        info = {"revision": revision, "base_commit": REVISIONS[revision], "grid": int(grid)}
        runs, region_time = [], defaultdict(int)
        for (repeat,), rows in group(measurements, "repeat").items():
            slots = {(row["region"], int(row["omp_eligible"])): int(row["elapsed_ns"]) for row in rows}
            metadata = rows[0]
            if (len(slots) != len(rows) or metadata["pressure_steps"] != metadata["koraka"]
                    or any(ns < 0 for ns in slots.values())):
                raise ValueError(f"Invalid exclusive intervals for {info}, repeat {repeat}")
            eligible_ns = sum(ns for (_, eligible), ns in slots.items() if eligible)
            total = sum(slots.values())
            if not total or total > float(metadata["ukupno_ms"]) * 1e6 + 500:
                raise ValueError(f"Exclusive intervals do not fit the reference time for {info}")
            run = dict(info, repeat=int(repeat), total_ns=total, parallel_ns=eligible_ns,
                       reference_ms=time_per_step(metadata), initialization_ns=int(metadata["initialization_ns"]))
            runs.append(run)
            profile_runs.append(run)
            for key, ns in slots.items():
                region_time[key] += ns
            fields = ("pressure_steps", "eligible_pressure_steps", "min_active_cells", "max_active_cells",
                      "jacobi_iterations", "jacobi_checks", "eligible_jacobi_iterations", "eligible_jacobi_checks")
            details = {key: int(metadata[key]) for key in fields}
            particle_regions = sum(int(row["calls"]) for row in rows if row["omp_eligible"] == "1"
                                   and row["region"] in ("g2p.loop", "advection.loop", "fused.loop"))
            # Worksharing update per iteration, then single + reduction + single on check iterations.
            jacobi_rows.append(dict(info, repeat=int(repeat), **details, particle_regions=particle_regions,
                                    jacobi_workshare_barriers=details["eligible_jacobi_iterations"] +
                                    3 * details["eligible_jacobi_checks"],
                                    jacobi_team_end_barriers=details["eligible_pressure_steps"]))
        check_repeats(runs)
        steps = 200 * len(runs)
        total = sum(region_time.values())
        parallel = sum(run["parallel_ns"] for run in runs) / total
        sequential = 1 - parallel
        observed = [100 * run["parallel_ns"] / run["total_ns"] for run in runs]
        fractions.append(dict(info, runs=len(runs), profile_ms_per_step=total / steps / 1e6,
                              profile_reference_median_ms=median(run["reference_ms"] for run in runs),
                              initialization_mean_ms=mean(run["initialization_ns"] for run in runs) / 1e6,
                              sequential_pct=100 * sequential, parallel_pct=100 * parallel,
                              parallel_min_pct=min(observed), parallel_max_pct=max(observed),
                              amdahl_max=1 / sequential))

        by_phase = defaultdict(lambda: [0, 0])
        for (region, eligible), ns in sorted(region_time.items()):
            phase = PHASE[region.split(".", 1)[0]]
            by_phase[phase][eligible] += ns
            region_rows.append(dict(info, phase=phase, region=region, omp_eligible=eligible,
                                    mean_ms_per_step=ns / steps / 1e6, total_share_pct=100 * ns / total))
        for phase, (serial_ns, parallel_ns) in by_phase.items():
            duration = serial_ns + parallel_ns
            phase_rows.append(dict(info, phase=phase, mean_ms_per_step=duration / steps / 1e6,
                                   total_share_pct=100 * duration / total,
                                   sequential_ms_per_step=serial_ns / steps / 1e6,
                                   omp_eligible_ms_per_step=parallel_ns / steps / 1e6))
    return fractions, phase_rows, region_rows, jacobi_rows, profile_runs


def speedup_table(scaling, fractions):
    result = []
    for share in fractions:
        revision, grid = share["revision"], share["grid"]
        rows = [row for row in scaling if row["revision"] == revision and int(row["grid"]) == grid]
        cases = group(rows, "mode", "threads")
        for runs in cases.values():
            check_repeats(runs)
        seq, seq_q1, seq_q3 = stats([time_per_step(row) for row in cases["sequential", "1"]])
        omp_one = median(time_per_step(row) for row in cases["openmp", "1"])
        p = share["parallel_pct"] / 100
        s = 1 - p
        for (mode, label), runs in sorted(cases.items(), key=lambda pair: int(pair[0][1])):
            if mode == "sequential":
                continue
            n = int(label)
            omp, omp_q1, omp_q3 = stats([time_per_step(row) for row in runs])
            ideal_time = seq * (s + p / n)
            result.append(dict(revision=revision, base_commit=share["base_commit"], grid=grid,
                               threads=n, samples=len(runs), sequential_ms=seq, sequential_q1_ms=seq_q1,
                               sequential_q3_ms=seq_q3, openmp_ms=omp, openmp_q1_ms=omp_q1, openmp_q3_ms=omp_q3,
                               ideal_ms=ideal_time, amdahl_speedup=seq / ideal_time, measured_speedup=seq / omp,
                               same_openmp_build_speedup=omp_one / omp, time_gap_ms=omp - ideal_time,
                               amdahl_max=share["amdahl_max"]))
    return result


def openmp_phase_table(measurements):
    result = []
    for (revision, grid, threads), runs in group(measurements, "revision", "grid", "threads").items():
        check_repeats(runs)
        fields = {
            "P2G + ćelije + ekstrapolacija + kopije": "p2g",
            "Gravitacija + granični uslovi": "gravity",
            "Pressure Solver + granični uslovi": "pressure",
            **({"G2P": "g2p", "Advekcija": "advection"} if revision == "before" else
               {"G2P + advekcija": "g2p"}),
        }
        if revision == "after" and any(float(row["advection_ms_po_koraku"]) != 0 for row in runs):
            raise ValueError("Unexpected standalone advection time on the fused revision")
        phases = {name: mean(float(row[f"{field}_ms_po_koraku"]) for row in runs)
                  for name, field in fields.items()}
        total = sum(phases.values())
        for phase, duration in phases.items():
            result.append(dict(revision=revision, base_commit=REVISIONS[revision], grid=int(grid),
                               threads=int(threads), samples=len(runs), phase=phase,
                               mean_ms_per_step=duration, total_share_pct=100 * duration / total))
    return result


def dec(value, digits=2):
    return f"{value:.{digits}f}".replace(".", ",")


def save(fig, output, stem):
    fig.savefig(output / f"{stem}.png", dpi=220, facecolor="white")
    svg = output / f"{stem}.svg"
    with matplotlib.rc_context({"svg.hashsalt": "fluid-amdahl"}):
        fig.savefig(svg, facecolor="white", metadata={"Date": None})
    # SVG path coordinates can be separated by a newline without trailing spaces.
    clean = "\n".join(line.rstrip() for line in svg.read_text(encoding="utf-8").splitlines())
    svg.write_text(clean + "\n", encoding="utf-8", newline="\n")
    plt.close(fig)


def plot_fractions(fractions, output):
    data = sorted(fractions, key=lambda row: (row["grid"], row["revision"] == "after"))
    fig, ax = plt.subplots(figsize=(9.2, 4.7))
    fig.subplots_adjust(left=.22, right=.95, top=.80, bottom=.15)
    fig.suptitle("Udio izmjerenog sekvencijalnog vremena", fontsize=17, weight="bold", y=.95)
    y = list(range(len(data)))
    serial = [row["sequential_pct"] for row in data]
    parallel = [row["parallel_pct"] for row in data]
    ax.barh(y, serial, color="#35465f", height=.62, label="Sekvencijalni dio")
    ax.barh(y, parallel, left=serial, color="#007e82", height=.62, label="Dio koji aktivira OpenMP s ≥2 niti")
    for i, (s, p) in enumerate(zip(serial, parallel)):
        ax.text(s / 2, i, f"{dec(s, 1)}%", va="center", ha="center", color="white", weight="bold")
        ax.text(s + p / 2, i, f"{dec(p, 1)}%", va="center", ha="center", color="white", weight="bold")
    ax.set(yticks=y, yticklabels=[f'{row["grid"]} × {row["grid"]}  ·  {LABELS[row["revision"]]}' for row in data],
           xlim=(0, 100), xlabel="Udio u ukupnom vremenu koraka (%)")
    ax.invert_yaxis()
    ax.legend(loc="lower center", bbox_to_anchor=(.5, 1.02), frameon=False, ncols=2, fontsize=9)
    ax.spines[["top", "right", "left"]].set_visible(False)
    ax.tick_params(axis="y", length=0)
    save(fig, output, "udjeli")


def plot_speedup(rows, output):
    sizes = sorted({row["grid"] for row in rows})
    fig, axes = plt.subplots(1, len(sizes), figsize=(12, 4.8), sharey=True, squeeze=False)
    fig.subplots_adjust(left=.087, right=.977, top=.69, bottom=.18, wspace=.15)
    fig.suptitle("Teorijsko i izmjereno OpenMP ubrzanje", fontsize=19, weight="bold", y=.97)
    fig.text(.5, .885, "Amdahlov model i medijani vremena prema sekvencijalnom buildu iste verzije",
             ha="center", fontsize=10.5, color="#374151")
    for grid, ax in zip(sizes, axes[0]):
        for revision, color in COLORS.items():
            series = [row for row in rows if row["grid"] == grid and row["revision"] == revision]
            x = [row["threads"] for row in series]
            ax.plot(x, [row["amdahl_speedup"] for row in series], color=color, linestyle="--",
                    marker="o", markerfacecolor="white", label=f"{LABELS[revision]} · Amdahl")
            ax.plot(x, [row["measured_speedup"] for row in series], color=color,
                    marker="s", label=f"{LABELS[revision]} · izmjereno")
        ax.set_xscale("log", base=2)
        ax.set_xticks(x, labels=x)
        ax.set_xlabel("Broj niti")
        ax.set_title(f"{grid} × {grid}", fontsize=12, weight="bold", pad=9)
        ax.grid(alpha=.22)
        ax.spines[["top", "right"]].set_visible(False)
    axes[0, 0].set_ylabel("Ubrzanje prema sekvencijalnom buildu (×)")
    handles, labels = axes[0, 0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="upper center", bbox_to_anchor=(.5, .83),
               frameon=False, ncols=4, fontsize=9)
    save(fig, output, "amdahl-vs-mjerenje")


def main(data, output):
    scaling = read_csv(data / "raw-scaling.csv")
    profile = read_csv(data / "raw-profile.csv")
    phases_path = data / "raw-phases.csv"
    omp_phases = read_csv(phases_path) if phases_path.exists() else []
    validate(scaling, profile + omp_phases)
    fractions, phases, regions, jacobi, runs = profile_tables(profile)
    speedup = speedup_table(scaling, fractions)
    output.mkdir(parents=True, exist_ok=True)
    for name, rows in (("udjeli", fractions), ("faze", phases), ("podfaze", regions),
                       ("jacobi", jacobi), ("profil-serije", runs), ("ubrzanje", speedup)):
        write_csv(output / f"{name}.csv", rows)
    if omp_phases:
        write_csv(output / "openmp-faze.csv", openmp_phase_table(omp_phases))
    plot_fractions(fractions, output)
    plot_speedup(speedup, output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    main(args.data, args.output)
