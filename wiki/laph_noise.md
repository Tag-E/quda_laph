**[Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)** · files: [`source/tier5_handlers/laph_noise.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/laph_noise.h), [`source/tier5_handlers/laph_noise.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/laph_noise.cc)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software; the random number
> generator is a C++ version of the Mersenne Twister by Richard J. Wagner, after Makoto Matsumoto, Takuji Nishimura
> and Shawn Cokus. This fork has only added comments to it ([details](#origin)).

The module makes the noise of stochastic LapH: random vectors in the LapH subspace (time, spin, eigenvector index)
whose components are elements of $`{Z_N}`$, the $`{N}`$-th roots of unity
([Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH#stochastic-laph)). It has two
classes: `UniformDeviate32`, the 32-bit Mersenne Twister, and `LaphZnNoise`, which turns its output into $`{Z_N}`$
numbers. **No code of this version uses the module**: no task computes stochastic sources. It is compiled and
documented here for the stochastic LapH method, together with the noise parameters of
[laph_noise_info](https://github.com/Tag-E/quda_laph/wiki/laph_noise_info).

## Overview

### The Mersenne Twister

`UniformDeviate32` is MT19937, the 32-bit Mersenne Twister of M. Matsumoto and T. Nishimura (ACM Transactions on
Modeling and Computer Simulation 8 (1998) 3), with period $`{2^{19937}-1}`$. The seed initialises its state with the
recurrence of the reference implementation (`init_genrand`), so `UniformDeviate32(s)` gives the same numbers as
`std::mt19937(s)` of the C++ standard library, and as `numpy.random.RandomState(s)` for a 32-bit seed: a test
program compared 3000 outputs for several seeds, including the standard's check value (the 10000th output for the
seed 5489 is 4123659995).

The seed 0 is special: `Reseed(0)`, and so the default constructor and `UniformDeviate32(0)`, seed from the clock
(`time(NULL)`, scrambled) and print `WARNING: Setting MT seed using system time`. Such a noise cannot be reproduced,
and may differ from rank to rank.

### Z_N noise

`LaphZnNoise(N, seed)` holds a generator seeded with `seed` and the table
$`{e^{2\pi i k/N}}`$, $`{k = 0, \dots, N-1}`$, for $`{N = 4, 8, 32}`$; $`{N = 1}`$ gives always 1 and prints
`Warning: ZN group set to N=1 for debugging ONLY`. Each call of `generate()` returns $`{e^{2\pi i k/N}}`$ with
$`{k}`$ taken from the next $`{\log_2 N}`$ bits of the current 32-bit word of the generator:

| $`{N}`$ | Bits per number | Numbers per word |
| --- | --- | --- |
| 4 | 2 | 16 (all 32 bits) |
| 8 | 3 | 10 (bits 0 to 29) |
| 32 | 5 | 6 (bits 0 to 29) |

The constructor discards the first 11 outputs of the generator and keeps the 12th as the first word. The first
call already shifts that word, so its lowest bits (2, 3 or 5 of them) are never used; later words are used from bit
0\. (This reproduces the stream of the author's earlier software, which the comments ask to keep: "Must generate
noise in **exactly** the same way every time".)

A noise vector of the LapH subspace, $`{\rho(t, s, v)}`$, is filled in the order time, then spin, then eigenvector
index, from the start of the stream: `generateLapHQuarkSourceForSink(T, Nspin, nEv)` gives all times,
`generateLapHQuarkSource(t, T, Nspin, nEv)` the times 0 to $`{t}`$ only (the elements for times up to $`{t}`$ are
the same in both, if the object is new).

## Classes and functions

The classes are in the namespace `LaphEnv`; the header also defines `cmplx` as `std::complex<double>`, outside it.

| Member | What it does |
| --- | --- |
| `UniformDeviate32()` | Seeded from the clock (as `Reseed(0)`). |
| `UniformDeviate32(uint32_t seed)` | Seeded with `seed` (0: the clock). |
| `void Reseed(uint32_t seed)` | Initialises the state again; 0 seeds from the clock. |
| `uint32_t generate()` | The next 32-bit number. |
| `LaphZnNoise(int N, const uint32_t& seed)` | $`{N}`$ = 1, 4, 8 or 32; another value stops the run (`Unsupported Zn group in LaphZnNoise: only Z4, Z8, Z32`; a negative one with an exception of the standard library). Seed 0: the clock. Copying is disabled. |
| `cmplx generate()` | The next $`{Z_N}`$ number. |
| `Array<cmplx> generateLapHQuarkSourceForSink(int T, int Nspin, int nEv)` | $`{\rho(t, s, v)}`$ for all $`{t < T}`$, an `Array` of shape $`{T \times N_\mathrm{spin} \times N_\mathrm{ev}}`$. |
| `Array<cmplx> generateLapHQuarkSource(int t, int T, int Nspin, int nEv)` | $`{\rho}`$ for the times 0 to $`{t}`$ only, shape $`{(t+1) \times N_\mathrm{spin} \times N_\mathrm{ev}}`$; `T` is not used. |
| `int getZnGroup()` | $`{N}`$. |

## Usage

None in the current code. A noise would be made from the two values of
[laph_noise_info](https://github.com/Tag-E/quda_laph/wiki/laph_noise_info), for the gauge configuration `G`:

```cpp
LaphZnNoise noise(rho.getZNGroup(), rho.getSeed(G));
Array<cmplx> source = noise.generateLapHQuarkSourceForSink(T, 4, nEv);
```

## Notes

- **One stream per object.** Both generator functions continue the stream of the object: called twice, they give
  two different noises. To get the same noise again, build a new object with the same seed.
- **Seed 0.** It seeds from the clock, on each rank separately, although the comments of the generator functions
  say that the noise is the same on all ranks (that holds for any other seed). Upstream's comment of the constructor,
  "seed < 0 to seed by time", cannot apply to an unsigned seed: it is the value 0.
- **Licence.** The header keeps the credit of the original authors of the generator but no licence text; whether
  the licence of the original code asks for its notice to be kept is for the maintainers to check.
- **Upstream comments.** The banner names the method `Generate()`; it is `generate()`.

## Origin

- **Authors.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph): its upstream commits are his,
  from July 2024 to January 2025.
- **Earlier code.** The module is in the first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), in `testing/`, and comes from the
  author's earlier LapH software built on Chroma and QDP++, "chroma_laph", like
  [laph_noise_info](https://github.com/Tag-E/quda_laph/wiki/laph_noise_info#origin) (whose banner explains why a
  Mersenne Twister replaced the generator of Chroma/QDP++).
- **Code of other projects.** `UniformDeviate32` is a version of the C++ Mersenne Twister of Richard J. Wagner
  (version 0.8, 24 March 2002), "based on code by Makoto Matsumoto, Takuji Nishimura, and Shawn Cokus", as the
  header says; it cites M. Matsumoto and T. Nishimura, ACM Trans. Model. Comput. Simul. 8 (1998) 3.
- **Changes in this fork: comments only.** The fork added Doxygen docstrings and one-line comments, in commit
  [34513aa](https://github.com/Tag-E/quda_laph/commit/34513aa), and corrected them later; the move of the sources
  into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the
  `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b):
  [`laph_noise.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/laph_noise.h),
  [`laph_noise.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/laph_noise.cc). A test
  program built on the sources of tiers 1 to 5 in a serial build compared the generator with `std::mt19937`, checked
  the clock seeding, the $`{Z_N}`$ values and the use of the bits for $`{N = 4, 8, 32}`$ against a model of the
  stream, and the order of the noise vectors.
