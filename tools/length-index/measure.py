#!/usr/bin/env python3
"""Times each search as a full scan and through the (len, name) index, and checks both return the same rows.
Prints the table used in doc/Indexing.md. Needs the container started by run.sh."""
import subprocess, statistics, sys
CASES = [("Mian St",1),("Brodway",1),("Brodway",2),("Washingtn Ave",2),("Massachusets Ave",2),("Comonwealth Ave",3),
         ("Old Post Raod",2),("Martin Luther Kng Jr Blvd",3),("Elm",1),("Mapel Street",3)]
REPS = 15
def sql(q):
    r = subprocess.run(["docker","exec","-i","length-index-demo","mysql","-uroot","-pdemo","-N","-B","demo"],
                       input=q, capture_output=True, text=True)
    if r.returncode: sys.exit(r.stderr)
    return [l.split("\t") for l in r.stdout.strip().split("\n")]
total = int(sql("select count(*) from streets")[0][0])
print("| Search term | Bytes | k | Rows in window | Matches | Scan (ms) | Index (ms) | Speed-up |"); print("|---|---|---|---|---|---|---|---|")
for term, k in CASES:
    L = len(term.encode())
    scan = f"FROM streets IGNORE INDEX (ix_len_name) WHERE bounded_edit_dist_t(name, '{term}', {k}) <= {k}"
    idx  = f"FROM streets FORCE INDEX (ix_len_name) WHERE len BETWEEN {max(L-k,0)} AND {L+k} AND bounded_edit_dist_t(name, '{term}', {k}) <= {k}"
    q = "SET @x=0;"
    for body in (scan, idx):
        q += f"SELECT COUNT(*), COALESCE(MD5(GROUP_CONCAT(id ORDER BY id)),'') {body};"
    q += f"SELECT COUNT(*) FROM streets WHERE len BETWEEN {max(L-k,0)} AND {L+k};"
    for body in (scan, idx):
        q += f"SELECT COUNT(*) INTO @x {body};" * 3
        for _ in range(REPS):
            q += f"SET @t=NOW(6); SELECT COUNT(*) INTO @x {body}; SELECT TIMESTAMPDIFF(MICROSECOND,@t,NOW(6));"
    out = sql("SET SESSION group_concat_max_len=100000000;" + q)
    (n1,h1),(n2,h2),(win,) = out[0],out[1],out[2]
    assert (n1,h1)==(n2,h2), (term,k,out[:2])
    t = [int(r[0])/1000 for r in out[3:]]
    s, i = statistics.median(t[:REPS]), statistics.median(t[REPS:])
    print(f"| `{term}` | {L} | {k} | {int(win):,} ({100*int(win)/total:.0f}%) | {n1} | {s:.1f} | {i:.1f} | {s/i:.1f}× |")
