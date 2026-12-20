**[Tier 6: Tasks and main driver](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver)** · files: [`source/tier6_tasks/quda_laph.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/quda_laph.cc)

> **Origin:** upstream code by Colin Morningstar. This fork has registered the task `LAPH_GENER_PERAMBULATORS`,
> unregistered the check and merge tasks, and added comments ([details](#origin)).

The main program: it reads the command line, starts MPI and QUDA, reads the input file, runs its tasks one after the
other, and shuts everything down. It also defines the static members of
[HostGlobal](https://github.com/Tag-E/quda_laph/wiki/host_global), the memory that the tasks of a run share. How to
run the program, from the user's side, is on [Running](https://github.com/Tag-E/quda_laph/wiki/Running).

## Overview

### Start-up

`main` does, in this order:

1. `parse_args` reads `-i <input file>` and `-npartitions <nx> <ny> <nz> <nt>` from the command line, in any order;
   other arguments are ignored ([below](#the-command-line)).
2. In a parallel build: `MPI_Init`; if the input file or the four partitions are missing, rank 0 prints
   `Invalid command line options: should be -i <inputxmlfile> -npartitions <nx> <ny> <nz> <nt>` and the program calls
   `MPI_Abort` with status 1. Then the rank map: `LayoutInfo::getMPIRankDistributionOnNodes()` tells how the launcher
   placed the ranks on the nodes, and QUDA's `initCommsGridQuda` gets the matching function that numbers the ranks of
   the grid ([layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#the-grid-of-ranks)).
   In a serial build: without `-i`, the same message and `exit(1)`.
3. `initRand()` seeds C's random number generator ([Notes](#notes)); the log starts with `Starting QUDA_LAPH`, the
   date and the name of the input file.
4. The input file is read into an [XMLHandler](https://github.com/Tag-E/quda_laph/wiki/xml_handler). A file that
   cannot be read stops the run (`Unable to read/parse XML content in input file ... exiting...`), a document that is
   not valid for the parser too (`Serious XML document error: fatal  Invalid XML`, without the place of the error:
   [xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler#the-xml-that-quda_laph-accepts)), and so does a
   root other than `<QudaLaph>` (`Root tag of input XML must be named "QudaLaph" ... exiting...`).
5. The log says whether the environment variable `QUDA_RESOURCE_PATH` is set (the folder where QUDA keeps its tuning
   cache) and, in a parallel build, which rank distribution was found.
6. The children of the root are scanned ([below](#the-input-file)): the tasks are counted, and the other blocks read.
7. `LayoutInfo::init` reads `<LatticeLayoutInfo>` and checks it against the partitions; `QudaInfo::init` reads
   `<QudaInfo>`, if present ([quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info#input)).
8. The verbosity of the run is passed to QUDA (`setVerbosity`); at `high`, a parallel build prints the map of the
   ranks onto the sublattices.
9. QUDA's `initQuda` starts QUDA on the GPU of the rank (`QudaInfo::getDeviceOrdinal()`: $`{-1}`$, QUDA's choice, in
   a parallel build, 0 in a serial one); the log gives the number of tasks and, in a parallel build, of ranks.

### The input file

The root `<QudaLaph>` may have only these children, in any order:

| Child | Required | Effect |
| --- | --- | --- |
| `<LatticeLayoutInfo>` | yes | the extents of the lattice ([layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#input)) |
| `<QudaInfo>` | no | the precisions ([quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info#input)) |
| `<Verbosity>` | no | the verbosity of the run, `none` if absent ([verbosity_info](https://github.com/Tag-E/quda_laph/wiki/verbosity_info)) |
| `<EchoXML/>` | no | print `<LatticeLayoutInfo>`, `<QudaInfo>` and each task's XML before it runs |
| `<Task>` | no (a run without tasks only starts and stops) | one task each, run in the order of the file |

Anything else, even a stray text between the blocks, stops the run with
`Error:   Error: Invalid XML input ... exiting...` (sic). Comments are allowed anywhere. If a block other than `<Task>` is given twice, the last one counts,
without a message. Without `<LatticeLayoutInfo>`: `No <LatticeLayoutInfo> tag was found as child of root tag`; with
invalid content: `Problem reading contents of <LatticeLayoutInfo>`, which is also the message when a serial build is
given partitions other than `1 1 1 1`.

### The task loop

For each task, in the order of the file, `main`:

1. prints a banner, `Starting Task N`;
2. moves to the next `<Task>` among the children of the root, and gives a copy of it to `Tasker::do_task`, which (in a
   parallel build, after a barrier of all ranks) echoes its XML if `<EchoXML/>` is set, reads its `<Name>`, prints
   `Task name = ...`, looks the name up in its table and calls the function;
3. sets QUDA's verbosity back to the level of the run, since a task may have changed it;
4. prints `Task N done using time = ... secs`.

`Tasker` is a table, a `std::map` from the task name to the function
([tasks](https://github.com/Tag-E/quda_laph/wiki/tasks)). A `<Name>` that is missing or not a plain text gives
`<Name> tag absent or is not simple XML element`; a name that is not in the table, `Unknown task name`. Blanks around
the name are removed.

What one task leaves is what the next one finds: the data in HostGlobal and the fields on the GPU stay from one task
to the next, for the whole run ([Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#sequences-of-tasks)).

**Errors.** The loop catches every exception derived from `std::exception` that a task throws, and stops the run with
`errorLaph("Error on Task N: <message>")`. Errors that a task or a handler detects itself call `errorLaph` directly,
without the task number. Either way the program ends at once, on all ranks, with exit status 1 (in a parallel build the launcher reports
it in its own way, and a QUDA built with `HOST_DEBUG` raises `SIGABRT` first): `errorLaph` prints
its message on every rank that calls it, then `laph_abort` frees the fields on the GPU and calls QUDA's `errorQuda`,
which ends the program (`MPI_Abort` in a parallel build, `exit` in a serial one;
[laph_stdio](https://github.com/Tag-E/quda_laph/wiki/laph_stdio)). An exception of another type (the binary file layer, removed with the change to HDF5, threw
`std::string`s) is not caught and ends the process through
`std::terminate` (the message `terminate called after throwing an instance of ...` and the signal `SIGABRT`). A
`catch(...)` for them is in the code, commented out. The following tasks never run.

### The end

After the last task: a barrier (parallel build), `QudaInfo::clearDevice()` frees the fields left on the GPU, the log
prints `QUDA_LAPH: total time = ... secs`, `QUDA_LAPH: completion` and the date, then `endQuda()`, and in a parallel
build QUDA's `comm_finalize` and `MPI_Finalize`. `main` returns 0.

### The command line

`parse_args(&argc, &argv, npartitions, inputxmlfile)` looks at every argument:

- `-i` followed by a word: the input file (a later `-i` replaces it);
- `-npartitions` followed by four words: each is read with `sscanf("%d")`; a value of 0 or less empties the list and
  ends the reading of the command line, so the arguments after it are not read. A parallel build then stops with the
  message above; a serial build stops too if `-i` came later, and otherwise runs as with `1 1 1 1`;
- anything else is skipped.

A missing word after `-i`, or fewer than four after `-npartitions`, leaves the value unset.

## Classes and functions

In the global namespace of `quda_laph.cc` (the file says `using namespace LaphEnv`); the last row defines static members of `LaphEnv::HostGlobal`.

| Name | What it does |
| --- | --- |
| `int main(int argc, char** argv)` | The program ([above](#overview)). |
| `void parse_args(int* argc, char*** argv, std::vector<int>& npartitions, std::string& inputxmlfile)` | The command line ([above](#the-command-line)). |
| `class Tasker` | The table of tasks: `Tasker()` registers the four names, `do_task(xml_task, echo)` runs one task ([above](#the-task-loop)). |
| `void initRand()` | `srand(time(NULL)*rank + 1073741827)`. |
| `void output_datetime()` | Prints `Current date/time: ...` on the primary rank. |
| `HostGlobal::theGaugeConfig`, `theSmearedGaugeConfig`, `theLaphEigvecs`, `theGaugeConfigInfoPtr`, `theGluonSmearingInfoPtr`, `theQuarkSmearingInfoPtr` | The definitions of the static members of `HostGlobal`, declared in [host_global](https://github.com/Tag-E/quda_laph/wiki/host_global). |

## Usage

```sh
quda_laph -i input.xml > run.log 2>&1                                   # serial build
mpirun -n 16 quda_laph -i input.xml -npartitions 1 2 2 4 > run.log 2>&1   # parallel build, 16 ranks
```

The log goes to standard output, from the primary rank, except the errors, which every rank that meets them prints.
[Running](https://github.com/Tag-E/quda_laph/wiki/Running) describes the options, the environment and the log.

## Notes

- **The number of threads is always printed as 1.** With a QUDA built with OpenMP (`QUDA_OPENMP`, which QUDA passes on
  to the programs that use it), the log should give `Maximum number of threads is N`, but the code passes the function
  `omp_get_max_threads` instead of calling it, `omp_get_max_threads()`. `make_strf` turns the address of the function
  into the `bool` `true`, which prints as 1. A host build with OpenMP printed 1 with `OMP_NUM_THREADS=4`, and the
  compiler warns about it (`-Waddress`). The threads themselves are not affected.
- **Only `std::exception` is caught** ([above](#the-task-loop)): an error of the file layer ends the process with
  `SIGABRT` instead of `Error on Task N`, without freeing the GPU. A host test merging the same records twice ended this
  way.
- **`<QudaInfo>` is read outside the error handling**: an invalid precision ends the program through
  `std::terminate` (`Unsupported CPUPrecision`), seen in a host test.
- **`initRand` is unused.** Nothing in quda_laph calls `rand()`; the seed would also be the same at every run on rank 0
  (`time(NULL)*0`). The noise of stochastic LapH has its own generator
  ([laph_noise](https://github.com/Tag-E/quda_laph/wiki/laph_noise)).
- **A partition that is not a number** (`-npartitions 1 x 1 1`) is not detected: `sscanf` fails and the program uses
  an uninitialized value. Write four positive integers.
- **The rank map is printed only in a parallel build**, even at `high` verbosity.
- **Upstream comments.** The banner says that the program "does stochastic LapH tasks" (no such task is registered
  now), that QUDA "should also be compiled with the QDP interface turned ON" (the README says the same), that `1 1 1 1` is assumed without `-npartitions` (only in a serial build: a parallel one stops), that the valid
  verbosities are `none, low, medium, high` (`full` and `med` work too) and that the root contains one or more
  `<Task>` tags (zero is accepted).

## Origin

- **Author.** Colin Morningstar wrote the program for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). It is in the first commit of
  upstream, [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c) (July 2024, in `testing/`), and
  was developed until April 2025: HostGlobal and the verbosity of the run in
  [01534f9](https://github.com/cosmon-collaboration/quda_laph/commit/01534f9), the printout of the rank map in
  [1ca174e](https://github.com/cosmon-collaboration/quda_laph/commit/1ca174e) (January 2025), the check and merge tasks
  in [2379c2c](https://github.com/cosmon-collaboration/quda_laph/commit/2379c2c) (April 2025).
- **Changes in this fork.**
  - The line `TaskMap["LAPH_GENER_PERAMBULATORS"]=&doLaphGenerPerambulators;`, in
    [49eb768](https://github.com/Tag-E/quda_laph/commit/49eb768) (September 2026), which makes the new task
    available.
  - The registrations of `LAPH_CHECK_PERAMBULATORS` and `LAPH_MERGE_PERAMBULATORS` removed, with the tasks (December
    2026, [Development](https://github.com/Tag-E/quda_laph/wiki/Development#removed-tasks)).
  - *Comments*: docstrings of `Tasker` and one-line comments in [2907128](https://github.com/Tag-E/quda_laph/commit/2907128)
    (July 2026); the include paths, in the move into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1).
- **How this was checked.** With the comments removed and the include paths written the same way, the file differs
  from that of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b) only by the registration lines. The
  program itself, with its real `main`, was built serially on a computer without GPU, with QUDA replaced by stand-ins
  ([Tier 6](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver#origin)), and run on input files
  that test the command line, every rule of the input file and every message above, and the exit status. MPI was not
  run: the parallel start-up is described from the code.
