**[Tier 3: I/O infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure)** · files: [`source/tier3_io/perambulator_h5_file.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/perambulator_h5_file.h), [`source/tier3_io/perambulator_h5_file.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/perambulator_h5_file.cc)

> **Origin:** written for this fork, December 2026, to write the perambulators in HDF5 ([details](#origin)).

The class `PerambulatorH5File` holds one HDF5 file of perambulators (or, later, of generalized perambulators) in
memory while it is computed, split by rows over the MPI ranks, and writes it whole, in one parallel write, at each
checkpoint. [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler) uses it for the
files of `LAPH_QUARK_PERAMBULATORS`, of `LAPH_MERGE_PERAMBULATORS` and for the ordinary perambulators of
`LAPH_GENER_PERAMBULATORS`. The files are described on
[Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#perambulators); they are written with
[hdf5_handler](https://github.com/Tag-E/quda_laph/wiki/hdf5_handler).

## Overview

### Why the file is held in memory

The computation produces the perambulators in its own order: for one source spin $`{b}`$ and a batch of source
eigenvectors $`{k}`$, all sink times $`{t}`$, sink spins $`{a}`$ and sink eigenvectors $`{n}`$. The file has the
layout that analysis code wants, `peram[t, n, k, a, b]`, where $`{k}`$ and $`{b}`$ are the fastest axes: what one
batch gives is spread over the whole file, in pieces of 16 bytes. Writing these pieces one by one would be many
small accesses of a parallel file system, the slowest way to use it. Instead the whole dataset is kept in memory in
its final layout, each rank holding a contiguous range of it, and written in one collective MPI-IO write: few, large,
contiguous accesses. The computation itself (solves, projections, their batches) is unchanged.

### Rows, columns and records

The axes of the dataset are split in two: the leading *row* axes, split over the ranks, and the trailing *column*
axes, which every rank holds whole. Rank $`{r}`$ of $`{R}`$ holds the rows $`{[r N/R, (r+1) N/R)}`$ of the $`{N}`$
rows, an even share of the memory.

| File | Rows | Columns | Record axes | A record |
| --- | --- | --- | --- | --- |
| perambulators | $`{(t, n)}`$: $`{L_t N_\mathrm{ev}}`$ | $`{(k, a, b)}`$: $`{N_\mathrm{ev} N_s^2}`$ | $`{n}`$ | `peram[t, :, k, a, b]`, $`{N_\mathrm{ev}}`$ numbers |
| generalized perambulators | $`{(g, i_q, i_t, n)}`$ | $`{(k, a, b)}`$ | $`{(i_q, n)}`$ | `genperamb[g, :, i_t, :, k, a, b]`, $`{N_q N_\mathrm{ev}}`$ numbers |

A *record* is what the computation gives at once, for one column: the numbers along the *record axes*, the other row
axes (the *group*) fixed. These are the records of the earlier binary files, and those that distillation_workspace's
converter counts in `n_expected_records` and `n_missing_records`. After QUDA's projection (and the MPI sum of the
contraction of the generalized perambulators) every rank has every record: all ranks call `putRecord` with the same
records, each keeps the numbers of its own rows, and all keep the same table of missing records, without any
communication.

### Missing entries

The dataset starts as NaN + NaN i, the value of the entries that are not computed, as in the converter's files. A
record is missing if any of its numbers is NaN. A computation that gave NaN therefore counts as missing, and is
computed again on a restart (the binary files kept such a record as computed).

### Writing

`write()` writes the whole file, every time, *atomically*: the primary rank creates it under a temporary name
(`HDF5Handler::temporaryName`), with the attributes and small datasets that the owner's `MetadataWriter` writes, the
completeness attributes (`LaphH5Layout::writeCompleteness`) and the main dataset, allocated; then all ranks write their
rows together (`writeFlatRange`, collective, in pieces of at most 512 MiB per rank); then the file is renamed to its
name (`commitTemporary`). The file under its name is therefore always complete and consistent, the state of the last
write: a job killed during a write leaves the previous file and a stray temporary file `.<name>.tmp-<tag>`, which can
be deleted.

### Restarts and merging

`load(checker)` reads an existing file: the owner's `FileChecker` looks at its attributes first (the header must match
the computation, or the run stops), then the shape and type of the main dataset are checked, then every rank reads its
rows and the table of missing records is set up. The records on file need not be computed again. A file written with
another number of ranks reads alike: the split into rows only concerns the memory.

`mergeFrom(other, overwrite)` takes the entries of another file of the same layout that are present there: an entry
missing here is added, an entry present in both and different is replaced with `overwrite`, and counted as a conflict
otherwise. The counts are summed over the ranks.

### Memory

The constructor allocates the rows of its rank (all NaN, so every page is touched at once and a shortage shows before
any computation) and prints the size, e.g. `peramb_tsrc4.h5: 0.403 GB in memory per rank (4 ranks on the node of
rank 0)`. Before that, it adds up what the ranks of each node need (the ranks that share memory,
`MPI_Comm_split_type`) and compares it with `MemAvailable` of `/proc/meminfo`; if a node lacks memory, the run stops
with a message per node. `MemAvailable` does not know the memory limit of a batch job, so this check only catches the
cases that surely fail.

| File | Size | Per rank, 16 ranks |
| --- | --- | --- |
| perambulators, $`{L_t = 96}`$, $`{N_\mathrm{ev} = 64}`$ | 0.1 GB | 6 MB |
| perambulators, $`{L_t = 192}`$, $`{N_\mathrm{ev} = 256}`$ | 3.2 GB | 0.2 GB |

## Classes and functions

`PerambulatorH5File` is in the namespace `LaphEnv`. Calls marked collective must be made by all ranks, in the same
order, with the same arguments.

| Member | What it does |
| --- | --- |
| `Layout` | `kind` (`Perambulators` or `GenPerambulators`, the name of the main dataset), `rowDims`, `colDims`, `recordAxes` (positions in `rowDims`, increasing) |
| `MetadataWriter`, `FileChecker` | `std::function<void(HDF5Handler&)>`: the owner's writer of the attributes (called by every `write`) and its check of an existing file (called by `load`); the handler is open in the `Primary` mode |
| `PerambulatorH5File(filename, layout, writer)` | allocates the rows of this rank, NaN; stops on an invalid layout or a lack of memory. Collective |
| `load(checker)` | reads the existing file into the rows; returns false if there is none. Collective |
| `putRecord(group, column, values, factor)` | stores a record (`recordLength()` numbers in the C order of the record axes, each times `factor`); all ranks the same records |
| `isRecordMissing(group, column)`, `numMissingRecords()`, `numRecords()` | the table of missing records (no communication) |
| `numGroups()`, `numColumns()`, `recordLength()`, `datasetDims()` | the layout |
| `isModified()` | records were put or merged since the last `load` or `write` |
| `write()` | writes the whole file atomically. Collective (the caller times it, with `StopWatch`: this tier includes no header of QUDA) |
| `mergeFrom(other, overwrite)` | takes the present entries of `other`; returns `MergeCounts` (`added`, `identical`, `replaced`, `conflicts`). Collective |
| `localRowBegin()`, `localRowEnd()`, `localData()` | the rows of this rank and their numbers |
| `bytesPerRank(nrows, ncols, nranks)` | the largest share of the memory |

## Usage

PerambulatorHandler opens the file of a source time like this (`openFile`):

```cpp
PerambulatorH5File::Layout layout;
layout.kind=LaphH5Kind::Perambulators;
layout.rowDims={T,nev};             // rows (t, n), split over the ranks
layout.colDims={nev,4,4};           // columns (k, a, b)
layout.recordAxes={1};              // a record: the nev numbers n of one (t; k, a, b)
PerambulatorH5File file(name,layout,[&](HDF5Handler& h5){writeFileAttributes(h5,t0);});
file.load([&](HDF5Handler& h5){/* stop the run if the header does not match */});
...
file.putRecord(t,(k*4+a)*4+b,record.data(),LaphH5Layout::gamma4Sign(b));   // without the gamma_4
...
file.write();                       // a checkpoint
```

## Notes

- **Checkpoints, not every record.** The binary files were flushed after every batch; an HDF5 file is written whole,
  so the perambulator handler writes it after each source spin (four times per source time). A job that stops loses at
  most the source spin in progress, instead of the batch in progress. Each write costs one write of the whole file,
  which on a parallel file system is a matter of seconds for the sizes above.
- **The ranks must agree.** `putRecord` does no communication, but every rank must put the same records with the same
  numbers: the table of missing records, and with it the decisions of the handler (which sources to solve), would
  otherwise differ between the ranks. QUDA's projection and the contraction end with an MPI sum, which gives all ranks
  the same numbers.
- **MPI counts.** MPI passes counts as `int`; the pieces of at most 512 MiB per rank keep every MPI-IO call far below
  2 GiB, whatever the size of the file and the number of ranks.

## Origin

- **Written for this fork**, December 2026, for the HDF5 output of the perambulators. The layout of the files is that
  of distillation_workspace's converter; keeping the file in memory and writing it at checkpoints is the design
  chosen so that the computation is not restructured.
- **How this was checked.** A test program writes and loads files of both layouts serially and on 1 to 8 MPI ranks
  (parallel HDF5 1.14, MPICH), including ranks without rows: every number against its definition, the table of missing
  records, the γ₄ factor, NaN records, the merge counts, files written with one number of ranks and loaded with another,
  a dataset of $`{2^{25} + 1024}`$ numbers written in two pieces, the error cases and the memory check; the files are
  read back with h5py (types, contiguous layout, alignment) and are the same for every number of ranks. The
  perambulator tasks were run end to end on the host harness with a toy QUDA, and their files compared with the
  converter's files of the same computation: the same numbers, bit for bit. It has not been run on the cluster yet.
