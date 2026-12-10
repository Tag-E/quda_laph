**[Tier 2: Data containers and lattice geometry](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry)** · files: [`source/tier2_containers/dir_path.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/dir_path.h)

> **Origin:** upstream code by Colin Morningstar. This fork has only added comments to it ([details](#origin)).

The class `DirPath` is a path on the lattice, a sequence of hops along the spatial axes, packed into one integer. The
header also defines `SetIndexer`, which gives the elements of a `std::set` positions, like a vector.

**No file of quda_laph includes this header**, so the build does not compile it. Upstream used `DirPath` for
covariantly displaced LapH eigenvectors (displacements of quark fields along gauge paths, as used for hadron
operators), code that is commented out in this version, in
[quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler).

## Overview

A hop is a direction $`{d \in \{\pm 1, \pm 2, \pm 3\}}`$, for $`{\pm x}`$, $`{\pm y}`$, $`{\pm z}`$; 0 is ignored
and anything else is an error. A path stores each hop in three bits, as the code $`{d + 4}`$ (1 to 3 for the
negative directions, 5 to 7 for the positive ones), the last hop in the lowest bits. A hop opposite to the last one
removes it instead of being added, so that a path never steps straight back: (1, 2, −2, −1) is the empty path. A
path holds at most ten hops.

The packing gives paths a cheap order and equality, so that they can be keys of a `std::map` or elements of a
`std::set`. Shorter paths come first; paths of the same length are ordered hop by hop from the first, with
$`{-3 < -2 < -1 < 1 < 2 < 3}`$.

## Classes and functions

`DirPath` and `SetIndexer` are in the namespace `LaphEnv`.

### DirPath

| Member | What it does |
| --- | --- |
| `DirPath()` | The empty path. |
| `DirPath(int d1)`, `DirPath(int d1, int d2)`, ..., up to eight hops; `DirPath(const std::vector<int>& dirs)` | A path of these hops, added in order (with the cancellations above). |
| `DirPath(const XMLHandler& xml_in)` | Reads `<DirPath><Directions>1 2 -1</Directions></DirPath>`, with `<DirPath>` anywhere below the root of `xml_in`. A missing or invalid `<Directions>` calls `errorLaph("could not read DirPath")`; a missing `<DirPath>` throws. |
| `operator=(const DirPath&)`, `operator=(int d)` | A copy; the path of the single hop `d`. |
| `DirPath& addDir(int d)` | Adds a hop. A direction outside −3 to 3 calls `errorLaph("bad direction in dirPath")`, an eleventh hop `errorLaph("cannot add more directions in dirPath")`. |
| `int Length() const` | The number of hops. |
| `operator<`, `operator==`, `operator!=` | Compare the packed integers. |
| `begin()`, `end()` | A `const_iterator` over the hops, from the first to the last; `*it` is the direction. |
| `rbegin()`, `rend()` | A `const_reverse_iterator`, from the last hop to the first. |
| `std::string output() const` | The hops as text, `[ 1 2 -1]`. |
| `void output(XMLHandler& xmlout) const` | Makes `xmlout` the document `<DirPath><Directions>1 2 -1</Directions></DirPath>`. |

### SetIndexer

| Member | What it does |
| --- | --- |
| `SetIndexer(const std::set<T>& data)` | Records an iterator to each element of `data`. |
| `const T& operator[](int k) const` | The element at position `k`, in the order of the set. |
| `int size() const` | The number of elements. |

The set must not change while a `SetIndexer` refers to it. A `SetIndexer` cannot be copied or created empty.

## Usage

A path, its hops in both orders, and its text:

```cpp
DirPath p(1, 2, -1);                 // +x, +y, -x
p.Length();                          // 3
for (DirPath::const_iterator it=p.begin(); it!=p.end(); ++it) { int d=*it; ... }   // 1, 2, -1
DirPath(1, 2, -2, -1)==DirPath();    // true: the hops cancel
p.output();                          // "[ 1 2 -1]"
```

The commented-out declarations of
[`source/tier5_handlers/quark_smearing_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.h)
show the intended use: `displaceLaphEigenvectors(const std::set<DirPath>& displacements, ...)` and a key that packs
a level number with a `DirPath`.

## Notes

- **Not compiled.** Since no file includes the header, a change that breaks it goes unnoticed by the build. It
  compiles as it is (checked with the test program below).
- **The postfix `++` of the iterators returns the iterator already advanced**, as the prefix `++` does:
  `*(it++)` gives the second hop, not the first. The loops of the class use `it++` only as a statement, where this
  makes no difference. A default-constructed iterator is not initialised.
- **Only adjacent hops cancel.** (1, 2, −1) keeps its three hops: the path is not reduced to a shortest form.
- **The limit of ten hops.** The comment of the header gives 32 bits as the reason. The stored type, `unsigned long`,
  has 64 bits on Linux; the limit comes from the constant `full` of `add_dir`, and ten hops take 30 bits.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his (November 2024 and January 2025), and so are the comment and the usage example of `SetIndexer`.
- **Changes in this fork: comments only.** The fork added Doxygen docstrings and one-line comments, in commit
  [c0f8767](https://github.com/Tag-E/quda_laph/commit/c0f8767), and corrected some of them later; the move of the
  sources into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the
  `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, the file is identical to that of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`dir_path.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/dir_path.h). The packing,
  the cancellations, the limit of ten hops, the order, the iterators, the XML input and output and `SetIndexer` were
  checked with a test program built on it.
