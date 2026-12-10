**[Tier 1: Infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure)** · files: [`source/tier1_infrastructure/laph_stdio.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/laph_stdio.h), [`source/tier1_infrastructure/laph_stdio.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/laph_stdio.cc)

> **Origin:** upstream code by Colin Morningstar. This fork has only added comments to it ([details](#origin)).

The messages of quda_laph: two functions that build a string (`make_str` and `make_strf`), one that prints it once
(`printLaph`) and one that reports an error and stops the program (`errorLaph`). Most modules of tiers 2 to 6
print through them.

## Overview

In a parallel run every MPI rank executes the same program, so a plain `std::cout << ...` prints the same line once
per rank: 64 copies with 64 ranks. `printLaph` prints only on the primary rank (rank 0). Errors are different: an
error can happen on a single rank, so `errorLaph` prints on every rank that calls it, with the rank number in front,
and then stops all the ranks.

The message is built beforehand, with one of two functions:

| | `make_str(start, a1, ..., a12)` | `make_strf(format, a1, ..., a8)` |
| --- | --- | --- |
| How | appends the arguments to `start` with `<<`, through a `std::stringstream` | formats the arguments with `sprintf` and a printf format string |
| Arguments after the first | 0 to 12, of any type that can be written with `<<`: numbers, strings, `std::complex`, manipulators such as `std::setprecision(12)` | 1 to 8, of the types `int`, `unsigned int`, `long`, `unsigned long`, `short`, `unsigned short`, `char`, `bool`, `float`, `double`, `const char*` and `std::string` |
| Length of the result | any | at most 1023 characters |
| Checks | the compiler checks that each argument can be written with `<<` | nothing checks that the format matches the arguments |
| Good for | long messages, file names, XML, complex numbers | numbers with a fixed width or precision |

`make_strf` accepts a `std::string` for `%s` directly: it is the reason the function exists, since C's `sprintf`
only knows null-terminated `char` arrays (`.c_str()`).

## Classes and functions

Everything is in the namespace `LaphEnv`.

| Function | What it does |
| --- | --- |
| `std::string make_str(const std::string& start, const T1& a1, ...)` | Returns `start` followed by the arguments, each written with `<<`. One overload per number of arguments, 0 to 12. |
| `std::string make_strf(const std::string& format, const T1& a1, ...)` | Returns the arguments formatted by `sprintf` according to `format` (`%d`, `%u`, `%g`, `%e`, `%s`, widths and precisions as in C). One overload per number of arguments, 1 to 8. Throws `std::invalid_argument("Buffer overflow in make_strf")` if the result has 1024 characters or more (see [Notes](#notes)). |
| `void printLaph(const std::string& mesg)` | On the primary rank only, writes `mesg` and a newline to standard output and flushes it. |
| `void errorLaph(const std::string& mesg, bool abort=true)` | On every rank that calls it, writes `Error from rank R: mesg` (parallel build) or `Error: mesg` (serial build) to standard output. If `abort` is true, then calls `laph_abort()`, which stops the program. |
| `to_c_str(x)` | Helper of `make_strf`: returns numbers and C strings unchanged and a `std::string` as its `.c_str()`, which is what `sprintf` expects. |
| `std::string charstar_to_string(const char* buffer, int n)` | Helper of `make_strf`: copies the buffer into a `std::string`, and throws if it has `n` characters or more. |

How `errorLaph(mesg)` stops the program: `laph_abort()` (in [utils](https://github.com/Tag-E/quda_laph/wiki/utils))
first frees the gauge field, the smeared gauge field and the clover field held on the GPU
(`QudaInfo::clearDevice()`), then calls QUDA's `errorQuda("aborting")`. QUDA prints its own error report and ends
the program with exit status 1, on all ranks: with `MPI_Abort` in a parallel build, with `exit` in a serial one.

## Usage

From the main program, [`source/tier6_tasks/quda_laph.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/quda_laph.cc),
and from [`source/tier5_handlers/quark_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.cc):

```cpp
printLaph(make_strf("Task %d done using time = %g secs\n", task, swatch.getTimeInSeconds()));
printLaph(make_str("  #", liner2a, liner2b, liner2c, "#"));

if (!gHandler.querySmearedGaugeField()){
   errorLaph("Unable to get the smeared gauge field: cannot continue");}
```

The Info classes of tier 4 and the XML readers report bad input by throwing a C++ exception instead. The task loop of
the main program catches it and calls `errorLaph("Error on Task N: <message of the exception>")`. The page of the
tier describes [how errors travel](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure#errors-and-how-the-program-stops).

## Notes

- **`make_strf` does not check the format.** The format is an ordinary run-time string, so the compiler cannot
  compare it with the arguments. `make_strf("%d", n)` with `n` a `size_t` compiles, but its result is undefined:
  write `int(n)`, or `%lu`. An argument of type `long long` or `std::complex` does not compile at all (there is no
  `to_c_str` for it): use `make_str`, or pass the real and imaginary parts as two `double`.
- **`make_strf` is limited to 1023 characters, and the check comes too late.** `sprintf` writes into a buffer of
  1024 characters on the stack before the length is checked, so a longer result has already overwritten memory
  when the exception is thrown. Use `make_str` for anything that can be long, such as file names and XML.
- **Argument counts.** `make_strf` needs at least one argument after the format: `make_strf("text")` does not
  compile (write `make_str("text")` or just `"text"`). More than 12 arguments for `make_str`, or 8 for `make_strf`,
  do not compile either; join the pieces with `+` instead.
- **Everything goes to standard output, errors included.** `errorLaph` writes to standard output, not to standard
  error, and so does QUDA's error report (QUDA's default). In a batch job, the errors are in the output file.
- **One rank stops all.** `errorLaph` called on a single rank ends every rank, wherever it is: only the ranks that
  called `errorLaph` print the message.
- **Parallel build: QUDA first.** In a parallel build `printLaph` asks QUDA for the rank number, so it works only
  after QUDA's communication grid has been set up (`initCommsGridQuda`, at the start of the main program).
- **The verbosity level does not apply.** `printLaph` always prints; the
  [verbosity](https://github.com/Tag-E/quda_laph/wiki/verbosity_info) controls QUDA's own output.
- **The banner of the header disagrees with the code.** The boxed comment at the top of `laph_stdio.h` (upstream's)
  says that `make_str` takes at most 8 arguments and `make_strf` at most 12. The code is the other way round: 12 and 8.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his, from the first one (July 2024) to the last (January 2025).
- **Changes in this fork: comments only.** The fork added the Doxygen docstrings (`/** @brief ... */`) and some
  one-line comments, in commit [9b7f2d4](https://github.com/Tag-E/quda_laph/commit/9b7f2d4), and corrected a few
  of them later; the move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines. The boxed
  banner comments are upstream's.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`laph_stdio.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/laph_stdio.h),
  [`laph_stdio.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/laph_stdio.cc).
