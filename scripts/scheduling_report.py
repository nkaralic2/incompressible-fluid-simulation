"""Validate a complete scheduling series before plotting any medians."""
import csv
import math
from statistics import median, quantiles

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt


def report(args, configs):
    with (args.output / "raw.csv").open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    groups = {key: [] for key in configs}
    metrics = [k for k in rows[0] if k.endswith("ms_po_koraku")]
    for row in rows:
        if (row["mreza"] != f"{args.grid}x{args.grid}" or int(row["broj_niti"]) != args.threads
                or row["broj_cestica"] != rows[0]["broj_cestica"] or row["koraka"] != "200"
                or not all(math.isfinite(float(row[k])) and math.isclose(
                    float(row[k]), float(rows[0][k]), abs_tol=1e-9, rel_tol=1e-9)
                    for k in ("prosj_x", "prosj_y", "kineticka_energija"))
                or not all(math.isfinite(float(row[k])) and float(row[k]) >= 0 for k in metrics)
                or float(row["ms_po_koraku"]) <= 0):
            raise ValueError(f"Invalid measurement: {row}")
        groups[row["strategy"], int(row["chunk"]) if row["chunk"] else ""].append(row)

    summary = {}
    for key, runs in groups.items():
        if sorted(int(r["ponavljanje"]) for r in runs) != list(range(1, args.repeats + 1)):
            raise ValueError(f"Incomplete series: {key}")
        times = [float(r["ms_po_koraku"]) for r in runs]
        q1, _, q3 = quantiles(times, method="inclusive") if len(times) > 1 else times * 3
        summary[key] = dict(strategy=key[0], chunk=key[1], broj_niti=args.threads,
                            mreza=runs[0]["mreza"], broj_cestica=runs[0]["broj_cestica"],
                            koraka=200, ponavljanja=len(times), min_ms=min(times), max_ms=max(times),
                            q1_ms=q1, q3_ms=q3)
        for name in metrics:
            summary[key][name] = median(float(r[name]) for r in runs)

    def time(key):
        return summary[key]["ms_po_koraku"]

    best = min(summary, key=time)
    for key, row in summary.items():
        row["speedup"] = time(("static", "")) / time(key)
    with (args.output / "summary.csv").open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(summary[best]))
        writer.writeheader()
        writer.writerows(summary.values())
    print(f"Best: {best}, {time(best):.6f} ms/step, {summary[best]['speedup']:.4f}x")

    fig, ax = plt.subplots(figsize=(12, 6.8))
    fig.subplots_adjust(top=.78, bottom=.13, left=.095, right=.965)
    fig.suptitle("Utjecaj OpenMP strategije raspoređivanja i veličine bloka na vrijeme izvršavanja",
                 fontsize=16, weight="bold", y=.965)
    fig.text(.5, .885, f"Broj niti = {args.threads}    |    Mreža {args.grid} × {args.grid}    |    "
             f"Medijan od {args.repeats} mjerenja po 200 koraka", ha="center", fontsize=12)
    ax.set_xscale("log", base=2)
    ax.axhline(time(("static", "")), color="#26344e", lw=2, ls="--", label="Static")
    for policy, color, marker, style in [
            ("static", "#0072b2", "o", "-"), ("dynamic", "#c44b00", "s", "-."),
            ("guided", "#008565", "^", (0, (5, 2, 1, 2)))]:
        ax.plot(args.chunks, [time((policy, c)) for c in args.chunks], color=color,
                marker=marker, ms=8, mfc="none" if policy == "static" else color,
                mew=1.6, lw=2, ls=style, label=policy.title() + ", c")
    ax.axhline(time(("auto", "")), color="#9b4199", lw=2.6, ls=":", label="Auto")
    ax.set_xticks(args.chunks, labels=[str(c) for c in args.chunks])
    ax.set_xlabel("Chunk size", fontsize=12, labelpad=9)
    ax.set_ylabel("Vrijeme izvršavanja (ms/korak)", fontsize=12, labelpad=10)
    ax.grid(alpha=.22)
    ax.set_axisbelow(True)
    ax.spines[["top", "right"]].set_visible(False)
    ax.legend(ncol=5, loc="lower center", bbox_to_anchor=(.5, 1), frameon=False,
              fontsize=11, handlelength=3.5)
    for ext in ("png", "svg"):
        fig.savefig(args.output / f"scheduling.{ext}", dpi=300)
    plt.close(fig)
