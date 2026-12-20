**Tier 6 of 6**, in the folder [`source/tier6_tasks/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier6_tasks): the tasks that an input XML file can ask for, and the main program, which reads the input and runs them.

A file of this tier may include headers of this tier and of tiers 1 to 5, never of a higher tier. The rule and the
other tiers are described on the [Home page](https://github.com/Tag-E/quda_laph/wiki#source-layout).

> **Origin:** upstream code by Colin Morningstar. This fork added the task `LAPH_GENER_PERAMBULATORS`, testing mode,
> the second printout of the suffix maps, the tag `<LaphEigenvaluesFileName>`, the HDF5 output files, the tag `<RemoveUnsmearedGaugeField/>` (ported from upstream), and docstrings
> ([Changes in this fork](#changes-in-this-fork)). Each page says what is upstream code, what the fork
> changed, why, and how it was checked.

## Files

Each module (a header and its implementation, if it has one) has a page of its own.

| Page | Files | In one line |
| --- | --- | --- |
| [tasks](https://github.com/Tag-E/quda_laph/wiki/tasks) | [`tasks.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/tasks.h) | the declarations of the tasks |
| [task_smear_gauge_field](https://github.com/Tag-E/quda_laph/wiki/task_smear_gauge_field) | [`task_smear_gauge_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_smear_gauge_field.cc) | `SMEAR_GAUGE_FIELD`: the stout-smeared gauge field |
| [task_smear_quark_field](https://github.com/Tag-E/quda_laph/wiki/task_smear_quark_field) | [`task_smear_quark_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_smear_quark_field.cc) | `SMEAR_QUARK_FIELD`: the LapH eigenvectors, and their eigenvalues |
| [task_quark_perambulators](https://github.com/Tag-E/quda_laph/wiki/task_quark_perambulators) | [`task_quark_perambulators.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_quark_perambulators.cc) | the two perambulator tasks: compute, compute generalized |
| [quda_laph](https://github.com/Tag-E/quda_laph/wiki/quda_laph) | [`quda_laph.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/quda_laph.cc) | the main program: command line, input file, task loop |

## Overview

The main program reads the input file and runs its tasks in order. Each task reads its own block of the input,
creates the handlers of [tier 5](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers) and lets them work.
The user's view of this is on [Running](https://github.com/Tag-E/quda_laph/wiki/Running) and
[Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML).

```text
quda_laph -i input.xml [-npartitions nx ny nz nt]        (-npartitions required in a parallel build)
  │  MPI, rank map, QUDA's communication grid             (parallel build)
  │  <QudaLaph>: <LatticeLayoutInfo>, <QudaInfo>, <Verbosity>, <EchoXML/>   → LayoutInfo, QudaInfo
  │  initQuda
  ├─ Task 1 ─ Tasker::do_task: <Name> → doSmearGaugeField(xmltask) → GluonSmearingHandler ...
  ├─ Task 2 ─ ...                                         HostGlobal and the GPU keep their content
  ├─ ...                                                  from one task to the next
  │  clearDevice, endQuda, MPI_Finalize
  └─ exit status 0; 1 after an error (errorLaph); SIGABRT after an uncaught non-standard exception
```

### What one task leaves for the next

The tasks of a run share the data that the handlers keep in
[HostGlobal](https://github.com/Tag-E/quda_laph/wiki/host_global) and the fields QUDA holds on the GPU. After a task
that completes:

| Task | Puts into HostGlobal | Leaves on the GPU |
| --- | --- | --- |
| `SMEAR_GAUGE_FIELD` | the gauge field, the smeared field | the gauge field |
| `SMEAR_QUARK_FIELD` | the eigenvectors and, if it was not there, the gauge field (and removes the smeared field) | nothing: frees the gauge and the smeared field |
| `LAPH_QUARK_PERAMBULATORS`, `LAPH_GENER_PERAMBULATORS` | the gauge field, the eigenvectors if read from files | the gauge field (the clover term is freed) |

When an output file already exists, the smearing tasks skip their work, add nothing and free nothing
([task_smear_gauge_field](https://github.com/Tag-E/quda_laph/wiki/task_smear_gauge_field),
[task_smear_quark_field](https://github.com/Tag-E/quda_laph/wiki/task_smear_quark_field)). The keys of HostGlobal
identify the configuration and the smearings, but the GPU holds one gauge field whatever its configuration, and it
is loaded only if none is there: a run should therefore treat one gauge configuration
([Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#one-configuration-per-run)).

### Reading the input

The tasks read their tags with a few functions of [xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler),
which search different parts of the `<Task>` element. The result for the user is that most flags and file names must
be direct children of a given element, while some blocks may sit deeper; a flag counts by its presence alone (but
`<TestingMode>` reads its value); and a repeated optional file name is ignored without a message (but a repeated
`<LaphEigenvaluesFileName>` stops the run). The rules and every tag are on
[Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#how-the-tasks-read-their-input).

### Errors

A task stops the run in one of four ways: an error found by the code (`errorLaph`, with its own message), an
exception derived from `std::exception` (`Error on Task N: ...`), an error inside QUDA (`errorQuda`), all three with
exit status 1 on all ranks; or an exception of another type, which ends the process through `std::terminate`. In every case the run ends: the tasks after it do
not run ([quda_laph](https://github.com/Tag-E/quda_laph/wiki/quda_laph#the-task-loop),
[Running](https://github.com/Tag-E/quda_laph/wiki/Running#errors-and-exit-status)).

## Changes in this fork

| Change | Files, commits | Why | How it was checked |
| --- | --- | --- | --- |
| the task `LAPH_GENER_PERAMBULATORS` | `task_quark_perambulators.cc`, `tasks.h`, `quda_laph.cc`; [49eb768](https://github.com/Tag-E/quda_laph/commit/49eb768), [beacecc](https://github.com/Tag-E/quda_laph/commit/beacecc), [5a27c74](https://github.com/Tag-E/quda_laph/commit/5a27c74), [5bec64d](https://github.com/Tag-E/quda_laph/commit/5bec64d) | three-point functions in distillation | host: the task run whole, its messages and files, and the tests of [tier 5](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#validation); cluster: runs complete, values not yet checked |
| testing mode (`<TestingMode>`) | `task_quark_perambulators.cc`; 5a27c74 | complete data by default; subsets only for tests | host: every value, the misplaced tag, the banner |
| the suffix maps printed after the computation | `task_quark_perambulators.cc`; [bf5e69b](https://github.com/Tag-E/quda_laph/commit/bf5e69b) | the log says which file holds which key | host |
| `<LaphEigenvaluesFileName>` | `task_smear_quark_field.cc`; [54bb727](https://github.com/Tag-E/quda_laph/commit/54bb727) | keep the eigenvalues in a file | host: the tag parsing and the files; cluster: not yet compared with QUDA's printout |
| the merge task no longer calls `setChecks` (the task was removed since) | `task_quark_perambulators.cc`; [0d85cd0](https://github.com/Tag-E/quda_laph/commit/0d85cd0) | upstream's merge always stopped (in `setChecks`, or before it when no `<CheckSet>` was given) | host: a merge of two lists, checked afterwards; upstream's version stops; not yet run on the cluster |
| `<RemoveUnsmearedGaugeField/>` in `SMEAR_GAUGE_FIELD` (ported from upstream cd1b5e7) | `task_smear_gauge_field.cc`, `tasks.h` | on large lattices, the host copy of the unsmeared gauge field is not needed after the smearing | host: the eigenvectors and perambulators are identical with and without the flag; the configuration is read again when needed |
| the HDF5 files of the smearing tasks: the smeared gauge field, the eigenvectors (one file) and the eigenvalues | `task_smear_gauge_field.cc`, `task_smear_quark_field.cc`, `tasks.h` (banners and docstrings; the files are written by tier 5) | the layout of distillation_workspace's converted files, written directly | host: the files equal those of the converter, bit for bit |
| the HDF5 files of the perambulator tasks: one per source time; the lists of files printed before and after the computation; the check and merge of these files (removed since) | `task_quark_perambulators.cc`, `tasks.h` (the files are written by tier 5) | as for the smearing tasks; merging equal entries twice is no longer an error | host: the four tasks run whole, a killed run restarted, merges and checks; the files equal those of the converter, bit for bit |
| the tasks `LAPH_CHECK_PERAMBULATORS` and `LAPH_MERGE_PERAMBULATORS` removed | `task_quark_perambulators.cc`, `tasks.h`, `quda_laph.cc`; December 2026 | production does not use them; distillation_workspace checks, and merges if needed, the HDF5 files ([Development](https://github.com/Tag-E/quda_laph/wiki/Development#removed-tasks)) | the main program and the handler type-checked; the template and the wiki checked by the repository's tests; cluster: pending |
| docstrings and comments, corrected for these pages; the include paths of the tier move | every file; [f6d3960](https://github.com/Tag-E/quda_laph/commit/f6d3960), [2907128](https://github.com/Tag-E/quda_laph/commit/2907128), [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1) | documentation | with the comments removed, `task_smear_gauge_field.cc` is identical to upstream's, the other files differ only by the changes above |

The titles of the commits [49eb768](https://github.com/Tag-E/quda_laph/commit/49eb768) and
[beacecc](https://github.com/Tag-E/quda_laph/commit/beacecc) say that their code was written by Claude, an AI tool,
and not yet revised or checked; it has since been tested on the host as described on the pages. On the cluster, the
state on 14 December 2026 is that the runs of `LAPH_GENER_PERAMBULATORS` complete and the solves converge; no value of
the fork's additions has yet been compared with another code or with a physical quantity.

## Origin

- **Authors.** Colin Morningstar wrote the files of this tier for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph), from July 2024 to June 2025:
  the main program and the smearing tasks are in the first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), in `testing/`; the perambulator task
  came in [2ad84cb](https://github.com/cosmon-collaboration/quda_laph/commit/2ad84cb) (November 2024), the check and
  merge tasks in [2379c2c](https://github.com/cosmon-collaboration/quda_laph/commit/2379c2c) (April 2025).
  `LAPH_GENER_PERAMBULATORS`, testing mode and the reading of `<LaphEigenvaluesFileName>` were written for this fork by
  its maintainer, [Tag-E](https://github.com/Tag-E), partly with an AI tool ([above](#changes-in-this-fork)). No code of other projects was found in this tier.
- **How this was checked.** Each page compares its file, with the comments removed, with upstream's `develop` branch at
  commit [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b). The tier was then tested on a
  computer without GPU: the sources of tiers 1 to 6, with the real main program, were built in a serial build, with
  QUDA replaced by stand-ins written from its source (they hold the "GPU" fields in host memory, log the calls that
  load and free them, solve with a toy propagator, and stop like QUDA on its errors). A test script wrote toy gauge
  configurations and over a hundred input files, ran each through the program, and checked the exit status, the log
  and the files: the command line, the rules of the input file, every task with its flags, defaults and error
  messages, testing mode, reruns, the sequences of tasks of the pages (and the failing ones), and the merge of
  upstream. Each test was itself checked by deliberate changes to copies of the sources, which it had to detect. Nothing
  of QUDA ran, MPI was not run with several processes, and no GPU was used: those parts are described from the code.
  The values of the perambulators are checked by the tests of tier 5.

---

Previous: [Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)
