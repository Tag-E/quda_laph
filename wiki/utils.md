**[Tier 1: Infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure)** · files: [`source/tier1_infrastructure/utils.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/utils.h), [`source/tier1_infrastructure/utils.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/utils.cc)

> **Origin:** upstream code by Colin Morningstar. This fork has only added comments to it ([details](#origin)).

A collection of helpers: tests on files, functions that ask or exchange something across the MPI ranks, the function
that stops the program, and the "QL" functions with which the multigrid parameters of the solver are read from XML.

## Overview

The helpers fall into five groups:

| Group | Functions | Used by |
| --- | --- | --- |
| [Files](#files) | `doesFileExist`, `fileExists`, `tidyNameOfFile` | the handlers and tasks that read or write files |
| [Ranks and MPI](#ranks-and-mpi) | `isPrimaryRank`, `broadcastString`, `globalAnd`, `globalMax`, `globalMin`, `isIntegerSameAllRanks`, `isBooleanSameAllRanks`, and in parallel builds `commSendRecv`, `comm_size`, `comm_rank`, `comm_broadcast`, `comm_barrier`, `commCoords` | messages, I/O, layout, field checks |
| [Stopping the program](#stopping-the-program) | `laph_abort` | [`errorLaph`](https://github.com/Tag-E/quda_laph/wiki/laph_stdio) |
| [QL parameter vectors](#ql-parameter-vectors) | `xmlsetQL...`, `xmloutputQL...`, `xmlputQL...` | [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info), for `GCR_MULTIGRID` |
| [Other](#other) | `getXML_nofail`, `unsign` | [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info) |

Several of these functions are *collective*: every MPI rank must call them, at the same point of the program. If one
rank skips the call, the others wait for it forever, and the job hangs until its time limit, without an error
message. The page of the tier lists
[all the collective calls of tier 1](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure#collective-calls).

## Classes and functions

Everything is in the namespace `LaphEnv`. In a serial build (`ARCH_SERIAL`) the functions on ranks return at once:
the only rank is the primary one, and every value is the same "on all ranks".

### Files

| Function | What it does |
| --- | --- |
| `bool doesFileExist(const std::string& name, bool global_mode=true)` | True if a file or folder of that name exists (POSIX `access(name, F_OK)`; whether it can be read is not tested). With `global_mode` true, rank 0 looks and sends the answer to all ranks: a collective call. With false, each rank looks for itself. |
| `bool fileExists(const std::string& name, bool global_mode=true)` | The same function under another name. |
| `std::string tidyNameOfFile(const std::string& name)` | Removes tabs, newlines and carriage returns, then the blanks at both ends ([`tidyString`](https://github.com/Tag-E/quda_laph/wiki/xml_handler#conversions-and-string-tidying)). A name that then starts with `NOM_` gives an empty string, which the code reads as "no file". |

The `NOM_` rule is kept for compatibility: in earlier versions of quda_laph a `NOM_...` name stood for an object kept
in memory between tasks rather than in a file (the "NamedObjMap", replaced by
[host_global](https://github.com/Tag-E/quda_laph/wiki/host_global), as the README of upstream recalls).

### Ranks and MPI

| Function | What it does |
| --- | --- |
| `bool isPrimaryRank()` | True on rank 0, and always in a serial build. Decides which rank prints ([`printLaph`](https://github.com/Tag-E/quda_laph/wiki/laph_stdio)) and which reads the input file. |
| `void broadcastString(std::string& s, int send_rank=0)` | Copies the string of rank 0 to all the other ranks. Collective. Only `send_rank=0` works (see [Notes](#notes)). |
| `bool globalAnd(const bool& flag)` | The logical AND of `flag` over all ranks, returned on every rank. Collective. |
| `uint globalMax(const uint&)`, `float globalMax(const float&)`, `double globalMax(const double&)` | The maximum over all ranks, returned on every rank. Collective. |
| `uint globalMin(const uint&)` | The minimum over all ranks, returned on every rank. Collective. |
| `bool isIntegerSameAllRanks(const int& i)` | True if `i` has the same value on all ranks. One reduction finds the minimum of `-i` and of `i`, i.e. minus the maximum and the minimum, which are then compared. Collective. |
| `bool isBooleanSameAllRanks(bool b)` | True if `b` has the same value on all ranks: all true, or all false (two AND reductions). Collective. |

The reductions use `MPI_Allreduce` on `MPI_COMM_WORLD`; if MPI reports a failure, they call `errorLaph`.

Only in a parallel build (`ARCH_PARALLEL`), so their calls must be inside `#ifdef ARCH_PARALLEL`:

| Function | What it does |
| --- | --- |
| `void commSendRecv(void* buffer, size_t nbytes, int send_rank, int recv_rank)` | Rank `send_rank` sends `nbytes` bytes of `buffer` to rank `recv_rank`, which receives them into its `buffer` (blocking `MPI_Send` and `MPI_Recv`); then all ranks wait for each other (`comm_barrier`). Every rank must call it, not only the two concerned. Nothing happens if the two ranks are the same; a rank number out of range throws `std::runtime_error`. |
| `size_t comm_size()`, `int comm_rank()` | The number of ranks, and the number of this rank. |
| `void comm_broadcast(void* data, size_t nbytes, int root=0)` | Copies `nbytes` bytes from rank `root` to all ranks. Collective. |
| `void comm_barrier()` | Waits until all ranks have reached it. Collective. |
| `int commCoords(int dim)` | The coordinate of this rank in the grid of ranks, along the direction `dim` (0 to 3 for x, y, z, t). |

The last five are one-line wrappers of QUDA's functions of the same names (namespace `quda`), so they act on QUDA's
communicator, and they work only after the main program has set up QUDA's communication grid
(`initCommsGridQuda`). QUDA's communicator is a copy of `MPI_COMM_WORLD` (`MPI_Comm_dup`), so the ranks and their
numbers are the same as for the reductions above.

### Stopping the program

| Function | What it does |
| --- | --- |
| `void laph_abort()` | Frees the gauge field, the smeared gauge field and the clover field held on the GPU (`QudaInfo::clearDevice()`), then calls QUDA's `errorQuda("aborting")`, which prints QUDA's error report and ends all the ranks (`MPI_Abort`; `exit` in a serial build). Normally reached through `errorLaph`. |

For `QudaInfo`, `utils.cc` includes `tier4_info/quda_info.h`: the only include of a higher tier in the sources. It
is listed as a known exception in `ALLOWED_UPWARD_INCLUDES` of `tests/test_layout.py`; the header `utils.h` itself
depends on nothing above tier 1.

### QL parameter vectors

The solver `GCR_MULTIGRID` of [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info) has dozens of
parameters (per multigrid level, plus the optional deflation). `InverterInfo` keeps them in two flat vectors, the
integers (`ivalues`: integers, booleans as 0 or 1, and choices as their position in a list) and the reals
(`rvalues`), filled in a fixed order with a running index. Three families of functions work on these vectors; every
call moves the index by the number of values it handles.

| Family | Functions | What a call does |
| --- | --- | --- |
| read from XML | `xmlsetQLInt`, `xmlsetQLBool`, `xmlsetQLReal`, `xmlsetQLIntVector`, `xmlsetQLEnum` | reads the child `<tag>` of the current node of the XML into `values[index]` (for `IntVector`, exactly `nvalues` integers). An `Enum` must be one of the strings of the list `xmlchoices`, and its position in the list is stored. With `optional` true, an absent tag stores the default; with `optional` false, it throws `std::invalid_argument`. |
| write to XML | `xmloutputQLInt`, `xmloutputQLBool`, `xmloutputQLReal`, `xmloutputQLIntVector`, `xmloutputQLEnum` | returns a new `XMLHandler` holding `<tag>value</tag>`: reals with 12 significant digits, booleans as `true` or `false`, choices as their string. |
| read back | `xmlputQLInt`, `xmlputQLBool`, `xmlputQLReal`, `xmlputQLIntVector`, `xmlputQLEnum` | returns `values[index]`; `xmlputQLEnum` translates the stored position into a QUDA enum value through a table. The tag name is not used: it only documents the call. |

Every function first checks that the vector is long enough, and throws `std::runtime_error` if it is not.

**Optional tags fall back to the default silently.** For the optional tags of the multigrid solver (they all are),
what is stored:

| The tag is... | `Int`, `Bool`, `Real`, `IntVector` | `Enum` |
| --- | --- | --- |
| absent | the default | the default |
| present with a valid value | the value | the value |
| present with an invalid value (`yes` for a boolean, `12a`, too few integers) | **the default, without a message** | an exception |
| empty (`<Tag/>`) | **the default, without a message** | **the default, without a message** |
| present twice | **the default, without a message** | **the default, without a message** |

So `<RunVerify>yes</RunVerify>` leaves the verification on (the default), and a typing error in a number goes
unnoticed. Booleans must be written `true` or `false`. The echo of the input (`<EchoXML/>`), or the XML that
`InverterInfo` writes into the output files, shows the values actually used.

### Other

| Function | What it does |
| --- | --- |
| `XMLHandler getXML_nofail(XMLHandler xml, const std::string& tag)` | Returns the child `<tag>` of the current node of `xml`, as a handler rooted there. If there is no such child, or more than one, returns a new document holding only an empty `<tag/>`. Never throws. `InverterInfo` reads `<MGPreconditioner>` and its levels this way, so that each can be omitted. |
| `std::vector<uint> unsign(const std::vector<int>& v)` | The same numbers as unsigned integers (a negative number becomes a large positive one). |

## Usage

A check of two fields in [`source/tier5_handlers/field_ops.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/field_ops.cc):
each rank compares its part of the lattice, then the ranks combine their answers.

```cpp
bool gflag = globalAnd(flag);     // true only if the fields agree on every rank
double gdf = globalMax(df);       // the largest difference found on any rank
if (gflag){ printLaph(make_strf("Fields AGREE within %g", gdf));}
```

A file name of the input, in [`source/tier5_handlers/gluon_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gluon_smearing_handler.cc):

```cpp
h_filename = tidyNameOfFile(smearedFieldFileName);      // "" means: no file
...
if ((!h_filename.empty()) && (fileExists(h_filename))){ ... }
```

The checksum of a lattice field in [`source/tier3_io/io_fm_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/io_fm_handler.cc)
is handed from rank to rank in the order of the sites; every rank runs the loop, so every rank calls
`commSendRecv`:

```cpp
for (uint site=lexicostart; site<lexicostop; site += xinc){
   rank = LayoutInfo::getRankFromLexicoLinearIndex(site);
   if (lastrank != rank){
      commSendRecv(&checksum, sizeof(ByteHandler::n_uint32_t), lastrank, rank);
      lastrank = rank;}
   ...}
```

## Notes

- **`broadcastString` works only from rank 0.** The length and the characters are taken on rank 0 whatever
  `send_rank` is, while MPI broadcasts from `send_rank`. All the calls in the code use the default, 0.
- **`commSendRecv` sends at most 2 GiB**: the number of bytes is passed to MPI as an `int`.
- **Booleans in MPI.** The boolean reductions use the MPI type `MPI_C_BOOL`, which is C's `_Bool`; the type for C++'s
  `bool` is `MPI_CXX_BOOL`. The two have the same size with the usual compilers, so the results are right.
- **Comments and code.** The upstream comments of the reductions say that the result goes to the primary rank; it
  goes to every rank (`MPI_Allreduce`). The upstream comment of `tidyNameOfFile` says `_NOM`; the code tests `NOM_`.
  The error message of `globalMin` names `globalMax`, and that of `isBooleanSameAllRanks` names `globalAnd`.
- **Not used in the current code:** `globalMin`, `isIntegerSameAllRanks`, `isBooleanSameAllRanks`, `unsign`,
  `xmlputQLBool`, `xmlputQLIntVector` and `xmlputQLEnum`.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his (July 2024 to January 2025).
- **Changes in this fork: comments only.** The fork added the Doxygen docstrings and some one-line comments, in
  commit [76b892e](https://github.com/Tag-E/quda_laph/commit/76b892e), and corrected a few of them later; the move of
  the sources into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of
  the `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`utils.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/utils.h),
  [`utils.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/utils.cc). The behaviour of the
  QL functions described above was checked with a copy of their code in a test program.
