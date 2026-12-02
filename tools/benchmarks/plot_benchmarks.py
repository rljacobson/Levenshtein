#!/usr/bin/env python3
"""Draws the figures of doc/Benchmarks.md from the CSVs written by run.sh, and copies the provenance
block into the page.

    python3 tools/benchmarks/plot_benchmarks.py doc/assets doc/Benchmarks.md

Each point is the median of the repetitions; the faint band around a line spans the fastest and the
slowest repetition. Also prints, per figure, the medians and how far the repetitions spread.
"""

import csv
import statistics
import sys
from collections import defaultdict
from pathlib import Path

import matplotlib
import matplotlib.ticker

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

# The same colour, marker and line for an algorithm in every figure.
STYLE = {
    "edit_dist": dict(color="#6a4ce2", marker="D", linestyle="-"),
    "bounded_edit_dist": dict(color="#257de0", marker="o", linestyle="-"),
    "min_edit_dist": dict(color="#f47230", marker="s", linestyle="-"),
    "postgres": dict(color="#00b894", marker="^", linestyle="-"),
    "noop": dict(color="#8a8a8a", marker="", linestyle="--"),
}
ORDER = list(STYLE)

LENGTH = ("word_length", "String length (characters)")
CUTOFF = ("max_distance", "Cutoff (max_distance)")

# stem: (x column and label, title). The figures named in LOG_SCALE get a logarithmic time axis, because
# edit_dist is so much slower that on a linear axis the other algorithms are flattened onto the bottom.
LOG_SCALE = {"synthetic_cutoff6_edits2"}

FIGURES = {
    "synthetic_cutoff6_edits2": (LENGTH, "Generated strings    Cutoff: 6    Actual edits: 2"),
    "synthetic_cutoff8_edits2": (LENGTH, "Generated strings    Cutoff: 8    Actual edits: 2"),
    "synthetic_cutoff16_edits2": (LENGTH, "Generated strings    Cutoff: 16    Actual edits: 2"),
    "synthetic_cutoff16_edits10": (LENGTH, "Generated strings    Cutoff: 16    Actual edits: 10"),
    "taxanames_cutoff_edits_plus10": (CUTOFF, "Scientific names    Cutoff = actual edits + 10"),
    "taxanames_cutoff_edits_minus6": (CUTOFF, "Scientific names    Cutoff = actual edits − 6"),
    "taxanames_cutoff_equals_edits": (CUTOFF, "Scientific names    Cutoff = actual edits"),
}

MARK_START = "<!-- benchmark-provenance:start -->"
MARK_END = "<!-- benchmark-provenance:end -->"


def plot(assets, stem, xcol, xlabel, title):
    times = defaultdict(lambda: defaultdict(list))
    calls = set()
    with open(assets / f"bench_{stem}.csv", newline="") as f:
        for row in csv.DictReader(f):
            times[row["algorithm"]][int(row[xcol])].append(float(row["seconds"]))
            calls.add(int(row["function_calls"]))
    if len(calls) != 1:
        raise SystemExit(f"bench_{stem}.csv: points with different numbers of calls: {sorted(calls)}")
    calls = calls.pop()

    fig, ax = plt.subplots(figsize=(6.4, 4.4), dpi=160)
    fig.patch.set_facecolor("white")
    ax.set_facecolor("white")
    print(f"\n{stem}")
    for name in sorted(times, key=ORDER.index):
        xs = sorted(times[name])
        med = [statistics.median(times[name][x]) for x in xs]
        lo = [min(times[name][x]) for x in xs]
        hi = [max(times[name][x]) for x in xs]
        style = STYLE[name]
        ax.fill_between(xs, lo, hi, color=style["color"], alpha=0.18, linewidth=0)
        ax.plot(xs, med, label=name, linewidth=2, markersize=4, **style)
        spread = [(h - l) / m for h, l, m in zip(hi, lo, med) if m > 0]
        print(f"  {name:18s} " + " ".join(f"{x}:{m:.3f}" for x, m in zip(xs, med)))
        print(f"  {'':18s} spread (max-min)/median: median {statistics.median(spread):.1%}, worst {max(spread):.1%}")

    ax.set_title(title)
    ax.set_xlabel(xlabel)
    if stem in LOG_SCALE:
        ax.set_yscale("log")
        ax.yaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda v, _: f"{v:g}"))
        ax.set_ylabel(f"Time (s) for {calls:,} comparisons, log scale")
        ax.grid(True, which="minor", axis="y", color="#f1f1f1", linewidth=0.6)
    else:
        ax.set_ylabel(f"Time (s) for {calls:,} comparisons")
        ax.set_ylim(bottom=0)
    ax.grid(True, color="#e6e6e6", linewidth=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    ax.legend(title="Algorithm", frameon=False)
    fig.tight_layout()
    fig.savefig(assets / f"bench_{stem}.png", facecolor="white")
    plt.close(fig)


def stamp(assets, page):
    """Copies bench_provenance.md into the page between the marker comments."""
    block = (assets / "bench_provenance.md").read_text().strip()
    text = page.read_text()
    start, end = text.find(MARK_START), text.find(MARK_END)
    if start < 0 or end < start:
        raise SystemExit(f"{page}: no {MARK_START} ... {MARK_END} block to fill in")
    text = text[: start + len(MARK_START)] + "\n" + block + "\n" + text[end:]
    page.write_text(text)


def main():
    assets, page = Path(sys.argv[1]), Path(sys.argv[2])
    for stem, ((xcol, xlabel), title) in FIGURES.items():
        plot(assets, stem, xcol, xlabel, title)
    stamp(assets, page)


if __name__ == "__main__":
    main()
