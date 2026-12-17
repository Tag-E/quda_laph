Improvements of quda_laph that were proposed while the fork's additions were written, and that are **not
implemented**. The pages of the modules describe the code as it is; this page collects what could be changed, with
the problem, the proposal, notes for whoever implements it, and the tests it would need on the cluster. Most of it
comes from the fork's design notes ([Development](https://github.com/Tag-E/quda_laph/wiki/Development#the-forks-design-notes)).

A commit that implements a proposal removes its section here and updates the pages of the modules it changes.

## Reusing the LapH eigenvectors

Eigenvectors computed in one job can serve later jobs on the same configuration: `SMEAR_QUARK_FIELD` and the
perambulator task get the same `<SmearedQuarkFileStub>`
([Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#reusing-the-eigenvectors)). This
works, but has weak points ([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#notes)):

- after the skip of the eigensolve (the eigenvector file exists) the eigenvectors are not in HostGlobal, so the perambulator task needs its own stub; and the
  smeared field that `SMEAR_GAUGE_FIELD` put into HostGlobal stays in the host memory for the rest of the run, since
  only the eigensolve removes it;
- the gauge configuration of the eigenvector file is not checked: a file of another configuration is read without
  a message;
- the eigensolve needs the smeared field from `SMEAR_GAUGE_FIELD` (or from a smeared-field file); an input used for
  every job cannot know whether the eigensolve will run, so it keeps `SMEAR_GAUGE_FIELD`, which then smears for
  nothing in the jobs that find the eigenvectors on file.

Proposals A to C below address them; with all three, a job needs only two tasks, `SMEAR_QUARK_FIELD` with the stub and
the perambulator task.

### A: read the eigenvector file when it exists

Since December 2026 the eigenvectors are in one HDF5 file, which gets its name only when it is complete, so an existing
file is always a complete set (with the earlier binary files `<stub>_level.<k>`, one file of an incomplete set was
enough to skip the eigensolve; this part of the former proposal is done). What remains: in
`QuarkSmearingHandler::computeLaphEigenvectors`, replace the rule "the file exists, so return" by

| The file | Then |
| --- | --- |
| there and valid (header and shape) | print that the eigenvectors are reused, read them into HostGlobal, remove the smeared field from HostGlobal (`GB::clearSmearedGaugeConfigData()`), return |
| there but not valid | stop, with the reason: "remove the file and submit again" |
| none | compute, as now |

After A the eigenvectors are in HostGlobal after every `SMEAR_QUARK_FIELD`, computed or read, and a perambulator task
that follows it needs no stub; the stub stays supported for inputs without `SMEAR_QUARK_FIELD`.

Notes for the implementation:

- **Reading.** `loadLaphEigenvectors` works only in read mode, but the handler of `computeLaphEigenvectors` is in
  write mode. Read through a temporary read-mode handler:
  `QuarkSmearingHandler reader(*gSmearPtr,*uPtr,*qSmearPtr,smearedQuarkFileStub,true); reader.queryLaphEigenvectors();`
  It already checks the header and the shape, and returns false instead of stopping the run.
- The messages about the eigenvalue file in the skip case stay as they are.

### B: check the gauge configuration of the eigenvector files

`QuarkSmearingHandler::checkEigenvectorHeader` does not compare the gauge configuration, as upstream's `checkHeader`
had that comparison commented out ("TO MATCH USQCD CHANGE LATER!!"), so a stub that points to the file of another
configuration (a template variable not updated, for example) gives wrong perambulators without a message.

The check can be switched on for the files that quda_laph writes: `eigenvectorHeader` writes the whole
`<GaugeConfigurationInfo>`, and `GaugeConfigurationInfo::operator==` compares the ensemble, the configuration type
and number, the Markov chain, the anisotropy and the boundary condition in time, not the file name or format
([Tier 4](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata#comparisons)). The smeared-field files and
the eigenvalue file are already checked this way.

The comment suggests that the check was switched off to read eigenvector files of the USQCD software, whose header
differs. A compromise: if the header holds exactly one `<GaugeConfigurationInfo>` that can be read, compare it, and
refuse the file if it differs; if it holds none, or one that cannot be read, print a warning ("gauge configuration
not verified") and go on. B also gives the validity check of A its meaning.

### C: SMEAR_QUARK_FIELD smears the gauge field itself

`computeLaphEigenvectors` gets the smeared field through a read-mode `GluonSmearingHandler`, which looks only in
HostGlobal and in `<SmearedGaugeFileName>`, and stops the run otherwise
(`Unable to get the smeared gauge field: cannot continue`). Once A has decided that the eigenvectors must be computed:

```cpp
if (!gHandler.querySmearedGaugeField()){                     // not in HostGlobal, not on file
   GluonSmearingHandler gcomp(*gSmearPtr,*uPtr,"",false);    // compute mode, no output file
   gcomp.computeSmearedGaugeField();}                        // into HostGlobal
gHandler.copyDataToDevice();                                 // as now
```

`computeSmearedGaugeField` loads the gauge configuration, smears it with QUDA, puts the result into HostGlobal and
removes it from the GPU; the read-mode handler then copies it to the GPU, as now. Do not give the compute-mode
handler the name of a file that exists: `computeSmearedGaugeField` then returns at once, without loading anything.
Try read mode first (it loads the file), and compute only if that fails. `SMEAR_GAUGE_FIELD` becomes optional, and the
stout smearing runs only when an eigensolve does.

### Documentation and tests

When A to C are done, update:

- the docstrings of `doSmearQuarkField` and of the two computing perambulator tasks in
  [`source/tier6_tasks/tasks.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/tasks.h);
- the banners of `task_smear_quark_field.cc` and `task_quark_perambulators.cc` (the stub);
- the class comment and the comment of `computeLaphEigenvectors` in `quark_smearing_handler.h` and `.cc`;
- the template [`examples/input_template.xml`](https://github.com/Tag-E/quda_laph/blob/HEAD/examples/input_template.xml):
  its comments on `<SmearedQuarkFileStub>` (B removes the warning about the configuration) and on
  `<SmearedGaugeFileName>`, and the first task, which C makes unnecessary;
- the pages [quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler),
  [task_smear_quark_field](https://github.com/Tag-E/quda_laph/wiki/task_smear_quark_field) and
  [Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#sequences-of-tasks).

Tests on the cluster, on a small lattice ($`{24^3 \times 48}`$, $`{N_\mathrm{ev} = 32}`$):

1. a new configuration: the eigensolve runs, the files and the mark are written, the perambulators are computed;
2. the same input with another source time: no eigensolve, the log says that the eigenvectors are reused, and the
   eigenvectors and the common perambulator records are the same as in job 1;
3. a job killed while it writes the eigenvectors, then submitted again: A stops with the list of the missing levels;
4. another `<ConfigNumber>` with the same stub: B refuses the files;
5. C: a job without `SMEAR_GAUGE_FIELD` on a new configuration, and one on a configuration whose eigenvectors exist
   (no smearing must run).

### Smaller points

- **A subset of a larger set.** Files of 768 eigenvectors cannot serve a run with 512, because the header check
  compares $`{N_\mathrm{ev}}`$ exactly. `QuarkSmearingInfo::checkOK` (stored number at least the requested one) exists
  but is not used. To allow it, use `checkOK` in `checkHeader` and read only the levels 0 to $`{m-1}`$; the key in
  HostGlobal is then the requested info, not the stored one.
- **Jobs at the same time.** Two jobs that start on a configuration before its eigenvector file exists both run the
  eigensolve and both write the file (each its own temporary file; the second rename replaces the first file with an
  identical one); two jobs that compute the same source time into the same perambulator file each write their own
  version (the last one wins, the records of the other are computed again by a later run), and two jobs that write
  into the same stub of generalized perambulators collide
  ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#repeated-and-concurrent-runs)).
  A fix would be a lock file that the primary rank creates exclusively. For the HDF5 perambulator files, another fix
  is to read the file on disk again just before each checkpoint and take the entries that another job has added
  (`PerambulatorH5File::mergeFrom` without overwrite), so that concurrent writers add up instead of replacing each
  other. Until then: chain the jobs of a new configuration (with Slurm, `--dependency=afterok:<job id>`), and give
  jobs that run at the same time their own output stubs, or different source times.
- **Finer checkpoints of the perambulators.** A perambulator file is written after each source spin, so a job that
  stops loses up to $`{N_\mathrm{ev}}`$ solves. A checkpoint after each batch would cost a write of the whole file per
  batch; a checkpoint whenever the time since the last one exceeds a multiple of the time of a write (say 20 times)
  would bound both the loss and the cost of writing (to 5% of the run).
- **Nothing left to compute.** When all records are on file, a perambulator task still loads the gauge field,
  computes the clover term, sets up the multigrid solver and reads the eigenvectors before the check of each source
  finds nothing to do. Looking for missing records first, and returning if there are none, would save that time; with
  the HDF5 files, the attribute `n_missing_records` of each file says it without reading the data.
- **The cost of keeping the eigenvectors.** A file of eigenvectors holds $`{48\,V}`$ bytes in double precision
  ($`{V}`$ the lattice volume): for $`{96^3 \times 192}`$ and $`{N_\mathrm{ev} = 768}`$, 8.2 GB per level and 6.3 TB per
  configuration; for $`{24^3 \times 48}`$ and $`{N_\mathrm{ev} = 32}`$, 1 GB per configuration. Reuse trades disk
  space and reading time against GPU time. Single precision would halve it, but `<CPUPrecision>` applies to every
  host field ([latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field#precision)).

## Generalized perambulators

- **Write only the missing records.** Whether a source is needed is decided for all its generalized records at
  once, and `contractAndWrite` then writes all of them; in protect mode a record already on file makes the program
  terminate ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#notes), "Partly
  filled generalized files"). `projectAndWritePerambulators` already skips the ordinary records that are on file
  (`queryData` before `putData`); the same test before `putData` in `contractAndWrite` would fix it.
- **Check and merge tasks** for the files of generalized perambulators, like `LAPH_CHECK_PERAMBULATORS` and
  `LAPH_MERGE_PERAMBULATORS`: `doChecks` and `mergeData` with the keys `GenFileKey` and `GenRecordKey`. Until then the
  files are read with a `GenPerambulatorHandler` in `ReadOnly` mode, or by scripts
  ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#reading-the-files)).
- **The sink leg is solved again in every job.** Jobs that share a sink time each repeat its $`{4N_\mathrm{ev}}`$
  solves; keep the computations of one sink time in one job.
- **Displaced currents** (covariant derivatives at the insertion) are not supported: only local matrices
  $`{\Gamma}`$.
- **Other fermion actions.** The two-sided method needs $`{\gamma_5}`$-hermiticity of the Dirac operator, which holds
  for the Wilson-clover operator, the only one implemented. Another action needs its own relation: for twisted mass,
  $`{\gamma_5 M(\mu)\gamma_5 = M(-\mu)^\dagger}`$, so the sink leg would be solved with the opposite twisted mass.
- **The host contraction** reads the sink leg once per momentum; placing several momenta side by side in the columns
  of one product, as the GPU path does, would read it fewer times
  ([gen_perambulator_kernels](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_kernels#the-spin-resolved-contraction)).

## The GPU contraction

Possible next steps for [gen_perambulator_gpu](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_gpu), if its
timers show the need:

- **HIP.** The GPU path uses CUDA only; hipBLAS has the same calls (`hipblasZgemm`, `hipblasZdgmm`), so a thin wrapper
  would add AMD GPUs.
- **The projection** onto the matrices $`{\Gamma}`$ runs on the host; it could be written as matrix products on the
  GPU, or overlap with the next product.
- **Page-locked host memory** (`cudaHostRegister` or `cudaMallocHost`) for the copies of the source leg and of the
  result, if the copy time shows in the timers.
- **The host copy of the sink leg** is kept in the GPU build, where it is not used; it could be freed after the
  upload.
- **Fewer operations.** Contract the colour indices site by site first, then take a separable Fourier transform per
  direction, in the global coordinates: 3 to 15 times fewer operations, but it needs GPU kernels of its own (today
  quda_laph compiles no CUDA code).

## The build

The build with CMake ([Building](https://github.com/Tag-E/quda_laph/wiki/Building#building-with-cmake)) could use
more of what QUDA's CMake package offers.

- **Link the target `QUDA::quda`.** `source/CMakeLists.txt` finds QUDA's package, but links QUDA's library by its
  name (`-lquda`), and adds QUDA's include folder, the macros `MPI_COMMS` and `MULTI_GPU`, and MPI itself. The
  package's target `QUDA::quda` carries all of these and more: the libraries QUDA was linked with (MPI, OpenMP, the
  CUDA driver, NVML, ...), and macros such as `QUDA_OPENMP`, `QUDA_PRECISION` and `QUDA_RECONSTRUCT`. Linking it
  would replace several lines, and would make sure that quda_laph sees QUDA's headers as QUDA was built. But it
  changes the compile and link commands: `QUDA_OPENMP` turns on the line of the log with the number of threads, which
  is wrong as it is ([quda_laph](https://github.com/Tag-E/quda_laph/wiki/quda_laph#notes)), and the new libraries
  must link on the cluster. Test: build with distillation_workspace (`HOST` and `CUBLAS`), compare the compile
  commands (`compile_commands.json`) with those of the current build, and run a short job of each task.
