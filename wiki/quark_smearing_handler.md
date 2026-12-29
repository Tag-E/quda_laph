**[Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)** · files: [`source/tier5_handlers/quark_smearing_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.h), [`source/tier5_handlers/quark_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.cc)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software. This fork has added
> the file of the LapH eigenvalues, `<LaphEigenvaluesFileName>`, writes both files in HDF5, and added comments
> ([details](#origin)).

The class `QuarkSmearingHandler` computes the LapH eigenvectors with QUDA (task `SMEAR_QUARK_FIELD`): the lowest
$`{N_\mathrm{ev}}`$ eigenvectors of minus the gauge-covariant spatial Laplacian, on every time slice. It keeps them in
[HostGlobal](https://github.com/Tag-E/quda_laph/wiki/host_global), writes them with their eigenvalues to an HDF5 file if
asked, and gives them to the perambulator tasks, from memory or from that file. In this fork it can also write the
eigenvalues to a file of their own ([below](#the-eigenvalue-file-this-fork)).

## Overview

A handler is made for one gluon smearing, one gauge configuration and one quark smearing
([field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info),
[gauge_configuration_info](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info)), with a file stub that
may be empty, in write mode (to compute) or read mode (to get the eigenvectors).

### The eigensolve

`computeLaphEigenvectors(solver, smeared_gauge_file, print_eigvals, eigvals_file)`, in write mode:

1. returns at once if the eigenvector file of the stub exists (`file ... already exists:`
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
7. writes the eigenvalue file, then the eigenvector file, if asked;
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

### The eigenvector file

With a stub, the eigenvectors are written to one HDF5 file, the stub with `.h5` appended unless it ends in `.h5` or
`.hdf5` ([laph_h5_layout](https://github.com/Tag-E/quda_laph/wiki/laph_h5_layout#file-names)). Its datasets
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#eigenvectors)):

| Dataset | Shape | Content |
| --- | --- | --- |
| `eigvecs` | $`{(L_t, N_\mathrm{ev}, L_z, L_y, L_x, 3)}`$ | `eigvecs[t, k, z, y, x, c]`: color `c` of eigenvector `k` on time slice `t` at the site $`{(x, y, z)}`$, complex128 (complex64 in single precision) |
| `eigenvalues` | $`{(L_t, N_\mathrm{ev})}`$ | `eigenvalues[t, k]` = $`{\lambda_k(t)}`$, float64, the eigenvalue of `eigvecs[t, k]` |

with the attributes of every file of quda_laph, among them `header_xml`: the XML document `<LaphEigenvectors>` with
the gluon smearing, the gauge configuration and the quark smearing. The file is written in three steps
(`writeLaphEigenvectorFile`): the primary rank creates it under a temporary name `.<name>.tmp-<tag>` with its
attributes, the eigenvalues and the dataset `eigvecs` (allocated, not filled); every rank then writes its sublattice of
each eigenvector into `eigvecs[:, k]`, all ranks at once through MPI-IO
([hdf5_handler](https://github.com/Tag-E/quda_laph/wiki/hdf5_handler#lattice-fields)); last, the file is marked
complete and renamed. A file under its final name is therefore always complete. This is the same layout, number for
number, as the file that distillation_workspace's converter made from the earlier binary files `<stub>_level.<k>`,
one per eigenvector; the eigenvalues of that file came from the log (15 decimals), they now have full precision.

In read mode, `queryLaphEigenvectors()` and `getLaphEigenvectors()` take the eigenvectors from HostGlobal or, if they
are not there and the handler has a stub, read them from the file: every rank its sublattice of each eigenvector,
collectively, in the precision of the file (converted to that of the run if they differ). The header check compares
the gluon smearing and the quark smearing (the number of eigenvectors exactly), **not** the gauge configuration
([Notes](#notes)); a file that does not exist, does not match
(`the header of the LapH eigenvector file ... does not match this task`) or does not hold $`{N_\mathrm{ev}}`$
eigenvectors is not read, and the perambulator tasks then stop
with `Could not load the LapH eigenvectors--computation cannot continue`, as they do without a stub and without
eigenvectors in memory.

### The eigenvalue file (this fork)

With `<LaphEigenvaluesFileName>` in the task `SMEAR_QUARK_FIELD`, the eigenvalues are written to one HDF5 file of that
name (`.h5` appended if missing), independent of the eigenvector stub: either may be given without the other. Its
dataset `eigenvalues` $`{(L_t, N_\mathrm{ev})}`$ holds $`{\lambda_k(t)}`$ of $`{-\Delta}`$ in lattice units, float64,
the same table as the dataset `eigenvalues` of the eigenvector file; its attribute `header_xml` is `<LaphEigenvalues>`
with the gluon smearing, the gauge configuration and the quark smearing
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#eigenvalues)). It is written by the primary rank
under a temporary name and then renamed. The file is the one distillation_workspace's converter made from the earlier
binary eigenvalue file, number for number.

The file is never overwritten. What happens is decided before the eigensolve, by the primary rank, and sent to all:

| Situation | Eigensolve | Eigenvalue file |
| --- | --- | --- |
| no tag | as before | none |
| the eigenvector file exists | skipped (the old rule) | not written; a `WARNING` explains that the eigenvalues come only from an eigensolve (the eigenvector file holds them) and that removing the eigenvector file gives both again, but warns not to do so once perambulators have been computed from it (they belong to its eigenvectors, which a new eigensolve need not reproduce); an existing eigenvalue file is left alone, with a note if it matches |
| the name is that of the smeared gauge file or of the eigenvector file, a directory, ends with `/`, or its directory is not a directory or not writable | not started | the run stops with a message that says which |
| its directory is missing | runs | the directory is created, as for the other output files |
| the file exists and matches this task (same configuration, smearing and $`{N_\mathrm{ev}}`$) | runs | left alone; `WARNING ... probably holds these eigenvalues already` |
| the file exists but is incomplete, of another configuration or smearing, or not an eigenvalue file, **with** an eigenvector stub | not started | the run stops (`unusable existing LapH eigenvalue file`): going on would write the eigenvector file without a valid eigenvalue file, and later runs would skip the eigensolve |
| the same, **without** a stub | runs | not written; `WARNING ... the eigenvalues of this run will NOT be saved` |
| otherwise | runs | written after the eigensolve, before the eigenvector file |

"Matches" uses `operator==` of the Info classes, so the file name and format of the configuration are not compared
([Tier 4](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata#comparisons)). "Not an eigenvalue file" is
a file that is not HDF5 (`HDF5Handler::isHDF5File`, which never stops the run) or an HDF5 file without the attribute
`header_xml`; "incomplete" is one without the dataset `eigenvalues` or not marked `complete` (written by hand: quda_laph
renames its files only when they are complete). The eigenvalues are written before the eigenvector file on purpose: a
failed write then leaves no eigenvector file, and the next run does the eigensolve again. No code of quda_laph reads the file back; the readers of
[Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#reading-the-hdf5-files) do.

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
row of the table above, the message of the printout and the incomplete-file detection. The HDF5 files of a whole run
(the task programs with a stand-in for QUDA) were compared with h5py with those that distillation_workspace's converter
made from the binary files of the earlier code for the same run: the datasets `eigvecs` and the eigenvalue files are
identical, bit for bit; the `eigenvalues` of the eigenvector file differ by at most $`{3 \cdot 10^{-17}}`$ (the
converter read them from the log). It has not yet been checked on the cluster. A run on a small lattice with `<SmearedQuarkFileStub>`, `<LaphEigenvaluesFileName>`,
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
| `bool queryLaphEigenvectors()` | True if the eigenvectors are in HostGlobal or could be read from the file. |
| `const std::vector<LattField>& getLaphEigenvectors()` | The eigenvectors; stops the run if they cannot be found. |
| `applyLaphPhaseConvention(fields)` | The phase convention ([above](#the-phase-convention)). |
| `checkLaphEigvecComputation(fields, smeared_gauge)` | With `<CheckSolution/>`: prints $`{\langle v_k(t)\vert -\Delta \vert v_k(t)\rangle / \langle v_k(t)\vert v_k(t)\rangle}`$ for every $`{k}`$ and $`{t}`$ (`Eigenvalue[...]`, with `Wrong order` if not increasing) and the largest off-diagonal element, computed on the host with [field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops). |
| getters (`getGluonSmearingInfo()`, ..., `getNumberOfLaplacianEigenvectors()`), `isInfoSet()`, `clear()` | |
| private: `eigenvectorFileName`, `writeLaphEigenvectorFile`, `eigenvectorHeader`, `checkEigenvectorHeader`, `loadLaphEigenvectors` | The HDF5 eigenvector file: its name, its writing, its header and the check of a header read back, and the reading ([above](#the-eigenvector-file)). |
| private, this fork: `prepareLaphEigenvaluesOutput`, `inspectExistingLaphEigenvaluesFile`, `writeLaphEigenvalues`, `eigenvalueHeader(xml)`, `checkEigenvalueHeader(xml)` | The decisions of the table above, the inspection of an existing file (HDF5 or not, header, completeness, without stopping the run), the writing, and the header of the eigenvalue file. |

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
skips the eigensolve) and to the perambulator task (which reads the file).

## Notes

- **The gauge configuration of the eigenvector file is checked by its identity only.** `checkEigenvectorHeader`
  compares the ensemble name, the configuration number and the Markov chain number of the file's
  `<GaugeConfigurationInfo>` with those of the task. It does not compare the boundary condition in time, the
  anisotropy, `<ConfigType>`, or the file name and format: the Laplacian is built from the spatial links of the
  configuration alone, so the eigenvectors do not depend on them. A file of another configuration, or one whose header
  has no readable `<GaugeConfigurationInfo>`, is refused: the log prints the file's header and the task's
  configuration, and the perambulator task stops with `Could not load the LapH eigenvectors--computation cannot
  continue`. Upstream had the comparison commented out ("TO MATCH USQCD CHANGE LATER!!", already so in its first
  commit), and the fork kept that until December 2026; before, eigenvectors of configuration 1 were read into a run on
  configuration 9 without a message. The comparison costs nothing measurable: the header is read anyway, once per
  task, on one rank. `SMEAR_QUARK_FIELD` does not read an existing eigenvector file (it only skips the eigensolve),
  so a file of another configuration at its stub is found by the perambulator task that reads it. (The eigenvalue
  file is compared with `GaugeConfigurationInfo::operator==`, which also compares the fields above except the file.)
- **An existing eigenvector file stops the eigensolve, and it is complete.** The file gets its name only when it is
  complete; a job killed while writing it leaves a hidden temporary file `.<name>.tmp-<tag>` (tag: the SLURM job id)
  in its folder, which the next run ignores and which can be removed. Two jobs writing the same file at the same time
  write two temporary files; the second rename replaces the first file with an identical one. (With the earlier
  binary files, one file of an incomplete set was enough to skip the eigensolve, and an empty stub made the code look
  for `_level.0`, ... in the working directory.)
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
  appears in the short moment between that last check and the rename of the temporary file, the rename replaces it
  with this run's file. An existing file is otherwise never replaced: to compute it again, remove it, and the
  eigenvector file if it exists (otherwise the eigensolve is skipped). Do not remove an eigenvector file from which
  perambulators were already computed: they belong to its eigenvectors, and a new eigensolve need not reproduce them.
  The [phase convention](#the-phase-convention) fixes only the phase of each eigenvector: recomputed ones agree only
  up to rounding and the tolerance of the eigensolver, and nearly degenerate levels may come out in another basis of
  the same space. Its dataset `eigenvalues` holds the same numbers as the eigenvalue file.
- **The name of the eigenvalue file is compared as written.** The checks against the smeared-field file and the
  eigenvector file compare the names as spelled (with `.h5` appended), so `./a` and `a` count as different files.
- **An eigenvalue file with a broken header** (an HDF5 file whose `header_xml` is not XML, which needs a damaged or
  foreign file) stops the run before the eigensolve, instead of giving a warning.
- **HDF5 errors stop the run.** A file that cannot be opened or read as HDF5 (other than in the checks above) stops
  the run with HDF5's error stack and `HDF5 error with file ...` ([hdf5_handler](https://github.com/Tag-E/quda_laph/wiki/hdf5_handler)).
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
  - *HDF5 files* (December 2026). Why: to write the files that distillation_workspace's converter made from the
    binary ones, without a conversion. The eigenvectors and their eigenvalues go into one HDF5 file instead of the
    files `<stub>_level.<k>` (`writeLaphEigenvectorFile`, `loadLaphEigenvectors`, the header functions), and the
    eigenvalue file is HDF5 too; the keys `LevelKey` and `TimeKey` and the `friend` declarations of the binary data
    handlers were removed; an empty stub no longer looks for files; a missing folder of the eigenvalue file is created.
    The eigensolve itself did not change.
  - *The configuration of the eigenvector file is compared* (December 2026), by its identity
    ([Notes](#notes)). Why: with the eigenvectors and the perambulators in separate jobs, a stub that points to the
    file of another configuration gave wrong perambulators without a message.
  - *Comments*: Doxygen docstrings and one-line comments, in commit
    [f5c4342](https://github.com/Tag-E/quda_laph/commit/f5c4342), with later corrections; the move of the sources into
    tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include`
    lines.
- **How this was checked.** With the comments removed and the include paths written the same way, the files differ
  from those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b) only by the lines of the eigenvalue
  file, of the HDF5 files and of the comparison of the configuration. A test program built on the sources of tiers 1 to 5 in a serial build, with QUDA's functions replaced by
  stand-ins, checked the eigensolve path, the phase convention, the eigenvector file and its reading, the early
  return, the gauge check (then missing; the comparison added later was tested on its own: the same configuration with
  another boundary condition, anisotropy, type, file name or format is accepted, another configuration number,
  ensemble or chain and a header without the block are refused), the exact $`{N_\mathrm{ev}}`$, the second eigensolve, and the eigenvalue file
  ([Validation](#the-eigenvalue-file-this-fork)). The layout and the scale of QUDA's eigenvalues, and the start vector,
  were read in QUDA's source (`develop` branch); the cluster runs a QUDA fork.
