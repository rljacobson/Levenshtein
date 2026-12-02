# Blazingly Fast Damerau–Levenshtein Edit Distance UDF for MySQL and MariaDB

[![Linux](https://github.com/rljacobson/Levenshtein/actions/workflows/linux.yml/badge.svg?branch=master)](https://github.com/rljacobson/Levenshtein/actions/workflows/linux.yml)
[![Windows](https://github.com/rljacobson/Levenshtein/actions/workflows/windows.yml/badge.svg?branch=master)](https://github.com/rljacobson/Levenshtein/actions/workflows/windows.yml)
[![macOS](https://github.com/rljacobson/Levenshtein/actions/workflows/macos.yml/badge.svg?branch=master)](https://github.com/rljacobson/Levenshtein/actions/workflows/macos.yml)
[![MySQL](https://github.com/rljacobson/Levenshtein/actions/workflows/mysql.yml/badge.svg?branch=master)](https://github.com/rljacobson/Levenshtein/actions/workflows/mysql.yml)
[![MariaDB](https://github.com/rljacobson/Levenshtein/actions/workflows/mariadb.yml/badge.svg?branch=master)](https://github.com/rljacobson/Levenshtein/actions/workflows/mariadb.yml)
[![From source](https://github.com/rljacobson/Levenshtein/actions/workflows/from-source.yml/badge.svg?branch=master)](https://github.com/rljacobson/Levenshtein/actions/workflows/from-source.yml)
[![Tested on MySQL 8.0, 8.4, 9.7 and 26.10](https://img.shields.io/badge/MySQL-8.0%20%7C%208.4%20%7C%209.7%20%7C%2026.10-4479A1?logo=mysql&logoColor=white)](https://github.com/rljacobson/Levenshtein/actions/workflows/mysql.yml)
[![Tested on MariaDB 10.11, 11.4 and 11.8](https://img.shields.io/badge/MariaDB-10.11%20%7C%2011.4%20%7C%2011.8-003545?logo=mariadb&logoColor=white)](https://github.com/rljacobson/Levenshtein/actions/workflows/mariadb.yml)
[![Latest release](https://img.shields.io/github/v/release/rljacobson/Levenshtein)](https://github.com/rljacobson/Levenshtein/releases/latest)
[![License: MIT](https://img.shields.io/github/license/rljacobson/Levenshtein)](License.txt)

An extremely fast and efficient implementation of Levenshtein edit distance and Damerau–Levenshtein edit distance for
MySQL and MariaDB. This UDF is implemented in C++.

The _edit distance_ between two strings is defined as the minimum number of edits required to transform one string into
the other. The difference between _Levenshstein_ edit distance and _Damerau–Levenshtein_ edit distance is in what counts
as an "edit": Damerau–Levenshtein includes the transposition of two characters.

|                                      | Levenshstein | Damerau–Levenshtein |
|:-------------------------------------|:------------:|:-------------------:|
| insert a character                   |      X       |          X          |
| delete a character                   |      X       |          X          |
| substitute one character for another |      X       |          X          |
| swap two adjacent characters         |    &nbsp;    |          X          |

The most interesting feature of this library is a variant optimized for finding the closest match to a particular string among a list of strings: `min_edit_dist`. Compare its performance to PostgreSQL's implementation.

| <img src="doc/assets/bench_synthetic_cutoff8_edits2.png" alt="Cutoff 8, actual edits 2" style="zoom:33%;" /> | <img src="doc/assets/bench_taxanames_cutoff_edits_plus10.png" alt="Scientific names, cutoff = actual edits + 10" style="zoom:33%;" /> |
| ------------------------------------------------------------ | ------------------------------------------------------------ |
| `min_edit_dist` performs much faster searching for closest match. | `min_edit_dist`'s benefit increases when cutoff grows larger than  number of edits. |



## Getting the Library

**Download a prebuilt binary.** Each release on the [Releases page](https://github.com/rljacobson/Levenshtein/releases) has a file for:

| Platform | File |
| :------- | :--- |
| Linux, x86-64 | `libdamlev-VERSION-linux-x64.tar.gz` |
| Linux, ARM64 | `libdamlev-VERSION-linux-arm64.tar.gz` |
| macOS, Apple Silicon and Intel | `libdamlev-VERSION-macos-universal.tar.gz` |
| Windows, x86-64 | `libdamlev-VERSION-windows-x64.zip` |

What the prebuilt files work with:

- **MySQL 8.0 or newer.** One file serves every version, because MySQL's interface for loadable functions is the same in all of them. On every change the Linux library is loaded into the official MySQL 8.0, 8.4, 9.7 and 26.10 Docker images, on x86-64 and ARM64, and every function is called. Before a release is published, the Linux files are also loaded into MySQL 8.0, the Windows file into 8.4 and the macOS file into the current Homebrew version.
- **Linux:** glibc 2.28 or newer. That is RHEL 8, Oracle Linux 8, Debian 10, Ubuntu 20.04, anything newer, and the official MySQL Docker images.
- **macOS:** 11 or newer.
- **Windows:** 64-bit. The Visual C++ runtime does not need to be installed.
- **MariaDB 10.11 or newer, on Linux.** The same Linux files load into MariaDB. On every change they are loaded into the official MariaDB 10.11, 11.4 and 11.8 Docker images, on x86-64 and ARM64, and every function is called. MariaDB on Windows and macOS is not checked.

Every file is built by the [Release workflow](.github/workflows/release.yml), which also loads the library into MySQL and calls the functions before the release is published.

**Or build it yourself.** If your system is not in the list above, or you simply prefer a library built on the machine that runs it, see [Building from source](doc/Building.md#building-from-source). It takes a few minutes and the result matches your MySQL and your system exactly. There are also instructions for [Docker](doc/Building.md#building-from-docker) and for [Windows](doc/Building.md#building-on-windows).

Either way, copy the library to your MySQL plugin directory and [register the functions](doc/Building.md#register-the-plugin-with-mysql).

## Catalog of Functions

This UDF provides several different functions for different use cases.

| Function                                        | Description                                                  |
| :---------------------------------------------- | :----------------------------------------------------------- |
| `edit_dist(string1, string2)`                   | Computes the edit distance between two strings.<br> (Levenshtein edit distance, no transpositions) |
| `edit_dist_t(string1, string2)`                 | Computes the edit distance between two strings, allowing transpositions.<br/> (Damerau-Levenshtein edit distance) |
| `bounded_edit_dist(string1, string2, cutoff)`   | Computes the edit distance between two strings if the distance is at most `cutoff`; otherwise returns `cutoff + 1`.<br/> (Levenshtein edit distance, no transpositions) |
| `bounded_edit_dist_t(string1, string2, cutoff)` | Computes the edit distance between two strings if the distance is at most `cutoff`; otherwise returns `cutoff + 1`.<br/> (Damerau-Levenshtein edit distance) |
| `min_edit_dist(string1, string2, cutoff)`       | Remembers the smallest edit distance seen so far during the query and uses it as a cutoff during the computation. |
| `min_edit_dist_t(string1, string2, cutoff)`     | Same as `min_edit_dist` but allows transpositions.           |
| `similarity_t(string1, string2, cutoff)`        | Computes a _normalized_ Damerau-Levenshtein percent **_similarity_** between two strings. |
| `min_similarity_t(string1, string2, cutoff)`    | Same as `similarity_t`, but remembers the largest similarity seen so far during the query and uses it as a cutoff during the computation. |

- The suffix `_t` stands for *transpositions* and indicates the function counts swapping two adjacent characters as an edit (Damerau-Levenshtein edit distance).
- The prefix `bounded_` allows the algorithm to stop computing if it can prove the cutoff will be exceeded. This provides a *significant* performance improvement over the unbounded version, especially if you can give it a very small `cutoff`.
- The `min_`  functions remember the smallest edit distance seen so far in the search and use it as the upper bound as in the `bounded_` functions. Use this for searching for the closest match to a single particular string, as it will give you much better performance for this use case.<br><br>Because of how this algorithm works, the "distance" computed is only guaranteed to be accurate if it is the *smallest* distance computed during the query. 

- The `min_` functions only come in the bounded variety. If you want unbounded, set the bound to a very high number.
- Similarity is a number from 0.0 to 1.0 interpreted as a percent similarity. Its advantage is that it is independent of string length. Similarity is computed by *normalizing* the edit distance by dividing it by the length of the longest string and subtracting that number from 100%: $100\% - \frac{\text{edit distance}}{\text{max}(\;\text{length}(\text{string1}),\; \text{length}(\text{string2})\;)}$
- There is no plain `similarity`, only `similarity_t`. If you want a similarity without transpositions, you can either compute it yourself using `edit_dist` and the formula for similarity, or you can request we add it.
- **If the column can contain `NULL`, add `where Column is not null` to your query.** Every function returns `NULL`
  for a `NULL` string, and `NULL` sorts before every number, so a query such as
  `order by edit_dist(Name, 'Smith') limit 1` returns a row with no `Name` instead of the closest one. The function is
  called once per row and can only return a value for it, so it cannot drop those rows; only the query can. See
  [NULL values](doc/Usage.md#null-values-always-add-where--is-not-null).

## Limitations

* This implementation compares strings byte by byte. In UTF-8, every character outside of ASCII (any character whose
  code is 128 or above) takes more than one byte, so changing it counts as more than one edit: `edit_dist('é', 'e')` is 2.
* This function is case sensitive. If you need case insensitivity, you need to either compose this
  function with `LOWER`/`TOLOWER`, or adapt the code.
* By default, `BUFFER_SIZE` is 4096 (`int`s, not bytes), which limits strings to 4095 bytes, or 2047 for the `_t`
  functions. You can configure this maximum by changing `BUFFER_SIZE` when you build the library. With the default
  policy, longer strings are truncated, so two long strings that differ only after that length return 0 (or a similarity
  of 1.0), as if they were identical. See [Configuration](doc/Building.md#configuration) for more details.

Any one of these limitations would be a good for a contributor to solve. Make a pull
request!

## Building, Installation, Detailed Documentation, Benchmarks, Testing, Contributing

|                                                              |                                                              |
| :----------------------------------------------------------- | :----------------------------------------------------------- |
| [Detailed Function Usage](doc/Usage.md)                      | Detailed documentation for each function with examples       |
| [Using an Index](doc/Indexing.md)                            | How to make searches faster with a length column and an index, with measurements |
| [Common Optimizations For Computing<br>Levenshtein Edit Distance](doc/OptimizatingEditDistance.md) | An article describing a variety of optimizations used in this and other libraries |
| [Building and Installing](doc/Building.md)                   | How to compile and install the library on your system        |
| [Testing and Benchmarking](doc/Testing.md)                   | How to use the testing and benchmarking tools                |
| [Some benchmark results](doc/Benchmarks.md)                  | A comparison between the different functions in this library and to a couple of other libraries |
| [Notes](doc/Notes.md)                                        | Developer notes - a dumping ground for To-Do's and bits of information that doesn't belong anywhere else |
| [License](License.txt)                                       | The MIT license                                              |

## Tested Platforms

The library is built and its tests are run on every pull request and on every change to `master`, on these systems:

| System | Versions | Compiler |
| :----- | :------- | :------- |
| Linux | Ubuntu 22.04 and 24.04, each on x86-64 and ARM64 | GCC 11 and 13 |
| Windows | Windows Server 2022 and 2025 | Visual Studio 2022 and 2026 |
| macOS | macOS 15 and 26, on Apple Silicon | Apple Clang |
| MySQL | MySQL 8.0, 8.4, 9.7 and 26.10 (official Docker images), each on x86-64 and ARM64 | GCC 8 (Oracle Linux 8, as for the release files) |
| MariaDB | MariaDB 10.11, 11.4 and 11.8 (official Docker images), each on x86-64 and ARM64 | GCC 8 (Oracle Linux 8, as for the release files) |

On MySQL and MariaDB the tests follow the documentation step by step: they install the library and register the functions with the SQL in [Building and Installing](doc/Building.md), run every example in [Usage](doc/Usage.md) and check its result, then update and uninstall the library as the documentation says.

The build-from-source instructions are tested the same way: the commands in [Building and Installing](doc/Building.md) are run exactly as written with `make` and with `ninja` on Ubuntu 24.04 and 22.04 and Oracle Linux 9 (MySQL), Debian 12 (MariaDB) and macOS (Homebrew MySQL), and with Visual Studio on Windows, and the installed library is then checked against that system's own server. Docker Compose and every CMake option are also built and checked.

The badges at the top of this page show the current result for each system.

## Invitation For Peer Review

I have tested this library extensively, but a single person is susceptible to making the same mistake over and over again. There is no substitute for quality peer review. I invite other people to test and critique this library and report back to me. 

## Authors and License

Copyright (C) 2019-2024 Robert Jacobson. Released under the MIT license.

The MIT License

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to
deal in the Software without restriction, including without limitation the
rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
sell copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
IN THE SOFTWARE.
