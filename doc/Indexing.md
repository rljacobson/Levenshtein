# Using an Index: Search Only the Rows of the Right Length

The functions in this library are fast, but a query like

    select Name from Streets where bounded_edit_dist_t(Name, 'Mian St', 1) <= 1;

still calls the function once for every row of the table. MySQL and MariaDB cannot use an ordinary index to answer
"which names are within 1 edit of this one", so the query is a full table scan.

You can avoid most of that work with one extra column and one index. An edit inserts, deletes, replaces or swaps
bytes, and each edit changes the length of a string by at most one byte. So a name within `k` edits of a search term
of length `L` must have a length between `L - k` and `L + k`. Rows outside that window cannot match, and an index on
the length lets the server skip them without reading them.

The window never removes a true match. It gives exactly the same rows as the full scan, only faster.

## Setting It Up

Add a stored column that holds the length of the name in bytes, and an index on that length followed by the name:

    alter table Streets
        add column len smallint unsigned as (octet_length(Name)) stored not null,
        add key ix_len_name (len, Name);

The server keeps `len` up to date by itself whenever a row is inserted or changed. Putting `Name` in the index as
well means a query that only needs the name can be answered from the index alone, without touching the table.

## Searching

Add the length window to the `where` clause, using the same `k` you pass to the function:

    select Name, bounded_edit_dist_t(Name, 'Mian St', 1) as EditDist
        from Streets
        where len between 6 and 8
          and bounded_edit_dist_t(Name, 'Mian St', 1) <= 1;

`'Mian St'` is 7 bytes long and `k` is 1, so the window is 6 to 8. On the table measured below this returns

| Name     | EditDist |
|:---------|:---------|
| Man St   | 1        |
| Dian St  | 1        |
| Main St  | 1        |
| Mina St  | 1        |
| Milan St | 1        |

In an application, compute the two ends of the window from the search term, or let the server do it:

    set @term = 'Mian St', @k = 1;
    select Name from Streets
        where len between greatest(octet_length(@term), @k) - @k and octet_length(@term) + @k
          and bounded_edit_dist_t(Name, @term, @k) <= @k;

Things to get right:

* **Count bytes, not characters.** This library compares strings byte by byte (see
  [Limitations](../ReadMe.md#limitations)), so the window must use `octet_length`, not `char_length`. The two differ
  for any text outside ASCII.
* **Use the same `k` for the window and for the function.** A window narrower than the function's cutoff loses
  matches. A wider one is correct but slower.
* **Index the string you compare.** If you search case-insensitively with `lower(Name)`, compute the length from
  `lower(Name)` as well. Better still, store the lower-case name in its own column and index that, so `lower` is not
  called for every row.
* **Check the plan.** `explain` should show `type: range` and `key: ix_len_name`. If the server chooses a full scan
  anyway, add `force index (ix_len_name)` after the table name.

The same window works with `bounded_edit_dist`, which does not count swaps: a swap leaves the length unchanged.

## How Much Faster

The gain depends on one thing: what share of the table falls inside the length window. A window that holds 1% of
the rows leaves the function 1% of the work. A window that holds 75% of the rows saves very little.

The table below uses 141,432 distinct road names from the six New England states, taken from the US Census Bureau's
TIGER/Line files. Most are 8 to 15 bytes long. Each search was run 15 times as a full scan and 15 times through the
index, and the median time is shown. Both forms returned identical rows in every case.

| Search term                 | Bytes | k | Rows in window | Matches | Full scan (ms) | With index (ms) | Speed-up |
|:----------------------------|------:|--:|---------------:|--------:|---------------:|----------------:|---------:|
| `Elm`                       |     3 | 1 |    582 (0.4%)  |       1 |           13.5 |             0.1 |    ~140× |
| `Martin Luther Kng Jr Blvd` |    25 | 3 |  1,207 (1%)    |       0 |           13.5 |             0.2 |     ~67× |
| `Mian St`                   |     7 | 1 | 16,638 (12%)   |       5 |           13.7 |             2.2 |     6.3× |
| `Brodway`                   |     7 | 1 | 16,638 (12%)   |       1 |           13.8 |             2.2 |     6.2× |
| `Brodway`                   |     7 | 2 | 33,574 (24%)   |       2 |           14.5 |             4.6 |     3.2× |
| `Massachusets Ave`          |    16 | 2 | 34,228 (24%)   |       2 |           14.3 |             4.6 |     3.1× |
| `Comonwealth Ave`           |    15 | 3 | 65,137 (46%)   |       1 |           15.8 |             9.3 |     1.7× |
| `Washingtn Ave`             |    13 | 2 | 70,263 (50%)   |       1 |           15.4 |             9.6 |     1.6× |
| `Old Post Raod`             |    13 | 2 | 70,263 (50%)   |       1 |           15.3 |             9.5 |     1.6× |
| `Mapel Street`              |    12 | 3 | 105,670 (75%)  |       0 |           17.3 |            15.4 |     1.1× |

Measured with MySQL 8.4.13 in Docker on an AMD Ryzen 9 9950X, with the server pinned to four cores and the library
built from this repository with its default options. Times are for `select count(*)` with the whole table in
memory, so they measure the search itself and not the cost of sending rows to a client.

What to take from this:

* Search terms that are unusually short or unusually long gain the most, because few rows share their length.
* A search term of the most common length with a large `k` gains the least. Keep `k` as small as the application
  allows; each step in `k` widens the window by two lengths.
* The index was never slower than the full scan here.

## What It Costs

The index holds a copy of every name, so it is about as large as the table itself: 4.5 MB next to 5.5 MB of table
data in this example. Inserts and updates do a little more work to keep it current.

## Reproducing These Numbers

    tools/length-index/run.sh

downloads the road names, builds a MySQL image with the library from your checkout, loads the table and prints the
table above. It needs Docker and Python 3. Set `CPUSET=4-7` (or any quiet cores) to pin the build and the server.
