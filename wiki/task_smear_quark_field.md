**[Tier 6: Tasks and main driver](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver)** · files: [`source/tier6_tasks/task_smear_quark_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_smear_quark_field.cc)

> **Origin:** upstream code by Colin Morningstar. This fork has added the tag `<LaphEigenvaluesFileName>`, which
> writes the LapH eigenvalues to a file, and comments ([details](#origin)).

The task `SMEAR_QUARK_FIELD`: it computes the LapH eigenvectors, the lowest $`{N_\mathrm{ev}}`$ eigenvectors of minus
the gauge-covariant Laplacian on every time slice, built from the stout-smeared gauge field. It keeps them in
[HostGlobal](https://github.com/Tag-E/quda_laph/wiki/host_global) for the perambulator tasks of the same run, and
writes them, and in this fork their eigenvalues, to files if asked
([Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH)).

## Overview

`doSmearQuarkField(xmltask)` receives the `<Task>` element and:

1. reads the `<GaugeConfigurationInfo>`, the `<GluonStoutSmearingInfo>`, the optional `<SmearedGaugeFileName>`, the
   `<QuarkLaphSmearingInfo>`, the optional `<SmearedQuarkFileStub>`, the optional `<LaphEigenvaluesFileName>`
   ([below](#the-eigenvalue-file-name)) and the `<LaphEigenSolverInfo>`
   ([laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info));
2. if the task has a `<Verbosity>`, passes it to QUDA for this task; the main program restores the level of the run
   after the task ([verbosity_info](https://github.com/Tag-E/quda_laph/wiki/verbosity_info));
3. notes whether `<PrintEigenvalues/>` is there;
4. prints a banner, the Info blocks and the file names;
5. creates a [QuarkSmearingHandler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler) in write mode
   with the stub, and calls `computeLaphEigenvectors(solver, smeared_gauge_file, print_eigvals, eigvals_file)`
   ([the eigensolve](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigensolve));
6. prints the time and `SMEARED_QUARK_FIELD task: ran successfully` (sic: the label has an extra `ED`).

The handler takes the smeared field from HostGlobal or, if it is not there, reads the file of
`<SmearedGaugeFileName>`; without either the run stops (`Unable to get the smeared gauge field: cannot continue`).
What the task leaves behind:

| Case | HostGlobal | GPU | Files |
| --- | --- | --- | --- |
| normal | the gauge field and the eigenvectors; the smeared field is removed | nothing: the smeared and the gauge field are freed | the HDF5 eigenvector file (with the eigenvalues) if a stub is given; the HDF5 eigenvalue file if `<LaphEigenvaluesFileName>` is given |
| the eigenvector file of the stub exists | unchanged: no eigenvectors are added, and a smeared field put there by `SMEAR_GAUGE_FIELD` stays | unchanged | none; if an eigenvalue file was asked for, a warning that none is written (or, if the file exists and matches, a note that it is left untouched) |

After the second case, the perambulator tasks must read the eigenvectors with their own `<SmearedQuarkFileStub>`.
Both cases were run in a host test ([Origin](#origin)).

### The eigenvalue file name

The tag `<LaphEigenvaluesFileName>` (this fork) is read by the task, which hands the name to the handler; what the
handler does with it (when the file is written, when it is refused, its format) is described on
[quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigenvalue-file-this-fork).
The task itself:

- refuses the tag given twice: `SMEAR_QUARK_FIELD: the tag <LaphEigenvaluesFileName> may appear at most once`
  (`xmlreadif`, which reads the other file names, would ignore a repeated tag without a message);
- turns the bare `err` of an empty tag into
  `SMEAR_QUARK_FIELD: could not read a file name from <LaphEigenvaluesFileName> (empty tag?): give a file name, or remove the tag`;
- cleans the name with `tidyNameOfFile`, like every file name of the code: blanks at both ends are removed, and a name
  that starts with `NOM_` counts as no name, which the log notes
  (`Note: <LaphEigenvaluesFileName> is empty: no eigenvalue file will be written`);
- prints `LapH eigenvalues file name = ...`.

The two refusals stop the run before anything is computed.

## Input

```xml
<Task>
   <Name>SMEAR_QUARK_FIELD</Name>
   <GaugeConfigurationInfo> ... </GaugeConfigurationInfo>
   <GluonStoutSmearingInfo> ... </GluonStoutSmearingInfo>
   <SmearedGaugeFileName>/path/smeared_gauge_cfg1</SmearedGaugeFileName>      (optional)
   <QuarkLaphSmearingInfo> ... </QuarkLaphSmearingInfo>
   <SmearedQuarkFileStub>/path/laph_eigvecs_cfg1</SmearedQuarkFileStub>      (optional)
   <LaphEigenvaluesFileName>/path/laph_eigvals_cfg1</LaphEigenvaluesFileName>  (optional, this fork)
   <LaphEigenSolverInfo> ... </LaphEigenSolverInfo>
   <Verbosity>low</Verbosity>                                                (optional)
   <PrintEigenvalues/>                                                       (optional)
</Task>
```

| Tag | Read by | Where it is looked for |
| --- | --- | --- |
| `<GaugeConfigurationInfo>`, `<GluonStoutSmearingInfo>`, `<QuarkLaphSmearingInfo>`, `<LaphEigenSolverInfo>` | the constructors of the Info classes | a direct child of `<Task>` |
| `<SmearedGaugeFileName>`, `<SmearedQuarkFileStub>` | `xmlreadif` | a direct child of `<Task>` |
| `<LaphEigenvaluesFileName>` | `xml_tag_count`, then `xmlreadif` | a direct child of `<Task>` |
| `<Verbosity>` | `xml_read_if` ([verbosity_info](https://github.com/Tag-E/quda_laph/wiki/verbosity_info)) | a direct child of `<Task>` |
| `<PrintEigenvalues/>` | `xml_tag_count` | a direct child of `<Task>`; only its presence counts |

The defaults, accepted values and error messages are on
[Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#smear_quark_field).

## Classes and functions

| Function | What it does |
| --- | --- |
| `void doSmearQuarkField(XMLHandler& xmltask)` | The task, as above; declared in [tasks](https://github.com/Tag-E/quda_laph/wiki/tasks), in the namespace `LaphEnv`. |

## Usage

The main program calls it for a `<Task>` named `SMEAR_QUARK_FIELD`. The core of the function:

```cpp
 QuarkSmearingHandler Q(gsmear,gaugeinfo,qsmear,smeared_quark_filestub,false);
 Q.computeLaphEigenvectors(eigsolveinfo,smeared_gauge_filename,print_eigvals,
                           laph_eigvals_filename);
```

The perambulator tasks of the same run find the eigenvectors in HostGlobal; a later job finds them in the files, if
it gives the same stub to `SMEAR_QUARK_FIELD` (which then skips the eigensolve) and to the perambulator task
([Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#sequences-of-tasks)).

## Notes

- **A second `SMEAR_QUARK_FIELD` in the same run can fail** on the same configuration: the first frees the gauge
  field on the GPU but leaves it in HostGlobal, so the second does not load it again, and QUDA's eigensolver stops,
  unless a task in between loaded the gauge field again (a perambulator task, `SMEAR_GAUGE_FIELD`) or the second finds
  its eigenvector file and skips the eigensolve
  ([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#notes)). The smeared field
  is gone from memory too, so the second would also need `<SmearedGaugeFileName>`. A host test ran
  `SMEAR_GAUGE_FIELD`, `SMEAR_QUARK_FIELD`, `SMEAR_QUARK_FIELD` (the second with the smeared-field file): the third
  task stopped in the stand-in of QUDA's check, `Precise gauge field doesn't exist`. Compute all the eigenvectors a
  run needs in one task.
- **`<PrintEigenvalues>` is a flag**: `<PrintEigenvalues>false</PrintEigenvalues>` prints them too, and a
  `<PrintEigenvalues/>` inside `<LaphEigenSolverInfo>` is ignored (both seen in a host test).
- **Repeated or empty tags.** A repeated `<SmearedGaugeFileName>` or `<SmearedQuarkFileStub>` is ignored without a
  message (and then no eigenvector file is written); an empty one stops the run with `Error on Task N: err`. Only
  `<LaphEigenvaluesFileName>` has the clearer messages of [above](#the-eigenvalue-file-name).
- **The eigenvector file and the configuration.** The file is read back without comparing the gauge configuration
  ([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#notes)): put the
  configuration number into the stub.
- **Upstream comments.** The banner says that the eigenvectors are "removed from the gpu device memory"; quda_laph
  never keeps them on the GPU (QUDA's eigensolver writes them into host memory), and what is freed after the eigensolve
  are the gauge field and the smeared field.

## Origin

- **Author.** Colin Morningstar wrote the task for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). A first version is in the first
  commit of upstream, [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c) (July 2024, in
  `testing/`); the present one dates from [2ad84cb](https://github.com/cosmon-collaboration/quda_laph/commit/2ad84cb)
  (November 2024); January 2025 brought HostGlobal ([01534f9](https://github.com/cosmon-collaboration/quda_laph/commit/01534f9)),
  `<PrintEigenvalues/>` and the `<Verbosity>` of the task, until then read inside `<LaphEigenSolverInfo>`
  ([d18f22c](https://github.com/cosmon-collaboration/quda_laph/commit/d18f22c)).
- **Changes in this fork.**
  - *`<LaphEigenvaluesFileName>`*, commit [54bb727](https://github.com/Tag-E/quda_laph/commit/54bb727) (December 2026):
    the reading of the tag ([above](#the-eigenvalue-file-name)), its printout, and the fourth argument of
    `computeLaphEigenvectors`. Why: the eigenvalues were only printed; the file keeps them next to the eigenvectors.
  - *HDF5 files* (December 2026): the banner describes the HDF5 eigenvector and eigenvalue files instead of the
    binary ones (the upstream sentence on the eigenvector "file(s)" included), and the file includes `laph_stdio.h` and
    `utils.h` itself (they came through the binary data handlers before). The code of the task did not change.
  - *Comments*: one-line comments in [f6d3960](https://github.com/Tag-E/quda_laph/commit/f6d3960) (July 2026), the
    banner paragraph of the eigenvalue file in 54bb727, and the include paths of the move into tier folders,
    [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1).
- **How this was checked.** With the comments removed and the include paths written the same way, the file differs
  from that of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b) only by the lines of the eigenvalue
  file name and the two `#include` lines. The design note of 54bb727 ([Development](https://github.com/Tag-E/quda_laph/wiki/Development#the-forks-design-notes)) records a unit test of the tag parsing (absent,
  normal, blanks, empty, `NOM_`, repeated, together with a stub). For these pages the task was run again whole, on a
  computer without GPU, through the real main program with QUDA replaced by stand-ins
  ([Tier 6](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver#origin)): every message above, the
  eigenvector and eigenvalue files, the skip case, the flags and the second eigensolve. The eigenvalue file has not yet
  been compared on the cluster with the eigenvalues that QUDA prints.
