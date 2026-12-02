#!/usr/bin/env python3
"""Draws the figures of doc/Benchmarks.md from the CSVs written by run.sh, and copies the provenance
block into the page.

    python3 tools/benchmarks/plot_benchmarks.py doc/assets doc/Benchmarks.md

Each point is the median of the repetitions. Also prints, per figure, the medians and how far the repetitions spread.
"""

import csv
import statistics
import sys
from collections import defaultdict
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

# The figures keep the look of the original ones: matplotlib's default style and colours, a framed legend
# titled "Algorithm". Unlike the originals, an algorithm has the same colour in every figure.
STYLE = {
    "bounded_edit_dist": dict(color="C0"),
    "min_edit_dist": dict(color="C1"),
    "noop": dict(color="C2"),
    "postgres": dict(color="C3"),
    "edit_dist": dict(color="C4"),
}
ORDER = list(STYLE)

LENGTH = ("word_length", "String Length")
CUTOFF = ("max_distance", "Cutoff")

# stem: (x column and label, title). In the figures named in RIGHT_AXIS, the algorithm given is drawn against
# its own time axis on the right, because it is so much slower that on a shared axis the other algorithms
# are flattened onto the bottom.
RIGHT_AXIS = {"synthetic_cutoff6_edits2": "edit_dist"}
FIGURES = {
    "synthetic_cutoff6_edits2": (LENGTH, "Cutoff: 6    Actual Edits: 2"),
    "synthetic_cutoff8_edits2": (LENGTH, "Cutoff: 8    Actual Edits: 2"),
    "synthetic_cutoff16_edits2": (LENGTH, "Cutoff: 16    Actual Edits: 2"),
    "synthetic_cutoff16_edits10": (LENGTH, "Cutoff: 16    Actual Edits: 10"),
    "taxanames_cutoff_edits_plus10": (CUTOFF, "Cutoff = Actual Edits + 10"),
    "taxanames_cutoff_edits_minus6": (CUTOFF, "Cutoff = Actual Edits − 6"),
    "taxanames_cutoff_equals_edits": (CUTOFF, "Cutoff = Actual Edits"),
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

    fig, ax = plt.subplots(figsize=(6.4, 4.8), dpi=300)
    slow = RIGHT_AXIS.get(stem)
    right = ax.twinx() if slow else None
    print(f"\n{stem}")
    for name in sorted(times):
        xs = sorted(times[name])
        med = [statistics.median(times[name][x]) for x in xs]
        lo = [min(times[name][x]) for x in xs]
        hi = [max(times[name][x]) for x in xs]
        target = right if name == slow else ax
        label = f"{name} (right axis)" if name == slow else name
        target.plot(xs, med, label=label, linewidth=2, **STYLE[name])
        spread = [(h - l) / m for h, l, m in zip(hi, lo, med) if m > 0]
        print(f"  {name:18s} " + " ".join(f"{x}:{m:.3f}" for x, m in zip(xs, med)))
        print(f"  {'':18s} spread (max-min)/median: median {statistics.median(spread):.1%}, worst {max(spread):.1%}")

    ax.set_title(title, fontsize=14)
    ax.set_xlabel(xlabel)
    ax.set_ylabel("Time (s)")
    handles, labels = ax.get_legend_handles_labels()
    if right:
        colour = STYLE[slow]["color"]
        ax.set_ylim(0, ax.get_ylim()[1] * 2.1)  # room above the lines for the legend
        right.set_ylim(bottom=0)
        right.set_ylabel(f"Time (s), {slow} only", color=colour)
        right.tick_params(axis="y", colors=colour)
        more = right.get_legend_handles_labels()
        handles, labels = handles + more[0], labels + more[1]
        order = sorted(range(len(labels)), key=lambda i: labels[i])
        handles, labels = [handles[i] for i in order], [labels[i] for i in order]
    ax.legend(handles, labels, title="Algorithm", loc="upper left" if right else "best")
    fig.savefig(assets / f"bench_{stem}.png", facecolor="white", bbox_inches="tight")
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
