**[Tier 4: Physics metadata](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata)** · files: [`source/tier4_info/laph_noise_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/laph_noise_info.h), [`source/tier4_info/laph_noise_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/laph_noise_info.cc)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software. This fork has only
> added comments to it ([details](#origin)).

The class `LaphNoiseInfo` identifies a noise of stochastic LapH: a random vector $`{\rho}`$ in the LapH subspace
(time, spin and eigenvector index) whose components are elements of $`{Z_N}`$, the $`{N}`$-th roots of unity. It
holds $`{N}`$ and a user seed, and makes from them and the number of the configuration the seed of the random number
generator. **No code of this version uses the class**: no task computes stochastic sources, and the noise generator
of tier 5, [laph_noise](https://github.com/Tag-E/quda_laph/wiki/laph_noise), takes $`{N}`$ and a seed directly. The
class is compiled, and documented here, for the stochastic LapH method
([Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH)).

## Overview

### Input

```xml
<LaphNoiseInfo>
   <ZNGroup>4</ZNGroup>
   <Seed>315</Seed>
</LaphNoiseInfo>
```

| Tag | Meaning | If absent | Accepted values |
| --- | --- | --- | --- |
| `<ZNGroup>` | $`{N}`$ of $`{Z_N}`$ | an error | 4, 8, 32; 1 for debugging, with the message `Warning: znGroup = 1 so debugging ONLY` |
| `<Seed>` | the seed chosen by the user | an error | 0 to 65535 |

`<LaphNoiseInfo>` must be the element given to the constructor or one of its children. An invalid value prints
`improper initialization of LaphNoiseInfo` and the reason (`ZNGroup must have integer value 4, 8, or 32`,
`seed must have value 0 to 65535`) on the primary rank, then throws a `std::invalid_argument` whose message is the XML
of the block after `*****ERROR**** LaphNoiseInfo constructor failed on XML content:`.

The "identity" of a noise is meant for a whole ensemble, as the banner of the header says: the same
`<LaphNoiseInfo>` on every configuration gives a different noise on each, since the seed of the generator also
depends on the number of the configuration.

### The seed of the generator

The class stores both numbers in one 32-bit word, the seed above six bits that hold $`{N}`$:
`store` $`{= 64\,s + N}`$. `getSeed(G)` makes the seed of the 32-bit Mersenne Twister from the user seed $`{s}`$ and
the configuration number $`{k}`$ = `<ConfigNumber>` of the
[gauge configuration](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info) `G`, both at most 65535,
by interleaving their bytes:

| Bits of the seed | 31–24 | 23–16 | 15–8 | 7–0 |
| --- | --- | --- | --- | --- |
| Content | low byte of $`{s}`$ | high byte of $`{k}`$ | high byte of $`{s}`$ | low byte of $`{k}`$ |

For example, $`{s = 315}`$ (hexadecimal `013B`) and $`{k = 244}`$ (`00F4`) give the seed `3B0001F4`. The group
$`{N}`$ and the Markov-chain number do not enter.

## Classes and functions

`LaphNoiseInfo` is in the namespace `LaphEnv`.

| Member | What it does |
| --- | --- |
| `LaphNoiseInfo()` | $`{N = 4}`$, seed 0. |
| `LaphNoiseInfo(const XMLHandler& xml)` | Reads `<LaphNoiseInfo>` ([Input](#input)). |
| `LaphNoiseInfo(int znGroup, int seed)` | From values; invalid values print the reason and throw `std::runtime_error("Invalid LaphNoiseInfo construction")`. |
| copy constructor, `operator=` | Copy the stored word. |
| `getZNGroup()`, `getSeed()` | $`{N}`$ and the user seed. |
| `uint32_t getSeed(const GaugeConfigurationInfo& G)` | The seed of the generator ([above](#the-seed-of-the-generator)). A configuration number outside 0 to 65535 prints `Error in LaphNoiseInfo::getSeed; unsupported HMC trajectory number...limited range 0..65535` on `std::cerr` and throws `std::invalid_argument("error")`. |
| `operator==`, `operator!=`, `checkEqual(rhs)` | Compare the stored word; `checkEqual` throws `std::invalid_argument("LaphNoiseInfo does not checkEqual")`, without printing. |
| `operator<` | Orders by the stored word, so by seed and then by $`{N}`$: the class can be a key of a `std::map`. |
| `output(int indent=0)`, `output(XMLHandler&)`, `str()` | The XML of the two values; `str()` on one line. |
| `getHeader()`, `getHeader(XMLHandler&)` | The same as `str()` and `output(XMLHandler&)`. |

## Usage

None in the current code. The constructor of the noise generator of tier 5, in
[`source/tier5_handlers/laph_noise.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/laph_noise.cc),
takes the two values that the class would supply:

```cpp
LaphZnNoise::LaphZnNoise(int zn, const uint32_t& seed) : rng(seed), values(zn)
```

A task that used both would pass `rho.getZNGroup()` and `rho.getSeed(G)` to it.

The class befriends handlers that are not part of quda_laph (`MesonHandler`, `BaryonHandler`, `CurrentHandler`,
the tetraquark handlers, ...): their names point to the contractions of hadron correlators in the author's earlier
software.

## Notes

- **Seed 0 on configuration 0 means "seed from the clock".** `getSeed(G)` returns 0 for $`{s = 0}`$ and
  $`{k = 0}`$, and the Mersenne Twister of [laph_noise](https://github.com/Tag-E/quda_laph/wiki/laph_noise) reseeds
  itself from the system time when given 0 (it prints `WARNING: Setting MT seed using system time`): that noise could
  not be reproduced. Avoid the seed 0.
- **The Markov chain is ignored.** Configurations with the same number in two chains (replicas) get the same seed,
  hence the same noise.
- **The range of the configuration numbers** is 0 to 65535: larger numbers, which occur in long Monte Carlo
  histories, stop `getSeed`.
- **Why a Mersenne Twister.** The banner of the header records that the linear congruential generator of
  Chroma/QDP++ "is not adequate for generating the noise and leads to seriously incorrect results in some instances".
- **Upstream comments.** The banner calls the configuration number the HMC trajectory number; it is
  `<ConfigNumber>`, whatever it counts. Its example, `Seed s = rho.getSeed(G);`, names a type `Seed` that does not
  exist: the function returns a `uint32_t`.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his, from July 2024 to January 2025, and so is the boxed banner of the header.
- **Earlier code.** The class comes from the author's earlier LapH software, built on
  [Chroma](https://github.com/JeffersonLab/chroma) and [QDP++](https://github.com/usqcd-software/qdpxx): it is in the
  first commit of upstream, [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), its banner
  compares the generator with that of Chroma/QDP++, and it befriends the hadron handlers of that software. No code of
  other projects was found in the module (the Mersenne Twister itself is in
  [laph_noise](https://github.com/Tag-E/quda_laph/wiki/laph_noise)).
- **Changes in this fork: comments only.** The fork added Doxygen docstrings and one-line comments, in commit
  [015d051](https://github.com/Tag-E/quda_laph/commit/015d051), and corrected them later ($`{N = 1}`$ is accepted;
  the Markov chain is not used; the class has no user); the move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`laph_noise_info.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/laph_noise_info.h),
  [`laph_noise_info.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/laph_noise_info.cc).
  A test program built on these files in a serial build checked the input, the errors and their messages, the
  encoding, the comparisons and the order, and `getSeed(G)` against an independent formula of the byte layout on a
  grid of seeds and configuration numbers.
