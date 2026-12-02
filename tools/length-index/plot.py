#!/usr/bin/env python3
"""Draws the two figures of doc/Indexing.md into doc/assets. Needs matplotlib and the container started by run.sh.

For every name length from 3 to 30 bytes and k = 1, 2, 3 it takes a real name of that length, swaps two neighbouring
letters, and times the search as a full scan (lower(name) for every row) and through the (len, name_lc) index.
"""
import os, random, statistics, subprocess, sys
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

REPS = 7
BLUE, ORANGE, INK, MUTED, GRID = "#257de0", "#f47230", "#191919", "#666666", "#e6e6e6"
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "doc", "assets")

def sql(q):
    r = subprocess.run(["docker", "exec", "-i", "length-index-demo", "mysql", "-uroot", "-pdemo", "-N", "-B", "demo"],
                       input=q, capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr)
    return [line.split("\t") for line in r.stdout.strip().split("\n")]

def style(ax):
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(GRID)
    ax.tick_params(colors=MUTED, length=0, labelsize=10)
    ax.grid(axis="y", color=GRID, linewidth=1)
    ax.set_axisbelow(True)

lengths = {int(l): int(n) for l, n in sql("select len, count(*) from streets group by len order by len")}
total = sum(lengths.values())

# Figure 1: how many names there are of each length.
fig, ax = plt.subplots(figsize=(8, 3.6), dpi=160)
xs = [l for l in lengths if l <= 30]
ax.bar(xs, [lengths[l] for l in xs], width=0.78, color=BLUE)
style(ax)
ax.set_xticks(range(2, 31, 2))
ax.set_xlabel("Length of the name in bytes", color=MUTED)
ax.set_ylabel("Names", color=MUTED)
ax.yaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda v, _: f"{int(v):,}"))
ax.set_title(f"Lengths of {total:,} New England road names", loc="left", color=INK, fontsize=12)
fig.tight_layout()
fig.savefig(os.path.join(OUT, "length_index_lengths.png"), facecolor="white")

# Figure 2: time against the share of the table inside the length window.
rng = random.Random(1)
points = []
for L in range(3, 31):
    names = [r[0] for r in sql(f"select name_lc from streets where len = {L} and name_lc regexp '^[a-z ]+$' "
                               f"order by id limit 200")]
    if not names:
        continue
    name = rng.choice(names)
    i = rng.choice([j for j in range(L - 1) if name[j] != name[j + 1]])
    term = name[:i] + name[i + 1] + name[i] + name[i + 2:]
    for k in (1, 2, 3):
        window = f"len BETWEEN {max(L - k, 0)} AND {L + k}"
        scan = f"FROM streets IGNORE INDEX (ix_len_name_lc) WHERE bounded_edit_dist_t(LOWER(name), '{term}', {k}) <= {k}"
        idx = f"FROM streets FORCE INDEX (ix_len_name_lc) WHERE {window} AND bounded_edit_dist_t(name_lc, '{term}', {k}) <= {k}"
        q = "SET @x = 0;" + f"SELECT COUNT(*) {scan}; SELECT COUNT(*) {idx}; SELECT COUNT(*) FROM streets WHERE {window};"
        for body in (scan, idx):
            q += f"SELECT COUNT(*) INTO @x {body};" * 2
            for _ in range(REPS):
                q += f"SET @t = NOW(6); SELECT COUNT(*) INTO @x {body}; SELECT TIMESTAMPDIFF(MICROSECOND, @t, NOW(6));"
        out = sql(q)
        assert out[0] == out[1] and int(out[0][0]) >= 1, (term, k, out[:2])
        t = [int(r[0]) / 1000 for r in out[3:]]
        points.append((100 * int(out[2][0]) / total, statistics.median(t[:REPS]), statistics.median(t[REPS:]), L, k, term))

points.sort()
share = [p[0] for p in points]
fig, ax = plt.subplots(figsize=(8, 4.4), dpi=160)
ax.scatter(share, [p[1] for p in points], s=34, color=ORANGE, edgecolors="white", linewidths=1, zorder=3)
ax.scatter(share, [p[2] for p in points], s=34, color=BLUE, edgecolors="white", linewidths=1, zorder=3)
style(ax)
top = max(p[1] for p in points)
ax.set_xlim(-2, max(share) + 4); ax.set_ylim(0, top + 3)
ax.set_xlabel("Share of the table inside the length window (%)", color=MUTED)
ax.set_ylabel("Time for one search (ms)", color=MUTED)
ax.set_title(f"Search time with and without the length index, {len(points)} searches", loc="left", color=INK,
             fontsize=12, pad=12)
ax.scatter([20], [top + 1.5], s=34, color=ORANGE)
ax.text(21.5, top + 1.5, "Full scan, lower() per row", color=INK, ha="left", va="center", fontsize=10)
ax.scatter([44], [4.0], s=34, color=BLUE)
ax.text(45.5, 4.0, "With the length index", color=INK, ha="left", va="center", fontsize=10)
fig.tight_layout()
fig.savefig(os.path.join(OUT, "length_index_time.png"), facecolor="white")

with open(os.path.join(OUT, "length_index_time.csv"), "w") as fh:
    fh.write("share_of_table_pct,full_scan_ms,index_ms,term_bytes,k,term\n")
    fh.writelines(f"{p[0]:.2f},{p[1]:.2f},{p[2]:.2f},{p[3]},{p[4]},{p[5]}\n" for p in points)
print(f"{len(points)} searches; full scan {min(p[1] for p in points):.1f}-{max(p[1] for p in points):.1f} ms; "
      f"index {min(p[2] for p in points):.2f}-{max(p[2] for p in points):.1f} ms")
