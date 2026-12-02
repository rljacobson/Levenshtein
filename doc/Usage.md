# Function Documentation, Usage, and Examples

All of the functions compare strings byte by byte, so a character that takes more than one byte in UTF-8 (any
character other than ASCII) counts as more than one character. If either string is `NULL`, every function returns
`NULL`. A negative limit, or a threshold outside of [0.0, 1.0], is handled according to the bad max policy chosen
when the library was built (see [Configuration](Building.md#configuration)); by default the function returns 0.

## NULL values: always add `where ... is not null`

**If the column you search can contain `NULL`, add `where Column is not null` to your query.** This matters most
in a database that has not been cleaned, where some rows are missing a value.

Why the library cannot do this for you: MySQL calls a function once for each row, passing it only that row's
values. The function returns one value for that row; it cannot remove the row from the result. Only the query can
leave rows out. For a `NULL` string every function returns `NULL`, because there is no distance to a missing value.

What goes wrong without it: MySQL and MariaDB sort `NULL` before every number. A query that sorts by distance to find
the closest match, such as

    select Name from Customers
        order by edit_dist(Name, "Vladimir Iosifovich Levenshtein")
        limit 1;

returns a row whose `Name` is `NULL`, not the closest name, whenever the table has such a row. With
`where Name is not null` it returns the closest name.

A filter on the result, as in `where bounded_edit_dist(...) <= 6`, also leaves out `NULL` rows, because `NULL` never
passes a comparison. A sort from largest to smallest puts them last. Adding `where Name is not null` anyway costs
nothing, and it keeps the query correct if someone later changes the filter or the sort, so the examples below
use it wherever they sort.

## Levenshtein Edit Distance: `edit_dist(String1, String2)`

Computes the Levenshtein edit distance between two strings.

Syntax:

    edit_dist(String1, String2);

`String1`:  A string constant or column.
`String2`:  A string constant or column to be compared to `String1`.

Returns: The edit distance between `String1` and `String2`.

Example Usage:

    select Name, edit_dist(Name, "Vladimir Iosifovich Levenshtein") AS
        EditDist from Customers where  edit_dist(Name, "Vladimir Iosifovich Levenshtein") <= 6;

The above will return all rows `(Name, EditDist)` from the `Customers` table
where `Name` has edit distance within 6 of "Vladimir Iosifovich Levenshtein".


## Damarau-Levenshtein Edit Distance: `edit_dist_t(String1, String2)`

Computes the Damarau-Levenshtein edit distance (allows transpositions) between two strings.

Syntax:

    edit_dist_t(String1, String2);

`String1`:  A string constant or column.
`String2`:  A string constant or column to be compared to `String1`.

Returns: An integer equal to the Damarau-Levenshtein edit distance between
`String1` and `String2`.

Example Usage:

    select Name, edit_dist_t(Name, "Vladimir Iosifovich Levenshtein") as EditDist
        from Customers
        where  edit_dist_t(Name, "Vladimir Iosifovich Levenshtein") <= 6;

The above will return all rows `(Name, EditDist)` from the `Customers` table
where `Name` has edit distance within 6 of "Vladimir Iosifovich Levenshtein".


## Bounded Levenshtein Edit Distance: `bounded_edit_dist(String1, String2, PosInt)`

Computes the Levenshtein edit distance between two strings when the
edit distance is less than a given number.

Syntax:

    bounded_edit_dist(String1, String2, PosInt);

`String1`:  A string constant or column.
`String2`:  A string constant or column to be compared to `String1`.
`PosInt`:   A positive integer. If the distance between `String1` and
            `String2` is greater than `PosInt`, `bounded_edit_dist()` will stop its
            computation at `PosInt` and return `PosInt + 1`. Make `PosInt` as
            small as you can to improve speed and efficiency. For example,
            if you put `where bounded_edit_dist(...) <= k` in a `where`-clause, make
            `PosInt` be `k`.

Returns: Either an integer equal to the edit distance between `String1` and `String2` or `PosInt + 1`,
whichever is smaller.

Example Usage:

    select Name, bounded_edit_dist(Name, "Vladimir Iosifovich Levenshtein", 6) AS
        EditDist from Customers where  bounded_edit_dist(Name, "Vladimir Iosifovich Levenshtein", 6) <= 6;

The above will return all rows `(Name, EditDist)` from the `Customers` table
where `Name` has edit distance within 6 of "Vladimir Iosifovich Levenshtein".

On a large table, see [Using an Index](Indexing.md) for a way to skip the rows that are too short or too long to
match.


## Bounded Damarau-Levenshtein Edit Distance: `bounded_edit_dist_t(String1, String2, PosInt)`

Computes the Damarau-Levenshtein edit distance between two strings when the
edit distance is less than a given number.

Syntax:

    bounded_edit_dist_t(String1, String2, PosInt);

`String1`:  A string constant or column.
`String2`:  A string constant or column to be compared to `String1`.
`PosInt`:   A positive integer. If the distance between `String1` and
            `String2` is greater than `PosInt`, `bounded_edit_dist_t()` will stop its
            computation at `PosInt` and return `PosInt + 1`. Make `PosInt`
            as small as you can to improve speed and efficiency. For example,
            if you put `where bounded_edit_dist_t(...) <= k` in a `where`-clause, make
            `PosInt` be `k`.

Returns: Either an integer equal to the Damarau-Levenshtein edit distance between
`String1` and `String2` or `PosInt + 1`, whichever is smaller.

Example Usage:

    select Name, bounded_edit_dist_t(Name, "Vladimir Iosifovich Levenshtein", 6) AS EditDist
        from Customers
        where  bounded_edit_dist_t(Name, "Vladimir Iosifovich Levenshtein", 6) <= 6;

The above will return all rows `(Name, EditDist)` from the `Customers` table
where `Name` has edit distance within 6 of "Vladimir Iosifovich Levenshtein".

On a large table, see [Using an Index](Indexing.md) for a way to skip the rows that are too short or too long to
match.


## Damarau-Levenshtein Similarity: `similarity_t(String1, String2, RealNum)`


Computes the Damarau-Levenshtein similarity of two strings, a number from 0.0 to 1.0
computed from the edit distance normalized by the length of the longest string:

    similarity = 1.0 - ("edit distance")/("length of longest string").

One can easily use `bounded_edit_dist_t(..)` and this formula instead to achieve the same
thing, so this can be seen as a convenience function. Note that the only variant of this
function is the bounded Damarau (transpositions) variant and its `min_` counterpart. 
For unbounded or regular Levenshtein (no transpositions), you can use the formula above 
or request for us to add it.

Syntax:

    similarity_t(String1, String2, RealNum);

`String1`:  A string constant or column.
`String2`:  A string constant or column to be compared to `String1`.
`RealNum`:  A number between 0.0 and 1.0 inclusive. If the similarity is less than 
            `RealNum`,  `similarity_t()` will stop computation and return some number strictly
            less than `RealNum`. Make `RealNum` as close to 1.0 as possible.

Returns: A floating point number equal to the similarity of `String1` and `String2` if it is at
least `RealNum`, or some number less than `RealNum` otherwise.

Example Usage:

    select Name, similarity_t(Name, "Vladimir Iosifovich Levenshtein", 0.80) as
        Similarity from Customers where similarity_t(Name, "Vladimir Iosifovich Levenshtein", 0.80)  >= 0.80;

The above will return all rows `(Name, Similarity)` from the `Customers` table
where `Name` is at least 80% similar to "Vladimir Iosifovich Levenshtein".


## Minimum Levenshtein Edit Distance / "Closest Match": `min_edit_dist(String1, String2, PosInt)`

Computes the Levenshtein edit distance (without transpositions) between two strings unless
that distance will exceed `current_min_distance`, the minimum edit distance
it has computed in the query so far, in which case it will return
`current_min_distance + 1`. The `current_min_distance` is initialized to
`PosInt`.

In the common case that we wish to find the rows that have the *smallest*
distance between strings, we can achieve significant performance
improvements if we stop the computation when we know the distance will be
*greater* than some other distance we have already computed.

Syntax:

    min_edit_dist(String1, String2, PosInt);

`String1`:  A string constant or column.
`String2`:  A string constant or column to be compared to `String1`.
`PosInt`:   A positive integer. If the distance between `String1` and
            `String2` is greater than `PosInt`, `min_edit_dist()` will stop its
            computation at `PosInt` and return `PosInt + 1`. Make `PosInt` as
            small as you can to improve speed and efficiency.

Returns: Either an integer equal to the Levenshtein edit distance (without transpositions)
between `String1` and `String2`, if that distance is minimal among all distances computed
in the query, or some unspecified number greater than the minimum distance computed
in the query.

Example Usage:

    select Name, min_edit_dist(Name, "Vladimir Iosifovich Levenshtein", 6) as EditDist
         from Customers
         where Name is not null
         order by EditDist, Name asc
         limit 1;

The above will return the row `(Name, EditDist)` from the `Customers` table whose `Name` is closest
to "Vladimir Iosifovich Levenshtein", with `EditDist` equal to the edit distance (without
transpositions) between them, or 7 if no `Name` is within 6. Without the `limit`, the first row(s)
are the same, and all other rows have `EditDist` equal to some other unspecified larger number.

The `where Name is not null` is there because `Name` can be `NULL` (see [NULL values: always add `where ... is not null`](#null-values-always-add-where--is-not-null)).

Use the `min_` functions with `ORDER BY ... LIMIT`, not in a `WHERE` filter. A row that is farther
away than the closest match found so far comes back as `current_min_distance + 1`, not its real
distance. Once a match closer than `PosInt` has been found, that value is at most `PosInt`, so a filter
such as `where min_edit_dist(...) <= PosInt` keeps rows that are much farther away. The
`current_min_distance` is kept for the whole query and is not reset for each group of a `GROUP BY`,
so later groups start from the smallest distance found in earlier groups.

`PosInt` can be different on each row, for example when it comes from a column. A row's result is then its
distance if that is at most both its own `PosInt` and `current_min_distance`, and only such a distance lowers
`current_min_distance`; a row that is farther away than its own `PosInt` leaves it as it was. This makes each
row's result right for that row's limit. It does not make the results a ranking of all the rows: a row that is
farther away than its own `PosInt` returns a number just above that limit (or above `current_min_distance`, if that
is smaller), not its distance, so it can sort ahead of a row that is closer but has a larger `PosInt`. For example,
"Vladimir Levenshtein" (distance 11) with `PosInt` 1 returns 2, and sorts ahead of "Vladmir Iosifovich Lewenstein"
(distance 3) with `PosInt` 6, which returns 3. To find the closest row of all, give every row the same `PosInt`.


## Minimum Damarau-Levenshtein Edit Distance / "Closest Match":  `min_edit_dist_t(String1, String2, PosInt)`

Computes the Damarau-Levenshtein edit distance (transpositions) between two strings unless
that distance will exceed `current_min_distance`, the minimum edit distance
it has computed in the query so far, in which case it will return
`current_min_distance + 1`. The `current_min_distance` is initialized to
`PosInt`.

In the common case that we wish to find the rows that have the *smallest*
distance between strings, we can achieve significant performance
improvements if we stop the computation when we know the distance will be
*greater* than some other distance we have already computed.

Syntax:

    min_edit_dist_t(String1, String2, PosInt);

`String1`:  A string constant or column.
`String2`:  A string constant or column to be compared to `String1`.
`PosInt`:   A positive integer. If the distance between `String1` and
            `String2` is greater than `PosInt`, `min_edit_dist_t()` will stop its
            computation at `PosInt` and return `PosInt + 1`. Make `PosInt` as
            small as you can to improve speed and efficiency.

Returns: Either an integer equal to the Damarau-Levenshtein edit distance between
`String1` and `String2`, if that distance is minimal among all distances computed
in the query, or some unspecified number greater than the minimum distance computed
in the query.

Example Usage:

    select Name, min_edit_dist_t(Name, "Vladimir Iosifovich Levenshtein", 6) as EditDist
         from Customers
         where Name is not null
         order by EditDist, Name asc
         limit 1;

The above will return the row `(Name, EditDist)` from the `Customers` table whose `Name` is closest
to "Vladimir Iosifovich Levenshtein", with `EditDist` equal to the edit distance between them, or 7
if no `Name` is within 6. Without the `limit`, the first row(s) are the same, and all other rows have
`EditDist` equal to some other unspecified larger number.

As with `min_edit_dist`, use this function with `ORDER BY ... LIMIT`, not in a `WHERE` filter, and note that
`current_min_distance` is kept for the whole query, across `GROUP BY` groups, and that a different `PosInt` on each
row gives each row the right result for its own limit but does not rank all the rows.


## Minimum Damarau-Levenshtein Similarity / "Closest Match": `min_similarity_t(String1, String2, RealNumber)`

Computes a similarity score in the range [0.0, 1.0] of two strings
unless that similarity score will be less than `current_max_similarity`,
the largest similarity score it has computed in the query so far, in
which case it will return some smaller value. The `current_max_similarity`
is initialized to `RealNumber`.

In the common case that we wish to find the rows that have the *greatest*
similarity between strings, we can achieve *significant* performance
improvements if we stop the computation when we know the similarity will be
*smaller* than some other similarity we have already computed. Under reasonable
conditions, the speed of this function (excluding overhead) can be only twice
as slow as doing nothing at all!

Similarity is computed from Damarau-Levenshtein edit distance by "normalizing"
using the length of the longest string:

    similarity = 1.0 - EditDistance(String1, String2)/max(len(String1), len(String2))

Syntax:

    min_similarity_t(String1, String2, RealNumber);

`String1`:  A string constant or column.
`String2`:  A string constant or column to be compared to `String1`.
`RealNumber`: A number between 0.0 and 1.0 inclusive. If the similarity between `String1` and
            `String2` is less than `current_max_similarity`, `min_similarity_t()` will stop its
            computation and return a number strictly less than
            `current_max_similarity`. Make `RealNumber` as large as you can to improve
            speed and efficiency.

Returns: Either a real number equal to the similarity between `String1` and `String2`,
if that similarity is at least `current_max_similarity`, or some
unspecified number smaller than `current_max_similarity`. As with the other `min_` functions,
use it with `ORDER BY ... LIMIT`, not in a `WHERE` filter, and note that `current_max_similarity`
is kept for the whole query, across `GROUP BY` groups. `RealNumber` can be different on each row, as `PosInt` can
for `min_edit_dist`: only a similarity that is at least both the row's own `RealNumber` and
`current_max_similarity` raises `current_max_similarity`, and a row that is less similar than its own `RealNumber`
returns some number below that threshold (or below `current_max_similarity`, if that is larger), not its
similarity, so the results are not a ranking of all the rows.
To find the most similar row of all, give every row the same `RealNumber`.

Example Usage:

    select Name, min_similarity_t(Name, "Vladimir Iosifovich Levenshtein", 0.75) as Similarity
         from Customers
         where Name is not null
         order by Similarity desc, Name asc
         limit 1;

The above will return the row `(Name, Similarity)` from the `Customers` table whose `Name` is most
similar to "Vladimir Iosifovich Levenshtein", with `Similarity` equal to the similarity between
them if it is at least 0.75. If no `Name` is at least 75% similar, `Similarity` is some number less
than 0.75. Without the `limit`, the first row(s) are the same, and all other rows have `Similarity`
equal to some other unspecified smaller number.
