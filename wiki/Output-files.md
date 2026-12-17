The files that quda_laph writes: which task writes which file, and what each file holds. The smeared gauge field,
the LapH eigenvectors, the LapH eigenvalues and the perambulators are HDF5 files ([HDF5 files](#hdf5-files)), with the
layout that [distillation_workspace](https://github.com/Tag-E/distillation_workspace)'s converter gave to the earlier
binary files. The generalized perambulators are still written in quda_laph's own binary format, the IOMap file
([The binary files of the generalized perambulators](#the-binary-files-of-the-generalized-perambulators)).

## The files

| Content | Written by the task, input tag | File | Main dataset, or file ID |
| --- | --- | --- | --- |
| the smeared gauge field | `SMEAR_GAUGE_FIELD`, `<SmearedGaugeFileName>` (which `SMEAR_QUARK_FIELD` reads) | the name given, `.h5` appended if missing | `gauge` $`{(4, L_t, L_z, L_y, L_x, 3, 3)}`$ |
| the LapH eigenvectors and their eigenvalues | `SMEAR_QUARK_FIELD`, `<SmearedQuarkFileStub>` (which the perambulator tasks read) | the stub, `.h5` appended if missing: one file | `eigvecs` $`{(L_t, N_\mathrm{ev}, L_z, L_y, L_x, 3)}`$ and `eigenvalues` $`{(L_t, N_\mathrm{ev})}`$ |
| the LapH eigenvalues | `SMEAR_QUARK_FIELD`, `<LaphEigenvaluesFileName>` | the name given, `.h5` appended if missing | `eigenvalues` $`{(L_t, N_\mathrm{ev})}`$ |
| the perambulators | `LAPH_QUARK_PERAMBULATORS`, `<FileListInfo>`; also `LAPH_GENER_PERAMBULATORS`, `<PerambulatorFileListInfo>`, and the output of `LAPH_MERGE_PERAMBULATORS` | one file per source time $`{t_0}`$: the stub (`<FileNameStub>`) with `{tsrc}` replaced by $`{t_0}`$, or with `_tsrc<t0>` appended; `.h5` appended if missing | `peram` $`{(L_t, N_\mathrm{ev}, N_\mathrm{ev}, 4, 4)}`$ |
| the generalized perambulators | `LAPH_GENER_PERAMBULATORS`, `<FileListInfo>` | binary: `<stub>.<N>`, one file per source time, sink time and source spin | `Laph--QuarkGenPeramb` |

The eigenvalues and the generalized perambulators are additions of this fork. The input tags are described on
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
  leaves only the temporary file, which can be removed. A file of perambulators is written in this way again at every
  checkpoint of its computation, the new version replacing the old one ([Perambulators](#perambulators)); the other
  files are never overwritten.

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

### The attributes of every file

| Attribute | Value |
| --- | --- |
| `format` | `quda_laph HDF5 output (https://github.com/Tag-E/quda_laph/wiki/Output-files)` |
| `layout_version` | the version of the layout of the kind of file: 2 for eigenvectors, eigenvalues and perambulators, 1 for the smeared gauge field |
| `ensemble`, `cfg` | `<EnsembleName>` and `<ConfigNumber>` of the gauge configuration |
| `lattice_extents`, `nt`, `nev` | $`{[L_x, L_y, L_z, L_t]}`$, $`{L_t}`$, $`{N_\mathrm{ev}}`$ |
| `axes` | the axes of the main dataset, e.g. `t, n, z, y, x, color` |
| `header_xml` | the XML header: what the file holds; quda_laph compares it when it reads the file |
| `job_name`, `slurm_job_id` | the SLURM job that wrote the file (`SLURM_JOB_NAME`, `SLURM_JOB_ID`; empty outside SLURM) |
| `n_expected_records`, `n_missing_records`, `complete` | the bookkeeping of missing data; complete files have none |
| `written_at` | when the file was completed, local time `YYYY-MM-DDTHH:MM:SS` |

These are the attributes of distillation_workspace's converted files, except `layout_version` and `written_at`, which
take the place of the converter's `converter_version` (same numbers) and `converted_at`; the converter's bookkeeping
of its sources (`source_stub`, `source_files`, `source_signature`, `spot_checked_records`) has no meaning here.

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
```

## The binary files of the generalized perambulators

The generalized perambulators are written in quda_laph's binary format, the *IOMap* file of
[io_map](https://github.com/Tag-E/quda_laph/wiki/io_map), through
[io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler) and the
[data handlers](https://github.com/Tag-E/quda_laph/wiki/data_io_handler) of
[tier 3](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure), byte by byte as below; the file lists are
described on [filelist_info](https://github.com/Tag-E/quda_laph/wiki/filelist_info). The scripts of
distillation_workspace convert them to HDF5. (The ordinary perambulators were written in this format too, one file
per source time and source spin, before they were written in HDF5.)

The number `N` of a file says nothing about its content: a new file gets the lowest free number, and the *file key*
(source time, sink time and source spin) is written in the XML header of the file ([Headers](#headers)). To find a
file, read the headers, or the log, which prints the "suffix map" of the file list before and after the computation.
In a shell, this line prints the key of every file of a stub (the header starts at byte 46, and 64 kB is far more
than it needs):

```bash
for f in /path/quark_gen_perambs.*; do printf '%s  ' "$f"; head -c 65536 "$f" | tr -d '\n' | grep -a -o '<FileKey>.*</FileKey>' | head -1; done
```

```text
/path/quark_gen_perambs.4  <FileKey><SourceTime>0</SourceTime><SinkTime>20</SinkTime><SourceSpin>1</SourceSpin></FileKey>
```

### The container

All the integers of a file are in the byte order given by its first byte; quda_laph writes `L`, little-endian. All
the positions stored in a file count from byte 33, the start of the data.

| Byte | Type | Content |
| --- | --- | --- |
| 0 | char | `L` (little-endian) or `B` (big-endian) |
| 1 to 32 | 32 chars | the file ID, padded with blanks |
| 33 | uint64 | the position of the map, from byte 33; 0 while the file is being written ([Complete and incomplete files](#complete-and-incomplete-files)) |
| 41 | char | `Y` if each record and the map end with a checksum, `N` otherwise; quda_laph writes `N` |
| 42 | int32 | the length $`{h}`$ of the header |
| 46 | $`{h}`$ chars | the header: an XML document on one line, ending with a newline, without a final zero |
| $`{46 + h}`$ | | the records, one after the other, in the order in which they were written |

Each record:

| Type | Content |
| --- | --- |
| uint64 | the size $`{s}`$ of the value, in bytes |
| $`{s}`$ bytes | the value ([Values](#values)) |
| uint32 | with `Y` only: the CRC-32 of the size and the value |

The map, right after the last record, at byte 33 plus the position of the map:

| Type | Content |
| --- | --- |
| uint64 | the number $`{n}`$ of records |
| uint64 | the size of a key in bytes: 4 times its number of words |
| $`{n}`$ keys | the keys, each as its uint32 words ([Record keys](#record-keys)), in increasing order |
| $`{n}`$ uint64 | the positions of the records, from byte 33, in the order of the keys; a position points to the size of the record |
| uint32 | with `Y` only: the CRC-32 of the map, from the number of records to the last position |
| char | `E` |

The map ends the file. The CRC-32 is the standard one of zlib
([byte_handler](https://github.com/Tag-E/quda_laph/wiki/byte_handler)).

### Values

| Value | Bytes |
| --- | --- |
| a vector of numbers (`std::vector`) | an int32 length $`{m}`$, then $`{m}`$ numbers: a complex number is two float64, the real then the imaginary part (complex128) |

The sizes of the records:

| File | Size of a record value, in bytes |
| --- | --- |
| generalized perambulators | $`{4 + 16 \, N_q N_{\mathrm{ev}}}`$ |

### Record keys

A key is two uint32 words.

| File | Words | Meaning |
| --- | --- | --- |
| generalized perambulators | 2 | word 0, bits 0–1: sink spin − 1; bits 2–16: insertion time $`{t}`$; bits 17–31: source eigenvector $`{k}`$; word 1: the index $`{g}`$ of the Dirac matrix in the list `<InsertionGammas>` of the header |

The keys of the map are in increasing order, by word 1 and then word 0. Spins are numbered 1 to 4, in the Dirac–Pauli
basis. (Word 0 is the key of the earlier binary files of ordinary perambulators, with the sink time in place of the
insertion time.)

A record of the file with source time $`{t_i}`$, sink time $`{t_f}`$ and source spin $`{b}`$, for the key (sink spin
$`{a}`$, insertion time $`{t}`$, source eigenvector $`{k}`$, Dirac matrix $`{g}`$), holds the elements $`{a b}`$,
$`{n k}`$ of $`{J_\Gamma(t_f, t, t_i; q) \gamma_4}`$ for all the momenta $`{q}`$ of the header: entry
$`{i_q N_{\mathrm{ev}} + n}`$ for momentum number $`{i_q}`$ and sink eigenvector $`{n}`$. The definitions and
conventions are on
[Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH#perambulators) and
[perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#what-the-files-hold), which also
shows how to fill a numpy array with the generalized perambulators of one pair of times
([Reading the files](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#reading-the-files)).

### Headers

The header of a file is the XML document that the handler of tier 5 writes when it creates the file. When quda_laph
opens a file again, to read it or to add records, it compares the header with the parameters of the run and stops if
they differ. The root element and its content:

| File | Root element | Content |
| --- | --- | --- |
| perambulators (attribute `header_xml` of the HDF5 file) | `<PerambulatorHandlerDataFile>` | `<GaugeConfigurationInfo>`, `<GluonStoutSmearingInfo>`, `<QuarkLaphSmearingInfo>`, `<QuarkActionInfo>`, `<FileKey>` with `<SourceTime>`, `<NumSpinComponents>` |
| generalized perambulators | `<GenPerambulatorHandlerDataFile>` | the same, with `<SinkTime>` and `<SourceSpin>` in `<FileKey>`, then `<InsertionGammas>` (the Dirac matrices) and `<InsertionMomenta>` (the momenta of the current) |

The `<FileKey>` of the earlier binary files of perambulators also had a `<SourceSpin>` (one file per source spin), and
so does the `header_xml` of the files that distillation_workspace's converter made of them; quda_laph does not compare
the `<FileKey>`. The two blocks that only the generalized perambulators have, as a file with
$`{q^2_\mathrm{max} = 1}`$ holds them (the header is one line in the file):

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
real and imaginary part, written with `%g`. The `<Index>` of a `<Gamma>` is the index $`{g}`$ of the record keys, and
that of a `<Momentum>` the index $`{i_q}`$ of the record entries. `<PhaseConvention>` and `<RecordLayout>` describe the
file and are not compared; a file written before the momenta existed has no `<InsertionMomenta>` and holds
$`{q = 0}`$ only ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#what-the-files-hold)).

The info elements are those of the input, written back with their defaults and with reals of 12 significant
digits: [`<GaugeConfigurationInfo>`](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info#input),
[`<GluonStoutSmearingInfo>` and `<QuarkLaphSmearingInfo>`](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info#input),
[`<QuarkActionInfo>`](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#input). Which of their values the
comparison uses, and with which tolerance, is said on the page of
[tier 4](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata#comparisons): in particular, the file name
and the format of the gauge configuration are not compared.

### Complete and incomplete files

A file is complete when the 8 bytes at byte 33, the position of the map, are not zero. While quda_laph adds records
to a file, these bytes are zero; they get the position of the map when the file is flushed or closed
([io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#the-life-of-a-file)). A file left by a run that stopped
in between, for example at the time limit of a job, is incomplete and cannot be read: its keys were only in the map,
which is lost. quda_laph stops when it opens such a file through IOMap (`corrupted from prior aborted execution`),
also when it is started again to complete the computation: remove the file first, and the next run in protect mode
computes its records again. The other files of the list are not affected. GenPerambulatorHandler flushes its files
after each batch of sources, which keeps the interval in which a file is incomplete short. (The HDF5 files have no
such state: see [HDF5 files](#hdf5-files).)

### Reading the files

This Python function, which needs `numpy`, reads the header and the map of a complete file, and the value of a
record (a vector of numbers):

```python
import struct
import numpy as np

def read_iomap(path):
    """Return (file ID, XML header, records) of a complete IOMap file written by quda_laph.

    records maps each key, a tuple of uint32 words, to the byte position of its value in the file.
    """
    with open(path, "rb") as f:
        prefix = f.read(46)    # endianness, ID, map start, checksum flag, header length
        if prefix[0:1] != b"L":
            raise ValueError(f"{path}: not a little-endian IOMap file")
        file_id = prefix[1:33].decode().strip()
        mapstart, flag, hlen = struct.unpack_from("<Qci", prefix, 33)
        if mapstart == 0:
            raise ValueError(f"{path}: incomplete file, its record map was never written")
        header = f.read(hlen).decode()
        f.seek(33 + mapstart)  # every position stored in the file counts from byte 33
        nrec, keysize = struct.unpack("<QQ", f.read(16))
        nwords = keysize // 4
        words = struct.unpack(f"<{nrec * nwords}I", f.read(nrec * keysize))
        positions = struct.unpack(f"<{nrec}Q", f.read(8 * nrec))
    records = {words[i * nwords:(i + 1) * nwords]: 33 + pos + 8   # + 8: skip the record size
               for i, pos in enumerate(positions)}
    return file_id, header, records

def read_vector(path, position, dtype):
    """Read a value that is a std::vector: int32 length n, then n elements of type dtype."""
    with open(path, "rb") as f:
        f.seek(position)
        (n,) = struct.unpack("<i", f.read(4))
        return np.frombuffer(f.read(n * np.dtype(dtype).itemsize), dtype=dtype)

file_id, header, records = read_iomap("quark_gen_perambs.0")
for key, position in sorted(records.items()):
    rec = read_vector("quark_gen_perambs.0", position, "<c16")   # N_q * nev complex numbers
    snk_spin, ins_time, src_ev = (key[0] & 3) + 1, (key[0] >> 2) & 0x7FFF, key[0] >> 17
    gamma = key[1]
```

The type is `"<c16"` for the complex numbers of the generalized perambulators. The script
[`quda-laph-run/scripts/iomap.py`](https://github.com/Tag-E/distillation_workspace/blob/HEAD/quda-laph-run/scripts/iomap.py)
of distillation_workspace is a complete reader of the binary files, also of the perambulators, eigenvectors and
eigenvalues that quda_laph wrote in this format before it wrote them in HDF5.

### Limits

quda_laph refuses to read a file whose map has more than 16777216 ($`{2^{24}}`$) records, and a vector of more than
$`{2^{24}}`$ numbers ([io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#notes),
[io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#notes)); it can write them, but not read them
back. A file of generalized perambulators has $`{4 \cdot n_T \cdot N_{\mathrm{ev}} \cdot 16}`$ records for $`{n_T}`$
insertion times; the usual sizes stay far below the limit.
