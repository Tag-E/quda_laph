**[Tier 4: Physics metadata](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata)** · files: [`source/tier4_info/dilution_scheme_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/dilution_scheme_info.h), [`source/tier4_info/dilution_scheme_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/dilution_scheme_info.cc)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software. This fork has only
> added comments to it ([details](#origin)).

The class `DilutionSchemeInfo` describes a dilution scheme of stochastic LapH: how the noise vector $`{\rho}`$, which
has a time, a spin and an eigenvector index, is split into pieces that are inverted one by one. It is read from
`<LaphDilutionScheme>`. **No task of this version uses it**: its only user is
[dilution_handler](https://github.com/Tag-E/quda_laph/wiki/dilution_handler), which no task uses either; they are
there for the stochastic LapH method
([Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH)).

## Overview

### Dilution

A dilution projector $`{P^{(a)}}`$ acts on the index space of the noise, and the projectors of a scheme add up to the
identity. Each diluted source $`{P^{(a)}\rho}`$ needs an inversion of its own, and the more projectors, the smaller
the stochastic error. The projectors of LapH are products of a projector in time, one in spin and one in the
eigenvector index:

```math
P_{t's'l',\,tsl} = P^{\mathrm{time}}_{t't}\; P^{\mathrm{spin}}_{s's}\; P^{\mathrm{eigvec}}_{l'l} .
```

In each of the three spaces, with $`{N}`$ values of the index $`{i}`$, the banner of the header defines four kinds of
diagonal projectors, numbered by $`{a}`$:

| Kind | Projectors | $`{P^{(a)}_{ij}}`$ |
| --- | --- | --- |
| none | $`{a = 0}`$ | $`{\delta_{ij}}`$ |
| full | $`{a = 0, \dots, N-1}`$ | $`{\delta_{ij}\,\delta_{a i}}`$ |
| block-$`{K}`$ | $`{a = 0, \dots, K-1}`$ | $`{\delta_{ij}\,\delta_{a,\lfloor K i / N \rfloor}}`$ |
| interlace-$`{K}`$ | $`{a = 0, \dots, K-1}`$ | $`{\delta_{ij}\,\delta_{a,\, i \bmod K}}`$ |

A block-$`{K}`$ projector keeps a run of consecutive indices, an interlace-$`{K}`$ projector every $`{K}`$-th index.
The class stores each kind as one integer: 0 none, 1 full, $`{K \ge 2}`$ block-$`{K}`$, $`{-K \le -2}`$
interlace-$`{K}`$.

### Input

```xml
<LaphDilutionScheme>
   <TimeDilution>
      <DilutionType>full</DilutionType>
   </TimeDilution>
   <SpinDilution>
      <DilutionType>none</DilutionType>
   </SpinDilution>
   <EigvecDilution>
      <DilutionType>block</DilutionType>
      <NumberProjectors>4</NumberProjectors>
   </EigvecDilution>
</LaphDilutionScheme>
```

| Tag | Meaning | Accepted values |
| --- | --- | --- |
| `<TimeDilution>`, `<SpinDilution>`, `<EigvecDilution>` | the dilution in each space; all three required | children of `<LaphDilutionScheme>` |
| `<DilutionType>` | the kind | `none`, `full`, `block`, `interlace` (blanks at the ends removed) |
| `<NumberProjectors>` | $`{K}`$, for `block` and `interlace` only | an integer larger than 1 |

- In spin, only `none`, `full` and $`{K = 2}`$ are allowed: block-2 separates the upper and the lower components of
  the Dirac-Pauli basis, interlace-2 the components 0, 2 and 1, 3.
- In time and in the eigenvector index, the class sets no upper limit on $`{K}`$;
  [dilution_handler](https://github.com/Tag-E/quda_laph/wiki/dilution_handler) refuses more than $`{N/2}`$.
- An error in the three blocks (a missing tag, an unknown kind, `NumberProjectors` missing, given twice or smaller
  than 2) prints `invalid DilutionSchemeInfo read from XML` immediately followed by the reason on `std::cerr`, then
  throws `std::invalid_argument` with `could not initialize DilutionSchemeInfo from XML input` and the XML of the
  block. A spin dilution with more than 2 projectors prints `Invalid DilutionSchemeInfo assigment:` and
  `spin dilution type must have value -2, 0, 1, 2` on `std::cerr` and stops the program through `errorLaph("abort")`.

### Undiluting

The solutions of a fine scheme can be summed into those of a coarser one without new inversions, if each projector of
the coarse scheme is a sum of projectors of the fine one. `canUndilute(newscheme)` answers this question for the
three spaces at once, from the two kinds only:

| Current kind | Can become |
| --- | --- |
| full | anything |
| none | none only |
| block-$`{K}`$ | none, or block-$`{L}`$ with $`{L}`$ a divisor of $`{K}`$ |
| interlace-$`{K}`$ | none, or interlace-$`{L}`$ with $`{L}`$ a divisor of $`{K}`$ |

The rule follows from $`{\lfloor \lfloor x \rfloor / n \rfloor = \lfloor x/n \rfloor}`$ for an integer $`{n}`$ and
from $`{(i \bmod K) \bmod L = i \bmod L}`$ when $`{L}`$ divides $`{K}`$. A test program compared it, for $`{N}`$ up to
16 and every pair of kinds, with the projectors themselves: with the projectors of the banner it never answers yes
wrongly, it is exact when $`{K}`$ and $`{L}`$ divide $`{N}`$ and are smaller than $`{N}`$, and it may answer no in
other cases where the sum would be possible (block-3 into block-2 for $`{N = 4}`$, for example). See also the
[Notes](#notes) on the projectors of [dilution_handler](https://github.com/Tag-E/quda_laph/wiki/dilution_handler).

## Classes and functions

`DilutionSchemeInfo` is in the namespace `LaphEnv`.

| Member | What it does |
| --- | --- |
| `DilutionSchemeInfo(const XMLHandler& xml)` | Reads `<LaphDilutionScheme>`, the element given or one of its children ([Input](#input)). |
| `DilutionSchemeInfo()` | No dilution in any space. |
| copy constructor, `operator=` | Copy the three kinds. |
| `isFullTimeDilution()` | True for full dilution in time. |
| `operator==`, `operator!=` | Compare the three kinds. |
| `operator<` | Orders by spin, then eigenvector, then time kind (as integers): the class can be a key of a `std::map`. |
| `checkEqual(rhs)` | If different, prints `DilutionSchemeInfo checkEqual failed` and the two XML texts on `std::cerr`, then throws `std::invalid_argument("DilutionSchemeInfo does not checkEqual...abort")`. |
| `canUndilute(newscheme)` | True if the current scheme can be summed into `newscheme` ([above](#undiluting)). |
| `output(int indent=0)`, `output(XMLHandler&)` | The XML of the scheme, with `<NumberProjectors>` written before `<DilutionType>`; see the [Notes](#notes) for the spin. |

[DilutionHandler](https://github.com/Tag-E/quda_laph/wiki/dilution_handler) is a friend of the class and reads the
three kinds directly.

## Usage

None by a task. The dilution handler keeps a copy and builds the lists of indices of each projector from the three
kinds, in
[`source/tier5_handlers/dilution_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/dilution_handler.cc):

```cpp
 setProjectorMasks(spinProjs, dilPtr->spinDilutionType, Nspin, 
                   which_spin_proj, nSpinProjectors);
 setProjectorMasks(eigvecProjs, dilPtr->eigvecDilutionType, nEigvecs, 
                   which_eigvec_proj, nEigvecProjectors);
 setProjectorMasks(timeProjs, dilPtr->timeDilutionType, Textent, 
                   which_time_proj, nTimeProjectors);
```

## Notes

- **The handler's blocks are not the banner's.** For block-$`{K}`$, `setProjectorMasks` makes blocks of
  $`{\lfloor N/K \rfloor}`$ consecutive indices and lengthens the first $`{N \bmod K}`$ of them by one, while the
  banner assigns index $`{i}`$ to block $`{\lfloor K i/N \rfloor}`$. The two agree when $`{K}`$ divides $`{N}`$. For
  $`{N = 10}`$ and $`{K = 4}`$, the handler makes $`{\{0,1,2\},\{3,4,5\},\{6,7\},\{8,9\}}`$ and the banner
  $`{\{0,1,2\},\{3,4\},\{5,6,7\},\{8,9\}}`$. `canUndilute` follows the banner, so with the handler's blocks it can
  answer yes wrongly when $`{K}`$ does not divide $`{N}`$: the handler's block-4 above cannot be summed into its
  block-2, $`{\{0,\dots,4\},\{5,\dots,9\}}`$, but `canUndilute` says it can. No code calls `canUndilute` today;
  whoever uses it should choose block numbers that divide $`{N}`$ (checked with a test program).
- **The spin projectors are not written out.** `output()` writes `<NumberProjectors>` for time and eigenvectors only.
  A spin dilution of block-2 or interlace-2 is therefore written as `<DilutionType>block</DilutionType>` without its
  number, and this output cannot be read back (`invalid number of block projectors`).
- **Errors on every rank.** The messages go to `std::cerr` of every rank, and an invalid spin dilution stops the
  program through `errorLaph` rather than with an exception that the main program would report.
- **Upstream comments.** The banner of the header shows a call `dil.match(dil2)` for matching the sources of a source
  and a sink; no such function exists. A second `dil_out`, with an indentation argument, is declared in the header
  but defined nowhere. The comments next to the three members describe together the encoding of the kinds, which is
  the same for all three.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his, from July 2024 to November 2024, and so is the boxed banner of the header, which defines the projectors.
- **Earlier code.** The class comes from the author's earlier LapH software, where stochastic LapH was used for
  hadron correlators: it is in the first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), with the dilution handler, and no task
  of quda_laph uses it. No code of other projects was found in the module.
- **Changes in this fork: comments only.** The fork added Doxygen docstrings and one-line comments, in commit
  [a69e9ee](https://github.com/Tag-E/quda_laph/commit/a69e9ee); the move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the same
  way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`dilution_scheme_info.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/dilution_scheme_info.h),
  [`dilution_scheme_info.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/dilution_scheme_info.cc).
  A test program built on these files in a serial build checked the input, the errors and where they are printed, the
  output and its round trip, the order, and `canUndilute` against the projectors of the banner and those of
  `setProjectorMasks`, for every pair of kinds on small index spaces.
