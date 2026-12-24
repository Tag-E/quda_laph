**[Tier 3: I/O infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure)** · files: [`source/tier3_io/laph_h5_layout.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/laph_h5_layout.h), [`source/tier3_io/laph_h5_layout.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/laph_h5_layout.cc)

> **Origin:** written for this fork, December 2026, to write all output files in HDF5 ([details](#origin)).

The class `LaphH5Layout` keeps in one place what quda_laph's HDF5 files look like: the names of their datasets, the
order of the axes, the version of each layout, the texts of their attributes, the sign that removes the $`{\gamma_4}`$
of the stored perambulators, and the names of the files. The files themselves are described on
[Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files); they are written with
[hdf5_handler](https://github.com/Tag-E/quda_laph/wiki/hdf5_handler).

## Overview

### The kinds of files

| `LaphH5Kind` | Main dataset | Axes (attribute `axes`) | `layout_version` |
| --- | --- | --- | --- |
| `SmearedGaugeField` | `gauge`, $`{(4, L_t, L_z, L_y, L_x, 3, 3)}`$ | `mu, t, z, y, x, row, col` | 1 |
| `Eigenvectors` | `eigvecs`, $`{(L_t, N_\mathrm{ev}, L_z, L_y, L_x, 3)}`$ | `t, n, z, y, x, color` | 2 |
| `Eigenvalues` | `eigenvalues`, $`{(L_t, N_\mathrm{ev})}`$ | `t, n` | 2 |
| `Perambulators` | `peram`, $`{(L_t, N_\mathrm{ev}, N_\mathrm{ev}, N_s, N_s)}`$ | `t_snk, n_snk, k_src, s_snk, s_src` | 2 |
| `GenPerambulators` | `genperamb`, $`{(n_\Gamma, N_q, n_t, N_\mathrm{ev}, N_\mathrm{ev}, 4, 4)}`$ | `g, i_q, i_t, n_snk, k_src, s_snk, s_src` | 3 |

The eigenvector, eigenvalue, perambulator and generalized-perambulator files have the datasets, the axes and the
attribute names and texts of the HDF5 files that
[distillation_workspace](https://github.com/Tag-E/distillation_workspace)'s converter made from quda_laph's earlier
binary files ([its page H5 conversion](https://github.com/Tag-E/distillation_workspace/blob/6816368/wiki/H5-conversion.md),
as of workspace commit 6816368, the last one with the converter): code that
reads those reads these. `layout_version` carries the converter's numbers (its attribute `converter_version`: the
version in which the layout of the kind last changed). The smeared gauge field had no converted form; its file keeps
the order of the binary file, the four directions one after the other.

### The attributes of every file

`writeCommonAttributes(h5, kind, ensemble, cfg, nev, header_xml)` writes, on the file:

| Attribute | Value |
| --- | --- |
| `format` | `quda_laph HDF5 output (https://github.com/Tag-E/quda_laph/wiki/Output-files)` |
| `layout_version` | the table above |
| `ensemble`, `cfg` | `<EnsembleName>` and `<ConfigNumber>` of the gauge configuration |
| `lattice_extents`, `nt` | $`{[L_x, L_y, L_z, L_t]}`$ and $`{L_t}`$ |
| `nev` | $`{N_\mathrm{ev}}`$ (not for the smeared gauge field) |
| `axes` | the table above |
| `header_xml` | the XML header of the file: what it holds, compared when quda_laph opens the file again |
| `job_name`, `slurm_job_id` | the environment variables `SLURM_JOB_NAME` and `SLURM_JOB_ID` of the job (empty outside SLURM) |

`writeCompleteness(h5, expected, missing)` writes `n_expected_records`, `n_missing_records`, `complete` (none
missing) and `written_at` (the local time, `YYYY-MM-DDTHH:MM:SS`). The converter's own bookkeeping attributes
(`source_stub`, `source_files`, `source_signature`, `spot_checked_records`, `converted_at`, `converter_version`) have
no meaning for a file that quda_laph writes itself; `layout_version` and `written_at` take the place of the last two.

### The removal of gamma_4

quda_laph's sources are multiplied by $`{\gamma_4}`$ (it uses the field $`{\chi = \bar\psi \gamma_4}`$), so what it
computes is $`{[\tau\gamma_4]_{ab}}`$ and $`{[J_\Gamma\gamma_4]_{ab}}`$
([Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH#perambulators)). The files hold
$`{\tau}`$ and $`{J_\Gamma}`$ themselves, as the converter's did: since $`{\gamma_4 = \mathrm{diag}(1, 1, -1, -1)}`$ in
the Dirac-Pauli basis, $`{\tau_{ab} = (\gamma_4)_{bb} [\tau\gamma_4]_{ab}}`$, and a record of source spin $`{b}`$
(0-based) is stored times `gamma4Sign(b)`: $`{+1}`$ for $`{b = 0, 1}`$, $`{-1}`$ for $`{b = 2, 3}`$.

### File names

`fileName(name)` appends `.h5` to a name that does not end in `.h5` or `.hdf5`; an empty name, or one that ends in
`/` (a folder), is returned as it is, so that the caller's checks report it. The perambulators are written into one
file per source time, the generalized perambulators into one file per pair of source and sink time; their names come
from the stub of `<FileListInfo>`:

| Stub | `fileName(stub, 12)` | `fileName(stub, 0, 12)` |
| --- | --- | --- |
| `/out/perambs` | `/out/perambs_tsrc12.h5` | `/out/perambs_tsrc0_tsnk12.h5` |
| `/out/perambs.h5` | `/out/perambs_tsrc12.h5` | `/out/perambs_tsrc0_tsnk12.h5` |
| `/out/tsrc{tsrc}/peram_{tsrc}_cfg1` | `/out/tsrc12/peram_12_cfg1.h5` | |
| `/out/tsrc{tsrc}/tsnk{tsnk}/g_{tsrc}_{tsnk}.h5` | | `/out/tsrc0/tsnk12/g_0_12.h5` |

The placeholders `{tsrc}` and `{tsnk}` are replaced by the times; a time without placeholder is appended as
`_tsrc<t>` or `_tsnk<t>`, before the extension. Any other `{...}` in a stub, or `{tsnk}` where only a source time is
known, stops the run (`checkStub`), so that a typo in a template cannot go unnoticed. With the placeholders,
distillation_workspace can pass its own paths of HDF5 files (`h5_perambulators_file`, `h5_gen_perambulators_file`),
which use the same names.

## Classes and functions

`LaphH5Layout` has static members only; `LaphH5Kind` is an enumeration. Both are in the namespace `LaphEnv`.

| Member | What it gives |
| --- | --- |
| `datasetName(kind)`, `axes(kind)`, `layoutVersion(kind)`, `storedQuantity(kind)` | the name of the main dataset, its axes, the layout version and the text of `stored_quantity` |
| `formatText()`, `missingValueText()`, `spinIndexingText()`, `gammaBasisText()`, `eigvecPhaseConventionText()`, `momentumPhaseConventionText()`, `eigenvalueOrderingText()` | the texts of the attributes `format`, `missing_value`, `spin_indexing`, `gamma_basis`, `phase_convention`, `momentum_phase_convention`, `ordering` |
| `gamma4Sign(src_spin)` | $`{+1}`$ or $`{-1}`$ ([above](#the-removal-of-gamma_4)) |
| `writtenAt()` | the local time, `YYYY-MM-DDTHH:MM:SS`, taken on the primary rank |
| `writeCommonAttributes(...)`, `writeCompleteness(...)` | the attributes of every file ([above](#the-attributes-of-every-file)); the handler must be open in the `Primary` or `Local` mode |
| `writePrecisionAndExtents(h5, precision)` | the attributes `precision` and `extents_xyzt` of the files of lattice fields and eigenvalues |
| `fileName(name)`, `fileName(stub, tsrc)`, `fileName(stub, tsrc, tsnk)`, `checkStub(stub, pairs, where)` | the names of the files ([above](#file-names)) |

## Usage

The handlers of [tier 5](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers) use it for every file they
write. The attributes of a new perambulator file, for example:

```cpp
HDF5Handler h(tmpname,HDF5Handler::Mode::Create,HDF5Handler::Sharing::Primary);
LaphH5Layout::writeCommonAttributes(h,LaphH5Kind::Perambulators,gauge.getEnsembleName(),
                                    gauge.getConfigNumber(),nev,header.str());
h.setStringAttribute("/","stored_quantity",LaphH5Layout::storedQuantity(LaphH5Kind::Perambulators));
```

## Notes

- **A change here changes the files.** The names, axes and texts are part of the layout that analysis code reads; a
  change of the layout of a kind raises its `layout_version`, and goes together with the matching change of
  distillation_workspace ([Development](https://github.com/Tag-E/quda_laph/wiki/Development#changes-that-concern-distillation_workspace)).
- **The texts are the converter's.** They were copied from `quda-laph-run/scripts/h5_convert.py` of
  distillation_workspace (removed after its commit 6816368), character for character, including the British spelling
  "colour" of the eigenvector phase convention.

## Origin

- **Written for this fork**, December 2026. The names and texts are those of distillation_workspace's converter,
  written by the maintainer of this fork; the file names with placeholders follow the paths that its yaml files use.
- **How this was checked.** The test program of [hdf5_handler](https://github.com/Tag-E/quda_laph/wiki/hdf5_handler#origin)
  checks the file names of the table above, the errors of `checkStub`, the sign of `gamma4Sign` and the attributes of
  every file, read back with h5py (types and values). It has not been run on the cluster yet.
