**[Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)** · files: [`source/tier5_handlers/dilution_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/dilution_handler.h), [`source/tier5_handlers/dilution_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/dilution_handler.cc)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software "chroma_laph". This
> fork has only added comments to it ([details](#origin)).

The class `DilutionHandler` turns a dilution scheme of stochastic LapH,
[dilution_scheme_info](https://github.com/Tag-E/quda_laph/wiki/dilution_scheme_info), into the lists of indices
that each dilution projector keeps: which times, which spins and which LapH eigenvectors a diluted noise source
contains ([Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH#stochastic-laph)).
**No code of this version uses it**: no task computes stochastic sources.

## Overview

A noise $`{\rho(t, s, v)}`$ lives on time $`{t}`$, spin $`{s}`$ and LapH eigenvector index $`{v}`$. A dilution
projector is a product of three diagonal projectors, one per index; each keeps a set of the values of its index.
The handler stores, for the time, the spin and the eigenvector index, the list of the values kept by each projector,
and for each value the projector that keeps it:

| Kind (as in `DilutionSchemeInfo`) | Projectors | Projector $`{a}`$ keeps (indices $`{0, \dots, N-1}`$) |
| --- | --- | --- |
| none (0) | 1 | all |
| full (1) | $`{N}`$ | $`{a}`$ |
| block-$`{K}`$ ($`{K}`$) | $`{K}`$ | a run of consecutive indices: blocks of $`{\lfloor N/K \rfloor}`$, the first $`{N \bmod K}`$ blocks one longer |
| interlace-$`{K}`$ ($`{-K}`$) | $`{K}`$ | the indices with $`{i \bmod K = a}`$ |

$`{N}`$ is the number of LapH eigenvectors (`<NumberLaphEigvecs>`), the number of spins (4, or 2 with the upper
components only), or the time extent of the lattice, taken from
[layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info). Spins are numbered 0 to 3 here, as the banner
says ("Elsewhere in the chroma_laph code, spin is unit-based").

Spin and eigenvector projectors are combined into one index, `spineigvec_index` $`{= v\,N_s + s}`$, with $`{N_s}`$
the number of spin projectors: the spin projector runs fastest. Time projectors have an index of their own.

Example, with $`{N = 10}`$ eigenvectors: block-4 gives $`{\{0,1,2\}, \{3,4,5\}, \{6,7\}, \{8,9\}}`$, interlace-4
gives $`{\{0,4,8\}, \{1,5,9\}, \{2,6\}, \{3,7\}}`$.

## Classes and functions

`DilutionHandler` is in the namespace `LaphEnv`. The getters stop the run if the handler has no scheme
(`check_info_set`).

| Member | What it does |
| --- | --- |
| `DilutionHandler()` | Empty. |
| `DilutionHandler(const DilutionSchemeInfo&, const QuarkSmearingInfo&, bool UpperSpinComponentsOnly=false)`, `setInfo(...)` | Builds the lists. More block or interlace projectors than $`{N/2}`$ (integer division) throws `std::invalid_argument("number of blocked dilution projectors too large")` (or `interlaced`). |
| `clear()` | Reset. The class cannot be copied (the copy constructor and assignment are private and not defined). |
| `getDilutionSchemeInfo()`, `isInfoSet()` | The scheme; true once set. |
| `getNumberOfSpinEigvecProjectors()`, `getNumberOfSpinProjectors()`, `getNumberOfEigvecProjectors()`, `getNumberOfTimeProjectors()` | The numbers of projectors. |
| `getSpinProjectorIndex(i)`, `getEigvecProjectorIndex(i)` | The spin and eigenvector projector of the combined index `i`. |
| `getTimeProjectorIndex(t)` | The projector that keeps time `t`; an invalid time throws `std::invalid_argument("bad time value")`. |
| `getOnSpinIndices(i)`, `getOnEigvecIndices(i)` | The spins and eigenvectors kept by the combined index `i`. |
| `getSourceOnEigvecIndices(a)` | The eigenvectors kept by eigenvector projector `a`. |
| `getOnTimes(a)` | The times kept by time projector `a`. |
| `isOnSpin(i, s)`, `isOnEigvec(i, v)`, `isOnTime(a, t)` | Whether the projector keeps that value. |
| `isValidTimeProjectorIndex(a)`, `isValidSpinEigvecProjectorIndex(i)` | Range checks. |
| `isFullTimeDilution()` | True for full time dilution. |

## Usage

None in the current code. A stochastic LapH task would build the handler from the scheme and the quark smearing,
and loop over the projectors, for example:

```cpp
DilutionHandler dil(dilscheme, qsmear);
for (int i = 0; i < dil.getNumberOfSpinEigvecProjectors(); ++i)
   for (int v : dil.getOnEigvecIndices(i)) ...
```

## Notes

- **The blocks of the code are not those of the banner.** The banner (the same as that of
  [dilution_scheme_info](https://github.com/Tag-E/quda_laph/wiki/dilution_scheme_info#notes)) assigns index $`{i}`$
  to block $`{\lfloor K i/N \rfloor}`$; `setProjectorMasks` makes blocks of $`{\lfloor N/K \rfloor}`$ with the first
  $`{N \bmod K}`$ one longer. They agree when $`{K}`$ divides $`{N}`$. For $`{N = 10}`$, $`{K = 4}`$, the banner
  gives $`{\{0,1,2\},\{3,4\},\{5,6,7\},\{8,9\}}`$ and the code $`{\{0,1,2\},\{3,4,5\},\{6,7\},\{8,9\}}`$. Since
  `DilutionSchemeInfo::canUndilute` follows the banner, it can answer yes for blocks of the code that do not nest
  (block-4 into block-2 for $`{N = 10}`$): use block numbers that divide $`{N}`$.
- **The time extent comes from the lattice layout**, not from the gauge configuration; the restriction of the times
  to a range (`minTime`, `maxTime`) of the earlier software is commented out.
- **Errors of two kinds.** Too many projectors and invalid indices or times throw `std::invalid_argument`
  (`bad spineigvec_index`, `bad time projector index`, ...), which the main program would report as
  `Error on Task N: ...`; a handler without a scheme calls `errorLaph`, which stops the run.
- `isFullTimeDilution()` does not check that the handler has a scheme.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph) (upstream commits of July and
  November 2024).
- **Earlier code.** The module is in the first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), in `testing/`, and its banner names
  the software it comes from, "the chroma_laph code": the author's earlier LapH software built on
  [Chroma](https://github.com/JeffersonLab/chroma) and [QDP++](https://github.com/usqcd-software/qdpxx). No code of
  other projects was found in the module.
- **Changes in this fork: comments only.** The fork added Doxygen docstrings and one-line comments, in commit
  [42317f6](https://github.com/Tag-E/quda_laph/commit/42317f6); the move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed and the include paths written the same way, both files are
  identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b). A test program built on the sources
  of tiers 1 to 5 in a serial build checked the blocks and the interlacing for $`{N = 10}`$, the combined index, the
  wrong answer of `canUndilute` for block-4 into block-2, the error for too many projectors, and the time projectors.
