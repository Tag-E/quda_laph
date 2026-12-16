**[Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)** · files: [`source/tier5_handlers/quark_smearing_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.h), [`source/tier5_handlers/quark_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.cc)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software. This fork has added
> the file of the LapH eigenvalues, `<LaphEigenvaluesFileName>`, and comments ([details](#origin)).

The class `QuarkSmearingHandler` computes the LapH eigenvectors with QUDA (task `SMEAR_QUARK_FIELD`): the lowest
$`{N_\mathrm{ev}}`$ eigenvectors of minus the gauge-covariant spatial Laplacian, on every time slice. It keeps them in
[HostGlobal](https://github.com/Tag-E/quda_laph/wiki/host_global), writes them to files if asked, and gives them to the
perambulator tasks, from memory or from those files. In this fork it can also write the eigenvalues to a file of their
own ([below](#the-eigenvalue-file-this-fork)).

## Overview

A handler is made for one gluon smearing, one gauge configuration and one quark smearing
([field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info),
[gauge_configuration_info](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info)), with a file stub that
may be empty, in write mode (to compute) or read mode (to get the eigenvectors).

### The eigensolve

`computeLaphEigenvectors(solver, smeared_gauge_file, print_eigvals, eigvals_file)`, in write mode:

1. returns at once if one of the files `<stub>_level.0`, ..., `<stub>_level.<N-1>` exists (`file ... already exists:`
   ` ... will not overwrite so computation aborted`): nothing is computed, and nothing is put into HostGlobal;
2. checks the eigenvalue file, if one is asked for ([below](#the-eigenvalue-file-this-fork));
3. if the gauge configuration is not in HostGlobal, loads it onto the GPU ("THIS IS A HACK UNTIL QUDA IS CHANGED":
   QUDA's eigensolver requires a gauge field on the GPU, although its Laplace operator uses the smeared one);
4. gets the smeared field from HostGlobal or from `smeared_gauge_file`, and loads it into QUDA
   ([gluon_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/gluon_smearing_handler#getting-the-smeared-field));
   without it the run stops (`Unable to get the smeared gauge field: cannot continue`);
5. runs QUDA's `eigensolveQuda` with the parameters of
   [LaphEigenSolverInfo](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info#from-xml-to-quda): the thick-restarted
   Lanczos method of QUDA for the three-dimensional Laplace operator (`QUDA_EIG_TR_LANCZOS_3D`, block size 1), which
   solves all time slices at once, for the smallest eigenvalues. QUDA writes the eigenvectors directly into the
   fields of HostGlobal;
6. applies the phase convention ([below](#the-phase-convention)), prints the eigenvalues if asked
   (`<PrintEigenvalues/>`), checks the eigenvectors on the host if `<CheckSolution/>` is set;
7. writes the eigenvalue file, then the eigenvector files, if asked;
8. removes the smeared field from HostGlobal and from the GPU, and frees the gauge field on the GPU ("THIS IS A HACK:
   QUDA LAPH EV SOLVER might be screwing things up so undo").

The start vector of the Lanczos method is a constant field for `<StartingVectorType>equal_components` and a zero
field otherwise; QUDA replaces a zero vector with uniform noise from a fixed seed (1234 in QUDA's `develop` branch),
so `random` is reproducible.

### The eigenvalues

QUDA's Laplace operator is $`{-\Delta/6}`$: QUDA returns $`{\lambda/6}`$ for each eigenvalue $`{\lambda}`$ of
$`{-\Delta}`$ ([field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops#the-host-operators),
[laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info#the-chebyshev-acceleration)). The code
multiplies by 6 where it prints or stores them. QUDA returns $`{N_\mathrm{ev} \times L_t}`$ values, those of time
slice $`{t}`$ at positions $`{t\,N_\mathrm{ev} + k}`$, $`{k = 0, \dots, N_\mathrm{ev}-1}`$, normally in increasing order (not enforced); with
`<PrintEigenvalues/>` they are printed as

```text
Eigenvalues of -Laplacian:
 eigenvalue[  0](t=  0) =    0.xxxxxxxxxxxxxxx
```

### The phase convention

An eigenvector is defined up to a phase on each time slice. The code fixes it: on every time slice, each eigenvector
is multiplied by the phase that makes its color component 0 at the spatial site $`{(0,0,0)}`$ real and positive. If
that component is smaller than $`{10^{-12}}`$ in modulus ($`{10^{-8}}`$ in single precision), the run stops
(`problem applying phase convention: 0-th color component at site (0,0,0) has very small magnitude`). The ranks that
hold the site $`{(0,0,0)}`$ of each time slice compute the phases and send them to the other ranks of that slice.
The perambulators depend on these phases; their eigenvalues do not.

### The eigenvector files

With a stub, eigenvector $`{k}`$ (all its time slices, one color-vector
[lattice field](https://github.com/Tag-E/quda_laph/wiki/latt_field)) is written to the file `<stub>_level.<k>`, file
ID `Laph--SmearedQuarkLevelFile`, one record with key $`{k}`$
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#the-files)). The header holds the gluon smearing,
the gauge configuration, the quark smearing and the level.

In read mode, `queryLaphEigenvectors()` and `getLaphEigenvectors()` take the eigenvectors from HostGlobal or, if they
are not there and the handler has a stub, read all $`{N_\mathrm{ev}}`$ files. The header check compares the gluon
smearing, the quark smearing (the number of eigenvectors exactly) and the level, **not** the gauge configuration
([Notes](#notes)); a file that does not match stops the run, through the data handler of
[tier 3](https://github.com/Tag-E/quda_laph/wiki/data_io_handler). Without a stub and without eigenvectors in memory,
the perambulator tasks stop with `Could not load the LapH eigenvectors--computation cannot continue`.

### The eigenvalue file (this fork)

With `<LaphEigenvaluesFileName>` in the task `SMEAR_QUARK_FIELD`, the eigenvalues are written to one file of that
name, independent of the eigenvector stub: either may be given without the other. The file is an IOMap file
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#the-files)): file ID
`Laph--SmearedQuarkEigenvalues`, header `<LaphEigenvalues>` with the gluon smearing, the gauge configuration and the
quark smearing, and one record per level $`{k}`$ holding the $`{L_t}`$ eigenvalues $`{\lambda_k(t)}`$ of
$`{-\Delta}`$, in lattice units (as `std::vector<double>`, little-endian). Record $`{k}`$ belongs to the eigenvector
file `<stub>_level.<k>`.

The file is never overwritten. What happens is decided before the eigensolve, by the primary rank, and sent to all:

| Situation | Eigensolve | Eigenvalue file |
| --- | --- | --- |
| no tag | as before | none |
| an eigenvector file `<stub>_level.<k>` exists | skipped (the old rule) | not written; a `WARNING` explains that the eigenvalues come only from an eigensolve; an existing eigenvalue file is left alone, with a note if it matches |
| the name is that of the smeared gauge file or of an eigenvector file, a directory, ends with `/`, or its directory is missing, not a directory or not writable | not started | the run stops with a message that says which |
| the file exists and matches this task (same configuration, smearing and $`{N_\mathrm{ev}}`$) | runs | left alone; `WARNING ... probably holds these eigenvalues already` |
| the file exists but is incomplete, of another configuration or smearing, or not an eigenvalue file, **with** an eigenvector stub | not started | the run stops (`unusable existing LapH eigenvalue file`): going on would write eigenvector files without valid eigenvalues, and later runs would skip the eigensolve |
| the same, **without** a stub | runs | not written; `WARNING ... the eigenvalues of this run will NOT be saved` |
| otherwise | runs | written after the eigensolve, before the eigenvector files |

"Matches" uses `operator==` of the Info classes, so the file name and format of the configuration are not compared
([Tier 4](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata#comparisons)). An incomplete file is one
whose record map was never written (the 8 bytes at byte 33 are zero:
[Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#complete-and-incomplete-files)). The eigenvalues
are written before the eigenvector files on purpose: a failed write then leaves no eigenvector file, and the next run
does the eigensolve again. No code of quda_laph reads the file back; the readers of
[Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#reading-the-files) do.

Why: the eigenvalues were only printed (`<PrintEigenvalues/>`); the file keeps them next to the eigenvectors, for
checks of the smearing and for analyses, at almost no cost ($`{N_\mathrm{ev} L_t}`$ numbers, about 1 MB for
$`{N_\mathrm{ev} = 768}`$, $`{L_t = 192}`$, against terabytes of eigenvectors). The perambulators do not use them; the
file shows:

- **the real cutoff.** The code keeps a fixed number of eigenvectors, and
  `<LaphSigmaCutoff>` is only a label ([field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info#the-laph-smearing));
  the smallest and the largest $`{\lambda_{N_\mathrm{ev}-1}(t)}`$ over the time slices say which cutoff the chosen
  $`{N_\mathrm{ev}}`$ corresponds to, on each configuration;
- **the margin of the Chebyshev window.** `<CutoffEigenvalue>`, in the same units, should lie just above the largest
  $`{\lambda_{N_\mathrm{ev}-1}(t)}`$ ([laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info#the-chebyshev-acceleration));
- **the input of a smooth smearing profile** $`{f(\lambda)}`$, a Gaussian for example, in place of the sharp projector,
  which needs $`{\lambda_k(t)}`$ for every mode and time slice;
- **the fluctuations of the spectrum** over the time slices and the configurations, and how it changes with the stout
  smearing.

**Validation.** On the host, a test program built on the sources of tiers 1 to 5, with QUDA's eigensolver replaced by
a stand-in that returns known values in QUDA's layout, checked the file (the factor 6, the layout, the header), every
row of the table above, the message of the printout and the incomplete-file detection. It has not yet been checked on
the cluster. A run on a small lattice with `<SmearedQuarkFileStub>`, `<LaphEigenvaluesFileName>`,
`<PrintEigenvalues/>` and `<CheckSolution/>` can check:
the same numbers as the printout; agreement, to the tolerance of the solver, with the values that `<CheckSolution/>`
computes on the host; increasing values on every time slice; $`{\lambda_{N_\mathrm{ev}-1}(t)}`$ below
`<CutoffEigenvalue>`; eigenvectors of norm 1 on every time slice (read with a script); and the same file from a run
with another layout of the ranks.

## Classes and functions

`QuarkSmearingHandler` is in the namespace `LaphEnv`; it cannot be copied.

| Member | What it does |
| --- | --- |
| `QuarkSmearingHandler(gsmear, gauge, qsmear, stub, read_mode=true)`, `setInfo(...)` | A handler; a stub beginning with `NOM_` counts as empty. |
| `void computeLaphEigenvectors(solver, smeared_gauge_file, print_eigvals, eigvals_file="")` | The eigensolve ([above](#the-eigensolve)); in read mode the run stops. `eigvals_file` is the fork's addition. |
| `bool queryLaphEigenvectors()` | True if the eigenvectors are in HostGlobal or could be read from the files. |
| `const std::vector<LattField>& getLaphEigenvectors()` | The eigenvectors; stops the run if they cannot be found. |
| `applyLaphPhaseConvention(fields)` | The phase convention ([above](#the-phase-convention)). |
| `checkLaphEigvecComputation(fields, smeared_gauge)` | With `<CheckSolution/>`: prints $`{\langle v_k(t)\vert -\Delta \vert v_k(t)\rangle / \langle v_k(t)\vert v_k(t)\rangle}`$ for every $`{k}`$ and $`{t}`$ (`Eigenvalue[...]`, with `Wrong order` if not increasing) and the largest off-diagonal element, computed on the host with [field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops). |
| getters (`getGluonSmearingInfo()`, ..., `getNumberOfLaplacianEigenvectors()`), `isInfoSet()`, `clear()` | |
| private, this fork: `prepareLaphEigenvaluesOutput`, `inspectExistingLaphEigenvaluesFile`, `writeLaphEigenvalues`, `writeHeader(xml)`, `checkHeader(xml)` | The decisions of the table above, the inspection of an existing file (its file ID, completeness and header, without stopping the run), the writing, and the header of the eigenvalue file. |

## Usage

The task `SMEAR_QUARK_FIELD`, in
[`source/tier6_tasks/task_smear_quark_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_smear_quark_field.cc):

```cpp
 QuarkSmearingHandler Q(gsmear,gaugeinfo,qsmear,smeared_quark_filestub,false);
 Q.computeLaphEigenvectors(eigsolveinfo,smeared_gauge_filename,print_eigvals,laph_eigvals_filename);
```

The perambulator handlers keep a read-mode handler with the `<SmearedQuarkFileStub>` of their task
([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler)):

```cpp
 if (!qSmearHandler->queryLaphEigenvectors()){
    errorLaph("Could not load the LapH eigenvectors--computation cannot continue");}
 const vector<LattField>& laphevs(qSmearHandler->getLaphEigenvectors());
```

To use eigenvectors of an earlier job, give the same `<SmearedQuarkFileStub>` to `SMEAR_QUARK_FIELD` (which then
skips the eigensolve) and to the perambulator task (which reads the files).

## Notes

- **The gauge configuration of the eigenvector files is not checked.** Its comparison is commented out in
  `checkHeader` ("TO MATCH USQCD CHANGE LATER!!", already so in the first commit of upstream): files of another
  configuration with the same smearing are read without a message, and the perambulators are then wrong. A test
  program read eigenvectors written for configuration 1 into a run on configuration 9. Put the configuration number
  into the stub. (The eigenvalue file of this fork does compare it.) A fix is proposed on
  [Proposed improvements](https://github.com/Tag-E/quda_laph/wiki/Proposed-improvements#b-check-the-gauge-configuration-of-the-eigenvector-files).
- **Any existing eigenvector file stops the eigensolve.** One file of an incomplete set (left by a job that was
  killed while writing) is enough: the eigensolve is skipped, and the perambulator task stops later, when a file is
  missing or unreadable. Remove all the `_level` files of an incomplete set. With an empty stub, the check looks for
  the files `_level.0`, ... in the working directory (seen with a test program). A check of the whole set is
  proposed on [Proposed improvements](https://github.com/Tag-E/quda_laph/wiki/Proposed-improvements#a-check-the-whole-set-of-eigenvector-files).
- **After that early return the eigenvectors are not in HostGlobal**, so the following perambulator task must read
  them with its own `<SmearedQuarkFileStub>`.
- **The number of eigenvectors must match exactly.** Files of 768 eigenvectors cannot serve a run with 512: the
  header check compares $`{N_\mathrm{ev}}`$ exactly (`QuarkSmearingInfo::checkOK`, which would allow it, is not used;
  [Proposed improvements](https://github.com/Tag-E/quda_laph/wiki/Proposed-improvements#smaller-points)).
- **A second `SMEAR_QUARK_FIELD` on the same configuration can fail.** The first frees the gauge field on the GPU but
  leaves it in HostGlobal; unless a task in between loaded it onto the GPU again (`SMEAR_GAUGE_FIELD`, a perambulator
  task) or the second returns early, the second sees it in HostGlobal, does not load it again, and QUDA's eigensolver stops ("Precise gauge field
  doesn't exist" in QUDA's `develop` branch; seen with a test program in which a stand-in plays QUDA's check). The
  smeared field must also be read from a file the second time ([gluon_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/gluon_smearing_handler#notes)).
- **The eigenvalue file does not record the eigensolver.** A matching file can come from other solver settings.
  If the file appears while the eigensolve runs (another job), it is not overwritten and a warning is printed; if it
  appears in the short moment between that last check and the writing, the run stops instead, and that file is not
  truncated. An existing file is never replaced: to compute it again, remove it, and the eigenvector files
  `<stub>_level.*` if they exist (otherwise the eigensolve is skipped).
- **The name of the eigenvalue file is compared as written.** The checks against the smeared-field file and the
  eigenvector files compare the names as spelled, so `./a` and `a` count as different files.
- **An eigenvalue file with a broken header** (the right file ID, but XML that cannot be read, which needs a damaged
  file) stops the run before the eigensolve, instead of giving a warning.
- **Almost unreachable code.** The `catch` that should print `unable to read Laph eigenvectors from file(s)` is reached
  only for allocation failures:
  the data handlers stop the run themselves, or throw a `std::string` that nothing catches
  ([io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#notes)).
- **Upstream comments.** A comment calls the eigensolver "(blocked version)"; its block size is 1. The log says
  `Computation of Laplacian eigenvectors commencing in FieldSmearingHandler`, a class name that does not exist in
  quda_laph.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph), with upstream commits from July
  2024 to June 2025.
- **Earlier code.** The module is in the first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), in `testing/`, in a much longer form
  (with time-sliced files and displaced eigenvectors, which are still in the header as comments); it comes from the
  author's earlier LapH software built on Chroma and QDP++. The QUDA eigensolve was written for quda_laph; in the first
  commit the printed eigenvalues still lacked the factor 6, marked "NOT CORRECT YET". No code of other projects was found in the
  module.
- **Changes in this fork.**
  - *The eigenvalue file.* Why: to keep the eigenvalues ([above](#the-eigenvalue-file-this-fork)). Commit
    [54bb727](https://github.com/Tag-E/quda_laph/commit/54bb727) (December 2026) added the argument `eigvals_file`,
    the five private functions, the helpers in an unnamed namespace of the `.cc` file (path checks, completeness test)
    and two `friend` declarations; the tag `<LaphEigenvaluesFileName>` is read by the task (tier 6). Nothing else of
    the eigensolve changed.
  - *Comments*: Doxygen docstrings and one-line comments, in commit
    [f5c4342](https://github.com/Tag-E/quda_laph/commit/f5c4342), with later corrections; the move of the sources into
    tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include`
    lines.
- **How this was checked.** With the comments removed and the include paths written the same way, the files differ
  from those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b) only by the lines of the eigenvalue
  file. A test program built on the sources of tiers 1 to 5 in a serial build, with QUDA's functions replaced by
  stand-ins, checked the eigensolve path, the phase convention, the eigenvector files and their reading, the early
  return, the missing gauge check, the exact $`{N_\mathrm{ev}}`$, the second eigensolve, and the eigenvalue file
  ([Validation](#the-eigenvalue-file-this-fork)). The layout and the scale of QUDA's eigenvalues, and the start vector,
  were read in QUDA's source (`develop` branch); the cluster runs a QUDA fork.
