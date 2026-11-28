#!/usr/bin/env bash
# Runs one of the build-and-install command blocks in doc/Building.md exactly as written, from the top of the
# source tree, so that the documented commands are what gets tested.
#
# usage: tests/server/run_documented_build.sh ninja|make|windows
#   ninja    the block under "Building from source" that uses `cmake .. -G Ninja`
#   make     the block under it that uses `make damlev`
#   windows  the block under "Building on Windows"
#
# Each line of the block is a prompt ("$ " or "> ") and a command. The commands run one after another in the same
# shell, so `cd build` carries over, and the script stops at the first one that fails. Set SUDO=sudo to run the
# install command with sudo, as the documentation says may be needed. Set CMAKE_EXTRA_ARGS to add options to the
# `cmake ..` command, as the documentation says to do with -DMYSQL_PLUGIN_DIR when mysql_config reports the wrong
# plugin directory.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
case "${1:-}" in
    ninja) marker='-G Ninja' ;;
    make) marker='make damlev' ;;
    windows) marker='cmake --install build' ;;
    *) echo "usage: $0 ninja|make|windows"; exit 2 ;;
esac

# Print each fenced block that contains the marker, one command per line, without the prompt.
commands=$(awk -v marker="$marker" '
    /^[[:space:]]*```/ {
        if (inside) { if (block ~ marker) printf "%s", block; inside = 0; block = "" }
        else inside = 1
        next
    }
    inside && /^[[:space:]]*[$>] / { line = $0; sub(/^[[:space:]]*[$>] /, "", line); block = block line "\n" }
' "$root/doc/Building.md")
[ -n "$commands" ] || { echo "no command block containing '$marker' in doc/Building.md"; exit 1; }
[ "$(grep -c . <<<"$commands")" -ge 3 ] || { echo "the '$1' block in doc/Building.md looks incomplete:"; echo "$commands"; exit 1; }

echo "Commands from doc/Building.md ($1):"
sed 's/^/    /' <<<"$commands"
cd "$root"
while IFS= read -r command; do
    case "$command" in
        *" install"*) command="${SUDO:+$SUDO }$command" ;;
        "cmake "*) command="$command${CMAKE_EXTRA_ARGS:+ $CMAKE_EXTRA_ARGS}" ;;
    esac
    echo "+ $command"
    eval "$command"
done <<<"$commands"
