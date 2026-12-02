#!/usr/bin/env bash
# Reproduces the measurements in doc/Indexing.md: downloads the street names, builds a MySQL 8.4 image with the
# library from this checkout, loads the names, and times each search with and without the length index.
# Needs Docker and Python 3. Set CPUSET (for example 4-7) to pin the build and the server to quiet cores.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../.." && pwd)"
work="${WORK_DIR:-$here/.work}"
pin=(); [ -n "${CPUSET:-}" ] && pin=(--cpuset-cpus "$CPUSET")

mkdir -p "$work"
[ -s "$work/streets.txt" ] || python3 "$here/fetch_streets.py" "$work/streets.txt"
docker build "${pin[@]}" -f "$here/Dockerfile" -t length-index-demo:1 --build-context "data=$work" "$root"
docker rm -f length-index-demo >/dev/null 2>&1 || true
docker run -d --name length-index-demo "${pin[@]}" -e MYSQL_ROOT_PASSWORD=demo length-index-demo:1 >/dev/null
trap 'docker rm -f length-index-demo >/dev/null' EXIT
# The entrypoint starts a temporary server to load the data, then the real one; wait for the real one.
until docker logs length-index-demo 2>&1 | grep -q "ready for connections.*port: 3306"; do sleep 2; done
python3 "$here/measure.py"
# The figures need matplotlib; skip them without it.
if python3 -c "import matplotlib" 2>/dev/null; then python3 "$here/plot.py"; fi
