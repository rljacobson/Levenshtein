#!/usr/bin/env bash
# Follows the documentation against a running MySQL or MariaDB server:
#
#   1. Install: put the library into the server's plugin directory (or check that `make install` put it there) and
#      run the CREATE FUNCTION statements from doc/Building.md.
#   2. Call every function on known inputs.
#   3. Run every example query from doc/Usage.md on a test table and check that it returns what the text
#      under it promises.
#   4. Check every bug found in the November 2026 code review (issues #40 to #43) stays fixed, inside a real server,
#      where the crashes happened.
#   5. Update: the steps in "Updating to a new version" in doc/Building.md (drop all, replace, register).
#   6. Uninstall: the DROP FUNCTION statements from doc/Building.md and removing the file, then check that
#      the functions and the library are gone.
#
# The SQL comes from the documentation itself, so a change to the documentation is tested too.
#
# usage:
#   tests/server/check_documented_steps.sh CONTAINER CLIENT LIBRARY
#       A server in a Docker container, root password "root". CLIENT is the command-line client in the container
#       (mysql or mariadb), and LIBRARY the path on this machine to the library to copy into it.
#   tests/server/check_documented_steps.sh --local LIBRARY [--installed] -- CLIENT_COMMAND...
#       A server on this machine. CLIENT_COMMAND runs the command-line client as root, for example
#       `mysql --no-defaults -uroot --protocol=tcp --host=127.0.0.1 --port=3307`. LIBRARY is the library file:
#       libdamlev.so, libdamlev.dylib or libdamlev.dll. With --installed, the build's install step has already put
#       LIBRARY in the plugin directory, and the script checks that it is there instead of copying it. Set SUDO=sudo
#       if writing to the plugin directory needs it.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
building="$root/doc/Building.md"
usage="$root/doc/Usage.md"
installed=no
if [ "${1:-}" = --local ]; then
    mode=local
    library=$2
    shift 2
    if [ "${1:-}" = --installed ]; then installed=yes; shift; fi
    [ "${1:-}" = -- ] || { echo "usage: $0 --local LIBRARY [--installed] -- CLIENT_COMMAND..."; exit 2; }
    shift
    client_command=("$@")
    sql() { "${client_command[@]}" -N -B "$@" | tr -d '\r'; }
    # A path from the server, which on Windows looks like C:\Program Files\..., as this shell needs it.
    local_path() { if command -v cygpath >/dev/null; then cygpath -u "$1"; else printf '%s\n' "$1"; fi; }
    put_file() { ${SUDO:-} cp "$1" "$(local_path "$2")"; }
    remove_file() { ${SUDO:-} rm "$(local_path "$1")"; }
    file_exists() { [ -f "$(local_path "$1")" ]; }
else
    mode=docker
    container=$1
    client=$2
    library=$3
    # TCP, not the socket: the images run a temporary socket-only server during first-time setup.
    sql() { docker exec -i "$container" "$client" -h127.0.0.1 -uroot -proot -N -B "$@"; }
    put_file() { docker cp "$1" "$container:$2"; }
    remove_file() { docker exec "$container" rm "$1"; }
    file_exists() { docker exec "$container" test -f "$1"; }
fi
# The documentation registers libdamlev.so and says to use .dll on Windows and .dylib on macOS.
lib=$(basename "$library")
case "$lib" in
    libdamlev.so | libdamlev.dylib | libdamlev.dll) ;;
    *) echo "LIBRARY must be named libdamlev.so, libdamlev.dylib or libdamlev.dll, not $lib"; exit 2 ;;
esac
# A copy of the library, for the update step, which deletes the installed file.
spare=$(mktemp -d)/$lib
cp "$library" "$spare"

fail() { echo "FAIL: $*"; exit 1; }
step() { echo; echo "== $*"; }

# Rewrites every number with a decimal point to 6 places, so that MySQL and MariaDB, which print doubles
# differently, compare equal.
normalize() { awk -F'\t' -v OFS='\t' '{ for (i = 1; i <= NF; i++) if ($i ~ /^-?[0-9]*\.[0-9]+(e-?[0-9]+)?$/) $i = sprintf("%.6f", $i); print }'; }

# check DESCRIPTION SQL EXPECTED: runs SQL and compares its output, sorted, with EXPECTED, sorted.
check() {
    local got want
    got=$(sql -e "$2" | normalize | sort)
    want=$(printf '%s\n' "$3" | normalize | sort)
    if [ "$got" != "$want" ]; then
        printf 'FAIL: %s\n  query:\n%s\n  expected:\n%s\n  got:\n%s\n' "$1" "$2" "$want" "$got"
        exit 1
    fi
    echo "ok: $1"
}

# The first ```sql block of doc/Building.md that contains TEXT.
sql_block() {
    awk -v text="$1" '/^```sql/ { p = 1; block = ""; next } p && /^```/ { if (index(block, text)) { printf "%s", block; exit } p = 0; next } p { block = block $0 "\n" }' "$building"
}
register=$(sql_block 'CREATE FUNCTION')
unregister=$(sql_block 'DROP FUNCTION')
[ "$(grep -c '^CREATE FUNCTION .* SONAME .libdamlev\.so.;$' <<<"$register")" = 8 ] \
    || fail "the CREATE FUNCTION block in doc/Building.md should have all 8 functions"
[ "$(grep -c '^DROP FUNCTION [a-z_]*;$' <<<"$unregister")" = 8 ] \
    || fail "the DROP FUNCTION block in doc/Building.md should have all 8 functions"
register=${register//libdamlev.so/$lib}

# doc/Building.md says to ask the server for its plugin directory this way.
grep -qx 'SELECT @@plugin_dir;' "$building" || fail "doc/Building.md no longer shows SELECT @@plugin_dir;"
plugin_dir=$(sql -e 'SELECT @@plugin_dir;')
plugin_dir=${plugin_dir%[/\\]}
registered() { sql -e "SELECT COUNT(*) FROM mysql.func WHERE dl = '$lib'"; }

if [ "$installed" = yes ]; then
    step "Install: check that the build's install step put $lib in the server's plugin directory, $plugin_dir"
    file_exists "$plugin_dir/$lib" || fail "$lib is not in the plugin directory $plugin_dir"
    echo "ok: $lib is in $plugin_dir"
    step "Register the functions as doc/Building.md shows"
else
    step "Install: copy the library to $plugin_dir and register the functions as doc/Building.md shows"
    put_file "$library" "$plugin_dir/$lib"
fi
sql <<<"$register"
[ "$(registered)" = 8 ] || fail "expected 8 functions in mysql.func, found $(registered)"
echo "ok: 8 functions registered"

step "Call every function"
check_functions() {
    check "edit_dist"           "SELECT edit_dist('kitten','sitting')" "3"
    check "edit_dist_t"         "SELECT edit_dist_t('abcdefg','abcdegf')" "1"
    check "bounded_edit_dist"   "SELECT bounded_edit_dist('kitten','sitting',2)" "3"
    check "bounded_edit_dist_t" "SELECT bounded_edit_dist_t('abcdefg','abcdegf',1)" "1"
    check "min_edit_dist"       "SELECT min_edit_dist('kitten','sitting',5)" "3"
    check "min_edit_dist_t"     "SELECT min_edit_dist_t('abcdefg','abcdegf',5)" "1"
    check "similarity_t"        "SELECT similarity_t('abcd','abdc',0.5)" "0.75"
    check "min_similarity_t"    "SELECT min_similarity_t('abcd','abdc',0.5)" "0.75"
}
check_functions
check "a NULL string gives NULL" \
    "SELECT edit_dist(NULL,'a'), edit_dist_t('a',NULL), bounded_edit_dist(NULL,'a',2), bounded_edit_dist_t(NULL,'a',2), min_edit_dist(NULL,'a',2), min_edit_dist_t(NULL,'a',2), similarity_t(NULL,'a',0.5), min_similarity_t(NULL,'a',0.5)" \
    "$(printf 'NULL\tNULL\tNULL\tNULL\tNULL\tNULL\tNULL\tNULL')"
# A bare NULL literal is typed as a string and rejected when the query starts, so use typed NULLs, as a NULL
# in an integer or floating-point column would be.
check "a NULL limit gives NULL" \
    "SELECT bounded_edit_dist('a','b',CAST(NULL AS SIGNED)), similarity_t('a','b',CAST(NULL AS DOUBLE))" \
    "$(printf 'NULL\tNULL')"

step "Run the examples in doc/Usage.md"
# Each example is an indented block that starts with "select" and ends with ";".
[ "$(grep -c '^    select ' "$usage")" = 9 ] || fail "expected 9 example queries in doc/Usage.md"
example() { awk -v n="$1" '/^    select / { c++; p = (c == n) } p { print } p && /;[[:space:]]*$/ { p = 0 }' "$usage"; }
for i in 1 2 3 4 5 6 7 8 9; do
    grep -q "from Customers" <<<"$(example "$i")" || fail "example $i in doc/Usage.md does not read from Customers"
done

# Distances to "Vladimir Iosifovich Levenshtein" (31 characters), from a separate reference implementation:
#                                              Levenshtein   with transpositions   similarity
#   Vladimir Iosifovich Levenshtein                    0          0                   1
#   Vladimir Iosifovich Levenstein                     1          1                   0.967742
#   Vladimir Iosifovihc Levenshtein                    2          1                   0.967742
#   Vladmir Iosifovich Lewenstein                      3          3                   0.903226
#   Vladimir Iosifovich Levenshtein-Ivanov             7          7                   0.815789
#   Vladimir Levenshtein                              11         11                   0.645161
#   Ada Lovelace                                      25         25                   0.193548
sql <<'SQL'
DROP DATABASE IF EXISTS damlev_docs;
CREATE DATABASE damlev_docs;
CREATE TABLE damlev_docs.Customers (Name VARCHAR(100));
INSERT INTO damlev_docs.Customers VALUES
    ('Vladimir Iosifovich Levenshtein'), ('Vladimir Iosifovich Levenstein'), ('Vladimir Iosifovihc Levenshtein'),
    ('Vladmir Iosifovich Lewenstein'), ('Vladimir Iosifovich Levenshtein-Ivanov'), ('Vladimir Levenshtein'),
    ('Ada Lovelace'), (NULL);
SQL
docs() { sql damlev_docs -e "$(example "$1")"; }
run_example() { # NUMBER DESCRIPTION EXPECTED
    local got want
    got=$(docs "$1" | normalize | sort)
    want=$(printf '%s\n' "$3" | normalize | sort)
    if [ "$got" != "$want" ]; then
        printf 'FAIL: Usage.md example %s: %s\n  query:\n%s\n  expected:\n%s\n  got:\n%s\n' "$1" "$2" "$(example "$1")" "$want" "$got"
        exit 1
    fi
    echo "ok: Usage.md example $1: $2"
}
t=$'\t'
within_6="Vladimir Iosifovich Levenshtein${t}0
Vladimir Iosifovich Levenstein${t}1
Vladimir Iosifovihc Levenshtein${t}2
Vladmir Iosifovich Lewenstein${t}3"
within_6_t="Vladimir Iosifovich Levenshtein${t}0
Vladimir Iosifovich Levenstein${t}1
Vladimir Iosifovihc Levenshtein${t}1
Vladmir Iosifovich Lewenstein${t}3"
# Example 1 is in "NULL values": it shows that sorting by distance without "where Name is not null" returns the
# NULL row.
got=$(docs 1)
[ "$got" = "NULL" ] || fail "Usage.md example 1: expected the NULL row that the text warns about, got: $got"
echo "ok: Usage.md example 1: without is not null the NULL row comes first, as the docs warn"
run_example 2 "edit_dist: all rows within 6" "$within_6"
run_example 3 "edit_dist_t: all rows within 6" "$within_6_t"
run_example 4 "bounded_edit_dist: all rows within 6" "$within_6"
run_example 5 "bounded_edit_dist_t: all rows within 6" "$within_6_t"
run_example 6 "similarity_t: all rows at least 80% similar" "Vladimir Iosifovich Levenshtein${t}1
Vladimir Iosifovich Levenstein${t}0.967742
Vladimir Iosifovihc Levenshtein${t}0.967742
Vladmir Iosifovich Lewenstein${t}0.903226
Vladimir Iosifovich Levenshtein-Ivanov${t}0.815789"
run_example 7 "min_edit_dist: the closest row" "Vladimir Iosifovich Levenshtein${t}0"
run_example 8 "min_edit_dist_t: the closest row" "Vladimir Iosifovich Levenshtein${t}0"
run_example 9 "min_similarity_t: the most similar row" "Vladimir Iosifovich Levenshtein${t}1"

# With no Name within 6, the min_ examples promise 7, and min_similarity_t a number below 0.75.
sql damlev_docs -e "DELETE FROM Customers WHERE Name NOT IN ('Vladimir Levenshtein', 'Ada Lovelace')"
run_example 7 "min_edit_dist: 7 when no row is within 6" "Ada Lovelace${t}7"
run_example 8 "min_edit_dist_t: 7 when no row is within 6" "Ada Lovelace${t}7"
below=$(docs 9 | awk -F'\t' 'NR == 1 { print ($2 < 0.75) ? "yes" : "no: " $0 }')
[ "$below" = yes ] || fail "Usage.md example 9: expected a similarity below 0.75 when no row is 75% similar, got $below"
echo "ok: Usage.md example 9: min_similarity_t: below 0.75 when no row is 75% similar"

step "Regression checks for the bugs found in the code review"
uptime() { sql -e "SHOW GLOBAL STATUS LIKE 'Uptime'" | cut -f2; }
before=$(uptime)
sql damlev_docs <<'SQL'
CREATE TABLE words (id INT PRIMARY KEY, w VARCHAR(20));
INSERT INTO words VALUES (1,'abcde'), (2,'abcdf'), (3,'vwxyz');
SQL
# #40: a bad or NULL third argument wrote 512 bytes into MySQL's 1-byte error flag, or dereferenced NULL, and
# crashed the server. These are the queries that crashed MySQL 8.0 before the fix. The default bad max policy
# (RETURN_ZERO_ON_BAD_MAX) gives 0 for a bad value; a NULL gives NULL.
check "#40 negative limit gives 0" \
    "SELECT bounded_edit_dist('abc','xyz',-1), bounded_edit_dist_t('abc','xyz',-1), min_edit_dist('abc','xyz',-1), min_edit_dist_t('abc','xyz',-1)" \
    "$(printf '0\t0\t0\t0')"
check "#40 threshold outside [0, 1] gives 0" \
    "SELECT similarity_t('abcd','abdc',1.5), similarity_t('abcd','abdc',-0.5), min_similarity_t('abcd','abdc',1.5)" \
    "$(printf '0\t0\t0')"
check "#40 a limit of 2^32 is capped, not wrapped to 0" "SELECT bounded_edit_dist('abc','xyz',4294967296)" "3"
check "#40 a bad limit on one row does not change the others" \
    "SELECT GROUP_CONCAT(COALESCE(bounded_edit_dist(w,'abcde',IF(id=1,-1,6)),'NULL') ORDER BY id) FROM damlev_docs.words" "0,1,5"
sql damlev_docs -e "SELECT min_edit_dist(w,'abcde',IF(id=1,-1,6)), min_similarity_t(w,'abcde',IF(id=2,CAST(NULL AS DOUBLE),1.5)) FROM damlev_docs.words" >/dev/null
after=$(uptime)
[ "$after" -ge "$before" ] || fail "#40: the server restarted (uptime went from $before to $after)"
echo "ok: #40 the queries that used to crash the server ran, and the server is still up"

# #41: (1 - 0.8) * 5 is 0.9999999999999998, which was truncated to 0 edits, so a pair far below the threshold came
# back equal to it and passed "similarity_t(...) >= 0.8".
check "#41 similarity below the threshold stays below it" \
    "SELECT similarity_t('abcde','vwxyz',0.8) < 0.8, min_similarity_t('abcde','vwxyz',0.8) < 0.8, similarity_t('abcdefghij','zzzzzzzzzz',0.9) < 0.9" \
    "$(printf '1\t1\t1')"
check "#41 a 0.8 filter keeps only the real matches" \
    "SELECT GROUP_CONCAT(w ORDER BY id) FROM damlev_docs.words WHERE similarity_t(w,'abcde',0.8) >= 0.8" "abcde,abcdf"

# #42: an empty string ignored the limit and returned the other string's length. (NULL is checked above.)
check "#42 an empty string respects the limit" \
    "SELECT bounded_edit_dist('','abcdef',2), bounded_edit_dist_t('','abcdef',2), min_edit_dist('','abcdef',2), min_edit_dist_t('','abcdef',2)" \
    "$(printf '3\t3\t3\t3')"
check "#42 an empty string without a limit" "SELECT edit_dist('','abc'), edit_dist_t('abc','')" "$(printf '3\t3')"
# An empty string's distance within the limit is exact, so it lowers the running minimum of the min_ functions. The
# rows are read in primary key order, so the empty string comes first: 'uvwxyz' (distance 6) then gets the running
# minimum + 1, 5. It used to get its own distance, 6.
sql damlev_docs <<'SQL'
CREATE TABLE after_empty (id INT PRIMARY KEY, w VARCHAR(20));
INSERT INTO after_empty VALUES (1,''), (2,'uvwxyz');
SQL
check "an empty string lowers the running minimum of the min_ functions" \
    "SELECT id, min_edit_dist(w,'abcd',5), min_edit_dist_t(w,'abcd',5) FROM damlev_docs.after_empty ORDER BY id" \
    "$(printf '1\t4\t4\n2\t5\t5')"

# #43: postgres() was compiled into the library by accident.
if sql -e "CREATE FUNCTION postgres RETURNS INTEGER SONAME '$lib'" >/dev/null 2>&1; then
    sql -e "DROP FUNCTION postgres" >/dev/null 2>&1 || true
    fail "#43: postgres() can be registered from $lib"
fi
echo "ok: #43 postgres() is not in the library"

# A different limit on each row of a min_ query. A row farther away than its own limit must not lower the running
# minimum (raise the running maximum) to that limit: 'aba' is within its limit of 4 and the closest so far, so it
# gets its distance, 2, where min_edit_dist_t used to return 1, and 'abcd' gets its similarity to 'abxy', 0.5, where
# min_similarity_t used to return 0.75. The rows are read in primary key order. The derived table with a LIMIT is
# computed once, before the outer query looks at its rows, so each function is called once per row.
sql damlev_docs <<'SQL'
CREATE TABLE per_row (id INT PRIMARY KEY, w VARCHAR(20), target VARCHAR(20), k INT, t DOUBLE);
INSERT INTO per_row VALUES (1,'b','a',0,0), (2,'aba','a',4,0), (3,'abcdefghijklmnopq','abcdefghijklmnopz',0,0.95),
    (4,'abcd','abxy',0,0.1);
CREATE TABLE per_row_names (id INT PRIMARY KEY, Name VARCHAR(100), k INT);
INSERT INTO per_row_names VALUES (1,'Vladimir Levenshtein',1), (2,'Vladmir Iosifovich Lewenstein',6);
SQL
check "a row outside its own limit does not lower the running minimum" \
    "SELECT id, min_edit_dist(w,target,k), min_edit_dist_t(w,target,k) FROM damlev_docs.per_row WHERE id <= 2 ORDER BY id" \
    "$(printf '1\t1\t1\n2\t2\t2')"
check "a row below its own threshold does not raise the running maximum" \
    "SELECT id, IF(s < t, 'below', s) FROM (SELECT id, t, min_similarity_t(w,target,t) AS s FROM damlev_docs.per_row WHERE id >= 3 ORDER BY id LIMIT 2) x ORDER BY id" \
    "$(printf '3\tbelow\n4\t0.5')"
# The example in doc/Usage.md: with a different limit on each row the results are not a ranking of all the rows.
# "Vladimir Levenshtein" (distance 11, limit 1) returns 2 and comes before "Vladmir Iosifovich Lewenstein" (distance 3).
check "Usage.md: a row farther away than its own limit can sort ahead of a closer row" \
    "SELECT Name, min_edit_dist(Name,'Vladimir Iosifovich Levenshtein',k) AS d FROM damlev_docs.per_row_names ORDER BY d LIMIT 1" \
    "$(printf 'Vladimir Levenshtein\t2')"

# Usage.md: sorting by a distance from smallest to largest puts NULL rows first, so a query that wants the closest
# match from a column that can be NULL needs "where ... is not null". If NULL handling ever changes, so must the docs.
sql damlev_docs -e "INSERT INTO damlev_docs.words VALUES (4, NULL)"
check "NULL rows come first in an ascending sort" "SELECT COALESCE(w,'NULL') FROM damlev_docs.words ORDER BY edit_dist(w,'abcde'), id LIMIT 1" "NULL"
check "with is not null the closest row comes first" "SELECT w FROM damlev_docs.words WHERE w IS NOT NULL ORDER BY edit_dist(w,'abcde'), id LIMIT 1" "abcde"
check "a <= filter drops NULL rows" "SELECT COUNT(*) FROM damlev_docs.words WHERE bounded_edit_dist_t(w,'abcde',1) <= 1" "2"

step "Update, as \"Updating to a new version\" in doc/Building.md says"
sql <<<"$unregister"
[ "$(registered)" = 0 ] || fail "expected no functions after dropping them, found $(registered)"
remove_file "$plugin_dir/$lib"
put_file "$spare" "$plugin_dir/$lib"
sql <<<"$register"
[ "$(registered)" = 8 ] || fail "expected 8 functions after registering them again, found $(registered)"
echo "ok: dropped, replaced and registered again"
check_functions

step "Uninstall, as doc/Building.md says"
sql <<<"$unregister"
[ "$(registered)" = 0 ] || fail "expected no functions after uninstalling, found $(registered)"
remove_file "$plugin_dir/$lib"
if sql -e "SELECT edit_dist('a','b')" >/dev/null 2>&1; then fail "edit_dist still works after uninstalling"; fi
echo "ok: the functions are gone"
if sql -e "CREATE FUNCTION edit_dist RETURNS INTEGER SONAME '$lib'" >/dev/null 2>&1; then
    fail "the library can still be loaded after its file was removed"
fi
echo "ok: the library file is gone"
sql -e "DROP DATABASE damlev_docs"

echo
echo "All documented steps work."
