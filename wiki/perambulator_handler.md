**[Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)** · files: [`source/tier5_handlers/perambulator_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.h), [`source/tier5_handlers/perambulator_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.cc)

> **Origin:** `PerambulatorHandler` is upstream code by Colin Morningstar; this fork changed how it selects the source
> eigenvectors, and its files, which are HDF5 files now. `GenPerambulatorHandler`, the generalized perambulators, was
> written for this fork, and its validation is ongoing ([details](#origin)).

The perambulators, the quark propagators between LapH subspaces, and the generalized perambulators of this fork,
which carry a local current between two quark lines. Two classes:

| Class | Computes | Used by the tasks | Modes |
| --- | --- | --- | --- |
| `PerambulatorHandler` (upstream) | $`{\tau(t',t) = V^\dagger(t')\, M^{-1}(t',t)\, V(t)}`$ | `LAPH_QUARK_PERAMBULATORS`, `LAPH_CHECK_PERAMBULATORS`, `LAPH_MERGE_PERAMBULATORS` | `Compute`, `Check`, `Merge`, `ReadOnly` |
| `GenPerambulatorHandler` (this fork) | $`{J_\Gamma(t_f,t,t_i;q)}`$ for 16 matrices $`{\Gamma}`$ and the momenta $`{q}`$ of the current, and the ordinary perambulators of the same inversions | `LAPH_GENER_PERAMBULATORS` | `Compute`, `ReadOnly` |

The physics, the conventions and the reasons for them are on
[Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH); the layout of the files on
[Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files).

## Overview

### What the files hold

Both classes use the Dirac–Pauli basis (`setInverter` stops the run otherwise), spins numbered 1 to 4, and put
$`{\gamma_4 = \mathrm{diag}(1,1,-1,-1)}`$ into the source, because the quark field is annihilated by
$`{\chi = \bar\psi\gamma_4}`$. The records that the computation gives therefore hold

```math
[\tau(t',t)\,\gamma_4]_{ab}^{nk} = \varepsilon_b\, \tau_{ab}^{nk}(t',t), \qquad
[J_\Gamma(t_f,t,t_i;q)\,\gamma_4]_{ab}^{nk} = \varepsilon_b\, J_{\Gamma, ab}^{nk}(t_f,t,t_i;q),
```

with $`{\varepsilon_b = +1}`$ for source spins $`{b = 1, 2}`$ and $`{-1}`$ for $`{b = 3, 4}`$: to get $`{\tau}`$ or
$`{J_\Gamma}`$, change the sign of the entries with source spin 3 or 4. $`{a}`$ is the sink spin, $`{n}`$ the sink
eigenvector, $`{k}`$ the source eigenvector. QUDA's operator is in its "mass normalization"; the solutions are multiplied
by $`{r}`$ = `QuarkActionInfo::getSolutionRescaleFactor()`, which is 1
([quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#notes)), so the records are in QUDA's
normalization.

| File | One file per | Holds | A record |
| --- | --- | --- | --- |
| perambulators, HDF5 | source time $`{t_0}`$ | `peram[t', n, k, a, b]` $`{= \tau(t', t_0)^{nk}_{ab}}`$ (spins 0 to 3): the $`{\gamma_4}`$ is removed when a record is stored | sink spin $`{a}`$, sink time $`{t'}`$, source eigenvector $`{k}`$, source spin $`{b}`$: `peram[t', :, k, a, b]`, $`{N_\mathrm{ev}}`$ numbers |
| generalized perambulators, binary `Laph--QuarkGenPeramb` | source time $`{t_i}`$, sink time $`{t_f}`$, source spin $`{b}`$ (the file key, in the header) | the records as computed, $`{J_\Gamma \gamma_4}`$ | key: sink spin $`{a}`$, insertion time $`{t}`$, source eigenvector $`{k}`$, index $`{g}`$ of $`{\Gamma}`$; $`{N_q N_\mathrm{ev}}`$ numbers, entry $`{i_q N_\mathrm{ev} + n}`$ |

The name of a perambulator file is its stub with `{tsrc}` replaced by $`{t_0}`$, or with `_tsrc<t0>` appended, and
`.h5` ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#perambulators)). A file `<stub>.<N>` of
generalized perambulators has its key in its header, not in $`{N}`$: a new key gets the lowest free $`{N}`$
([filelist_info](https://github.com/Tag-E/quda_laph/wiki/filelist_info), [data_io_handler](https://github.com/Tag-E/quda_laph/wiki/data_io_handler)).
The headers hold the gauge configuration, the two smearings, the quark action and the number of spins; those of the
generalized perambulators also the list of $`{\Gamma}`$ (names and matrices) and the momenta
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#headers)). The inverter is not recorded. A file
of generalized perambulators written before the momenta existed has no list of momenta: it holds $`{q = 0}`$ only,
and is read, and can be completed, as a file of $`{q^2_\mathrm{max} = 0}`$. A run with another list of $`{\Gamma}`$ or
another $`{q^2_\mathrm{max}}`$ than the files of its stub stops: it needs a new stub.

## PerambulatorHandler

### Modes

| Mode | What it does |
| --- | --- |
| `Compute` | Inverts the Dirac matrix with QUDA and writes the perambulators (`computePerambulators`). Loads the gauge field, the clover term and the LapH eigenvectors. |
| `Check` | Checks files: the file matches, and every record is there, without NaN (`setChecks`, `doChecks`). |
| `Merge` | Copies the entries of the files of other stubs into its own, source time by source time (`mergeData`). |
| `ReadOnly` | Reads records (`getData`, `getFullData`, `queryData`); no task of quda_laph uses it. |

### Input

`setComputationSet` reads the `<ComputationSet>` of `LAPH_QUARK_PERAMBULATORS`:

```xml
<ComputationSet>
   <UseMultiSrcInverter>yes</UseMultiSrcInverter>
   <NumSinksBeforeProject>8</NumSinksBeforeProject>
   <NumSinksInProjectBatch>8</NumSinksInProjectBatch>
   <NumEigsInProjectBatch>16</NumEigsInProjectBatch>
   <Computation>
      <SourceTime>0</SourceTime>
   </Computation>
   <Computation>
      <SourceTime>24</SourceTime>
   </Computation>
</ComputationSet>
```

| Tag | Meaning | If absent | Accepted values |
| --- | --- | --- | --- |
| `<UseMultiSrcInverter>` | invert a batch together (`invertMultiSrcQuda`) or one source at a time (`invertQuda`) | `yes` | `yes`, `YES`, `Yes`, `y`, `Y` for yes; anything else is no |
| `<NumSinksBeforeProject>` | sources inverted in one batch before the projection | an error | 1 to $`{N_\mathrm{spin} N_\mathrm{ev}}`$ |
| `<NumSinksInProjectBatch>` | solutions that `laphSinkProject` handles at a time on the GPU | an error | 1 to `<NumSinksBeforeProject>` |
| `<NumEigsInProjectBatch>` | eigenvectors that `laphSinkProject` handles at a time | an error | 1 to $`{N_\mathrm{ev}}`$ |
| `<Computation>` | one source time; repeat for more | no computation | |
| `<SourceTime>` (in `<Computation>`) | the source time $`{t}`$ | an error | 0 to $`{L_t - 1}`$ |
| `<SourceLaphEigvecIndices>` or `<SourceLaphEigvecIndexMin>` and `<SourceLaphEigvecIndexMax>` (in `<Computation>`) | a subset of source eigenvectors: a list, or a range | all $`{N_\mathrm{ev}}`$ | a subset **only in testing mode** ([below](#the-full-set-and-testing-mode)) |

A batch never mixes source spins, so a batch is at most $`{N_\mathrm{ev}}`$ sources; with the multi-source solver QUDA
also refuses more than 128 sources per call (`num_src ... exceeds limit of 128`, after the set-up). Errors stop the
run: `Invalid value N for <NumSinksBeforeProject>: must be between 1 and nEigs*Nspin=...`, `Invalid source time`,
`Invalid src laph eigvec index`, and the messages below. The other tags of the task (`<TestingMode>`,
`<UpperSpinComponentsOnly/>`, `<ExtraSolutionChecks/>`, `<PrintCoefficients/>`, `<ReportGflops/>`,
`<SmearedQuarkFileStub>`, `<FileListInfo>`) are read by the task
([Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#laph_quark_perambulators)).

#### The full set and testing mode

In this fork every source time gets the complete perambulator by default: all sink times, spins and sink
eigenvectors (always), and all source eigenvectors. A subset of source eigenvectors is accepted only if the task
contains `<TestingMode>true</TestingMode>`; without it, the selection tags must select all of them (for example Min 0,
Max $`{N_\mathrm{ev}-1}`$), or the run stops:

```text
LAPH_QUARK_PERAMBULATORS: the input selects a subset of the source LapH eigenvectors (1 of 32 selected, source time 0).
Selecting a subset is only allowed in testing mode: add <TestingMode>true</TestingMode> to the <Task>, ...
```

With or without testing mode, a selection tag given twice, or only one of Min and Max, stops the run
(`each of ... may appear at most once`, `... must be given together`); in `LAPH_CHECK_PERAMBULATORS` it silently
means all eigenvectors. If both a list and a range are given, the list is used, without a message. Min $`{\ge N_\mathrm{ev}}`$ stops it
(`SourceLaphEigvecIndexMin = ... is not a valid index`); a negative Min becomes 0 and a Max beyond
$`{N_\mathrm{ev}-1}`$ becomes $`{N_\mathrm{ev}-1}`$, each with a `WARNING`. Upstream accepted any subset, ignored a
repeated tag or a lone Min or Max (and computed all eigenvectors), and for Min $`{\ge N_\mathrm{ev}}`$ inserted an
index beyond the last eigenvector (reading past the list of eigenvectors).

### The computation

`computePerambulators(extra_checks, print_coeffs, report_gflops)`, after `setInfo`, `setComputationSet` and
`setInverter`:

1. checks that the boundary conditions in time of the quark action and of the gauge configuration agree;
2. loads the gauge field onto the GPU
   ([gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler#the-gauge-field-on-the-gpu)),
   has QUDA compute the clover term (`loadCloverQuda`, for the Wilson-clover operator) unless one is there (`QudaInfo::clover_on_device`), gets the
   LapH eigenvectors ([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigenvector-file)),
   and sets up the multigrid solver if `<InverterInfo>` asks for it (`newMultigridQuda` with the parameters of
   [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info#who-creates-the-multigrid));
3. for each source time: holds the file of the source time in memory, split over the MPI ranks
   ([perambulator_h5_file](https://github.com/Tag-E/quda_laph/wiki/perambulator_h5_file)), read back if it exists
   (its header must match, or the run stops), all NaN otherwise; the log says `perambulator file NAME read: M of N
   records missing` or `... is new`, and how much memory it takes;
4. for each source spin $`{b}`$ and each source eigenvector $`{k}`$: skips the source if all its $`{4 L_t}`$ records
   are in the file (none of their numbers is NaN) and the file list is not in overwrite mode; otherwise builds the
   source $`{\gamma_4 (v_k(t) \otimes e_b)}`$ (`make_source`: the eigenvector on time slice $`{t}`$ in spin component
   $`{b}`$, zero elsewhere, $`{-1}`$ for $`{b = 3, 4}`$) into the next slot of the batch;
5. when the batch is full (or the eigenvectors of this spin end), inverts it ([Convergence](#convergence));
6. projects the converged solutions onto the LapH eigenvectors of every time slice with QUDA's `laphSinkProject`:
   $`{\sum_{\vec x \in t'} \sum_c v_n(x)_c^*\, \mathrm{sol}(x)_{a,c}}`$ for all $`{t'}`$, $`{a}`$, $`{n}`$, summed over the
   ranks; with the factor $`{r}`$, this is the record $`{(a, t', k)}`$ of $`{\tau\gamma_4}`$;
7. stores the records in the file held in memory, times $`{\varepsilon_b}`$ (without the $`{\gamma_4}`$; each rank
   keeps the rows $`{(t', n)}`$ it holds);
8. after each source spin, writes the file whole, in one parallel write, under a temporary name that is then renamed
   (a *checkpoint*: `perambulator file NAME written in S seconds (M of N records missing)`); a job that stops loses at
   most the source spin in progress.

The time of the output (`Total file writing time`) is that of the stores in memory (`Storing this batch in memory
took ...`), of the reading of an existing file, and of the checkpoints.

With `<ExtraSolutionChecks/>`, QUDA applies the Dirac operator to each solution and
[`compare_latt_fields`](https://github.com/Tag-E/quda_laph/wiki/field_ops#notes) prints the largest difference from
the source; it never stops the run. With `<PrintCoefficients/>` every record is printed, with `<ReportGflops/>` the
value QUDA returns in `gflops` ([Notes](#notes)).

#### Convergence

| Solver | A solution is written if | Otherwise |
| --- | --- | --- |
| multi-source | the iteration count of the batch is above 0 and below `<MaxIterations>`; or, if not, its own residual is at most the tolerance | `This inversion failed to reach required tolerance` |
| single-source | the iteration count is above 0 and below `<MaxIterations>` (a residual above the tolerance is only reported) | `Inversion FAILED to converge before max iteration reached` |

A solution that is not written leaves its records missing: the task still ends with "ran successfully", and running
the same input again computes them.

### Check and Merge

- **Check** (`LAPH_CHECK_PERAMBULATORS`). `setChecks` reads `<CheckSet>` with `<Check>` blocks of the same form as the
  `<Computation>` blocks (no testing mode is needed: checking reads only). `doChecks(stub, verbose)` gives each check
  (one source time) to one rank in turn, which reads the file alone, one sink time at a time, and writes one log per
  source spin, `<stub>_<n>.checklog` with $`{n = 4 \times}`$ (number of the check) $`{+ b - 1}`$, the numbering of the
  binary files: `Checks OK`, or `Some checks FAILED` and, if verbose, why: the file is missing or does not match, or a
  record is missing (`Record missing (NaN) for <RecordKey>...`). A record that contains NaN counts as missing.
- **Merge** (`LAPH_MERGE_PERAMBULATORS`). `mergeData(files)` takes, for every source time whose file of the stub of
  `files` exists, the entries computed there (not NaN) into the handler's own file of that source time, which is
  created if missing; both files must match the handler. An entry already in the output with another value stops the
  run (`N entries of FILE differ ...`), unless the output list is in overwrite mode, which replaces it; equal entries
  are fine, so merging twice changes nothing. The log says `merged A into B: N entries added, M identical, R
  replaced`. Merging the files of testing-mode runs with different source eigenvectors gives the complete file.

### Changes in this fork to PerambulatorHandler

| Change | Commit | Why |
| --- | --- | --- |
| `setComputationSet(xml, testing_mode)`: the full set of source eigenvectors by default, subsets only in testing mode ([above](#the-full-set-and-testing-mode)) | [5a27c74](https://github.com/Tag-E/quda_laph/commit/5a27c74) | the perambulators of production runs must be complete; a subset is for tests |
| repeated or lone selection tags stop the run | 5a27c74 | a typo must not silently change what is computed |
| `SourceLaphEigvecIndexMin` $`{\ge N_\mathrm{ev}}`$ stops the run; clamping prints a warning | [49dae75](https://github.com/Tag-E/quda_laph/commit/49dae75) | upstream used an index past the last eigenvector |
| `errorLaph` instead of `errorQuda` when the basis is not Dirac–Pauli | 49dae75 | the message on every rank, and the GPU freed before the run stops |
| `friend class GenPerambulatorHandler` | [beacecc](https://github.com/Tag-E/quda_laph/commit/beacecc) | the generalized handler writes ordinary perambulators through it |
| testing-mode and default-size lines in the log; an `int` cast in a print | 5a27c74 | |
| HDF5 files: one per source time, held in memory while computed and written at checkpoints, $`{\tau}`$ without $`{\gamma_4}`$, NaN for missing entries; check, merge and the getters on these files; `outputFileList` instead of the suffix map; `getData` returns by value | the HDF5 output (December 2026) | the layout of distillation_workspace's conversion, written directly, in few large parallel writes ([perambulator_h5_file](https://github.com/Tag-E/quda_laph/wiki/perambulator_h5_file)) |

## GenPerambulatorHandler

### The method

The generalized perambulator, for a local matrix $`{\Gamma}`$ inserted at time $`{t}`$ with momentum $`{q}`$, is

```math
J_\Gamma(t_f,t,t_i;q) = \sum_{\vec x} e^{-iq\cdot x}\, V^\dagger(t_f)\, M^{-1}(t_f; \vec x, t)\, \Gamma\, M^{-1}(\vec x, t; t_i)\, V(t_i),
```

($`{x}`$ the global spatial coordinate, from the lattice site 0). It is computed with two sets of ordinary
perambulator solves ("two-sided" method), $`{S = M^{-1}}`$ in the Dirac–Pauli basis:

- the **source leg**, from $`{t_i}`$: $`{F_{k,b} = S\,\gamma_4\,\eta_{k,b}(t_i)}`$ for the source eigenvectors $`{k}`$ and
  spins $`{b}`$, with $`{\eta_{k,b}(t) = v_k(t) \otimes e_b}`$;
- the **sink leg**, from $`{t_f}`$: $`{B_{n,s} = S\,\gamma_4\,\eta_{n,s}(t_f)}`$ for **all** eigenvectors $`{n}`$ and
  spins $`{s}`$.

The propagator from the insertion point to $`{t_f}`$ would need a solve from every point $`{x}`$; $`{\gamma_5}`$-hermiticity,
$`{S(y;x) = \gamma_5 S(x;y)^\dagger \gamma_5}`$, turns it into the sink leg. In the Dirac–Pauli basis
$`{\gamma_5 = \gamma_4\gamma_1\gamma_2\gamma_3}`$ is the permutation $`{P}`$ that swaps spins $`{1 \leftrightarrow 3}`$,
$`{2 \leftrightarrow 4}`$, so $`{\gamma_5\,\eta_{n,a} = \eta_{n,a'}}`$ with $`{a' = a \pm 2}`$, and

```math
\eta_{n,a}(t_f)^\dagger\, S(t_f; x) = \left[S(x;t_f)\,\eta_{n,a'}(t_f)\right]^\dagger P = \varepsilon_{a'}\, B_{n,a'}(x)^\dagger\, P .
```

The two $`{\gamma_5}`$ act outside the inverse, so the sink leg is an ordinary solve (with source time $`{t_f}`$), and
their sign does not matter. The stored record is a local contraction on the slice $`{t}`$:

```math
\mathrm{rec}[\,i_q N_\mathrm{ev} + n\,] = r^2\, \varepsilon_{a'} \sum_{\vec x \in t} e^{-iq\cdot x}\, B_{n,a'}(x)^\dagger\, (P\Gamma)\, F_{k,b}(x)
= \left[J_\Gamma(t_f,t,t_i;q)\,\gamma_4\right]_{ab}^{nk}.
```

$`{P\Gamma}`$ is $`{\Gamma}`$ with its rows 1, 3 and 2, 4 exchanged. The contraction is done by
[gen_perambulator_kernels](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_kernels) on the host or by
[gen_perambulator_gpu](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_gpu) on the GPU. The phase is a number
at the site, so it does not interfere with the $`{\gamma_5}`$ relation. The method needs $`{\gamma_5}`$-hermiticity,
which holds for the Wilson-clover operator, with the linear or the exponentiated clover term.

### Dirac matrices

The basic matrices, in the Dirac–Pauli basis that QUDA uses with `QUDA_DIRAC_PAULI_GAMMA_BASIS`:

```math
\gamma_k = \begin{pmatrix} 0 & -i\sigma_k \\ i\sigma_k & 0 \end{pmatrix}, \quad
\gamma_4 = \begin{pmatrix} 1 & 0 \\ 0 & -1 \end{pmatrix}, \quad
\gamma_5 = \gamma_4\gamma_1\gamma_2\gamma_3 = \begin{pmatrix} 0 & 1 \\ 1 & 0 \end{pmatrix}.
```

They are the DeGrand–Rossi matrices of [field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops#conventions) in
this basis. Note the sign of $`{\gamma_5}`$: QUDA's header defines $`{\gamma_5 = \gamma_1\gamma_2\gamma_3\gamma_4}`$, which
is $`{-\gamma_4\gamma_1\gamma_2\gamma_3}`$.

**The default list.** Without `<InsertionGammas>`, the 16 products
$`{\Gamma_g = \gamma_1^i\gamma_2^j\gamma_3^k\gamma_4^l}`$, $`{g = i + 2j + 4k + 8l}`$ (bit $`{\mu-1}`$ of $`{g}`$ says
whether $`{\gamma_\mu}`$ is a factor, multiplied from the left), are computed:

| $`{g}`$ | name | $`{g}`$ | name |
| --- | --- | --- | --- |
| 0 | `1` | 8 | `gamma4` |
| 1 | `gamma1` | 9 | `gamma1 gamma4` |
| 2 | `gamma2` | 10 | `gamma2 gamma4` |
| 3 | `gamma1 gamma2` | 11 | `gamma1 gamma2 gamma4` |
| 4 | `gamma3` | 12 | `gamma3 gamma4` |
| 5 | `gamma1 gamma3` | 13 | `gamma1 gamma3 gamma4` |
| 6 | `gamma2 gamma3` | 14 | `gamma2 gamma3 gamma4` |
| 7 | `gamma1 gamma2 gamma3` | 15 | `gamma1 gamma2 gamma3 gamma4` |

They are a basis of the $`{4 \times 4}`$ matrices ($`{\mathrm{Tr}\,\Gamma_g^\dagger\Gamma_h = 4\delta_{gh}}`$), so the
generalized perambulator of any local $`{\Gamma}`$ follows from the stored ones,
$`{J_\Gamma = \frac14 \sum_g \mathrm{Tr}(\Gamma_g^\dagger\Gamma)\, J_{\Gamma_g}}`$, and computing all 16 costs no extra
inversion. Each standard structure is a single $`{\Gamma_g}`$ times $`{\pm 1}`$ or $`{\pm i}`$, with
$`{\gamma_5 = \gamma_4\gamma_1\gamma_2\gamma_3}`$ and $`{\sigma_{\mu\nu} = \frac{i}{2}[\gamma_\mu, \gamma_\nu]}`$:

| Structure | In the list | Structure | In the list |
| --- | --- | --- | --- |
| $`{1}`$ | $`{\Gamma_0}`$ | $`{\gamma_5}`$ | $`{-\Gamma_{15}}`$ |
| $`{\gamma_1}`$ | $`{\Gamma_1}`$ | $`{\gamma_1\gamma_5}`$ | $`{-\Gamma_{14}}`$ |
| $`{\gamma_2}`$ | $`{\Gamma_2}`$ | $`{\gamma_2\gamma_5}`$ | $`{\Gamma_{13}}`$ |
| $`{\gamma_3}`$ | $`{\Gamma_4}`$ | $`{\gamma_3\gamma_5}`$ | $`{-\Gamma_{11}}`$ |
| $`{\gamma_4}`$ | $`{\Gamma_8}`$ | $`{\gamma_4\gamma_5}`$ | $`{\Gamma_7}`$ |
| $`{\sigma_{12}}`$ | $`{i\,\Gamma_3}`$ | $`{\sigma_{23}}`$ | $`{i\,\Gamma_6}`$ |
| $`{\sigma_{13}}`$ | $`{i\,\Gamma_5}`$ | $`{\sigma_{24}}`$ | $`{i\,\Gamma_{10}}`$ |
| $`{\sigma_{14}}`$ | $`{i\,\Gamma_9}`$ | $`{\sigma_{34}}`$ | $`{i\,\Gamma_{12}}`$ |

For example, the records of $`{\gamma_3\gamma_5}`$ are those of $`{g = 11}`$ with the opposite sign.

**Names.** In testing mode, `<InsertionGammas>` can give another list: each `<Gamma>` is a product, from the left, of
the factors `1` (or `identity`), `gamma1` to `gamma5`, `gammax`, `gammay`, `gammaz`, `gammat` and `gamma0` (both
$`{\gamma_4}`$), separated by blanks. The name is stored in a canonical form (aliases resolved, identity factors dropped,
single blanks: `1 gammat gamma5` becomes `gamma4 gamma5`). An unknown factor, an empty `<Gamma>` or the same name (after the canonical
form) given twice stops the run; two different products that give the same matrix are not detected. The position in the list is the index $`{g}`$ of the records, and the header stores each name with its
matrix (row = sink side, column = source side), so the files describe themselves.

### Input

The task reads the files and flags ([Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#laph_gener_perambulators));
`setComputationSet` reads its `<ComputationSet>`:

```xml
<ComputationSet>
   <UseMultiSrcInverter>yes</UseMultiSrcInverter>
   <NumSinksBeforeProject>8</NumSinksBeforeProject>
   <NumSinksInProjectBatch>8</NumSinksInProjectBatch>
   <NumEigsInProjectBatch>8</NumEigsInProjectBatch>
   <InsertionMomentumSquaredMax>3</InsertionMomentumSquaredMax>
   <Computation>
      <SourceTime>0</SourceTime>
      <SinkTime>12</SinkTime>
   </Computation>
</ComputationSet>
```

| Tag | Meaning | If absent | Accepted values |
| --- | --- | --- | --- |
| `<UseMultiSrcInverter>`, `<NumSinksBeforeProject>`, `<NumSinksInProjectBatch>`, `<NumEigsInProjectBatch>` | as for `LAPH_QUARK_PERAMBULATORS` ([above](#input)); the batch size limit is $`{4N_\mathrm{ev}}`$, and the two projection tiles serve the ordinary perambulators | as there | as there |
| `<InsertionMomentumSquaredMax>` | $`{q^2_\mathrm{max}}`$: all integer $`{n}`$ with $`{n^2 \le q^2_\mathrm{max}}`$, $`{q = 2\pi n/L}`$ ([gen_perambulator_kernels](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_kernels#momentum-phases)); a physics choice, allowed in every mode | 0 (only $`{q = 0}`$) | an integer $`{\ge 0}`$, at most once; the momenta must not alias on the lattice |
| `<InsertionGammas>` | the list of $`{\Gamma}`$ ([above](#dirac-matrices)) | the 16 defaults | another list **only in testing mode** |
| `<Computation>` | one pair $`{(t_i, t_f)}`$; repeat for more | no computation | |
| `<SourceTime>`, `<SinkTime>` | $`{t_i}`$, $`{t_f}`$ | an error | 0 to $`{L_t - 1}`$, in either order |
| `<InsertionTimes>` (a list) or `<InsertionTimeMin>` and `<InsertionTimeMax>` | insertion times | all times from $`{\min(t_i,t_f)}`$ to $`{\max(t_i,t_f)}`$, both included, no wrapping: $`{\vert t_f - t_i\vert + 1}`$ times | other times **only in testing mode** (any times 0 to $`{L_t - 1}`$) |
| `<SourceLaphEigvecIndices>` or `<SourceLaphEigvecIndexMin>` and `<SourceLaphEigvecIndexMax>` | source eigenvectors | all $`{N_\mathrm{ev}}`$ | a subset **only in testing mode**, the same rules as [above](#the-full-set-and-testing-mode) |

Without testing mode the selection tags must give exactly the default set (the default list of $`{\Gamma}`$ in the
default order). `<UpperSpinComponentsOnly/>` is refused: the method needs all four spins.

### The computation

`computeGenPerambulators(extra_checks, print_coeffs, report_gflops)`, after `setPerambulatorFileList`,
`setComputationSet` and `setInverter`:

1. like `computePerambulators`: boundary conditions, gauge field, clover term, eigenvectors, multigrid; builds the
   phase tables of the momenta, and in the GPU build the cuBLAS object;
2. takes the computations **sorted by sink time** (`setComputationSet` sorts them, keeping the input order for equal
   sink times), so that computations with the same $`{t_f}`$ follow each other;
3. for each computation, each source spin $`{b}`$ (one file $`{(t_i, t_f, b)}`$) and each source eigenvector $`{k}`$,
   decides what the source is needed for:
   - **generalized records** are needed if one of the records $`{(a, t, k, g)}`$ of the computation is missing, or
     the file list is in overwrite mode;
   - **ordinary records** are needed if one of the $`{4L_t}`$ records of $`{(t_i, b, k)}`$ is missing from the ordinary
     file list ([below](#the-ordinary-perambulators-computed-alongside));
   - if neither, the source is skipped (`these generalized and ordinary perambulators already computed...`); if only
     one is needed, the log says so (`... inverting for the ordinary perambulators only`, or
     `... inverting for the generalized perambulators only`);
4. computes the sink leg if generalized records are needed and the cached one does not cover this sink time and its
   insertion times ([The sink leg](#the-sink-leg));
5. builds the source as `PerambulatorHandler` does, into the next slot of the batch, and inverts the batch when it is
   full or the eigenvectors of this spin end ([Convergence](#convergence), the same rules; a source-leg solution that
   did not converge is not written, `Source-leg solution for eigvec k NOT WRITTEN to file`);
6. contracts the converged solutions that need generalized records with the sink leg on the insertion slices of the
   rank, for all $`{\Gamma}`$ and momenta, sums over the ranks and writes the records (`contractAndWrite`); projects
   those that need ordinary records onto the LapH eigenvectors and writes them (`projectAndWritePerambulators`); then
   flushes the file.

The batch is contracted in chunks of solutions, so that the buffer of the sums, (insertion times) $`{\times}`$ 16
$`{\times N_q \times 4N_\mathrm{ev} \times}`$ (solutions in the chunk) complex numbers, stays below 1 GiB per rank; a
chunk has at least one solution.

#### The sink leg

The sink leg is $`{4N_\mathrm{ev}}`$ solves from $`{t_f}`$, in batches. Of each solution only the insertion time slices
are kept, those that the rank holds, spin-split ([gen_perambulator_kernels](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_kernels#spin-split-slices));
in the GPU build they are then copied to the GPU. It keeps the slices of the **union** of the insertion times of all
computations with that sink time, so it is computed once for all of them; it is computed only when a generalized
record is missing, so a rerun with everything on file does no solve. A sink-leg solve that does not converge stops the
run (`Sink-leg inversion ... failed to converge: generalized perambulators cannot be computed`), since every record
needs all $`{4N_\mathrm{ev}}`$ of them. The full solutions also give the ordinary perambulators of source time
$`{t_f}`$, which are written if needed.

### The ordinary perambulators computed alongside

The solves of both legs are exactly those of `LAPH_QUARK_PERAMBULATORS` (the same source, the same QUDA parameters), so
every run also writes ordinary perambulators, with no extra inversion: for source time $`{t_i}`$ with the computed
source eigenvectors (all by default) and, whenever the sink leg is computed, for source time $`{t_f}`$ with all
eigenvectors. For one computation $`{(t_i, t_f)}`$ with the set $`{K}`$ of source eigenvectors, the task makes
$`{4\vert K\vert + 4N_\mathrm{ev}}`$ solves and writes $`{J_\Gamma}`$, $`{\tau(\cdot, t_i)}`$ and $`{\tau(\cdot, t_f)}`$; separate
runs of the two tasks would need $`{8\vert K\vert + 8N_\mathrm{ev}}`$ solves for the same three. The ordinary
perambulators go to a second file list, `<PerambulatorFileListInfo>`, which must have another stub, in the format
of `PerambulatorHandler` (one HDF5 file per source time): the handler writes them through an internal
`PerambulatorHandler` in `Merge` mode (`setPerambulatorFileList`), which holds at most two files in memory, those of
$`{t_i}`$ and $`{t_f}`$ (a third one needed writes and releases the one used least recently). The files are written
after each source spin of the source leg (the file of $`{t_i}`$) and at the end of each sink leg (the file of
$`{t_f}`$). The list may be shared with `LAPH_QUARK_PERAMBULATORS` runs, and read by the check and merge tasks. A
record already on file is kept (unless the list is in overwrite mode, and then it is rewritten at most once per run);
the projection is QUDA's `laphSinkProject`, as in `computePerambulators`.

### Repeated and concurrent runs

- **Restarting.** A run that stopped (at the time limit of a job, for example) is completed by running the same input
  again: records already on file are not computed again. A perambulator file holds what was computed up to its last
  checkpoint (the end of a source spin), and is always complete and readable: a job killed while writing it leaves
  the previous version, and a temporary file `.<name>.tmp-<tag>` that can be removed. A binary file of generalized
  perambulators that was being written when the job was killed is incomplete and stops the next run; remove it
  ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#complete-and-incomplete-files)).
- **Runs one after another** may share the stubs. A perambulator file is found by its name (the source time is in
  it), so a source time already on file, computed by an earlier run of either task, is read and completed; a pair
  $`{(t_i, t_f)}`$ of generalized perambulators that is not on file gets new files. The log lists the perambulator
  files (with their missing records) and the suffix map of the generalized perambulators before and after the
  computation.
- **Jobs running at the same time** may share the stub of the perambulators if they compute different source times:
  each source time has its own file. Two jobs that compute the *same* source time into the same file (for example two
  `LAPH_GENER_PERAMBULATORS` jobs with a common $`{t_i}`$ or $`{t_f}`$) each hold their own copy in memory, and the
  last one to write wins: the records of the other are lost (the file stays readable, and a later run computes them
  again). The binary files of generalized perambulators must not share a stub at all: each job reads the keys of the
  existing files once, at its start, and does not see the files that another job creates later; two jobs can then
  create two files with the same key, after which every handler of that stub stops (`duplicate keys in fileMap`), or
  write the same file. Give concurrent jobs their own stubs (for example with $`{t_i}`$ and $`{t_f}`$ in them, or
  `{tsrc}` templates in separate folders); the perambulators can be merged afterwards with `LAPH_MERGE_PERAMBULATORS`.

### MPI

Every rank runs the same code; QUDA's calls, the file accesses and the sums are collective. Each rank holds and
contracts only the insertion slices of its sublattice; one `MPI_Allreduce` per chunk adds the partial sums, and ranks
that hold none of the slices add zeros. The decisions (what is needed, what converged) depend only on the files and on
QUDA's results, which all ranks see alike. With ranks split in time, the ranks without insertion slices wait in the
sum; the timing report prints the minimum and maximum of the contraction time over the ranks. Split the lattice in
space rather than in time (`-npartitions`, [Running](https://github.com/Tag-E/quda_laph/wiki/Running#the-mpi-ranks-and-the-lattice)),
so that the insertion slices are spread over all the ranks and GPUs.

**The log.** At the start, the task says where the contraction runs, with
`Generalized perambulator contraction on the host CPU (host CBLAS zgemm)` or
`Generalized perambulator contraction on the GPU with cuBLAS (rank 0: device N, name)`, and how many host threads it
has (`Host threading: ...`). After each batch it prints the times of the extraction, of the contraction with its
parts (phases, zgemm with its Gflop/s, projection, and the copies in the GPU build), of the MPI sum and of the
output; at the end their totals, and the minimum and maximum over the ranks of the contraction, zgemm and MPI-sum
times. The other times are those of rank 0. Compare the contraction with the time in the inverter to see which
dominates: the contraction grows as $`{N_\mathrm{ev}^2 N_q}`$, the solves only as $`{N_\mathrm{ev}}`$.

### Memory and cost

| | Amount |
| --- | --- |
| solves per sink time $`{t_f}`$ | $`{4N_\mathrm{ev}}`$, shared by all computations with that $`{t_f}`$ |
| solves per computation | $`{4 \times}`$ (source eigenvectors) = $`{4N_\mathrm{ev}}`$ by default |
| numbers per computation | $`{16 \cdot N_q \cdot (\vert t_f - t_i\vert + 1) \cdot N_\mathrm{ev}^2 \cdot 16}`$ complex numbers, 16 bytes each |
| sink leg in host memory | $`{16 \cdot 12 \cdot V_3 \cdot n_t \cdot 4N_\mathrm{ev}}`$ bytes over all ranks, $`{V_3}`$ the spatial volume, $`{n_t}`$ the kept slices |
| GPU build | the same sink leg on the GPUs, plus the phase tables ($`{16 \cdot 3 V_3 \cdot n_t \cdot N_q}`$ bytes) and work buffers of about 2 GiB per rank at most (more if a single momentum needs more) |
| ordinary perambulator files in host memory | at most two files of $`{16 \cdot 16 \cdot L_t N_\mathrm{ev}^2}`$ bytes, split over all ranks ([perambulator_h5_file](https://github.com/Tag-E/quda_laph/wiki/perambulator_h5_file#memory)); `LAPH_QUARK_PERAMBULATORS` holds one |

For example, $`{24^3 \times 48}`$ with $`{N_\mathrm{ev} = 32}`$: 0.34 GB of sink leg per kept slice. The number of
solves does not depend on the number of $`{\Gamma}`$, of momenta or of insertion times; the contraction time and the
file size grow with their product. `setComputationSet` prints the sizes for each computation and sink time. If the
computations of one sink time have $`{t_i}`$ on both sides of $`{t_f}`$, the union of their insertion times spans both
sides; put them into separate tasks to limit the memory (at the cost of solving the sink leg twice).

### Reading the files

The functions of [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#reading-the-files) read these files.
A complete set for one pair $`{(t_i, t_f)}`$ (four files, one per $`{b}`$) fits a numpy array
`Jg4[g, iq, t - tmin, n, k, a, b]` of shape $`{(16, N_q, n_t, N_\mathrm{ev}, N_\mathrm{ev}, 4, 4)}`$:

```python
import numpy as np
# files: the four files whose <FileKey> has this SourceTime and SinkTime (see their headers)
for path in files:
    file_id, header, records = read_iomap(path)
    b = int(header.split("<SourceSpin>")[1].split("<")[0]) - 1          # source spin, 0-based
    for (w0, w1), position in records.items():
        a, t, k, g = w0 & 3, (w0 >> 2) & 0x7FFF, w0 >> 17, w1
        rec = read_vector(path, position, "<c16").reshape(nq, nev)      # [iq, n]
        Jg4[g, :, t - tmin, :, k, a, b] = rec
J = Jg4.copy(); J[..., 2:] *= -1                                         # remove the gamma_4: source spins 3, 4
```

The ordinary perambulators of one source time are one HDF5 file, read with h5py
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#reading-the-hdf5-files)):
`h5py.File(name)["peram"][...]` is the array `tau[t', n, k, a, b]` of shape
$`{(L_t, N_\mathrm{ev}, N_\mathrm{ev}, 4, 4)}`$, already without the $`{\gamma_4}`$, NaN where a record is missing.

### Validation

**On the cluster**, `LAPH_GENER_PERAMBULATORS` has been run on one configuration, also with momenta up to
$`{q^2_\mathrm{max} = 6}`$ and with the GPU contraction: the solves converge and the files are written. The values have
**not** yet been checked: neither against another code, nor through a physical quantity, nor with the
$`{\gamma_5}`$-hermiticity relations of [Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH#checks);
the ordinary perambulators written alongside have not been compared with those of `LAPH_QUARK_PERAMBULATORS`, the GPU
contraction not with the host one, and runs with different numbers of ranks not with each other.

**On the host**, without QUDA, a test program built on the sources of tiers 1 to 5 in a serial build ran both handlers
end to end on a $`{4^3 \times 8}`$ lattice with 3 eigenvectors. QUDA was replaced by stand-ins whose "solver" applies a
random, non-local, $`{\gamma_5}`$-hermitian matrix $`{S}`$, and whose `laphSinkProject` follows QUDA's code. It checked:

- every record of four computations ($`{t_i < t_f}`$, $`{t_i > t_f}`$, $`{t_i = t_f}`$, two computations sharing a sink
  leg), 16 matrices and 7 momenta, against a direct evaluation of the definition that does not use $`{\gamma_5}`$-hermiticity:
  the largest relative difference was about $`{2 \times 10^{-15}}`$; the ordinary records agreed exactly;
- that `LAPH_QUARK_PERAMBULATORS` (with the multi-source and the single-source solver) gives exactly the ordinary
  perambulators that `LAPH_GENER_PERAMBULATORS` writes;
- the $`{\gamma_5}`$-hermiticity relations between the stored records of $`{(t_i, t_f)}`$ and $`{(t_f, t_i)}`$, to
  $`{10^{-13}}`$;
- the number of solves (one sink leg per sink time), that a second run does none, the reuse of ordinary perambulators
  of an earlier run, the single-source path, testing mode with subsets, the selection errors, the headers (also one
  without momenta, from before they existed), the convergence rules, and the check and merge modes;
- the same in the build with the GPU contraction, with CUDA and cuBLAS replaced by stand-ins.

Deliberate changes to a copy of the code (the row swap of $`{P\Gamma}`$, the spin of a sink-leg column, the cache of
the sink leg, the sorting, the $`{\gamma_4}`$ of the sources, the restart test, the header check, ...) were each caught.
This tests the code's bookkeeping and conventions under the assumption that QUDA solves and projects as its source
says; it does not test QUDA, MPI, or the GPU.

## Classes and functions

Both classes are in the namespace `LaphEnv`; neither can be copied.

### PerambulatorHandler

| Member | What it does |
| --- | --- |
| `PerambulatorHandler(gauge, gsmear, qsmear, action, files, smeared_quark_filestub, upper_spin_only=false, mode=ReadOnly, gauge_str)`, `setInfo(...)` | A handler for one set of parameters and one file list; `Compute` also connects the gauge and eigenvector handlers. `gauge_str` is not used. |
| `setInverter(InverterInfo)`, `getInverterInfo()` | The solver (`Compute` only); stops the run if the basis is not Dirac–Pauli. `getInverterInfo` is broken ([Notes](#notes)). |
| `setComputationSet(xml, testing_mode=false)`, `clearComputationSet()` | The source times and eigenvectors ([Input](#input)). |
| `computePerambulators(extra_checks, print_coeffs, report_gflops)` | The computation ([above](#the-computation)). |
| `getData(t', a, t, b, k)`, `getFullData(t', a, t, b, n)`, `queryData(...)`, `queryFullData(...)` | Read records (`ReadOnly`, `Check`; spins 1 to 4) from the HDF5 file, on the primary rank, broadcast (collective): a vector of $`{N_\mathrm{ev}}`$ numbers, returned by value, or the $`{n \times n}`$ matrix of the first $`{n}`$ eigenvectors; the $`{\gamma_4}`$ is put back, so they return $`{\tau\gamma_4}`$ as they did with the binary files. |
| `setChecks(xml)`, `doChecks(stub, verbose=true)` | Check mode ([above](#check-and-merge)). |
| `mergeData(files)` | Merge mode. |
| `getFileName(t0)`, `outputFileList()` | The file of a source time; the files of the stub that exist, with their missing records (collective). |
| getters: `getGaugeConfigurationInfo()`, ..., `getNumberOfLaplacianEigenvectors()`, `getTimeExtent()`, `getHeader(xml)` | |
| nested: `RecordKey`, `PerambComputation(s)`, `Mode`, `DataType` | The name of a record (in the check logs), the computation list. |
| private, used by `GenPerambulatorHandler`: `putRecord`, `isRecordOnFile`, `isSourceComplete`, `writeFile`, `closeAllFiles` | The files held in memory (`openFile`: at most `maxOpenFiles` at a time). |

### GenPerambulatorHandler

| Member | What it does |
| --- | --- |
| `GenPerambulatorHandler(gauge, gsmear, qsmear, action, files, smeared_quark_filestub, gammas, q2max, mode=ReadOnly, gauge_str)`, `setInfo(...)` | A handler; the list of $`{\Gamma}`$ and $`{q^2_\mathrm{max}}`$ are part of the headers, so they are given here (an existing file with others stops the run). |
| static: `defaultInsertionGammas()`, `parseInsertionGammas(xml)`, `canonicalGammaName(name)`, `gammaMatrixFromName(name)`, `selectInsertionGammas(xml, testing_mode)`, `selectInsertionMomentumSqMax(xml)`, `defaultInsertionTimes(ti, tf)` | The matrices, their names and the defaults ([above](#dirac-matrices)). |
| `setPerambulatorFileList(files)`, `getPerambulatorFileListInfo()`, `outputPerambulatorFileList()` | The ordinary perambulator files (`Compute`, required); their stub must differ. |
| `setInverter`, `getInverterInfo`, `setUpPreconditioning` | As for `PerambulatorHandler`. |
| `setComputationSet(xml, testing_mode=false)`, `clearComputationSet()` | The computations ([Input](#input-1)). |
| `computeGenPerambulators(extra_checks, print_coeffs, report_gflops)` | The computation. |
| `getData(ti, tf, b, a, t, k, g)` | A whole record, $`{N_q N_\mathrm{ev}}`$ numbers (`ReadOnly`). |
| `getData(ti, tf, b, a, t, k, g, Momentum)` | The $`{N_\mathrm{ev}}`$ numbers of one momentum. |
| `queryData(ti, tf, b, a, t, k, g)` | Whether the record is on file. |
| `getInsertionGammaNames()`, `getInsertionMomenta()`, `getMomentumIndex(q)`, `getMaxInsertionMomentumSquared()` | The lists of the headers. |
| `outputSuffixMap()`, `getSuffixMap()`, `getFileMap(xml)`, `getHeader(xml)`, other getters | |
| nested: `GenRecordKey`, `GenFileKey`, `GenPerambComputation(s)`, `Mode`, `DataType`, `SpinMatrix` | |

## Usage

`LAPH_GENER_PERAMBULATORS`, in
[`source/tier6_tasks/task_quark_perambulators.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_quark_perambulators.cc):

```cpp
 vector<string> insertion_gammas(GenPerambulatorHandler::selectInsertionGammas(xmlcmp,testing_mode));
 int insertion_momsq_max=GenPerambulatorHandler::selectInsertionMomentumSqMax(xmlcmp);
 GenPerambulatorHandler Q(gaugeinfo,gSmear,qSmear,quark,files,
                          smeared_quark_filestub,insertion_gammas,insertion_momsq_max,mode);
 Q.setPerambulatorFileList(peramb_files);
 Q.setComputationSet(xmlcmp,testing_mode);
 Q.setInverter(invinfo);
 Q.computeGenPerambulators(extra_soln_check,print_coeffs,report_gflops);
```

`LAPH_QUARK_PERAMBULATORS` does the same with a `PerambulatorHandler` in `Compute` mode; `LAPH_CHECK_PERAMBULATORS`
and `LAPH_MERGE_PERAMBULATORS` use the `Check` and `Merge` modes. To read generalized perambulators in C++, build a
`GenPerambulatorHandler` in `ReadOnly` mode with the list of $`{\Gamma}`$ and the $`{q^2_\mathrm{max}}`$ of the files.

## Notes

Problems found while writing these pages, by reading the code and with the test program; none is fixed yet, unless
the note says so.

- **`<UpperSpinComponentsOnly/>` breaks `LAPH_QUARK_PERAMBULATORS`.** With two spins, the array that receives the
  projection has room for 2 spins, but QUDA's `laphSinkProject` always writes 4: it writes past the array (heap
  corruption) and the records mix spins and times. With the stand-ins, the run crashed (`malloc(): invalid size`), and
  AddressSanitizer reported a heap-buffer-overflow. Do not use the option.
- **Freeing the handler reads freed memory.** `clear()`, also run by the destructor, deletes the `InverterInfo` and
  then destroys the multigrid solver; QUDA's multigrid keeps a reference to the multigrid parameters, which the
  `InverterInfo` owned, and reads them while it is destroyed (`MG::~MG`, QUDA's `develop` branch). With the stand-ins
  (which read the parameters as QUDA does), AddressSanitizer reported a heap-use-after-free. It happens at the end of
  every task with `GCR_MULTIGRID`, in both classes; it may well go unnoticed, but it is undefined behaviour.
- **A merge that met a record already in its output** (merging again, overlapping inputs) used to throw, from
  `IOMap`, a `std::string` that nothing caught: the program terminated. With the HDF5 files, an equal entry is fine and
  a different one stops the run with a message (or is replaced in overwrite mode).
- **"gflops" is not a rate.** In QUDA's `develop` branch, the field `gflops` that `<ReportGflops/>` prints ("... speed
  was N gflops") holds the total GFLOP count of the call; QUDA's own tests divide it by `secs`.
- **`PerambulatorHandler::getInverterInfo()` tests the wrong condition**: it stops the run when the inverter *is* set.
  No code calls it. (`GenPerambulatorHandler`'s is correct.)
- **Convergence.** A single-source solve that needs exactly `<MaxIterations>` iterations counts as failed, even with a
  small residual; with the multi-source solver, the residuals are ignored when the batch's iteration count is below
  the maximum. Skipped solutions leave missing records and the task still reports success
  ([Convergence](#convergence)).
- **Partly filled generalized files.** Whether a source is needed is decided for all its generalized records at once.
  If a file holds only some of them (for example from a testing-mode run with fewer insertion times on the same
  stub), the default run computes the source again and meets the existing records: outside overwrite mode `IOMap`
  throws a `std::string` that nothing catches, and the program terminates. Use a new stub or overwrite mode
  (a fix is proposed on [Proposed improvements](https://github.com/Tag-E/quda_laph/wiki/Proposed-improvements#generalized-perambulators)).
- **Nothing left to compute, but the whole set-up.** When every record is on file, both tasks still load the gauge
  field, compute the clover term, read the eigenvectors and set up the multigrid solver before the check of each
  source finds nothing to do ([Proposed improvements](https://github.com/Tag-E/quda_laph/wiki/Proposed-improvements#smaller-points)).
- **Check mode** reads each file one sink time at a time, on the rank of the check alone; a file that does not match
  is reported in the logs. A file that HDF5 cannot read (truncated, for example) still stops the whole check.
- **The multi-source limit** of 128 sources per call is checked by QUDA only when the first batch is solved, after the
  set-up.
- **The inverter is not in the headers**, so files of different solver tolerances can be mixed. The device gauge field
  is not replaced when a task works on another configuration ([gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler#notes)).
- **Labels.** The clamping warnings and some `xmlread` contexts of `LAPH_QUARK_PERAMBULATORS` say `LAPH_PERAMBULATORS`,
  and its log prints `LAPH_PERAMBULATORS sink computations`; no task has that name.
- **Files stay open (generalized perambulators).** Every binary file written by `GenPerambulatorHandler` stays open,
  with its record map in memory, until the handler is destroyed: a run over many pairs of times can reach the limit of
  open files. The HDF5 files are open only while they are read or written.
- **Restart granularity.** A perambulator file is written after each source spin, not after each batch as the binary
  files were: a job that stops loses at most the source spin in progress, $`{N_\mathrm{ev}}`$ solves (by default).
- **Upstream comments.** Some messages name `QuarkHandler::RecordKey`, `PerambulatorChecker` or
  `disconnectGluonSmearingHandler`, older names.

## Origin

- **Authors.** Colin Morningstar wrote `PerambulatorHandler` for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph), with upstream commits from
  November 2024 to June 2025: among them the multi-source solver
  ([2379c2c](https://github.com/cosmon-collaboration/quda_laph/commit/2379c2c)), CG instead of CGNR and the convergence
  checks ([cbcbad6](https://github.com/cosmon-collaboration/quda_laph/commit/cbcbad6),
  [8403e19](https://github.com/cosmon-collaboration/quda_laph/commit/8403e19)), and the freeing of the clover term in
  the destructor ([4a7c6cc](https://github.com/cosmon-collaboration/quda_laph/commit/4a7c6cc), "BUGFIX: ... subsequent
  perambulator tasks will not [compute fine] since clover field not refreshed with new kappa"). The record keys and the
  file format come from his earlier LapH software built on Chroma and QDP++. `GenPerambulatorHandler` was written for
  this fork by its maintainer, [Tag-E](https://github.com/Tag-E).
- **Changes in this fork.**
  - *`GenPerambulatorHandler`*, appended to both files: [49eb768](https://github.com/Tag-E/quda_laph/commit/49eb768)
    (September 2026, "Add LAPH_GENER_PERAMBULATORS task for generalized perambulators (Claude - not yet revised)")
    created it, for zero momentum and a given list of $`{\Gamma}`$;
    [beacecc](https://github.com/Tag-E/quda_laph/commit/beacecc) (November 2026, "Compute ordinary perambulators
    together with the generalized ones in LAPH_GENER_PERAMBULATORS (by Claude, not yet checked)") added the ordinary
    perambulators; [49dae75](https://github.com/Tag-E/quda_laph/commit/49dae75) ("Daily Claude Code Review") revised
    it; [5a27c74](https://github.com/Tag-E/quda_laph/commit/5a27c74) made the full set the default (all source
    eigenvectors, insertion times and 16 matrices) and introduced testing mode;
    [bf5e69b](https://github.com/Tag-E/quda_laph/commit/bf5e69b) the suffix maps after the run;
    [5bec64d](https://github.com/Tag-E/quda_laph/commit/5bec64d) the momenta of the current;
    [305cc6c](https://github.com/Tag-E/quda_laph/commit/305cc6c), [f8eecd2](https://github.com/Tag-E/quda_laph/commit/f8eecd2)
    and [139ad0c](https://github.com/Tag-E/quda_laph/commit/139ad0c) the GPU contraction, its timers and their
    comments. Why: three-point functions need the generalized perambulators for the quark line of the current and the
    ordinary ones for the other lines; the inversions, by far the most expensive part, serve both. It is a class of
    its own, not a mode of `PerambulatorHandler`, because the data handlers are templates on the keys of their
    handler (here with the sink time in the file key and the index of $`{\Gamma}`$ in the record key), and its
    headers hold the list of $`{\Gamma}`$ and the momenta; `PerambulatorHandler` got only a `friend` line, in
    beacecc, so that the generalized handler can write ordinary perambulators through it.
  - *`PerambulatorHandler`*: the changes listed [above](#changes-in-this-fork-to-perambulatorhandler).
  - *Comments*: Doxygen docstrings and comments, in commit [5e172ac](https://github.com/Tag-E/quda_laph/commit/5e172ac),
    and the banners of the new class, with later corrections; the move into tier folders,
    [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the include paths.
- **How this was checked.** With the comments removed and the include paths written the same way, the code of
  `PerambulatorHandler` differs from upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b) only by the changes listed above (the
  range check also applies to `LAPH_CHECK_PERAMBULATORS`), two `#include` lines for the new class and a simplified
  boolean expression; the
  rest of the files is `GenPerambulatorHandler`. The tests and the state of the validation are described
  [above](#validation). The HDF5 files were checked on the host harness with a toy QUDA: the files of both tasks equal,
  bit for bit (NaN entries included), those that distillation_workspace's converter makes from the binary files of the
  same computation, apart from the attributes that describe the producer (`format`, `job_name`) and the
  `<SourceSpin>` of the `<FileKey>` in `header_xml`; a job killed after some solves and run again gives the same file
  as an uninterrupted one; merging the files of two testing-mode runs gives the complete file; the check logs report
  missing records and files of another computation. The design notes written with each addition ([Development](https://github.com/Tag-E/quda_laph/wiki/Development#the-forks-design-notes)) record the host
  checks made then; this page
  replaces them where they differ from the current code.
