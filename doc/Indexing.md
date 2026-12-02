# Using an Index: Search Only the Rows of the Right Length

The functions in this library are fast, but a query like

    select Name from Streets where bounded_edit_dist_t(lower(Name), 'mian st', 1) <= 1;

still calls the function once for every row of the table. MySQL and MariaDB cannot use an ordinary index to answer
"which names are within 1 edit of this one", so the query is a full table scan.

You can avoid most of that work with two extra columns and one index. An edit inserts, deletes, replaces or swaps
bytes, and each edit changes the length of a string by at most one byte. So a name within `k` edits of a search term
of length `L` must have a length between `L - k` and `L + k`. Rows outside that window cannot match, and an index on
the length lets the server skip them without reading them.

The window never removes a true match. It gives exactly the same rows as the full scan, only faster.

## Setting It Up

This library is case sensitive, so most searches compare lower-case text. Store the lower-case name once, next to
its length in bytes, and index the two together:

    alter table Streets
        add column name_lc varchar(100) as (lower(Name)) stored not null,
        add column len smallint unsigned as (octet_length(lower(Name))) stored not null,
        add key ix_len_name_lc (len, name_lc);

The server keeps both columns up to date by itself whenever a row is inserted or changed. The original `Name` stays
as it is, for display.

## Searching

Lower-case the search term in your application before it reaches the database. Then compare it with `name_lc`, and
add the length window to the `where` clause using the same `k` you pass to the function:

    select Name, bounded_edit_dist_t(name_lc, 'mian st', 1) as EditDist
        from Streets
        where len between 6 and 8
          and bounded_edit_dist_t(name_lc, 'mian st', 1) <= 1;

`'mian st'` is 7 bytes long and `k` is 1, so the window is 6 to 8. On the table measured below this returns

| Name     | EditDist |
|:---------|:---------|
| Dian St  | 1        |
| Ian St   | 1        |
| Main St  | 1        |
| Man St   | 1        |
| Milan St | 1        |
| Mina St  | 1        |

In an application, compute the two ends of the window from the search term, or let the server do it:

    set @term = 'mian st', @k = 1;
    select Name from Streets
        where len between greatest(octet_length(@term), @k) - @k and octet_length(@term) + @k
          and bounded_edit_dist_t(name_lc, @term, @k) <= @k;

Things to get right:

* **Count bytes, not characters.** This library compares strings byte by byte (see
  [Limitations](../ReadMe.md#limitations)), so the window must use `octet_length`, not `char_length`. The two differ
  for any text outside ASCII.
* **Take the length of the string you compare.** `len` is the length of the lower-case name, because that is what
  the function sees. For a few characters outside ASCII, the lower-case form has a different number of bytes.
* **Lower-case the search term the same way.** The term must be lower case, and in the same character set as the
  column, before you measure its length.
* **Use the same `k` for the window and for the function.** A window narrower than the function's cutoff loses
  matches. A wider one is correct but slower.
* **Check the plan.** `explain` should show `type: range` and `key: ix_len_name_lc`. If the server chooses a full
  scan anyway, add `force index (ix_len_name_lc)` after the table name.

The same window works with `bounded_edit_dist`, which does not count swaps: a swap leaves the length unchanged.

## How Much Faster

The gain depends on one thing: what share of the table falls inside the length window. A window that holds 1% of
the rows leaves the function 1% of the work. A window that holds 75% of the rows saves very little.

The measurements use 141,432 distinct road names from the six New England states, taken from the US Census
Bureau's TIGER/Line files. Most are 8 to 15 bytes long:

![Number of road names of each length](assets/length_index_lengths.png)

The next figure shows 84 searches: for every name length from 3 to 30 bytes, a real name with two neighbouring
letters swapped, searched with `k` = 1, 2 and 3. The full scan takes about the same time whatever the search term.
With the index, the time falls in step with the share of the table inside the window.

![Search time against the share of the table inside the length window](assets/length_index_time.png)

The numbers behind the figure are in [length_index_time.csv](assets/length_index_time.csv).

The table below looks at ten searches more closely. Each was run three ways:

* **`lower()` per row**: a full scan that calls `lower(Name)` for every row, as in the query at the top of this page.
* **Stored lower case**: a full scan of the `name_lc` column, without the length window.
* **Stored + index**: the `name_lc` column with the length window, as in the query above.

Each was run 15 times and the median time is shown. All three returned identical rows in every case. The speed-up
compares the first form with the last.

| Search term        | Bytes | k | Rows in window  | Matches | `lower()` per row (ms) | Stored lower case (ms) | Stored + index (ms) | Speed-up |
|:-------------------|------:|--:|----------------:|--------:|-----------------------:|-----------------------:|--------------------:|---------:|
| `elm`              |     3 | 1 |     582 (0.4%)  |       1 |                   14.5 |                   13.7 |                 0.1 |    ~150× |
| `mian st`          |     7 | 1 |  16,638 (11.8%) |       6 |                   14.9 |                   14.0 |                 2.2 |     6.8× |
| `brodway`          |     7 | 1 |  16,638 (11.8%) |       1 |                   14.8 |                   14.1 |                 2.2 |     6.8× |
| `brodway`          |     7 | 2 |  33,574 (23.7%) |       5 |                   15.4 |                   14.7 |                 4.6 |     3.3× |
| `massachusets ave` |    16 | 2 |  34,228 (24.2%) |       2 |                   15.4 |                   14.8 |                 4.7 |     3.3× |
| `old king's hwy`   |    14 | 2 |  58,288 (41.2%) |       1 |                   16.0 |                   15.3 |                 7.9 |     2.0× |
| `comonwealth ave`  |    15 | 3 |  65,137 (46.1%) |       1 |                   16.8 |                   16.1 |                 9.4 |     1.8× |
| `washingtn ave`    |    13 | 2 |  70,263 (49.7%) |       1 |                   16.3 |                   15.7 |                 9.7 |     1.7× |
| `old post raod`    |    13 | 2 |  70,263 (49.7%) |       1 |                   16.2 |                   15.6 |                 9.6 |     1.7× |
| `mapel street`     |    12 | 3 | 105,670 (74.7%) |       0 |                   18.1 |                   17.6 |                15.5 |     1.2× |

Measured with MySQL 8.4.13 in Docker on an AMD Ryzen 9 9950X, with the server pinned to four cores and the library
built from this repository with its default options. Times are for `select count(*)` with the whole table in
memory, so they measure the search itself and not the cost of sending rows to a client.

What to take from this:

* Search terms that are unusually short or unusually long gain the most, because few rows share their length.
* A search term of the most common length with a large `k` gains the least. Keep `k` as small as the application
  allows; each step in `k` widens the window by two lengths.
* Storing the lower-case name saves a little by itself, about 0.7 ms of 15 ms here. Its main purpose is to give
  the index something to hold. The length window is where the time goes.
* The index was never slower than the full scan here.

## What It Costs

The table grows by the lower-case copy of each name, and the index holds another copy: here the table data went
from 5.5 MB to 7.5 MB, and the index is 4.5 MB. Inserts and updates do a little more work to keep both current.

## Reproducing These Numbers

    tools/length-index/run.sh

downloads the road names, builds a MySQL image with the library from your checkout, loads the table, prints the
table above and redraws the two figures. It needs Docker and Python 3, and matplotlib for the figures. Set `CPUSET=4-7` (or any quiet cores) to pin the build and the server.
