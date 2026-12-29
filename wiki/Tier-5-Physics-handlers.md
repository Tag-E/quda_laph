**Tier 5 of 6**, in the folder [`source/tier5_handlers/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier5_handlers): the classes that do the computations: reading and smearing the gauge field, the LapH eigenvectors, noise and dilution, operations on fields, and the ordinary and generalized perambulators.

A file of this tier may include headers of this tier and of tiers 1 to 4, never of a higher tier. The rule and the
other tiers are described on the [Home page](https://github.com/Tag-E/quda_laph/wiki#source-layout).

> **Origin:** upstream code by Colin Morningstar, most of it carried over from his earlier LapH software built on
> Chroma and QDP++; the Mersenne Twister of laph_noise is by R. J. Wagner after M. Matsumoto, T. Nishimura and
> S. Cokus. This is the tier that this fork has changed most: it added two modules and a class for the generalized
> perambulators, and the eigenvalue file of the LapH eigenvectors ([Changes in this fork](#changes-in-this-fork)).
> Each page says what is upstream code, what the fork changed, why, and how it was checked; the fork's code is still
> being validated.

## Files

Each module (a header and its implementation, if it has one) has a page of its own.

| Page | Files | In one line |
| --- | --- | --- |
| [read_gauge_field](https://github.com/Tag-E/quda_laph/wiki/read_gauge_field) | [`read_gauge_field.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/read_gauge_field.h), [`read_gauge_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/read_gauge_field.cc) | the readers of the gauge configuration files: CERN (openQCD) and SciDAC (LIME) |
| [gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler) | [`gauge_configuration_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gauge_configuration_handler.h), [`gauge_configuration_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gauge_configuration_handler.cc) | the gauge configuration in host memory (with the antiperiodic sign) and on the GPU |
| [gluon_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/gluon_smearing_handler) | [`gluon_smearing_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gluon_smearing_handler.h), [`gluon_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gluon_smearing_handler.cc) | the stout-smeared gauge field: computed with QUDA, kept, written, read |
| [quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler) | [`quark_smearing_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.h), [`quark_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.cc) | the LapH eigenvectors (QUDA's 3-D Lanczos), their files, and the eigenvalue file of this fork |
| [laph_noise](https://github.com/Tag-E/quda_laph/wiki/laph_noise) | [`laph_noise.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/laph_noise.h), [`laph_noise.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/laph_noise.cc) | the Mersenne Twister and the $`{Z_N}`$ noise of stochastic LapH (not used) |
| [field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops) | [`field_ops.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/field_ops.h), [`field_ops.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/field_ops.cc) | operations on lattice fields on the host: inner products, phases, Laplacian, Wilson-clover operator, spin bases |
| [dilution_handler](https://github.com/Tag-E/quda_laph/wiki/dilution_handler) | [`dilution_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/dilution_handler.h), [`dilution_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/dilution_handler.cc) | the dilution projectors of stochastic LapH (not used) |
| [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler) | [`perambulator_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.h), [`perambulator_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.cc) | the perambulators (upstream) and the generalized perambulators (this fork) |
| [gen_perambulator_kernels](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_kernels) | [`gen_perambulator_kernels.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_kernels.h), [`gen_perambulator_kernels.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_kernels.cc) | this fork: the host contraction of the generalized perambulators, momenta and phases |
| [gen_perambulator_gpu](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_gpu) | [`gen_perambulator_gpu.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_gpu.h), [`gen_perambulator_gpu.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_gpu.cc) | this fork: the same contraction on the GPU with cuBLAS |
| [host_global](https://github.com/Tag-E/quda_laph/wiki/host_global) | [`host_global.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/host_global.h) | the store of the gauge field, the smeared field and the eigenvectors shared by the tasks of a run |

## Overview

The handlers do the work of the tasks of [tier 6](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver):
each is built from the [Info classes](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata) of a task, calls
QUDA for the computations on the GPU, and reads and writes its results through the
HDF5 modules of [tier 3](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure).

```text
gauge file --read_gauge_field--> GaugeConfigurationHandler --> HostGlobal: gauge field --> GPU (loadGaugeQuda)

SMEAR_GAUGE_FIELD          GluonSmearingHandler: stout smearing (QUDA)  --> HostGlobal: smeared field [--> file]

SMEAR_QUARK_FIELD          QuarkSmearingHandler: 3-D Lanczos (QUDA)     --> HostGlobal: LapH eigenvectors [--> files]
                                                                            [eigenvalues --> file]
LAPH_QUARK_PERAMBULATORS   PerambulatorHandler (Compute): solves, laphSinkProject  --> perambulator files

LAPH_GENER_PERAMBULATORS   GenPerambulatorHandler: solves, contraction  --> generalized and ordinary
                             (gen_perambulator_kernels or _gpu)              perambulator files
```

### Memory: host and GPU

The three large data sets live in [HostGlobal](https://github.com/Tag-E/quda_laph/wiki/host_global), under their Info
objects, for the whole run: a task finds there what an earlier task of the same run computed, and otherwise reads it
from its file. On the GPU, QUDA holds at most one gauge field, one smeared field and one clover term; the flags of
[quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info#the-fields-on-the-gpu) say whether each is there, not
which one.

| Data | Brought to the GPU by | Freed on the GPU by |
| --- | --- | --- |
| gauge field | `GaugeConfigurationHandler::copyDataToDevice` (the smearing, the eigensolver if needed, the perambulator tasks) | the end of the eigensolve; the end of the program |
| smeared field | `GluonSmearingHandler::copyDataToDevice` (before the eigensolve) | the end of the smearing; the end of the eigensolve |
| clover term | `loadCloverQuda` (the perambulator tasks) | the destructor of every perambulator handler (upstream [4a7c6cc](https://github.com/cosmon-collaboration/quda_laph/commit/4a7c6cc)) |
| multigrid solver | `newMultigridQuda` (the perambulator tasks with `GCR_MULTIGRID`) | the destructor of the handler |
| sink leg, phase tables | `GpuGenPerambContraction` (GPU contraction of this fork) | the next sink leg; the end of the computation |

The gauge field is loaded only if the flag is not set: a task on another configuration in the same run would use the
old field ([gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler#notes)).

### QUDA's functions

| Function | Called by | For |
| --- | --- | --- |
| `loadGaugeQuda`, `freeGaugeQuda`, `gaugeObservablesQuda` | gauge_configuration_handler | the gauge field and its plaquette |
| `performGaugeSmearQuda`, `saveGaugeQuda`, `loadGaugeQuda` (smeared links), `freeGaugeSmearedQuda` | gluon_smearing_handler | the stout smearing |
| `eigensolveQuda` | quark_smearing_handler | the LapH eigenvectors and eigenvalues (`QUDA_EIG_TR_LANCZOS_3D`) |
| `loadCloverQuda`, `freeCloverQuda`, `newMultigridQuda`, `destroyMultigridQuda` | perambulator_handler | the operator and the solver set-up |
| `invertQuda`, `invertMultiSrcQuda`, `MatQuda` | perambulator_handler | the solves, and the optional check |
| `laphSinkProject` | perambulator_handler | the projection of the solutions onto the LapH eigenvectors |

The semantics of these calls were read in QUDA's source (`develop` branch); the cluster runs a QUDA fork that adds the
exponentiated clover term ([quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#the-exponentiated-clover-term)).
The GPU contraction of this fork calls cuBLAS and the CUDA runtime directly
([gen_perambulator_gpu](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_gpu)).

### Files

| File | Written by | Read by |
| --- | --- | --- |
| smeared gauge field, HDF5 | gluon_smearing_handler (`<SmearedGaugeFileName>`) | gluon_smearing_handler |
| LapH eigenvectors and their eigenvalues, one HDF5 file | quark_smearing_handler (`<SmearedQuarkFileStub>`) | quark_smearing_handler, for the perambulator tasks |
| LapH eigenvalues, HDF5 (this fork) | quark_smearing_handler (`<LaphEigenvaluesFileName>`) | not read by quda_laph |
| perambulators | perambulator_handler (both classes) | perambulator_handler (`ReadOnly`; existing files, to complete them) |
| generalized perambulators (this fork) | perambulator_handler (`GenPerambulatorHandler`) | `GenPerambulatorHandler` in `ReadOnly` mode |

The formats, byte by byte, and a Python reader are on [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files).
A file whose header does not match the parameters of the run stops it; files are not overwritten unless the file list
is in overwrite mode, and records already on file are not computed again, so an interrupted run is completed by running
it again (after removing a file left incomplete).

### Collective calls

Every rank runs the same code. QUDA's functions, the reading and writing of the files, the inner products of
[field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops) and the sums of the generalized perambulators are
collective: every rank must call them in the same order. Decisions taken on one rank (which file exists, whether it is
complete) are broadcast. The readers of the
gauge configurations use MPI-IO, each rank reading its part.

### Builds

| Option | Effect in this tier |
| --- | --- |
| `ARCH=SERIAL`, `PARALLEL` | the MPI parts (MPI-IO, exchanges, sums) are compiled only in a parallel build |
| `HOSTCBLAS=GSLCBLAS`, `OPENBLAS` | the host BLAS of the sources and of the host contraction |
| `GENPERAMB_CONTRACT=HOST` (default), `CUBLAS` | where the generalized perambulators are contracted ([Building](https://github.com/Tag-E/quda_laph/wiki/Building#the-contraction-of-the-generalized-perambulators)) |
| OpenMP | threads in the loops of the host contraction, if CMake finds it |

### Errors

The handlers stop the run with `errorLaph` (which frees the GPU and aborts on all ranks), or throw exceptions that the
main program reports as `Error on Task N: ...`. A failed solve does not
stop a perambulator task: its records stay missing, and the next run computes them; a failed solve of the sink leg of
the generalized perambulators does stop it.

## Changes in this fork

| Change | Files, commits | Why | How it was checked |
| --- | --- | --- | --- |
| the generalized perambulators, `LAPH_GENER_PERAMBULATORS` | `perambulator_handler.h`, `.cc` (`GenPerambulatorHandler`); [49eb768](https://github.com/Tag-E/quda_laph/commit/49eb768), [49dae75](https://github.com/Tag-E/quda_laph/commit/49dae75) | three-point functions in distillation | host: an end-to-end run with a toy propagator, every record against the definition ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#validation)); cluster: the runs complete, values not yet checked |
| the ordinary perambulators from the same solves | `perambulator_handler.cc`; [beacecc](https://github.com/Tag-E/quda_laph/commit/beacecc) | the solves are the expensive part and serve both | host: identical to those of `LAPH_QUARK_PERAMBULATORS`; cluster: not yet compared |
| the full set by default, testing mode for subsets | `perambulator_handler.h`, `.cc` (both classes); [5a27c74](https://github.com/Tag-E/quda_laph/commit/5a27c74) | complete data in production; subsets only for tests | host: the selection rules and their errors |
| the momenta of the current | `gen_perambulator_kernels.h`, `.cc` (new), `perambulator_handler`; [5bec64d](https://github.com/Tag-E/quda_laph/commit/5bec64d) | store $`{N_q}`$ Fourier components instead of the open spatial index | host: kernels against brute force on emulated ranks, end-to-end run; cluster: a run with $`{q^2_\mathrm{max} = 6}`$, no cross-check |
| the GPU contraction | `gen_perambulator_gpu.h`, `.cc` (new), `perambulator_handler`, `source/CMakeLists.txt`; [305cc6c](https://github.com/Tag-E/quda_laph/commit/305cc6c), [f8eecd2](https://github.com/Tag-E/quda_laph/commit/f8eecd2), [139ad0c](https://github.com/Tag-E/quda_laph/commit/139ad0c) | the host contraction took about as long as the rest of the run | host: CUDA and cuBLAS replaced by stand-ins, equal to the host path; cluster: faster, values not yet compared with the host build |
| the suffix maps after the computation | `perambulator_handler`, tier 6; [bf5e69b](https://github.com/Tag-E/quda_laph/commit/bf5e69b) | the log says which file holds which key | |
| the perambulators in HDF5: one file per source time, held in memory and written at checkpoints, $`{\tau}`$ without $`{\gamma_4}`$; check and merge on these files (both removed since, [Development](https://github.com/Tag-E/quda_laph/wiki/Development#removed-tasks)) | `perambulator_handler.h`, `.cc`, with [perambulator_h5_file](https://github.com/Tag-E/quda_laph/wiki/perambulator_h5_file) of tier 3; December 2026 | the layout of distillation_workspace's conversion, written directly, in few large parallel writes | host: the files equal, bit for bit, the converter's files of the same computation; restarts, merges, checks; cluster: not yet run |
| the file of the LapH eigenvalues | `quark_smearing_handler.h`, `.cc`; [54bb727](https://github.com/Tag-E/quda_laph/commit/54bb727) | keep the eigenvalues, only printed before | host: every case of the decision table; cluster: not yet compared with QUDA's printout |
| index checks of `PerambulatorHandler`; `errorLaph` for the basis check | `perambulator_handler.cc`; 49dae75 | an index past the last eigenvector was accepted | host |
| three upstream bugs fixed: `PerambulatorHandler::getInverterInfo` stopped the run when a solver was set; both perambulator handlers deleted the `InverterInfo` before destroying the multigrid solver that reads its parameters (`clear()`, `setInverter`); `HostGlobal::theLaphEigvecsAreSet` compared the gauge configuration twice and never the gluon smearing | `perambulator_handler.h`, `.cc`, `host_global.h`; December 2026 | QUDA read freed memory at the end of every task with the multigrid solver; the eigenvector check missed one of its keys | host: `theLaphEigvecsAreSet` by a C++ unit test, which fails with the old condition ([host_global](https://github.com/Tag-E/quda_laph/wiki/host_global#origin)); the order of the multigrid by reading QUDA's source (the handlers need QUDA); cluster: not yet run |
| Doxygen docstrings and comments, later corrected; the include paths of the tier move | every file | documentation | with the comments removed, the files compare with upstream's as listed under [Origin](#origin) |

The titles of the commits [49eb768](https://github.com/Tag-E/quda_laph/commit/49eb768) and
[beacecc](https://github.com/Tag-E/quda_laph/commit/beacecc) say that their code was written by Claude, an AI tool,
and not yet revised or checked; [49dae75](https://github.com/Tag-E/quda_laph/commit/49dae75) is a "Daily Claude Code
Review". The code has since been tested on the host as described on the pages. On the cluster, the state on
11 December 2026 is that the runs complete and the solves converge; no value of the fork's additions has yet been
compared with another code, with a physical quantity, or between its alternative paths (CPU and GPU contraction, the
ordinary perambulators of the two tasks, different numbers of ranks).

## Origin

- **Authors.** Colin Morningstar wrote the upstream modules of this tier for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph), from July 2024 to June 2025.
  The modules gen_perambulator_kernels and gen_perambulator_gpu, the class `GenPerambulatorHandler` and the eigenvalue
  file were written for this fork by its maintainer, [Tag-E](https://github.com/Tag-E).
- **Earlier code.** As in tiers 3 and 4, most modules come from the author's earlier LapH software built on
  [Chroma](https://github.com/JeffersonLab/chroma) and [QDP++](https://github.com/usqcd-software/qdpxx), which the
  banner of dilution_handler names "chroma_laph": the first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), holds read_gauge_field,
  gauge_configuration_handler, gluon_smearing_handler, quark_smearing_handler, laph_noise and dilution_handler in
  `testing/`. field_ops first appears in [2ad84cb](https://github.com/cosmon-collaboration/quda_laph/commit/2ad84cb)
  and host_global in [01534f9](https://github.com/cosmon-collaboration/quda_laph/commit/01534f9); the QUDA calls were
  written for quda_laph.
- **Code and formats of other projects.** The Mersenne Twister of
  [laph_noise](https://github.com/Tag-E/quda_laph/wiki/laph_noise#origin) (R. J. Wagner's C++ version of the code of
  M. Matsumoto, T. Nishimura and S. Cokus); the CERN file format of openQCD and the SciDAC/ILDG format of the USQCD
  libraries ([read_gauge_field](https://github.com/Tag-E/quda_laph/wiki/read_gauge_field#origin)); the Dirac matrices
  and spin bases follow QUDA's conventions ([field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops#origin)).
- **How this was checked.** Each page compares its files, with the comments removed, with upstream's `develop` branch
  at commit [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b): gauge_configuration_handler,
  laph_noise, dilution_handler and field_ops are identical; read_gauge_field differs by lines ported from upstream,
  gluon_smearing_handler by ported lines and its HDF5 file, host_global by one fixed condition, quark_smearing_handler
  by the eigenvalue file, its HDF5 files and the comparison of the configuration, perambulator_handler by the changes
  of its page. A test program built on the sources of tiers 1 to 5 in a serial build, with QUDA (and, for the GPU
  contraction, CUDA and cuBLAS) replaced by stand-ins written from their source or documentation, tested the modules
  and ran the perambulator tasks end to end; it was also built with AddressSanitizer, and was checked itself by making
  deliberate changes to copies of the sources, each of which had to make a test fail. Nothing of QUDA ran, MPI was not
  run with several processes, and no GPU was used: those parts were read in the code.

---

Previous: [Tier 4: Physics metadata](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata) · next: [Tier 6: Tasks and main driver](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver)
