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

- one existing file `<stub>_level.<k>` is enough to skip the eigensolve, so an incomplete set, left by a job that was
  killed while writing it, makes every later job skip the eigensolve and stop in the perambulator task;
- after that skip the eigenvectors are not in HostGlobal, so the perambulator task needs its own stub; and the
  smeared field that `SMEAR_GAUGE_FIELD` put into HostGlobal stays in the host memory for the rest of the run, since
  only the eigensolve removes it;
- the gauge configuration of the eigenvector files is not checked: files of another configuration are read without
  a message;
- the eigensolve needs the smeared field from `SMEAR_GAUGE_FIELD` (or from a smeared-field file); an input used for
  every job cannot know whether the eigensolve will run, so it keeps `SMEAR_GAUGE_FIELD`, which then smears for
  nothing in the jobs that find the eigenvectors on file.

Proposals A to C below address them; with all three, a job needs only two tasks, `SMEAR_QUARK_FIELD` with the stub and
the perambulator task.

### A: check the whole set of eigenvector files

In `QuarkSmearingHandler::computeLaphEigenvectors`, replace the rule "one file exists, so return" by a decision on
the whole set `<stub>_level.0` to `<stub>_level.<N-1>`, made only when the stub is not empty (today an empty stub
makes the code look for `_level.0`, ... in the working directory):

| The files | Then |
| --- | --- |
| all there and valid | print that the eigenvectors are reused, read them into HostGlobal, remove the smeared field from HostGlobal (`GB::clearSmearedGaugeConfigData()`), return |
| some there, or one of them invalid | stop with the list of the missing or invalid levels: "remove `<stub>_level.*` and submit again" |
| none | compute, as now |

After A the eigenvectors are in HostGlobal after every `SMEAR_QUARK_FIELD`, computed or read, and a perambulator task
that follows it needs no stub; the stub stays supported for inputs without `SMEAR_QUARK_FIELD`.

Notes for the implementation:

- **Valid, without stopping the run.** Opening an incomplete file through the data handlers stops the run
  ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#complete-and-incomplete-files)). The
  eigenvalue file is already inspected without that risk (`inspectExistingLaphEigenvaluesFile`): `IOMap::peekHeader`
  reads the file ID and the header, `iomap_file_is_complete` reads the position of the map, and the header is then
  compared. The same three steps work for each eigenvector file.
- **A completion mark.** After the loop that writes the files, the primary rank writes a small file
  `<stub>_level.complete` (holding, for example, the info XML). The set is complete when the mark, all $`{N}`$ files and
  matching headers are there. For sets written before the mark existed, accept a set whose $`{N}`$ files are all
  there, complete and with matching headers (and write the mark then). The files are written and closed one after
  the other, so at most the last one written is incomplete.
- **No automatic deletion.** Computing over a partial set would fail anyway: the data handler reopens the files on
  disk, so writing a level that is already there is refused (protect mode) and an incomplete file stops the run
  when it is opened; in a set with gaps, a missing level gets the first free suffix, and `writeHeader` stops unless
  the suffix is the level (`level suffix does not match file key`).
- **Reading.** `loadLaphEigenvectors` works only in read mode, and the header checks of the quark smearing and of the
  level run only in read mode, but the handler of `computeLaphEigenvectors` is in write mode. Read through a temporary read-mode handler:
  `QuarkSmearingHandler reader(*gSmearPtr,*uPtr,*qSmearPtr,smearedQuarkFileStub,true); reader.queryLaphEigenvectors();`
- The messages about the eigenvalue file in the skip case stay as they are.

### B: check the gauge configuration of the eigenvector files

`QuarkSmearingHandler::checkHeader` has the comparison of the gauge configuration commented out ("TO MATCH USQCD
CHANGE LATER!!"), so a stub that points to the files of another configuration (a template variable not updated, for
example) gives wrong perambulators without a message.

The check can be switched on again for the files that quda_laph writes: `writeHeader` writes the whole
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
- **Jobs at the same time.** Two jobs that start on a configuration before its eigenvector files exist both run the
  eigensolve and both write the same files; two jobs that write into the same perambulator stub collide
  ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#repeated-and-concurrent-runs)).
  A fix would be a lock file that the primary rank creates exclusively. Until then: chain the jobs of a new
  configuration (with Slurm, `--dependency=afterok:<job id>`), and give jobs that run at the same time their own
  output stubs.
- **Nothing left to compute.** When all records are on file, a perambulator task still loads the gauge field,
  computes the clover term, sets up the multigrid solver and reads the eigenvectors before the check of each source
  finds nothing to do. Looking for missing records first, and returning if there are none, would save that time.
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
