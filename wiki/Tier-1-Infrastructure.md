**Tier 1 of 6**, in the folder [`source/tier1_infrastructure/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier1_infrastructure): general-purpose services used by the rest of the code: string formatting and messages, verbosity levels, timers, byte swapping and checksums, utilities (file tests, MPI communication helpers), and the XML parser of the input file.

A file of this tier may include headers of this tier only, since there is no tier below it. The rule and the other tiers are described on the [Home page](https://github.com/Tag-E/quda_laph/wiki#source-layout).

> **Origin:** all six modules of this tier are upstream code by Colin Morningstar. This fork has changed only their
> comments and, when the sources were sorted into tiers, the paths of their `#include` lines. Each page says how
> this was checked. [byte_handler](https://github.com/Tag-E/quda_laph/wiki/byte_handler) also contains routines of
> QDP++ and zlib.

## Files

Each module (a header and its implementation, if it has one) has a page of its own.

| Page | Files | In one line |
| --- | --- | --- |
| [laph_stdio](https://github.com/Tag-E/quda_laph/wiki/laph_stdio) | [`laph_stdio.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/laph_stdio.h), [`laph_stdio.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/laph_stdio.cc) | building messages, printing them once, stopping on an error |
| [verbosity_info](https://github.com/Tag-E/quda_laph/wiki/verbosity_info) | [`verbosity_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/verbosity_info.h), [`verbosity_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/verbosity_info.cc) | QUDA's level of output, read from `<Verbosity>` |
| [stop_watch](https://github.com/Tag-E/quda_laph/wiki/stop_watch) | [`stop_watch.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/stop_watch.h), [`stop_watch.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/stop_watch.cc) | timing on the host |
| [byte_handler](https://github.com/Tag-E/quda_laph/wiki/byte_handler) | [`byte_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/byte_handler.h), [`byte_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/byte_handler.cc) | byte order and CRC-32 checksums of binary data |
| [utils](https://github.com/Tag-E/quda_laph/wiki/utils) | [`utils.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/utils.h), [`utils.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/utils.cc) | file tests, operations across the MPI ranks, stopping the program, the multigrid parameter readers |
| [xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler) | [`xml_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/xml_handler.h), [`xml_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/xml_handler.cc) | the XML parser and writer, and the functions that read typed values |

## Overview

The tier gathers what every other part of the code needs and what has nothing to do with lattice QCD: output,
errors, timing, binary data, MPI and XML. The conventions of the code ask to use these tools rather than their
standard equivalents:

| To... | use | page |
| --- | --- | --- |
| print a message, once | `printLaph(make_strf(...))` or `printLaph(make_str(...))` | [laph_stdio](https://github.com/Tag-E/quda_laph/wiki/laph_stdio) |
| stop on an error | `errorLaph(...)`, or throw an exception in code that runs inside a task | [laph_stdio](https://github.com/Tag-E/quda_laph/wiki/laph_stdio) |
| time a part of the code | `StopWatch` (not `std::chrono`) | [stop_watch](https://github.com/Tag-E/quda_laph/wiki/stop_watch) |
| read the input | `XMLHandler`, `xmlread`, `xmlreadif`, `xml_tag_count` | [xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler) |
| write XML (headers, echo) | `XMLHandler::set_root`, `put_child`, `make_string` | [xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler) |
| test a file, clean a file name | `fileExists`, `tidyNameOfFile` | [utils](https://github.com/Tag-E/quda_laph/wiki/utils) |
| combine values of all ranks | `globalAnd`, `globalMax`, `comm_broadcast`, ... | [utils](https://github.com/Tag-E/quda_laph/wiki/utils) |
| set QUDA's output level | `Verbosity` | [verbosity_info](https://github.com/Tag-E/quda_laph/wiki/verbosity_info) |
| convert byte order, compute checksums | `ByteHandler` | [byte_handler](https://github.com/Tag-E/quda_laph/wiki/byte_handler) |

### Dependencies

| Module | Uses, in tier 1 | Needs from outside |
| --- | --- | --- |
| laph_stdio | utils (`isPrimaryRank`, `comm_rank`, `laph_abort`) and, through it, xml_handler (`make_string`) | the standard library |
| verbosity_info | xml_handler, laph_stdio | QUDA's `quda.h`, for the enum of the verbosity levels |
| stop_watch | laph_stdio | QUDA's `timer.h`, for the timer |
| byte_handler | nothing | the standard library |
| utils | xml_handler, laph_stdio | QUDA's `util_quda.h` (`errorQuda` and the communication functions); MPI, in a parallel build; POSIX `access`; `tier4_info/quda_info.h`, for `laph_abort` |
| xml_handler | utils, laph_stdio | the standard library |

The include of `tier4_info/quda_info.h` by `utils.cc` is the only include of a higher tier in the sources, a known
exception listed in `tests/test_layout.py`. Since only the `.cc` file has it, the headers of tier 1 still depend on
nothing above the tier. The headers `laph_stdio.h`, `byte_handler.h` and `xml_handler.h` need only the standard
library, so code using them can be compiled and tested on a computer without QUDA, with small stand-ins for the
functions of `utils.cc`.

### Errors and how the program stops

1. Code that runs inside a task (the Info classes of tier 4, the handlers, the readers of the XML) reports bad
   input by throwing a C++ exception, usually `std::invalid_argument` or `std::runtime_error`.
2. The task loop of the main program, [`source/tier6_tasks/quda_laph.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/quda_laph.cc),
   catches it and calls `errorLaph("Error on Task N: <message of the exception>")`.
3. `errorLaph` prints the message on the ranks that call it, then calls `laph_abort()`, which frees the fields
   held on the GPU and calls QUDA's `errorQuda`. QUDA prints its own error report and ends all the ranks
   (`MPI_Abort`; `exit` in a serial build) with exit status 1.

Some errors skip the first two steps and stop the program at once through `errorLaph`, without the number of the
task: malformed XML, an invalid verbosity level, reading a running `StopWatch`, a failure of MPI in a reduction.
Others are silent, and the caller must check:

- an input file that cannot be opened leaves the `XMLHandler` empty (the main program checks it);
- a failed search of an `XMLHandler` whose exceptions are off leaves it in the `fail()` state;
- an invalid value of an optional multigrid parameter is replaced by its default (see
  [utils](https://github.com/Tag-E/quda_laph/wiki/utils#ql-parameter-vectors)).

All the messages, errors included, go to standard output.

### Serial and parallel builds

The build defines either `ARCH_PARALLEL` (with MPI) or `ARCH_SERIAL` (CMake option `-DARCH=PARALLEL` or
`-DARCH=SERIAL` of `source/CMakeLists.txt`). In tier 1 the difference is confined to a few functions:

| Function | Parallel build | Serial build |
| --- | --- | --- |
| `isPrimaryRank` | true on rank 0 | always true |
| `errorLaph` | prefixes `Error from rank R:` | prefixes `Error:` |
| `globalAnd`, `globalMax`, `globalMin`, `is...SameAllRanks` | `MPI_Allreduce` over all ranks | return their argument, or true |
| `doesFileExist`, `XMLHandler::set_from_file`, `broadcastString` | rank 0 looks or reads, then sends to all | rank 0 is the only rank |
| `commSendRecv`, `comm_size`, `comm_rank`, `comm_broadcast`, `comm_barrier`, `commCoords` | wrappers of MPI and QUDA | do not exist: calls must be inside `#ifdef ARCH_PARALLEL` |

In a parallel build the rank functions ask QUDA, so they work only after the main program has set up QUDA's
communication grid (`initCommsGridQuda`, before the input file is read).

### Collective calls

A collective call must be made by every MPI rank, at the same point of the program. If one rank skips it, for
example because it sits in an `if (isPrimaryRank())`, the other ranks wait forever: the job hangs until its time
limit, without an error message. The collective calls of tier 1:

| Function | Page | Why every rank must call it |
| --- | --- | --- |
| `XMLHandler::set_from_file` | [xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler) | rank 0 reads the file and sends its content to all |
| `doesFileExist`, `fileExists` (with the default `global_mode=true`) | [utils](https://github.com/Tag-E/quda_laph/wiki/utils) | rank 0 looks and sends the answer to all |
| `broadcastString`, `comm_broadcast` | [utils](https://github.com/Tag-E/quda_laph/wiki/utils) | one rank sends, all receive |
| `globalAnd`, `globalMax`, `globalMin`, `isIntegerSameAllRanks`, `isBooleanSameAllRanks` | [utils](https://github.com/Tag-E/quda_laph/wiki/utils) | reductions over all ranks |
| `commSendRecv`, `comm_barrier` | [utils](https://github.com/Tag-E/quda_laph/wiki/utils) | end with a barrier of all ranks |

Functions of higher tiers built on them, such as the file I/O of tier 3, are collective in turn. `printLaph` and
`errorLaph` are not collective.

---

Next: [Tier 2: Data containers and lattice geometry](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry)
