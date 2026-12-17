**[Tier 6: Tasks and main driver](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver)** · files: [`source/tier6_tasks/task_smear_gauge_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_smear_gauge_field.cc)

> **Origin:** upstream code by Colin Morningstar. This fork has only added comments ([details](#origin)).

The task `SMEAR_GAUGE_FIELD`: it stout-smears the gauge field of one configuration with QUDA, keeps the smeared field
in [HostGlobal](https://github.com/Tag-E/quda_laph/wiki/host_global) for the tasks that follow, and writes it to a file
if asked. The LapH eigenvectors (task `SMEAR_QUARK_FIELD`) are computed from this smeared field.

## Overview

`doSmearGaugeField(xmltask)` receives the `<Task>` element of the input file and:

1. reads the `<GaugeConfigurationInfo>` and the `<GluonStoutSmearingInfo>`
   ([gauge_configuration_info](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info),
   [field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info)), the optional file name
   `<SmearedGaugeFileName>` and the optional flag `<RemoveUnsmearedGaugeField/>`;
2. prints a banner and the two Info blocks;
3. creates a [GluonSmearingHandler](https://github.com/Tag-E/quda_laph/wiki/gluon_smearing_handler) in write mode and
   calls `computeSmearedGaugeField()`, which reads the configuration into HostGlobal, loads it onto the GPU, has QUDA
   smear it (only the spatial links), copies the result into HostGlobal (freeing the unsmeared links on the GPU
   meanwhile and loading them again afterwards, unless the flag is given), writes the file if a name was given, and
   frees the smeared field on the GPU ([gluon_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/gluon_smearing_handler#computing-the-smeared-field));
4. prints the time and `SMEAR_GAUGE_FIELD task: ran successfully`.

What the task leaves behind for the next tasks of the run:

| Case | HostGlobal | GPU | File |
| --- | --- | --- | --- |
| normal | the gauge field and the smeared field | the gauge field | written if `<SmearedGaugeFileName>` is given |
| normal, with `<RemoveUnsmearedGaugeField/>` | the smeared field (the gauge field is read again by the task that needs it) | nothing | written if `<SmearedGaugeFileName>` is given |
| HostGlobal already holds this smeared field (an earlier task) | unchanged | unchanged | not written, even if named and missing |
| the file of `<SmearedGaugeFileName>` exists | unchanged (nothing is read or computed) | unchanged | left as it is, header not checked; the log says `already exists` |

In the last case a later `SMEAR_QUARK_FIELD` must read the file, so it needs the same `<SmearedGaugeFileName>`. The
smeared field stays in host memory until a `SMEAR_QUARK_FIELD` has used it.

## Input

```xml
<Task>
   <Name>SMEAR_GAUGE_FIELD</Name>
   <GaugeConfigurationInfo> ... </GaugeConfigurationInfo>
   <GluonStoutSmearingInfo> ... </GluonStoutSmearingInfo>
   <SmearedGaugeFileName>/path/smeared_gauge_cfg1</SmearedGaugeFileName>   (optional)
   <RemoveUnsmearedGaugeField/>                                            (optional)
</Task>
```

| Tag | Read by | Where it is looked for |
| --- | --- | --- |
| `<GaugeConfigurationInfo>` | `GaugeConfigurationInfo(xmltask)` | a direct child of `<Task>` |
| `<GluonStoutSmearingInfo>` | `GluonSmearingInfo(xmltask)` | a direct child of `<Task>` |
| `<SmearedGaugeFileName>` | `xmlreadif` | a direct child of `<Task>` |
| `<RemoveUnsmearedGaugeField/>` | `xml_tag_count` (a flag: present or not) | anywhere in `<Task>` |

The defaults, the accepted values and the error messages are on
[Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#smear_gauge_field). The task reads
no other tag: a `<Verbosity>` in it has no effect.

## Classes and functions

| Function | What it does |
| --- | --- |
| `void doSmearGaugeField(XMLHandler& xmltask)` | The task, as above; declared in [tasks](https://github.com/Tag-E/quda_laph/wiki/tasks), in the namespace `LaphEnv`. |

## Usage

The main program calls it for a `<Task>` whose `<Name>` is `SMEAR_GAUGE_FIELD`
([quda_laph](https://github.com/Tag-E/quda_laph/wiki/quda_laph#the-task-loop)). The core of the function:

```cpp
 GaugeConfigurationInfo gaugeinfo(xmltask);
 GluonSmearingInfo smear(xmltask);
 string smeared_filename;
 xmlreadif(xmltask,"SmearedGaugeFileName",smeared_filename,"SMEAR_GAUGE_FIELD");
 bool remove_unsmeared=(xml_tag_count(xmltask,"RemoveUnsmearedGaugeField")>0);
 ...
 GluonSmearingHandler G(smear,gaugeinfo,smeared_filename,false);
 G.computeSmearedGaugeField(remove_unsmeared);
```

The typical sequences of tasks are on
[Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#sequences-of-tasks).

## Notes

- **The comments say that the smeared field stays on the GPU.** The banner ("The smeared gauge remains in the gpu
  device memory after this task") and a comment above `computeSmearedGaugeField()` say so; the handler frees it on the
  GPU at the end of the computation. After the task, the smeared field is in HostGlobal only (unless the file existed),
  and the unsmeared gauge field is on the GPU. A host test with QUDA replaced by a stand-in that logs its calls showed
  this order of calls.
- **A repeated `<SmearedGaugeFileName>` is ignored without a message**, and then no file is written: `xmlreadif` reads
  a tag only if it is there exactly once. An empty tag stops the run with `Error on Task N: err`.
- **Another configuration in the same run** is smeared from the gauge field already on the GPU, the one of the first
  configuration, because the gauge field is loaded only if the GPU holds none
  ([gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler#notes)). A host
  test showed it: in a run with two `SMEAR_GAUGE_FIELD` tasks for configurations 1 and 2, configuration 2 was read
  into HostGlobal and smeared from the field of configuration 1, and loaded onto the GPU only afterwards (when the
  handler loads the unsmeared links again after copying the smeared field back); in a run of the usual three tasks for each configuration, the eigenvectors of configuration 2 were computed
  from the smeared field of configuration 1. Use one configuration per run
  ([Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#one-configuration-per-run)).
- **The existing file is not checked** when the task finds it; a later `SMEAR_QUARK_FIELD` that reads it compares its
  header with the input and stops if they differ.

## Origin

- **Author.** Colin Morningstar wrote the task for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). A first version is in the first
  commit of upstream, [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c) (July 2024, in
  `testing/`); the present one dates from [2ad84cb](https://github.com/cosmon-collaboration/quda_laph/commit/2ad84cb)
  (November 2024), with the move to HostGlobal in [01534f9](https://github.com/cosmon-collaboration/quda_laph/commit/01534f9)
  (January 2025).
- **Ported from upstream.** The flag `<RemoveUnsmearedGaugeField/>`, with the lines of the banner that describe it, as
  in commit [cd1b5e7](https://github.com/cosmon-collaboration/quda_laph/commit/cd1b5e7) of upstream's `sparse_grid`
  branch (John Bulava, November 2026).
- **Changes in this fork.** Comments: one-line comments in
  [f6d3960](https://github.com/Tag-E/quda_laph/commit/f6d3960) (July 2026), the path of the `#include` lines in the
  move into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), and the banner's sentence on
  the file, which is an HDF5 file since December 2026 (with the `#include` of `laph_stdio.h` and `utils.h`, which
  came through the binary data handlers before).
- **How this was checked.** With the comments removed and the include paths written the same way, the file is
  identical to that of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), apart from the ported lines. The
  behaviour described above was run on
  a computer without GPU: the sources of tiers 1 to 6 in a serial build, with the real main program, and QUDA replaced
  by stand-ins written from its source, which log the calls that load and free fields on the "GPU"
  ([Tier 6](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver#origin)).
