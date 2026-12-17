**[Tier 6: Tasks and main driver](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver)** · files: [`source/tier6_tasks/task_quark_perambulators.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_quark_perambulators.cc)

> **Origin:** the tasks `LAPH_QUARK_PERAMBULATORS`, `LAPH_CHECK_PERAMBULATORS` and `LAPH_MERGE_PERAMBULATORS` are
> upstream code by Colin Morningstar; this fork added testing mode, a fix that makes the merge task work, and the HDF5
> files (with the lists of files printed before and after the computation). `LAPH_GENER_PERAMBULATORS` was written for
> this fork, and its validation is ongoing ([details](#origin)).

The four tasks of the perambulators. They read their parameters, create a
[perambulator handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler) and let it do the work:

| Task | Function | Handler, mode | What it does |
| --- | --- | --- | --- |
| `LAPH_QUARK_PERAMBULATORS` | `doLaphQuarkPerambulators` | `PerambulatorHandler`, `Compute` | solves the Dirac equation from the LapH eigenvectors of each source time and writes the perambulators |
| `LAPH_GENER_PERAMBULATORS` (this fork) | `doLaphGenerPerambulators` | `GenPerambulatorHandler`, `Compute` | the generalized perambulators, and the ordinary ones of the same solves |
| `LAPH_CHECK_PERAMBULATORS` | `doLaphCheckPerambulators` | `PerambulatorHandler`, `Check` | checks perambulator files: the file matches, every record is there (no NaN) |
| `LAPH_MERGE_PERAMBULATORS` | `doLaphMergePerambulators` | `PerambulatorHandler`, `Merge` | copies the perambulators of several stubs into the files of one |

What the handlers compute, and the files, are described on
[perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler) and
[Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files); this page describes what the tasks themselves do.
The tags, their defaults and the error messages are on
[Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML).

## Overview

### LAPH_QUARK_PERAMBULATORS

`doLaphQuarkPerambulators(xmltask)`:

1. requires exactly one `<QuarkPerambulatorInfo>` among the children of `<Task>`
   (`Must have one <QuarkPerambulatorInfo> tag`) and reads from it the gauge configuration, the two smearings, the
   optional `<SmearedQuarkFileStub>`, the `<QuarkActionInfo>`, the `<FileListInfo>` and the `<InverterInfo>`, and the
   flags `<UpperSpinComponentsOnly/>` and `<ExtraSolutionChecks/>`;
2. reads from `<Task>` the optional `<Verbosity>` (passed to QUDA for this task), the flags `<PrintCoefficients/>` and
   `<ReportGflops/>`, and `<TestingMode>` ([below](#testing-mode));
3. prints a banner, the testing-mode notice if it is on, and the parameters;
4. creates the `PerambulatorHandler` in `Compute` mode; it checks the stub (only `{tsrc}` may be in it) and says so
   if `<MinFileNumber>` or `<MaxFileNumber>` was given (they are ignored);
5. gives it the `<ComputationSet>` (`setComputationSet`, which checks the source times, the batch sizes and the
   selection of source eigenvectors) and the inverter (`setInverter`);
6. prints the perambulator files of the stub that exist, one per source time, with their missing records
   (`outputFileList`), computes (`computePerambulators`), prints the list again, now with the files written by this
   run, and the time.

The handler loads the gauge field onto the GPU (unless one is there), computes the clover term, takes the LapH
eigenvectors from HostGlobal or, if they are not there, reads them from the files of `<SmearedQuarkFileStub>`
(`Could not load the LapH eigenvectors--computation cannot continue` without either), and frees the clover term at
the end. After the task the gauge field and the eigenvectors are in HostGlobal (eigenvectors read from files are put
there), and the gauge field is on the GPU. The perambulators go only to the files: one HDF5 file per source time, held
in memory while it is computed and written after each source spin
([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#the-computation)).

The task ends with `LAPH_PERAMBULATORS: ran successfully` even if some solves did not converge: their records are
missing, and running the same input again computes them
([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#convergence)). A rerun with
everything on file solves nothing (`these quark sinks already computed ... skip re-computing`).

### LAPH_GENER_PERAMBULATORS

`doLaphGenerPerambulators(xmltask)` follows the same plan, with these differences:

- **Two file lists.** The `<FileListInfo>` of the generalized perambulators must be a *direct* child of
  `<QuarkPerambulatorInfo>`, exactly once
  (`Must have one <FileListInfo> (generalized perambulator files) directly inside <QuarkPerambulatorInfo>`); the one of the ordinary perambulators sits inside `<PerambulatorFileListInfo>`,
  which is required
  (`Must have one <PerambulatorFileListInfo><FileListInfo>...</FileListInfo></PerambulatorFileListInfo> inside <QuarkPerambulatorInfo>: the ordinary perambulators are always computed alongside`). The task counts the
  direct children and opens the first list with the children-only search of
  [XMLHandler](https://github.com/Tag-E/quda_laph/wiki/xml_handler#the-two-subtree-constructors), because
  `FileListInfo(xml)` searches the whole block and would find both. The handler refuses two equal stubs.
- **`<UpperSpinComponentsOnly/>` is an error**: the method needs all four spins.
- **The `<ComputationSet>` is read before the handler is created**, exactly once
  (`Must have one <ComputationSet> tag`): the list of inserted Dirac matrices (`selectInsertionGammas`, the 16 defaults or, in testing mode, an
  `<InsertionGammas>` list) and the largest squared momentum of the current (`selectInsertionMomentumSqMax`) are part of
  the file headers, so the handler needs them when it opens the files.
- **Order of the calls**: the handler, `setPerambulatorFileList` (the ordinary files), `setComputationSet`,
  `setInverter`, the suffix map of the generalized and the list of the ordinary perambulator files
  (`outputPerambulatorFileList`), `computeGenPerambulators`, both again.
- It prints `All spin components used` and ends with `LAPH_GENER_PERAMBULATORS: ran successfully`.

The computation is described on
[perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#genperambulatorhandler). As
there, a source-leg solve that does not converge leaves records missing, while a sink-leg solve that does not
converge stops the run.

### LAPH_CHECK_PERAMBULATORS

`doLaphCheckPerambulators(xmltask)` reads the same blocks as the computing task, except the inverter and the
eigenvectors, then the flag `<VerboseOutput/>` and the optional `<LogFileStub>` (default `perambs_check`) from
`<Task>`. It creates a `PerambulatorHandler` in `Check` mode, gives it the `<CheckSet>` (`setChecks`) and calls
`doChecks`. Each `<Check>` names a source time and, optionally, source eigenvectors (all by default; a subset needs no
testing mode). Each check is done by one rank in turn, which reads the file of the source time alone and writes a log
per source spin, `<LogFileStub>_<n>.checklog`, $`{n = 0, 1, \dots}`$ (4 logs per check; 2 with
`<UpperSpinComponentsOnly/>`): `Checks OK`, or `Some checks FAILED` and, with `<VerboseOutput/>`, why (the file is
missing or does not match, or which records are missing, i.e. NaN). Missing records do not make the task fail: read
the logs. The task uses neither the GPU nor the eigenvectors.

### LAPH_MERGE_PERAMBULATORS

`doLaphMergePerambulators(xmltask)` reads the same blocks as the check task; the `<FileListInfo>` of
`<QuarkPerambulatorInfo>` is the output. After the banner it requires exactly one `<InputFileListInfos>` among the
children of `<Task>` (`Must have one <InputFileListInfos> tag`), takes every `<FileListInfo>` among its children (an
empty list merges nothing and succeeds), creates a `PerambulatorHandler` in `Merge` mode, and calls `mergeData` for
each input list in turn: for every source time whose input file exists, its computed entries go into the output file
of that source time. The headers of the inputs must agree with the parameters of the task. An entry already in the
output with another value stops the run, unless the output list is in overwrite mode
([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#check-and-merge)); equal entries
are fine, so merging twice changes nothing. The task uses neither the GPU nor the eigenvectors.

### Testing mode

The computing tasks compute the full set by default: all source eigenvectors (as upstream's
`LAPH_QUARK_PERAMBULATORS` already did when no selection was given) and, for the generalized perambulators, all
insertion times between source and sink and all 16 Dirac matrices. In this fork a subset needs the flag
`<TestingMode>` in `<Task>`; upstream accepted any subset.
`read_testing_mode` reads it:

| `<TestingMode>` | Result |
| --- | --- |
| absent | off |
| `true`, `yes`, `y`, `1`, or empty (`<TestingMode/>`) | on |
| `false`, `no`, `n`, `0` | off |
| anything else, e.g. `off` | `LAPH_QUARK_PERAMBULATORS: invalid value 'off' in <TestingMode>: use true or false` |
| given twice | `...: more than one <TestingMode> tag` |
| with child elements | `...: <TestingMode> must contain true or false` |

The value is case-insensitive, and blanks around it are ignored. Only a direct child of `<Task>` counts: a
`<TestingMode>` inside `<ComputationSet>` or `<QuarkPerambulatorInfo>` is ignored. When it is on,
`print_testing_mode_banner` prints a notice that cannot be missed in the log:

```text
 ###########################################################################
 #  LAPH_QUARK_PERAMBULATORS: TESTING MODE is ON
 #  Subsets of source LapH eigenvectors may be selected in the input,
 #  so the output files may NOT contain the full set.  Do not use this
 #  mode for production runs.
 ###########################################################################
```

The task only reads the flag; the handlers apply it to the selection tags
([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#the-full-set-and-testing-mode)).
The check and merge tasks do not read it.

## Input

Where each tag is looked for (an Info class reads its own block, whose tags are on its page):

| Tag | Tasks | Read by | Where it is looked for |
| --- | --- | --- | --- |
| `<QuarkPerambulatorInfo>` | all four | `xml_tag_count`, then a deep search | a direct child of `<Task>`, exactly once |
| `<GaugeConfigurationInfo>`, `<GluonStoutSmearingInfo>`, `<QuarkLaphSmearingInfo>` | all four | the Info classes | direct children of `<QuarkPerambulatorInfo>` |
| `<QuarkActionInfo>`, `<InverterInfo>` | all four; the inverter only in the computing tasks | the Info classes | anywhere inside `<QuarkPerambulatorInfo>`, exactly once |
| `<FileListInfo>` | quark, check, merge | `FileListInfo(xmlr)` | anywhere inside `<QuarkPerambulatorInfo>`, exactly once |
| `<FileListInfo>` | gener | `xml_tag_count`, children-only search | a direct child of `<QuarkPerambulatorInfo>`, exactly once |
| `<PerambulatorFileListInfo>` | gener | `xml_tag_count`, `FileListInfo(xmlr, "PerambulatorFileListInfo")` | a direct child of `<QuarkPerambulatorInfo>`, once, holding one `<FileListInfo>` at any depth |
| `<SmearedQuarkFileStub>` | quark, gener | `xmlreadif` | a direct child of `<QuarkPerambulatorInfo>` |
| `<ExtraSolutionChecks/>` | quark, gener | `xml_tag_count` | a direct child of `<QuarkPerambulatorInfo>`; only its presence counts |
| `<UpperSpinComponentsOnly/>` | all four (an error in gener) | `xml_tag_count` | a direct child of `<QuarkPerambulatorInfo>`; only its presence counts |
| `<ComputationSet>` | quark | a deep search | anywhere inside `<Task>`, exactly once |
| `<ComputationSet>` | gener | `xml_tag_count`, then a deep search | a direct child of `<Task>`, exactly once |
| `<CheckSet>` | check | a deep search | anywhere inside `<Task>`, exactly once |
| `<InputFileListInfos>` | merge | `xml_tag_count`, then `find_among_children("FileListInfo")` | a direct child of `<Task>`; its `<FileListInfo>` direct children of it |
| `<Verbosity>` | quark, gener | `xml_read_if` | a direct child of `<Task>` |
| `<PrintCoefficients/>`, `<ReportGflops/>` | quark, gener | `xml_tag_count` | a direct child of `<Task>`; only its presence counts |
| `<TestingMode>` | quark, gener | `read_testing_mode` | a direct child of `<Task>` |
| `<VerboseOutput/>` | check | `xml_tag_count` | a direct child of `<Task>`; only its presence counts |
| `<LogFileStub>` | check | `xmlreadif` | a direct child of `<Task>`; default `perambs_check` |

"Only its presence counts" means that the text is not read: `<ExtraSolutionChecks>no</ExtraSolutionChecks>` switches
the checks on. A flag in the wrong place is ignored without a message (a host test put `<ExtraSolutionChecks/>` into
`<Task>`: no checks). A missing or repeated block that is searched deep gives
`seek unique of tag ComputationSet failed: none or plural` (and so on). The tags of the blocks of tier 5 (`<ComputationSet>`, `<CheckSet>`) are on
[perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#input).

## Classes and functions

All in the namespace `LaphEnv`; the four tasks are declared in [tasks](https://github.com/Tag-E/quda_laph/wiki/tasks).

| Function | What it does |
| --- | --- |
| `void doLaphQuarkPerambulators(XMLHandler& xmltask)` | `LAPH_QUARK_PERAMBULATORS` ([above](#laph_quark_perambulators)). |
| `void doLaphGenerPerambulators(XMLHandler& xmltask)` | `LAPH_GENER_PERAMBULATORS` (this fork, [above](#laph_gener_perambulators)). |
| `void doLaphCheckPerambulators(XMLHandler& xmltask)` | `LAPH_CHECK_PERAMBULATORS` ([above](#laph_check_perambulators)). |
| `void doLaphMergePerambulators(XMLHandler& xmltask)` | `LAPH_MERGE_PERAMBULATORS` ([above](#laph_merge_perambulators)). |
| `static bool read_testing_mode(XMLHandler& xmltask, const string& taskname)` | This fork: the flag `<TestingMode>` ([above](#testing-mode)); errors name `taskname`. |
| `static void print_testing_mode_banner(const string& taskname, const string& what)` | This fork: the notice of testing mode; `what` names the subsets allowed. |

## Usage

The main program calls the tasks by their `<Name>`
([quda_laph](https://github.com/Tag-E/quda_laph/wiki/quda_laph#the-task-loop)). The heart of
`LAPH_QUARK_PERAMBULATORS`:

```cpp
 bool testing_mode=read_testing_mode(xmltask,"LAPH_QUARK_PERAMBULATORS");
 ...
 PerambulatorHandler Q(gaugeinfo,gSmear,qSmear,quark,files,
                       smeared_quark_filestub,upper_spin_only,mode);
 XMLHandler xmlcmp(xmltask,"ComputationSet");
 Q.setComputationSet(xmlcmp,testing_mode);
 Q.setInverter(invinfo);
 Q.outputFileList();
 Q.computePerambulators(extra_soln_check,print_coeffs,report_gflops);
 Q.outputFileList();
```

and of `LAPH_MERGE_PERAMBULATORS`:

```cpp
 list<XMLHandler> infxmls=xmlinf.find_among_children("FileListInfo");
 ...
 for (list<FileListInfo>::iterator it=inflos.begin();it!=inflos.end();++it){
    Q.mergeData(*it);}
```

The list of files in the log, after the computation:

```text
Perambulator files AFTER the computation:

Perambulator files of the stub /path/to/out/perambs_n1:
  source time 0: /path/to/out/perambs_n1_tsrc0.h5 (complete)
  source time 12: /path/to/out/perambs_n1_tsrc12.h5 (complete)
```

## Notes

- **`<UpperSpinComponentsOnly/>` must not be used.** In `LAPH_QUARK_PERAMBULATORS` it makes QUDA write past the
  array that receives the projection, which corrupts memory and the records
  ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#notes)); the generalized task
  refuses it, and the check and merge tasks only pass it on to the handler, for files that have two spins.
- **Labels.** `LAPH_QUARK_PERAMBULATORS` prints `LAPH_PERAMBULATORS: total time` and
  `LAPH_PERAMBULATORS: ran successfully`, a name that no task has; search the log for that.
- **The merge task stopped the program on a duplicate record** with the binary files (an `IOMap` exception that
  nothing caught), and left the output files incomplete. With the HDF5 files, equal entries are fine, a different
  value stops the run with a message, and every output file is written whole ([above](#laph_merge_perambulators)).
- **A configuration other than the first in the same run** uses the gauge field already on the GPU, unless a
  `SMEAR_QUARK_FIELD` in between freed it: the perambulators would then be computed on the wrong configuration without
  any message ([gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler#notes)).
  Use one configuration per run.
- **Upstream comments.** The merge banner shows a `<SmearedQuarkFileStub>`, which the merge does not read, and its loop
  is introduced by `// now do the checks!`. (The banners showed `<FileListInfo>/path/quark_perambs_1</FileNameStub>`,
  which is not valid XML, until the HDF5 change rewrote these examples.)

## Origin

- **Author.** Colin Morningstar wrote the ordinary, check and merge tasks for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph): `LAPH_QUARK_PERAMBULATORS` in
  [2ad84cb](https://github.com/cosmon-collaboration/quda_laph/commit/2ad84cb) (November 2024), the check and merge tasks
  and the multi-source inverter in [2379c2c](https://github.com/cosmon-collaboration/quda_laph/commit/2379c2c) (April
  2025); [08680f2](https://github.com/cosmon-collaboration/quda_laph/commit/08680f2) (June 2025) removed a line of the
  check banner. `LAPH_GENER_PERAMBULATORS` and the testing-mode helpers were written for this fork by its maintainer,
  [Tag-E](https://github.com/Tag-E); the titles of the commits that created the task and its ordinary perambulators
  say that their code was written by Claude, an AI tool ([below](#origin)).
- **Changes in this fork.**
  - *The merge task works.* Upstream's merge looked for a `<CheckSet>` and passed it to `setChecks`, which accepts only
    a handler in `Check` mode, while its handler is in `Merge` mode. Every merge therefore stopped: without a
    `<CheckSet>` (as in its banner) with `Error on Task N: seek unique of tag CheckSet failed: none or plural`, with one
    with `Cannot setChecks in PerambulatorHandler unless in check mode`. This was so since the task appeared in 2379c2c.
    Commit [0d85cd0](https://github.com/Tag-E/quda_laph/commit/0d85cd0) (August 2026) commented the two lines out; the
    merge reads no `<CheckSet>` now.
  - *`LAPH_GENER_PERAMBULATORS`*: [49eb768](https://github.com/Tag-E/quda_laph/commit/49eb768) (September 2026, "Add
    LAPH_GENER_PERAMBULATORS task for generalized perambulators (Claude - not yet revised)") created the task;
    [beacecc](https://github.com/Tag-E/quda_laph/commit/beacecc) (November 2026, "... (by Claude, not yet checked)")
    added `<PerambulatorFileListInfo>` and the ordinary perambulators; [5a27c74](https://github.com/Tag-E/quda_laph/commit/5a27c74)
    the defaults and testing mode; [bf5e69b](https://github.com/Tag-E/quda_laph/commit/bf5e69b) the suffix maps after
    the computation; [5bec64d](https://github.com/Tag-E/quda_laph/commit/5bec64d) the momenta of the current. Why:
    three-point functions need generalized perambulators, and the same solves give the ordinary perambulators.
  - *Testing mode* in `LAPH_QUARK_PERAMBULATORS`: `read_testing_mode`, `print_testing_mode_banner` and the argument of
    `setComputationSet`, in 5a27c74 (November 2026). Why: the perambulators of production runs must be complete; a
    subset is for tests. A run that stops is restarted with the same input instead of being split by eigenvectors, as
    upstream's banner had advised.
  - *Suffix maps*: a label before the first printout and the second printout after the computation, in bf5e69b
    (November 2026). Why: the file names did not say which source time a file holds. With the HDF5 files (December
    2026) the source time is in the file name, and the two printouts list the files of the stub, with their missing
    records (`outputFileList`); `LAPH_GENER_PERAMBULATORS` still prints the suffix map of its generalized files.
  - *HDF5 files* (December 2026): the banners, the printouts and the merge and check semantics described above; the
    examples of the banners show the `<FileListInfo>` without the suffix range.
  - *Comments*: one-line comments in [f6d3960](https://github.com/Tag-E/quda_laph/commit/f6d3960) (July 2026), the
    banner paragraphs of each change above, and the include paths of the move into tier folders,
    [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1). `LAPH_CHECK_PERAMBULATORS` is otherwise as upstream.
- **How this was checked.** With the comments removed and the include paths written the same way, the file differs
  from that of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b) only by the changes listed above (and
  the two `#include` lines they need). On a computer without GPU, the four tasks were run whole through the real main
  program, with QUDA replaced by stand-ins ([Tier 6](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver#origin)):
  every message and flag of the tables above, the file counts, reruns, a merge of two lists checked afterwards with
  `LAPH_CHECK_PERAMBULATORS`, and upstream's merge (with the two lines restored), which stopped with each of the two
  messages above. With the HDF5 files: the files and their attributes, the checkpoints, a job killed after some solves
  and run again (the same file as an uninterrupted run), merges of partial files and of conflicting ones, and the check
  logs of incomplete and foreign files. The values
  computed by the handlers were checked by the tests of tier 5
  ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#validation)). On the cluster,
  `LAPH_GENER_PERAMBULATORS` has been run on one configuration (the solves converge, the files are written, the values
  are not yet checked); the merge task has not been run there since 0d85cd0.
