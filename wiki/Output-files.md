The files that quda_laph writes: which task writes which file, and what each file holds. All of them are HDF5 files
([HDF5 files](#hdf5-files)), with the layout that
[distillation_workspace](https://github.com/Tag-E/distillation_workspace)'s converter gave to the binary files that
quda_laph wrote before December 2026 ([Earlier binary files](#earlier-binary-files)).

## The files

| Content | Written by the task, input tag | File | Main dataset, or file ID |
| --- | --- | --- | --- |
| the smeared gauge field | `SMEAR_GAUGE_FIELD`, `<SmearedGaugeFileName>` (which `SMEAR_QUARK_FIELD` reads) | the name given, `.h5` appended if missing | `gauge` $`{(4, L_t, L_z, L_y, L_x, 3, 3)}`$ |
| the LapH eigenvectors and their eigenvalues | `SMEAR_QUARK_FIELD`, `<SmearedQuarkFileStub>` (which the perambulator tasks read) | the stub, `.h5` appended if missing: one file | `eigvecs` $`{(L_t, N_\mathrm{ev}, L_z, L_y, L_x, 3)}`$ and `eigenvalues` $`{(L_t, N_\mathrm{ev})}`$ |
| the LapH eigenvalues | `SMEAR_QUARK_FIELD`, `<LaphEigenvaluesFileName>` | the name given, `.h5` appended if missing | `eigenvalues` $`{(L_t, N_\mathrm{ev})}`$ |
| the perambulators | `LAPH_QUARK_PERAMBULATORS`, `<FileListInfo>`; also `LAPH_GENER_PERAMBULATORS`, `<PerambulatorFileListInfo>` | one file per source time $`{t_0}`$: the stub (`<FileNameStub>`) with `{tsrc}` replaced by $`{t_0}`$, or with `_tsrc<t0>` appended; `.h5` appended if missing | `peram` $`{(L_t, N_\mathrm{ev}, N_\mathrm{ev}, 4, 4)}`$ |
| the generalized perambulators | `LAPH_GENER_PERAMBULATORS`, `<FileListInfo>` | one file per pair of source time $`{t_i}`$ and sink time $`{t_f}`$: the stub with `{tsrc}` and `{tsnk}` replaced by the times, or with `_tsrc<ti>_tsnk<tf>` appended; `.h5` appended if missing | `genperamb` $`{(n_\Gamma, N_q, n_t, N_\mathrm{ev}, N_\mathrm{ev}, 4, 4)}`$ and `ins_times`, `gamma_names`, `gamma_matrices`, `momenta` |

The eigenvalues and the generalized perambulators are additions of this fork. `<MinFileNumber>` and `<MaxFileNumber>`
of a `<FileListInfo>`, which numbered the binary files, are ignored. The input tags are described on
[Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML). Missing folders of the HDF5 files
are created. For example, the stub `/data/peramb` gives the files `/data/peramb_tsrc0.h5`, `/data/peramb_tsrc1.h5`,
…, and the stub `/data/t{tsrc}/peramb.h5` the files `/data/t0/peramb.h5`, `/data/t1/peramb.h5`, …
([laph_h5_layout](https://github.com/Tag-E/quda_laph/wiki/laph_h5_layout)).

## HDF5 files

[HDF5](https://www.hdfgroup.org) files hold named datasets (arrays) and attributes, and are read with h5py in Python
([below](#reading-the-hdf5-files)). quda_laph writes them with
[hdf5_handler](https://github.com/Tag-E/quda_laph/wiki/hdf5_handler); their names and texts are kept in
[laph_h5_layout](https://github.com/Tag-E/quda_laph/wiki/laph_h5_layout). Common to all:

- **Layout.** The large datasets are contiguous and uncompressed, in C order (the last index runs fastest), aligned
  to 1 MiB in the file: slicing them is fast, and they can be memory-mapped with numpy.
- **Numbers.** Little-endian; complex numbers are the compound `{r, i}` of two floats, the type h5py gives to numpy's
  complex numbers (`complex128`, or `complex64` for a field in single precision, `<CPUPrecision>single</CPUPrecision>`).
- **Lattice coordinates.** Times are absolute time slices $`{0 \dots L_t-1}`$, sites global coordinates $`{(x, y, z)}`$
  with $`{x}`$ running fastest; colors are 0, 1, 2; a color matrix is stored row by row.
- **Complete files.** A file is written under a temporary name `.<name>.tmp-<tag>` in its folder (tag: the SLURM job
  id, or host and process) and gets its name only when it is written completely; a run that was stopped while writing
  leaves only the temporary file, which can be removed. A file of perambulators or generalized perambulators is written
  in this way again at every checkpoint of its computation, the new version replacing the old one
  ([Perambulators](#perambulators)); the other files are never overwritten.

### Smeared gauge field

| Dataset | Shape | Content |
| --- | --- | --- |
| `gauge` | $`{(4, L_t, L_z, L_y, L_x, 3, 3)}`$ | `gauge[mu, t, z, y, x, a, b]`: row `a`, column `b` of the stout-smeared link $`{U_\mu(x, y, z, t)}`$, with $`{\mu}`$ = 0, 1, 2, 3 for $`{x, y, z, t}`$ |

The four directions come one after the other, as in the earlier binary file. Only the spatial links are smeared; the
time links are those of the configuration, without the antiperiodic sign that quda_laph gives them for the quarks
([gluon_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/gluon_smearing_handler#computing-the-smeared-field)).
Attributes: [those of every file](#the-attributes-of-every-file) (without `nev`), `precision`, `extents_xyzt` and
`stored_quantity`. `header_xml` is `<SmearedGaugeField>` with the `<GluonStoutSmearingInfo>` and the
`<GaugeConfigurationInfo>`.

### Eigenvectors

| Dataset | Shape | Content |
| --- | --- | --- |
| `eigvecs` | $`{(L_t, N_\mathrm{ev}, L_z, L_y, L_x, 3)}`$ | `eigvecs[t, n, z, y, x, c]`: color `c` of LapH eigenvector `n` on time slice `t`, at the site $`{(x, y, z)}`$. The phase of each eigenvector on each time slice makes color 0 at the site $`{(0, 0, 0)}`$ real and positive |
| `eigenvalues` | $`{(L_t, N_\mathrm{ev})}`$ | `eigenvalues[t, n]`: the eigenvalue $`{\lambda_n(t)}`$ of $`{-\Delta}`$ of `eigvecs[t, n]`, float64, as in the eigenvalue file |

Attributes: [those of every file](#the-attributes-of-every-file), `precision`, `extents_xyzt`, `phase_convention` and
`eigenvalues_available` (true); `n_expected_records` is $`{N_\mathrm{ev}}`$. `header_xml` is `<LaphEigenvectors>` with
the gluon smearing, the gauge configuration and the quark smearing. The dataset `eigenvalues` has the attributes
`axes` (`t, n`) and `source`.

### Eigenvalues

| Dataset | Shape | Content |
| --- | --- | --- |
| `eigenvalues` | $`{(L_t, N_\mathrm{ev})}`$ | `eigenvalues[t, n]`: the eigenvalue $`{\lambda_n(t)}`$ of $`{-\Delta}`$ (the 3D Laplacian of the stout-smeared links) of LapH eigenvector `n` on time slice `t`, in lattice units, float64; ascending in `n` on every time slice, as QUDA sorts them |

Attributes: [those of every file](#the-attributes-of-every-file), `precision` (`double`), `extents_xyzt`,
`stored_quantity` and `ordering`. `header_xml` is `<LaphEigenvalues>` with the gluon smearing, the gauge configuration
and the quark smearing ([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigenvalue-file-this-fork)).

### Perambulators

| Dataset | Shape | Content |
| --- | --- | --- |
| `peram` | $`{(L_t, N_\mathrm{ev}, N_\mathrm{ev}, N_s, N_s)}`$ | `peram[t, n, k, a, b]` $`{= \tau(t, t_0)^{nk}_{ab}}`$: sink time `t`, sink eigenvector `n`, source eigenvector `k`, sink spin `a`, source spin `b` (spins 0 to 3, Dirac–Pauli basis), complex128; NaN + NaN i where not computed |

$`{N_s}`$ is 4, or 2 with `<UpperSpinComponentsOnly/>`. The file of source time $`{t_0}`$ holds the perambulator
$`{\tau(t, t_0) = V^\dagger(t) M^{-1}(t, t_0) V(t_0)}`$ itself
([Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH#perambulators)). The
computation gives $`{\tau \gamma_4}`$, because the sources carry the $`{\gamma_4}`$ of the field
$`{\chi = \bar\psi \gamma_4}`$; since $`{\gamma_4 = \mathrm{diag}(1, 1, -1, -1)}`$, the $`{\gamma_4}`$ is removed
when the numbers are stored by changing the sign of the source spins $`{b = 2, 3}`$, as distillation_workspace's
converter did (attribute `gamma4_removed`).

Attributes: [those of every file](#the-attributes-of-every-file), `src_time` ($`{t_0}`$), `nspin` ($`{N_s}`$),
`gamma4_removed` (true), `gamma_basis` (`Dirac-Pauli`), `spin_indexing`, `missing_value` and `stored_quantity`. A
*record* is the $`{N_\mathrm{ev}}`$ numbers `peram[t, :, k, a, b]`, the unit in which the computation produces them:
`n_expected_records` is $`{L_t N_\mathrm{ev} N_s^2}`$, and a record with a NaN counts as missing. `header_xml` is
`<PerambulatorHandlerDataFile>` with the gauge configuration, the gluon and quark smearing, the quark action,
`<FileKey><SourceTime>`$`{t_0}`$`</SourceTime></FileKey>` and `<NumSpinComponents>`
([Headers](#headers)); quda_laph uses an existing file only if its header matches (the `<FileKey>` aside), its
`src_time` is $`{t_0}`$ and `gamma4_removed` is true, so the files of distillation_workspace's converter can be read
and completed too.

**Written while computed.** quda_laph holds the file of the source time it computes in memory, split over the MPI
ranks by rows $`{(t, n)}`$ ([perambulator_h5_file](https://github.com/Tag-E/quda_laph/wiki/perambulator_h5_file)),
and writes it whole, in one parallel write, after each source spin: four times per source time, each time under a
temporary name that is then renamed. A job that stops leaves the file of its last checkpoint, whose missing records
are NaN; the next run with the same input reads it and computes only the missing records
([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#repeated-and-concurrent-runs)).
The log prints the memory this takes (`... GB in memory per rank`); quda_laph stops before the computation if the
ranks of a node would need more memory than the node has available.

### Generalized perambulators

| Dataset | Shape | Content |
| --- | --- | --- |
| `genperamb` | $`{(n_\Gamma, N_q, n_t, N_\mathrm{ev}, N_\mathrm{ev}, 4, 4)}`$ | `genperamb[g, iq, jt, n, k, a, b]` $`{= J_{\Gamma_g}(t_f, t, t_i; q)^{nk}_{ab}}`$ with $`{t}`$ = `ins_times[jt]` and $`{q = 2\pi (n_x/L_x, n_y/L_y, n_z/L_z)}`$, $`{(n_x, n_y, n_z)}`$ = `momenta[iq]`: sink eigenvector `n`, source eigenvector `k`, sink spin `a`, source spin `b` (spins 0 to 3, Dirac–Pauli basis), complex128; NaN + NaN i where not computed |
| `ins_times` | $`{(n_t)}`$ | the insertion times, int64, increasing; by default all times from $`{\min(t_i, t_f)}`$ to $`{\max(t_i, t_f)}`$ |
| `gamma_names` | $`{(n_\Gamma)}`$ | the names of the Dirac matrices $`{\Gamma_g}`$, strings; by default the 16 products `1`, `gamma1`, `gamma2`, `gamma1 gamma2`, ..., `gamma1 gamma2 gamma3 gamma4` ($`{g = i + 2j + 4k + 8l}`$ for $`{\gamma_1^i\gamma_2^j\gamma_3^k\gamma_4^l}`$) |
| `gamma_matrices` | $`{(n_\Gamma, 4, 4)}`$ | the matrices $`{\Gamma_g}`$, complex128, row = sink-side spin, column = source-side spin |
| `momenta` | $`{(N_q, 3)}`$ | $`{(n_x, n_y, n_z)}`$ of the momenta of the current, int64: all integer vectors with $`{n^2 \le q^2_\mathrm{max}}`$, by increasing $`{n^2}`$, then lexicographically; `momenta[0]` is $`{(0, 0, 0)}`$ |

The file of the pair $`{(t_i, t_f)}`$ holds the generalized perambulator $`{J_\Gamma}`$ itself
([Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH#generalized-perambulators)),
without the $`{\gamma_4}`$ of the sources, removed as for the perambulators. Attributes:
[those of every file](#the-attributes-of-every-file), `src_time` ($`{t_i}`$), `snk_time` ($`{t_f}`$), `nspin` (4),
`gamma4_removed`, `gamma_basis`, `spin_indexing`, `missing_value`, `stored_quantity`, `n_gamma`, `n_momenta`,
`max_momentum_squared` ($`{q^2_\mathrm{max}}`$), `momentum_phase_convention`, and `default_ins_times`,
`default_gammas` (whether these are the defaults). A *record* is the $`{N_q N_\mathrm{ev}}`$ numbers
`genperamb[g, :, jt, :, k, a, b]`: `n_expected_records` is $`{n_\Gamma n_t N_\mathrm{ev} \cdot 16}`$. `header_xml`
is `<GenPerambulatorHandlerDataFile>` with `<FileKey><SourceTime><SinkTime>` and the lists of matrices and momenta
([Headers](#headers)). quda_laph uses an existing file only if its header matches (the `<FileKey>` aside), its times
and `gamma4_removed` are right and its `ins_times` are those of the computation: a run with another
$`{q^2_\mathrm{max}}`$, list of matrices or set of insertion times needs a new stub. Like a perambulator file, it is
held in memory while it is computed and written after each source spin; the log prints its size, which grows as
$`{n_\Gamma N_q n_t N_\mathrm{ev}^2}`$: 16 bytes $`{\times\ 16 \cdot 33 \cdot 10 \cdot 256^2 \cdot 16}`$ = 89 GB for
$`{q^2_\mathrm{max} = 4}`$, ten insertion times and $`{N_\mathrm{ev} = 256}`$, split over the ranks.

### The attributes of every file

| Attribute | Value |
| --- | --- |
| `format` | `quda_laph HDF5 output (https://github.com/Tag-E/quda_laph/wiki/Output-files)` |
| `layout_version` | the version of the layout of the kind of file: 3 for generalized perambulators, 2 for eigenvectors, eigenvalues and perambulators, 1 for the smeared gauge field |
| `ensemble`, `cfg` | `<EnsembleName>` and `<ConfigNumber>` of the gauge configuration |
| `lattice_extents`, `nt`, `nev` | $`{[L_x, L_y, L_z, L_t]}`$, $`{L_t}`$, $`{N_\mathrm{ev}}`$ |
| `axes` | the axes of the main dataset, e.g. `t, n, z, y, x, color` |
| `header_xml` | the XML header: what the file holds; quda_laph compares it when it reads the file |
| `job_name`, `slurm_job_id` | the SLURM job that wrote this version of the file (`SLURM_JOB_NAME`, `SLURM_JOB_ID`; empty outside SLURM) |
| `n_expected_records`, `n_missing_records`, `complete` | the bookkeeping of missing data; complete files have none |
| `written_at` | when this version of the file was written (for perambulators and generalized perambulators, its last checkpoint), local time `YYYY-MM-DDTHH:MM:SS`, to the second |

These are the attributes of distillation_workspace's converted files, except `layout_version` and `written_at`, which
take the place of the converter's `converter_version` (same numbers) and `converted_at`; the converter's bookkeeping
of its sources (`source_stub`, `source_files`, `source_signature`, `spot_checked_records`) has no meaning here.

Every write of a file sets all of them again, `written_at`, `slurm_job_id` and `complete` included. Together,
`written_at` and `slurm_job_id` identify one write of a file: distillation_workspace compares them with what it
recorded, to tell that a file was written again since then
([Merging production data](https://github.com/Tag-E/distillation_workspace/wiki/Merging-production-data)).

### Reading the HDF5 files

```python
import h5py
import numpy as np

with h5py.File("eigvecs_cfg1.h5", "r") as f:
    v = f["eigvecs"][5]                 # (Nev, Lz, Ly, Lx, 3): every eigenvector of time slice 5
    lam = f["eigenvalues"][5]           # (Nev,): their eigenvalues
    print(f.attrs["ensemble"], f.attrs["cfg"], f.attrs["complete"])
    offset, shape, dtype = f["eigvecs"].id.get_offset(), f["eigvecs"].shape, f["eigvecs"].dtype
# the contiguous dataset can also be memory-mapped: numpy reads only what is used
eigvecs = np.memmap("eigvecs_cfg1.h5", mode="r", dtype=dtype, offset=offset, shape=shape)

with h5py.File("peramb_tsrc4.h5", "r") as f:
    tau = f["peram"][...]               # (Lt, Nev, Nev, 4, 4): tau[t, n, k, a, b], source time f.attrs["src_time"]
    print(f.attrs["n_missing_records"], "records missing")
missing = np.isnan(tau).any(axis=1)     # (Lt, Nev, 4, 4): True for the records (t; k, a, b) not computed
tau_g4 = tau * np.array([1, 1, -1, -1]) # tau gamma_4 (gamma_4 acts on the source spin b, the last axis)

with h5py.File("gen_perambs_tsrc0_tsnk12.h5", "r") as f:
    times = list(f["ins_times"][...])                       # the insertion times t of the axis jt
    names = [g.decode() for g in f["gamma_names"][...]]     # e.g. "gamma4" is index 8 with the defaults
    momenta = f["momenta"][...]                             # (N_q, 3)
    iq = int(np.flatnonzero((momenta == (0, 0, 1)).all(axis=1))[0])
    J = f["genperamb"][names.index("gamma4"), iq, times.index(5)]   # (Nev, Nev, 4, 4): J(t_f, 5, t_i; q)[n, k, a, b]
```

### Headers

The header of a file (its attribute `header_xml`) is the XML document that the handler of tier 5 writes with it. When
quda_laph opens a file again, to read it or to add records, it compares the header with the parameters of the run and
stops if they differ. The root element and its content, for the two kinds of perambulators:

| File | Root element | Content |
| --- | --- | --- |
| perambulators | `<PerambulatorHandlerDataFile>` | `<GaugeConfigurationInfo>`, `<GluonStoutSmearingInfo>`, `<QuarkLaphSmearingInfo>`, `<QuarkActionInfo>`, `<FileKey>` with `<SourceTime>`, `<NumSpinComponents>` |
| generalized perambulators | `<GenPerambulatorHandlerDataFile>` | the same, with `<SinkTime>` in `<FileKey>`, then `<InsertionGammas>` (the Dirac matrices) and `<InsertionMomenta>` (the momenta of the current) |

The `<FileKey>` of the earlier binary files also had a `<SourceSpin>` (one file per source spin), and so does the
`header_xml` of the files that distillation_workspace's converter made of them; quda_laph does not compare the
`<FileKey>`. The headers of the other files are described in their sections above. The two blocks that only the
generalized perambulators have, as a file with $`{q^2_\mathrm{max} = 1}`$ holds them (the header is one line):

```xml
<InsertionGammas>
   <NumGammas>16</NumGammas>
   <Gamma><Index>0</Index><Name>1</Name><Matrix>1 0 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 0 0 0 1 0</Matrix></Gamma>
   <Gamma><Index>1</Index><Name>gamma1</Name><Matrix>0 0 0 0 0 0 0 -1 0 0 0 0 0 -1 0 0 0 0 0 1 0 0 0 0 0 1 0 0 0 0 0 0</Matrix></Gamma>
   ...
</InsertionGammas>
<InsertionMomenta>
   <MaxMomentumSquared>1</MaxMomentumSquared>
   <NumMomenta>7</NumMomenta>
   <PhaseConvention>sum over the sites x of the insertion time slice of exp(-2 pi i (nx X/Lx + ny Y/Ly + nz Z/Lz)), (X,Y,Z) = global site coordinates</PhaseConvention>
   <RecordLayout>record entry iq*nev + n: momentum index iq (Index below), sink LapH eigvec n</RecordLayout>
   <Momentum><Index>0</Index><Components>0 0 0</Components></Momentum>
   <Momentum><Index>1</Index><Components>-1 0 0</Components></Momentum>
   ...
</InsertionMomenta>
```

`<Matrix>` holds the 16 entries of the matrix row by row (row: sink-side spin, column: source-side spin), each as its
real and imaginary part, written with `%g`. The `<Index>` of a `<Gamma>` is the index $`{g}`$ of the first axis of
`genperamb`, and that of a `<Momentum>` the index $`{i_q}`$ of its second axis (the datasets `gamma_names`,
`gamma_matrices` and `momenta` hold the same lists). `<PhaseConvention>` and `<RecordLayout>` describe the
file and are not compared; a header without `<InsertionMomenta>` (binary files written before the momenta existed, and
their conversions) counts as $`{q = 0}`$ only ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#what-the-files-hold)).

The info elements are those of the input, written back with their defaults and with reals of 12 significant
digits: [`<GaugeConfigurationInfo>`](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info#input),
[`<GluonStoutSmearingInfo>` and `<QuarkLaphSmearingInfo>`](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info#input),
[`<QuarkActionInfo>`](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#input). Which of their values the
comparison uses, and with which tolerance, is said on the page of
[tier 4](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata#comparisons): in particular, the file name
and the format of the gauge configuration are not compared.

## Earlier binary files

Before December 2026, quda_laph wrote its results in a binary format of its own, the *IOMap* file (a header, records
addressed by keys, and a map of the keys at the end), one file per source time and source spin (`<stub>.<N>`, the
number chosen by the program, the key in the header) for the perambulators and the generalized perambulators, and
one file per eigenvector level. distillation_workspace's script
[`quda-laph-run/scripts/iomap.py`](https://github.com/Tag-E/distillation_workspace/blob/6816368/quda-laph-run/scripts/iomap.py)
read these files, and its converter made of them HDF5 files with the layout of this page, which quda_laph reads and
completes like its own. Both were removed from the workspace after its commit 6816368, the last one that has them.
quda_laph itself reads only HDF5 files (and the gauge configurations, in their formats).
The format is described on the version of this page in the history of the repository before the change to HDF5.
