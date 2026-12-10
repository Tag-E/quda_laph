**[Tier 2: Data containers and lattice geometry](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry)** · files: [`source/tier2_containers/multi_compare.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/multi_compare.h)

> **Origin:** upstream code by Colin Morningstar. This fork has only added comments to it ([details](#origin)).

Function templates that compare objects made of several parts, part by part. The classes used as keys, such as the
file keys of the perambulator handlers, define their comparison operators with them.

## Overview

A `std::map` or a `std::set` keeps its elements sorted, so the type of its keys needs a "less than" operator. For a
key made of several values, say a source time and a spin, the usual choice is the *lexicographic* order: compare the
first values; if they are equal, compare the second ones; and so on. `multiLessThan` writes this order out. Its
arguments are the parts of the two objects $`{u}`$ and $`{v}`$, interleaved:

```cpp
multiLessThan(u1, v1, u2, v2, u3, v3)   // u < v: the first pair that differs decides
```

The result is that of `std::tie(u1, u2, u3) < std::tie(v1, v2, v3)` of the standard library. `multiEqual` and
`multiNotEqual` test all the pairs for equality. The two parts of a pair have the same type, and different pairs
may have different types.

The overloads for two `std::vector` or two `std::set` order by **size first**: a shorter container is less, and
containers of the same size are compared element by element. This differs from the operators of the standard
library, for which `{1, 1}` comes before `{5}`.

## Classes and functions

All in the namespace `LaphEnv`.

| Function | Returns |
| --- | --- |
| `bool multiLessThan(u1, v1, u2, v2, ...)` | whether $`{u < v}`$ in the lexicographic order; 2 to 9 pairs. Needs `<` and `==` for each type. |
| `bool multiEqual(u1, v1, u2, v2, ...)` | whether every pair is equal; 2 to 9 pairs |
| `bool multiNotEqual(u1, v1, u2, v2, ...)` | whether some pair differs; 2 to 9 pairs |
| `bool multiLessThan(const std::vector<T>& u, const std::vector<T>& v)`, and for `std::set<T>` | size first, then element by element |
| `bool multiEqual(...)`, `bool multiNotEqual(...)` for two vectors or two sets | the same size and the same elements, or not |
| `bool allEqual(u1, u2, u3, ...)` | whether all the arguments are equal; 3 to 6 arguments of one type |
| `bool allNotEqual(u1, u2, u3, ...)` | whether the arguments are pairwise different; 3 to 6 arguments |

## Usage

The key of a perambulator file,
[`source/tier5_handlers/perambulator_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.cc),
is a source time and a source spin:

```cpp
bool PerambulatorHandler::FileKey::operator<(const FileKey& rhs) const
{
 return multiLessThan(src_time,rhs.src_time,src_spin,rhs.src_spin);
}
```

so the keys are sorted by source time first, then by spin. The file key of the generalized perambulators adds the
sink time, between the two: `multiLessThan(src_time,rhs.src_time,snk_time,rhs.snk_time,src_spin,rhs.src_spin)`.
[dilution_scheme_info](https://github.com/Tag-E/quda_laph/wiki/dilution_scheme_info) compares dilution schemes by
their spin, eigenvector and time dilution types, and [momenta](https://github.com/Tag-E/quda_laph/wiki/momenta)
compares momenta by their x, y and z components.

## Notes

- **Interleave the arguments.** `multiLessThan(u1, u2, v1, v2)`, with the parts of each object together, still
  compiles when the types allow it, and gives a wrong order without a message.
- **Vectors and sets: size first.** See [above](#overview).
- **Unused in the current code:** the versions with more than three pairs, the overloads for vectors and sets,
  `allEqual` and `allNotEqual`.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his (November 2024 and January 2025), and so is the comment at the top of the header.
- **Changes in this fork: comments only.** The fork added the Doxygen docstrings, in commit
  [4e69721](https://github.com/Tag-E/quda_laph/commit/4e69721); the move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed its path.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`), the file is identical to that of
  upstream's `develop` branch at commit [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b),
  on which this fork is based:
  [`multi_compare.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/multi_compare.h). A test
  program compared the results with those of `std::tie` on random data, and checked the order of vectors and sets
  and `allEqual` and `allNotEqual`.
