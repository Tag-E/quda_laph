**[Tier 6: Tasks and main driver](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver)** · files: [`source/tier6_tasks/tasks.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/tasks.h)

> **Origin:** upstream code by Colin Morningstar. This fork has added the declaration of
> `doLaphGenerPerambulators` and a docstring for every task ([details](#origin)).

The header that declares the functions of the tasks, one per task name that the input file can ask for. The main
program includes it to register the tasks; each task is defined in a `task_*.cc` file of this tier.

## Overview

A task is a function that takes the `<Task>` element of the input file and does everything itself: it reads its
parameters, prints them, creates the handlers of [tier 5](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)
and lets them compute, read and write. Tasks share nothing but what the handlers keep in
[HostGlobal](https://github.com/Tag-E/quda_laph/wiki/host_global) and on the GPU, and the files.

| Task name | Function | Defined in | Origin |
| --- | --- | --- | --- |
| `SMEAR_GAUGE_FIELD` | `doSmearGaugeField` | [task_smear_gauge_field](https://github.com/Tag-E/quda_laph/wiki/task_smear_gauge_field) | upstream |
| `SMEAR_QUARK_FIELD` | `doSmearQuarkField` | [task_smear_quark_field](https://github.com/Tag-E/quda_laph/wiki/task_smear_quark_field) | upstream; the eigenvalue file is of this fork |
| `LAPH_QUARK_PERAMBULATORS` | `doLaphQuarkPerambulators` | [task_quark_perambulators](https://github.com/Tag-E/quda_laph/wiki/task_quark_perambulators#laph_quark_perambulators) | upstream; testing mode is of this fork |
| `LAPH_GENER_PERAMBULATORS` | `doLaphGenerPerambulators` | [task_quark_perambulators](https://github.com/Tag-E/quda_laph/wiki/task_quark_perambulators#laph_gener_perambulators) | this fork |
| `LAPH_CHECK_PERAMBULATORS` | `doLaphCheckPerambulators` | [task_quark_perambulators](https://github.com/Tag-E/quda_laph/wiki/task_quark_perambulators#laph_check_perambulators) | upstream |
| `LAPH_MERGE_PERAMBULATORS` | `doLaphMergePerambulators` | [task_quark_perambulators](https://github.com/Tag-E/quda_laph/wiki/task_quark_perambulators#laph_merge_perambulators) | upstream; made to work by this fork |

The names in the first column are those the main program registers
([quda_laph](https://github.com/Tag-E/quda_laph/wiki/quda_laph#the-task-loop)); the header itself does not hold them.
The input of each task, with an example, is on
[Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML).

## Classes and functions

Everything is in the namespace `LaphEnv`. Every task has the same signature, which is what lets the main program keep
them in one table of function pointers:

| Declaration | What it is |
| --- | --- |
| `void doSmearGaugeField(XMLHandler& xmltask)` | `SMEAR_GAUGE_FIELD` |
| `void doSmearQuarkField(XMLHandler& xmltask)` | `SMEAR_QUARK_FIELD` |
| `void doLaphQuarkLineEnds(XMLHandler& xmltask)` | declared only: no definition exists ([Notes](#notes)) |
| `void doLaphQuarkPerambulators(XMLHandler& xmltask)` | `LAPH_QUARK_PERAMBULATORS` |
| `void doLaphGenerPerambulators(XMLHandler& xmltask)` | `LAPH_GENER_PERAMBULATORS` (this fork) |
| `void doLaphCheckPerambulators(XMLHandler& xmltask)` | `LAPH_CHECK_PERAMBULATORS` |
| `void doLaphMergePerambulators(XMLHandler& xmltask)` | `LAPH_MERGE_PERAMBULATORS` |

`xmltask` is a handler rooted at the `<Task>` element. The header includes only
[xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler). A commented-out declaration of a
`doLaphSmearTune` is left from upstream.

The docstrings of the header, written by this fork, summarize each task and show its XML input. The `.cc` files keep
upstream's boxed banners with longer examples.

## Usage

[`source/tier6_tasks/quda_laph.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/quda_laph.cc)
includes the header and maps the names to the functions:

```cpp
 TaskMap["SMEAR_GAUGE_FIELD"]=&doSmearGaugeField;
 TaskMap["SMEAR_QUARK_FIELD"]=&doSmearQuarkField;
 TaskMap["LAPH_QUARK_PERAMBULATORS"]=&doLaphQuarkPerambulators;
 TaskMap["LAPH_GENER_PERAMBULATORS"]=&doLaphGenerPerambulators; //new gen. peramb. task
 TaskMap["LAPH_CHECK_PERAMBULATORS"]=&doLaphCheckPerambulators;
 TaskMap["LAPH_MERGE_PERAMBULATORS"]=&doLaphMergePerambulators;
```

A new task needs a function with this signature, its declaration here, a line in that table, its `.cc` file in
`target_sources` of `source/CMakeLists.txt`, its section on
[Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML) and, if it is a new file, a page of
its own ([Development](https://github.com/Tag-E/quda_laph/wiki/Development)).

## Notes

- **`doLaphQuarkLineEnds` is declared but defined nowhere.** It computed the quark sinks of stochastic LapH, task
  `LAPH_QUARK_LINE_ENDS`. Upstream unregistered the task in
  [2379c2c](https://github.com/cosmon-collaboration/quda_laph/commit/2379c2c) (April 2025) and removed its file,
  `task_quark_line_ends.cc`, in [84f9060](https://github.com/cosmon-collaboration/quda_laph/commit/84f9060) ("Removed
  three currently unused files", June 2025). The declaration is harmless (nothing calls it), but upstream's sample input
  [`aux/input_quark_sinks_A653.xml`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/aux/input_quark_sinks_A653.xml)
  still asks for `LAPH_QUARK_LINE_ENDS`, which now stops the run with `Error on Task 1: Unknown task name` (seen in a
  host test). This fork removed upstream's sample inputs, and has a template instead,
  [`examples/input_template.xml`](https://github.com/Tag-E/quda_laph/blob/HEAD/examples/input_template.xml). The
  classes of stochastic LapH that this task used are still in tiers 4 and 5, unused.
- **The banner of the header** says to consult the `.cc` files for the XML input; the docstrings of the header now
  show it too.

## Origin

- **Author.** Colin Morningstar wrote the header for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). It is in the first commit of
  upstream, [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c) (July 2024, in `testing/`),
  with the two smearing tasks and `doLaphQuarkLineEnds`; the perambulator task came in
  [2ad84cb](https://github.com/cosmon-collaboration/quda_laph/commit/2ad84cb) (November 2024), the check and merge
  tasks in [2379c2c](https://github.com/cosmon-collaboration/quda_laph/commit/2379c2c) (April 2025).
- **Changes in this fork.**
  - The declaration of `doLaphGenerPerambulators`, in [49eb768](https://github.com/Tag-E/quda_laph/commit/49eb768)
    (September 2026), for the new task.
  - *Docstrings*: written in [f6d3960](https://github.com/Tag-E/quda_laph/commit/f6d3960) (July 2026) and extended with
    each change of the tasks ([49eb768](https://github.com/Tag-E/quda_laph/commit/49eb768),
    [beacecc](https://github.com/Tag-E/quda_laph/commit/beacecc), [5a27c74](https://github.com/Tag-E/quda_laph/commit/5a27c74),
    [54bb727](https://github.com/Tag-E/quda_laph/commit/54bb727), [5bec64d](https://github.com/Tag-E/quda_laph/commit/5bec64d));
    corrected when these pages were written: where the smeared field and the eigenvectors are after their tasks, the
    `<FileListInfo>` of the examples (which lacked the required `<FileNameStub>`), the log files of the check task, and
    the merge.
  - The include path, in the move into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1).
- **How this was checked.** With the comments removed and the include paths written the same way, the header differs
  from that of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b) only by the declaration of
  `doLaphGenerPerambulators`. The statements of the docstrings were checked against the code and with the host test
  described on the [tier page](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver#origin).
