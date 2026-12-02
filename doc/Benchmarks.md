# Benchmarks

For purposes of comparison, in addition to the algorithms of this library, we include an "algorithm" called `noop`, which immediately returns without doing anything, and `postgres`. The implementation of Levenshtein edit distance in PostgreSQL is known for being very fast and efficient. It uses a two row banded algorithm (see [Optimizing Edit Distance](OptimizatingEditDistance.md)). The `postgres` algorithm is the code from PostgreSQL's implementation that has been modifed in a few ways:

- It has been modified to fit the test harness.
- Support for UTF-8 (variable byte length character encoding) has been removed. Thus, only it's "fast path" is being tested.
- Instead of allocating memory on each call (from PostgreSQL's internal allocator), it has been modified to reuse a pre-allocated buffer.

The last two modifications in particular can dramatically affect running time. Moreover, the algorithms might perform slightly differently on different platforms. 

## Synthetic Data

We generate 2,000 random strings of length `n` (the "haystack") and generate the list of strings to search for ("needles") by applying `e` edits to each. Every needle is compared with every string in the haystack, so each algorithm makes 4,000,000 comparisons. Notice that the needle is nearly the same length as the strings in the haystack, its length differing only due to unbalanced insertions and deletions. For simplicity, we will assume they are the same length in our analysis. The figures below show string length `n` from 10 (20 for a cutoff of 16) to 100 with `edit_dist` and to 250 without it, step by 10.

### Standard vs. Banded (Limited Distance)

The regular (non banded) algorithm `edit_dist` runs in $O(n^2)$ time, where $n$ is the length of the strings. The running time of the regular algorithm very quickly overwhelms all other algorithms. The cutoff parameter only applies to the banded variants (including `postgres`), and the running time of `edit_dist` is unaffected by number of actual edits `e`.

![Cutoff 6, actual edits 2, with edit_dist](assets/bench_synthetic_cutoff6_edits2.png)

In this figure `edit_dist` is drawn against its own time axis, on the right; the other algorithms use the axis on the left. The two axes differ by a factor of about 75, so do not compare the height of the `edit_dist` line with the others: at 100 characters it takes about 145 times as long as `bounded_edit_dist`.

We therefore remove `edit_dist` in the remaining plots.

### Advantage of `min_edit_dist` Over `bounded_edit_dist`

The `min_edit_dist` algorithm remembers the smallest edit distance observed so far as it searches the list. Thus, it gives the greatest benefit when it is able to find a very small edit distance. The location of the unedited version of the search string is in a random place within the list, so the expected value of its location is halfway through the search. If it finds an edit distance of 0, it can search the remainder of the list almost as fast as `noop`, which is a negligable amount of time relative to the other running times. Therefore, the running time of `min_edit_dist` approaches 50% of `bounded_edit_dist` as it's advantage approaches optimal (an edit distance of 0 in the list).

![Cutoff 16, actual edits 10](assets/bench_synthetic_cutoff16_edits10.png)

The shape of this graph (cutoff=16, edits=10) is typical. It is virtually identical to that of (cutoff=6, edits=2), for example, except for the time scale.

![Cutoff 16, actual edits 2](assets/bench_synthetic_cutoff16_edits2.png)

Observe that for small strings (< ~250 characters) the running time of the algorithms is virtually constant. This is because almost every comparison is between two unrelated strings: of the 2,000 strings in the haystack, only one is close to a given needle. For an unrelated pair the banded algorithms find that the distance exceeds the cutoff after reading only the first few characters, and stop, however long the strings are. In the figure above, from 30 to 250 characters the time of `postgres` grows by 1%, that of `bounded_edit_dist` by 3% and that of `min_edit_dist` by 7%; `min_edit_dist` is faster still on strings shorter than about 30 characters. With 10 edits instead of 2 (the previous figure) it grows more: by 3%, 6% and 19%.

In these measurements `postgres` takes almost the same time as `bounded_edit_dist`: from 4% less to 5% more, depending on the figure and the point.

## Real-world Data

The original real-world data set was a list of 2 million scientific names of species and subspecies from the online [GBIF](https://www.gbif.org/) database. That list is not in the repository; the figures below were measured with `tests/taxanames`, a list of 111,065 such names, from which 2,000 are chosen at random and given `e` edits each, as for the synthetic data. These names are found in a variety of sources with human-introduced errors and errors from Optical Character Recognition, for example, in CITES documents that accompany international shipments of wildlife. Strings were not sorted by string length, so we look at the effect of varying the cutoff. As the cutoff increases, running time approaches that of the non banded algorithm `edit_dist`.

The algorithms in this library perform the best relative to `postgres` when the cutoff is high and the actual number of edits is low.

![Cutoff = actual edits + 10](assets/bench_taxanames_cutoff_edits_plus10.png)

The algorithms converge in the worst case.

![Cutoff = actual edits - 6](assets/bench_taxanames_cutoff_edits_minus6.png)

Typically you will want the cutoff to be as low as possible without excluding the actual number of edits. The optimal case is when cutoff = actual edits.

![Cutoff = actual edits](assets/bench_taxanames_cutoff_equals_edits.png)

## Reproducing these figures

On Linux with CMake, a C++17 compiler, the MySQL or MariaDB development headers and Python 3 with matplotlib, run

```shell
tools/benchmarks/run.sh
```

from the top of the repository. It builds the `benchmark` program from `tests/benchmark.cpp` in Release mode, runs every point of every figure, writes the raw times to `doc/assets/bench_*.csv`, redraws `doc/assets/bench_*.png` and rewrites the block below. Each point is the median of `REPS` repetitions (default 5), each with its own random seed; the faint band around a line spans the fastest and the slowest repetition. Set `CPUSET` (for example `CPUSET=2`) to pin the benchmark to those CPUs with `taskset`. The whole run takes about half an hour, most of it for `edit_dist`. The Benchmarks workflow in GitHub Actions runs the same script when started by hand and keeps the results as an artifact. To time other parameters, see `tools/benchmarks/.work/build/tests/benchmark --help` after a run.

## How these were measured

<!-- benchmark-provenance:start -->
- Commit: `2ffc866376f0f57fef2aded6263c6ab482e07548`
- Date: 2026-12-02
- Compiler: c++ (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0
- Build: `CMAKE_BUILD_TYPE=Release`, `benchmark` target compiled with `-DDAMLEV_BUFFER_SIZE=4096 -DEXCLUDE_PREPROCESSING_FROM_NOOP -DRETURN_ZERO_ON_BAD_MAX -DTRUNCATE_ON_BUFFER_EXCEEDED -DUSE_GENERATED_WORDS -Ofast -Wall -pedantic -Wextra -O3 -DNDEBUG -std=gnu++17 -O3 -ffast-math`
- MySQL headers: 8.0.46
- CPU: AMD Ryzen 9 9950X 16-Core Processor, pinned to CPUs 13
- OS: Ubuntu 24.04.4 LTS, kernel 7.0.0-28-generic, in a Docker container
- Real-world words: `tests/taxanames`, 111065 names; 2,000 sampled at random for each repetition
- Each point: 2,000 subject strings × 2,000 edited strings = 4,000,000 calls per algorithm
- Repetitions: 5 per point, each with its own random seed (1 to 5); the figures show the median
- Time to measure everything: 31 min 48 s
<!-- benchmark-provenance:end -->
