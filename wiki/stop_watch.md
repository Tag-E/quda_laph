**[Tier 1: Infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure)** · files: [`source/tier1_infrastructure/stop_watch.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/stop_watch.h), [`source/tier1_infrastructure/stop_watch.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/stop_watch.cc)

> **Origin:** upstream code by Colin Morningstar. This fork has only added comments to it ([details](#origin)).

The class `StopWatch` measures elapsed time on the host, the CPU side of a node. It is how quda_laph times its tasks
and their parts; the conventions of the code ask for it rather than `std::chrono`.

## Overview

A `StopWatch` adds up the time between each `start()` and the following `stop()`, so the same watch can time a part
of a loop over many iterations, and the total is read with `getTimeInSeconds()`. It is a thin wrapper around QUDA's
host timer, `quda::Timer<false>` from QUDA's `timer.h` (`false` selects the host clock rather than GPU events). That
timer reads the system clock with `gettimeofday`: the time is wall-clock time, with a resolution of a microsecond.

What each call does, depending on whether the watch is running:

| Call | Watch stopped | Watch running |
| --- | --- | --- |
| `start()` | starts it | prints `Warning: calling start() on running StopWatch` and goes on; the running interval is not restarted |
| `stop()` | prints `Warning: calling stop() on stopped StopWatch` | stops it and adds the interval to the total |
| `reset()` | sets the total and the last interval to zero | QUDA reports `Cannot reset a started timer` and stops the program |
| `getTimeInSeconds()` | returns the total, in seconds | calls [`errorLaph`](https://github.com/Tag-E/quda_laph/wiki/laph_stdio) (`Can only query total time from a stopped StopWatch`): the program stops |
| `getLastIntervalInSeconds()` | returns the last completed interval | returns the interval completed *before* the current `start()` |
| `isRunning()` | false | true |

The warnings are printed with `printLaph`, so only on the primary rank.

## Classes and functions

`StopWatch`, in the namespace `LaphEnv`: a default constructor (a new watch is stopped, at zero), the six members of
the table above, and nothing else. A `StopWatch` cannot be copied or assigned (its copy constructor and assignment
operator are deleted), so it is passed by reference.

## Usage

The main program, [`source/tier6_tasks/quda_laph.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/quda_laph.cc),
times every task:

```cpp
StopWatch swatch;
swatch.start();
...                                   // the task
swatch.stop();
printLaph(make_strf("Task %d done using time = %g secs\n", task, swatch.getTimeInSeconds()));
```

The GPU contraction of the generalized perambulators,
[`source/tier5_handlers/gen_perambulator_gpu.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_gpu.cc),
keeps one watch per part of a loop, and waits for the GPU before stopping it:

```cpp
StopWatch transferwatch, phasewatch, zgemmwatch, projwatch;
...
zgemmwatch.start();
check_cublas(cublasZgemm(...), "cublasZgemm (spin-resolved contraction)");
check_cuda(cudaDeviceSynchronize(), "cudaDeviceSynchronize after the zgemm");
zgemmwatch.stop();
```

The tasks, the smearing and perambulator handlers, the gauge-field reader and the contraction kernels use it the
same way.

## Notes

- **It measures the host, not the GPU.** Many GPU calls only queue work and return at once: CUDA kernels, cuBLAS
  calls, some copies to the GPU. Timing them needs `cudaDeviceSynchronize()` (wait until the GPU has finished
  everything queued) before `stop()`, as above; otherwise the watch measures only the time to queue the work. A call
  that copies its result back to the host memory returns when the data are there, so it is timed correctly.
- **Wall-clock time, per rank.** The time includes waiting: for other ranks, for the file system. Every rank has
  its own watches; the times printed with `printLaph` are those of rank 0.
- **Reading while running is fatal.** `getTimeInSeconds()` on a running watch, and `reset()` on a running watch,
  stop the program. A watch that may be running can be tested with `isRunning()`.
- **It needs QUDA to compile.** The header includes QUDA's `timer.h`, so a test of host code that uses `StopWatch`
  needs a stand-in for that header.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his (July and November 2024). The usage example in the boxed banner of the header (`StopWatch rolex;`) is his too.
- **Changes in this fork: comments only.** The fork added the Doxygen docstrings and some one-line comments, in
  commit [d6f2dd3](https://github.com/Tag-E/quda_laph/commit/d6f2dd3), and corrected a few of them later; the move of
  the sources into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of
  the `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`stop_watch.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/stop_watch.h),
  [`stop_watch.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/stop_watch.cc).
