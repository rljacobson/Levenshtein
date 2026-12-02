#!/usr/bin/env python3
"""Download road names from the US Census Bureau's TIGER/Line files (public domain) and print the distinct names.

Usage: fetch_streets.py OUTPUT_FILE [STATE_FIPS ...]
The default states are the six of New England (09 CT, 23 ME, 25 MA, 33 NH, 44 RI, 50 VT), which give about
141,000 distinct names. The zip files are kept next to OUTPUT_FILE in a folder named tiger-featnames.
"""
import os, re, struct, sys, urllib.request, zipfile

BASE = "https://www2.census.gov/geo/tiger/TIGER2024/FEATNAMES/"

def road_names(zip_path):
    with zipfile.ZipFile(zip_path) as z:
        data = z.read(next(n for n in z.namelist() if n.lower().endswith(".dbf")))
    count, header_len, record_len = struct.unpack("<IHH", data[4:12])
    fields, offset, pos = {}, 1, 32
    while data[pos] != 0x0D:                       # one 32-byte descriptor per field
        name, length = data[pos:pos + 11].split(b"\0")[0].decode(), data[pos + 16]
        fields[name] = (offset, length)
        offset, pos = offset + length, pos + 32
    (no, nl), (mo, ml) = fields["FULLNAME"], fields["MTFCC"]
    for i in range(count):
        rec = data[header_len + i * record_len: header_len + (i + 1) * record_len]
        if rec[:1] != b"*" and rec[mo:mo + ml].startswith(b"S"):   # not deleted, and a road
            name = rec[no:no + nl].decode("latin-1").strip()
            if name:
                yield name

def main():
    out = sys.argv[1]
    states = sys.argv[2:] or ["09", "23", "25", "33", "44", "50"]
    cache = os.path.join(os.path.dirname(os.path.abspath(out)), "tiger-featnames")
    os.makedirs(cache, exist_ok=True)
    listing = urllib.request.urlopen(BASE).read().decode()
    files = sorted(set(re.findall(r"tl_2024_(?:%s)\d{3}_featnames\.zip" % "|".join(states), listing)))
    names = set()
    for f in files:
        path = os.path.join(cache, f)
        if not os.path.exists(path):
            urllib.request.urlretrieve(BASE + f, path)
        names.update(road_names(path))
    with open(out, "w", encoding="utf-8") as fh:
        fh.write("".join(n + "\n" for n in sorted(names)))
    print(f"{len(names)} distinct road names from {len(files)} county files -> {out}")

if __name__ == "__main__":
    main()
