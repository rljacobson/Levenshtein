#!/usr/bin/env python3
"""Times each search three ways and checks all three return the same rows. Prints the table used in doc/Indexing.md.

  lower   full scan, lower(name) computed for every row
  stored  full scan of the stored lower-case column
  index   the stored lower-case column through the (len, name_lc) index

Needs the container started by run.sh. The search terms are already lower case, as an application would send them.
"""
import statistics, subprocess, sys

CASES = [("elm", 1), ("old king's hwy", 2), ("mian st", 1), ("brodway", 1), ("brodway", 2), ("massachusets ave", 2),
         ("comonwealth ave", 3), ("washingtn ave", 2), ("old post raod", 2), ("mapel street", 3)]
REPS = 15

def sql(q):
    r = subprocess.run(["docker", "exec", "-i", "length-index-demo", "mysql", "-uroot", "-pdemo", "-N", "-B", "demo"],
                       input=q, capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr)
    return [line.split("\t") for line in r.stdout.strip().split("\n")]

total = int(sql("select count(*) from streets")[0][0])
print("| Search term | Bytes | k | Rows in window | Matches | `lower()` per row (ms) | Stored lower case (ms) "
      "| Stored + index (ms) | Speed-up |")
print("|:---|---:|---:|---:|---:|---:|---:|---:|---:|")
for term, k in CASES:
    L = len(term.encode())
    lit = term.replace("'", "''")
    window = f"len BETWEEN {max(L - k, 0)} AND {L + k}"
    bodies = [
        f"FROM streets IGNORE INDEX (ix_len_name_lc) WHERE bounded_edit_dist_t(LOWER(name), '{lit}', {k}) <= {k}",
        f"FROM streets IGNORE INDEX (ix_len_name_lc) WHERE bounded_edit_dist_t(name_lc, '{lit}', {k}) <= {k}",
        f"FROM streets FORCE INDEX (ix_len_name_lc) WHERE {window} AND bounded_edit_dist_t(name_lc, '{lit}', {k}) <= {k}",
    ]
    q = "SET SESSION group_concat_max_len = 100000000; SET @x = 0;"
    for body in bodies:
        q += f"SELECT COUNT(*), COALESCE(MD5(GROUP_CONCAT(id ORDER BY id)), '') {body};"
    q += f"SELECT COUNT(*) FROM streets WHERE {window};"
    for body in bodies:
        q += f"SELECT COUNT(*) INTO @x {body};" * 3                      # warm up
        for _ in range(REPS):
            q += f"SET @t = NOW(6); SELECT COUNT(*) INTO @x {body}; SELECT TIMESTAMPDIFF(MICROSECOND, @t, NOW(6));"
    out = sql(q)
    assert out[0] == out[1] == out[2], (term, k, out[:3])              # same rows from all three
    win = int(out[3][0])
    t = [int(r[0]) / 1000 for r in out[4:]]
    a, b, c = (statistics.median(t[i * REPS:(i + 1) * REPS]) for i in range(3))
    print(f"| `{term}` | {L} | {k} | {win:,} ({100 * win / total:.1f}%) | {out[0][0]} | {a:.1f} | {b:.1f} | {c:.1f} "
          f"| {a / c:.1f}× |")
