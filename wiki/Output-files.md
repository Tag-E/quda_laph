The binary files that quda_laph writes: which task writes which file, what each file holds, and the format of the
files, byte by byte. All of them use one container format, the *IOMap* file of
[io_map](https://github.com/Tag-E/quda_laph/wiki/io_map), written through
[io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler) and the
[data handlers](https://github.com/Tag-E/quda_laph/wiki/data_io_handler) of
[tier 3](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure). The scripts of
[distillation_workspace](https://github.com/Tag-E/distillation_workspace) read these files, for example to convert
them to HDF5.

## The files

| Content | Written by the task, input tag | File names | File ID | Record key | Record value |
| --- | --- | --- | --- | --- | --- |
| the smeared gauge field | `SMEAR_GAUGE_FIELD`, `<SmearedGaugeFileName>` (which `SMEAR_QUARK_FIELD` reads) | the name given | `Laph--SmearedGaugeField4D` | 0 (one record) | four lattice fields of color matrices, the directions $`{x, y, z, t}`$ |
| the LapH eigenvectors | `SMEAR_QUARK_FIELD`, `<SmearedQuarkFileStub>` | `<stub>_level.<k>`, one file per eigenvector $`{k = 0, \dots, N_{\mathrm{ev}}-1}`$ | `Laph--SmearedQuarkLevelFile` | the level $`{k}`$ (one record) | a lattice field of color vectors: on each time slice, the eigenvector $`{k}`$ of that slice |
| the LapH eigenvalues | `SMEAR_QUARK_FIELD`, `<LaphEigenvaluesFileName>` | the name given | `Laph--SmearedQuarkEigenvalues` | the level $`{k}`$ | $`{L_t}`$ real numbers: the eigenvalue $`{k}`$ of $`{-\Delta}`$ on each time slice, in lattice units |
| the perambulators | `LAPH_QUARK_PERAMBULATORS`, `<FileListInfo>`; also `LAPH_GENER_PERAMBULATORS`, `<PerambulatorFileListInfo>`, and the output of `LAPH_MERGE_PERAMBULATORS` | `<stub>.<N>`, one file per source time and source spin | `Laph--QuarkPeramb` | sink spin, sink time, source eigenvector | $`{N_{\mathrm{ev}}}`$ complex numbers |
| the generalized perambulators | `LAPH_GENER_PERAMBULATORS`, `<FileListInfo>` | `<stub>.<N>`, one file per source time, sink time and source spin | `Laph--QuarkGenPeramb` | sink spin, insertion time, source eigenvector, Dirac matrix | $`{N_q \cdot N_{\mathrm{ev}}}`$ complex numbers |

The eigenvalues and the generalized perambulators are additions of this fork. The input tags are described on
[Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML), the file lists on
[filelist_info](https://github.com/Tag-E/quda_laph/wiki/filelist_info).

For the files of perambulators, the number `N` of a file says nothing about its content: a new file gets the lowest
free number, and the *file key* (source time and spin, and for the generalized perambulators the sink time) is
written in the XML header of the file ([Headers](#headers)). To find a file, read the headers, or the log, which
prints the "suffix map" of each file list before and after the computation. In a shell, this line prints the key
of every file of a stub (the header starts at byte 46, and 64 kB is far more than it needs):

```bash
for f in /path/quark_gen_perambs.*; do printf '%s  ' "$f"; head -c 65536 "$f" | tr -d '\n' | grep -a -o '<FileKey>.*</FileKey>' | head -1; done
```

```text
/path/quark_gen_perambs.4  <FileKey><SourceTime>0</SourceTime><SinkTime>20</SinkTime><SourceSpin>1</SourceSpin></FileKey>
```

The files of ordinary perambulators have no `<SinkTime>` in their key.

## The container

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

## Values

| Value | Bytes |
| --- | --- |
| a vector of numbers (`std::vector`) | an int32 length $`{m}`$, then $`{m}`$ numbers: a complex number is two float64, the real then the imaginary part (complex128); a real number is a float64 |
| a lattice field (`LattField`) | six uint32: 4, $`{L_x}`$, $`{L_y}`$, $`{L_z}`$, $`{L_t}`$, the bytes per site; then the sites of the whole lattice in lexicographic order, site $`{x + L_x (y + L_y (z + L_z t))}`$; each site its complex numbers, color fastest |
| a vector of lattice fields | an int32 number of fields, then the fields |

The bytes per site of a lattice field give its type and precision:

| Bytes per site | Field | Complex numbers |
| --- | --- | --- |
| 48 or 24 | a color vector, 3 numbers per site (the eigenvectors) | complex128 or complex64 |
| 144 or 72 | a color matrix, 9 numbers per site, row by row (the gauge links of one direction) | complex128 or complex64 |

The lattice fields are written in the precision of the run, double unless the input sets
`<CPUPrecision>single</CPUPrecision>` ([latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field#precision));
quda_laph reads a file of either precision. The sizes of the records:

| File | Size of a record value, in bytes |
| --- | --- |
| smeared gauge field | $`{4 + 4 \, (24 + 144 \, V)}`$ in double precision, $`{V = L_x L_y L_z L_t}`$ |
| LapH eigenvectors | $`{24 + 48 \, V}`$ in double precision |
| LapH eigenvalues | $`{4 + 8 \, L_t}`$ |
| perambulators | $`{4 + 16 \, N_{\mathrm{ev}}}`$ |
| generalized perambulators | $`{4 + 16 \, N_q N_{\mathrm{ev}}}`$ |

## Record keys

A key is one or two uint32 words.

| File | Words | Meaning |
| --- | --- | --- |
| smeared gauge field | 1 | 0 |
| LapH eigenvectors and eigenvalues | 1 | the level $`{k}`$ of the eigenvector |
| perambulators | 1 | bits 0–1: sink spin − 1; bits 2–16: sink time $`{t'}`$; bits 17–31: source eigenvector $`{k}`$ |
| generalized perambulators | 2 | word 0 as for the perambulators, with the insertion time $`{t}`$ in place of the sink time; word 1: the index $`{g}`$ of the Dirac matrix in the list `<InsertionGammas>` of the header |

The keys of the map are in increasing order: by the value of the word for the files with one word, by word 1 and
then word 0 for the generalized perambulators. Spins are numbered 1 to 4, in the Dirac–Pauli basis.

The content of a record of perambulators of the file with source time $`{t}`$ and source spin $`{b}`$, for the key
(sink spin $`{a}`$, sink time $`{t'}`$, source eigenvector $`{k}`$), is the element $`{a b}`$, $`{n k}`$ of
$`{\tau(t', t) \gamma_4}`$, for $`{n = 0, \dots, N_{\mathrm{ev}}-1}`$: entry $`{n}`$ of the record. A record of
generalized perambulators holds $`{J_\Gamma(t_f, t, t_i; q) \gamma_4}`$ for all the momenta $`{q}`$ of the header,
entry $`{i_q N_{\mathrm{ev}} + n}`$ for momentum number $`{i_q}`$. The definitions and conventions are on
[Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH#perambulators) and
[perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#what-the-files-hold), which also
shows how to fill a numpy array with the generalized perambulators of one pair of times
([Reading the files](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#reading-the-files)). A record of
the eigenvalue file holds $`{\lambda_k(t)}`$, $`{t = 0, \dots, L_t - 1}`$, for the level $`{k}`$ of its key
([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigenvalue-file-this-fork)).

## Headers

The header of a file is the XML document that the handler of tier 5 writes when it creates the file. When quda_laph
opens a file again, to read it or to add records, it compares the header with the parameters of the run and stops if
they differ. The root element and its content:

| File | Root element | Content |
| --- | --- | --- |
| smeared gauge field | `<SmearedGaugeField>` | `<GluonStoutSmearingInfo>`, `<GaugeConfigurationInfo>` |
| LapH eigenvectors | `<LaphEigenvectors>` | `<GluonStoutSmearingInfo>`, `<GaugeConfigurationInfo>`, `<QuarkLaphSmearingInfo>`, `<Level>` |
| LapH eigenvalues | `<LaphEigenvalues>` | `<GluonStoutSmearingInfo>`, `<GaugeConfigurationInfo>`, `<QuarkLaphSmearingInfo>` |
| perambulators | `<PerambulatorHandlerDataFile>` | `<GaugeConfigurationInfo>`, `<GluonStoutSmearingInfo>`, `<QuarkLaphSmearingInfo>`, `<QuarkActionInfo>`, `<FileKey>` with `<SourceTime>` and `<SourceSpin>`, `<NumSpinComponents>` |
| generalized perambulators | `<GenPerambulatorHandlerDataFile>` | the same, with `<SinkTime>` in `<FileKey>`, then `<InsertionGammas>` (the Dirac matrices) and `<InsertionMomenta>` (the momenta of the current) |

The two blocks that only the generalized perambulators have, as a file with $`{q^2_\mathrm{max} = 1}`$ holds them
(the header is one line in the file):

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
and the format of the gauge configuration are not compared, and the eigenvector files are checked without their
`<GaugeConfigurationInfo>`
([gauge_configuration_info](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info#notes)).

## Complete and incomplete files

A file is complete when the 8 bytes at byte 33, the position of the map, are not zero. While quda_laph adds records
to a file, these bytes are zero; they get the position of the map when the file is flushed or closed
([io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#the-life-of-a-file)). A file left by a run that stopped
in between, for example at the time limit of a job, is incomplete and cannot be read: its keys were only in the map,
which is lost. quda_laph stops when it opens such a file through IOMap (`corrupted from prior aborted execution`),
also when it is started again to complete the computation: remove the file first, and the next run in protect mode
computes its records again. The other files of the list are not affected. The perambulator handlers flush their files
regularly, after each source or batch of sources, which keeps the interval in which a file is incomplete short.

## Reading the files

This Python function, which needs `numpy`, reads the header and the map of a complete file, and the value of a
record that is a vector of numbers:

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

file_id, header, records = read_iomap("quark_perambs.0")
for key, position in sorted(records.items()):
    rec = read_vector("quark_perambs.0", position, "<c16")   # nev complex numbers
    snk_spin, snk_time, src_ev = (key[0] & 3) + 1, (key[0] >> 2) & 0x7FFF, key[0] >> 17
```

The type is `"<c16"` for the complex numbers of the perambulators, `"<f8"` for the eigenvalues. The value of a
lattice field starts with its six header words instead ([Values](#values)). The script
[`quda-laph-run/scripts/iomap.py`](https://github.com/Tag-E/distillation_workspace/blob/HEAD/quda-laph-run/scripts/iomap.py)
of distillation_workspace is a complete reader of the files of eigenvectors, eigenvalues, perambulators and
generalized perambulators, with their keys and headers.

## Limits

quda_laph refuses to read a file whose map has more than 16777216 ($`{2^{24}}`$) records, and a vector of more than
$`{2^{24}}`$ numbers ([io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#notes),
[io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#notes)); it can write them, but not read them
back. A file of generalized perambulators has $`{4 \cdot n_T \cdot N_{\mathrm{ev}} \cdot 16}`$ records for $`{n_T}`$
insertion times; the usual sizes stay far below the limit.
