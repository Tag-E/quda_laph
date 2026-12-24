**[Tier 3: I/O infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure)** · files: [`source/tier3_io/hdf5_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/hdf5_handler.h), [`source/tier3_io/hdf5_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/hdf5_handler.cc)

> **Origin:** written for this fork, December 2026, to write all output files in HDF5 ([details](#origin)).

The class `HDF5Handler` reads and writes HDF5 files, serially or from all MPI ranks at once. It wraps the part of
HDF5's C library that quda_laph needs, so that no other file calls HDF5 directly. What quda_laph's files hold is on
[laph_h5_layout](https://github.com/Tag-E/quda_laph/wiki/laph_h5_layout) and
[Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files).

## Overview

[HDF5](https://www.hdfgroup.org) is a self-describing file format: a file holds named *datasets* (arrays of numbers
of any number of axes, with their shape and type) in a tree of groups, and named *attributes* (small values:
strings, integers, booleans) attached to the file or to a dataset. Python reads it with h5py. The handler:

- closes every HDF5 object (file, dataset, dataspace, type, property list) when it goes out of scope, through a
  small owner class of HDF5's ids (`hid_t`), also when the run stops in between;
- checks every HDF5 call: on a failure it prints HDF5's error stack and stops the run with
  [`errorLaph`](https://github.com/Tag-E/quda_laph/wiki/laph_stdio), naming the file and the operation
  (`HDF5 error with file ...: could not create the dataset peram`);
- stores the numbers with the HDF5 types that h5py gives to numpy's, so that the files cannot be told from files
  written by h5py ([Number types](#number-types));
- writes and reads the large datasets in parallel: each rank transfers its own part, and all ranks transfer at the
  same time through MPI-IO.

### Sharing a file

A file is opened in one of three ways, `HDF5Handler::Sharing`:

| Sharing | Who opens the file | Calls | For |
| --- | --- | --- | --- |
| `Collective` | every rank, together, through MPI-IO (HDF5's `mpio` driver; parallel HDF5) | every rank makes the same calls, in the same order, like a collective MPI call | the transfers of the large datasets: blocks, ranges of elements, lattice fields |
| `Primary` | the primary rank alone, with the serial driver | every rank makes the same calls; on the other ranks the writes do nothing and the reads return the primary rank's result (broadcast) | the metadata: attributes, small datasets, strings |
| `Local` | the calling rank alone, with the serial driver | only that rank calls; no communication | a file one rank works on by itself |

In a serial build the three are the same. Attributes, small datasets and strings are written in the `Primary` or
`Local` mode only: parallel HDF5 cannot write strings of variable length, and every rank would have to give the same
values. The handler stops the run if a `Collective` file with several ranks is asked for them. A typical file is
therefore written in three steps (all ranks):

```cpp
{HDF5Handler h(tmpname,HDF5Handler::Mode::Create,HDF5Handler::Sharing::Primary);
 h.createDataset("eigvecs",H5Number::Complex128,{T,nev,Lz,Ly,Lx,3});     // contiguous, allocated, not filled
 h.setStringAttribute("/","header_xml",header);}                         // closed at the "}"
{HDF5Handler h(tmpname,HDF5Handler::Mode::ReadWrite,HDF5Handler::Sharing::Collective);
 for (int k=0;k<nev;++k)
    h.writeLattField("eigvecs",{HDF5Handler::AxisT,k,HDF5Handler::AxisZ,HDF5Handler::AxisY,HDF5Handler::AxisX},evecs[k]);}
HDF5Handler::commitTemporary(tmpname,filename);                         // complete: give it its name
```

`Mode` is `Create` (a new file; an existing one of that name is replaced), `ReadWrite` or `ReadOnly`. A file created
by the handler aligns every object of 1 MiB or more to a 1 MiB boundary of the file, as distillation_workspace's
converter did; parallel file systems handle such accesses better.

### Datasets

`createDataset` makes the large datasets **contiguous** (one block of the file, in C order: the last index runs
fastest), **allocated early** (the block is reserved when the dataset is created) and **never filled** (HDF5 writes
no fill values; the caller writes every element). Such a dataset can also be read with `numpy.memmap` at its offset,
and a parallel write goes straight to its place in the file. `writeSmallDataset` and `writeStringDataset` make small
datasets with HDF5's defaults (lists of times, momenta, eigenvalues, names).

The transfers of a dataset's elements:

| Function | The elements of this rank |
| --- | --- |
| `writeBlock`, `readBlock` | a rectangular block, `H5Block`: the first index and the number of indices on each axis |
| `writeFlatRange`, `readFlatRange` | the elements $`{[b, e)}`$ of the dataset counted in C order: a range of rows of an array split by rows over the ranks |
| `writeLattField`, `readLattField` | this rank's sublattice of a lattice field ([below](#lattice-fields)) |

In the `Collective` mode every rank calls the function with its own part, which may be empty (a block with a zero
count, an empty range): the parts are transferred together. **No number is converted**: the buffer holds numbers of
the dataset's own type, which the caller names (`H5Number`), and a dataset of another type stops the run. A conversion
would be slower, and it would make HDF5 fall back from a collective to an independent transfer.

A range of elements is not a rectangular block in general. It is selected as a union of at most $`{2d-1}`$ blocks for
a dataset of $`{d}`$ axes: from its start, blocks of whole sub-arrays of coarser and coarser axes, then of finer and
finer ones up to its end. HDF5 transfers the elements of such a selection in the order of their positions in the
file, which is the order of the buffer.

### Lattice fields

A [`LattField`](https://github.com/Tag-E/quda_laph/wiki/latt_field) holds this rank's sublattice in even-odd site
order. `writeLattField(path, axes, field)` puts it into the lexicographic order of the sublattice (x fastest, with
[`LayoutInfo::evenodd_to_lexico`](https://github.com/Tag-E/quda_laph/wiki/layout_info)) and writes it as one block of
the dataset. The argument `axes` says where: one entry for each axis of the dataset before the site axes,
`HDF5Handler::AxisT`, `AxisZ`, `AxisY`, `AxisX` for the axes of the lattice (each once, in this order) and a
non-negative number for a fixed index of another axis. The remaining axes are the site axes, whose product must be the
number of complex numbers per site of the field.

| Dataset | Shape | `axes` |
| --- | --- | --- |
| LapH eigenvector `k` | `(Lt, Nev, Lz, Ly, Lx, 3)` | `{AxisT, k, AxisZ, AxisY, AxisX}` |
| gauge links of direction `mu` | `(4, Lt, Lz, Ly, Lx, 3, 3)` | `{mu, AxisT, AxisZ, AxisY, AxisX}` |

The block of a rank starts at the global coordinates of its sublattice (its comm coordinates times the local
extents) and has the local extents; since the fixed axes have one index each and the lattice axes come in the order
$`{t, z, y, x}`$, the block's C order is the lexicographic order of the sublattice. `readLattField` reads the field in
the precision of the file and converts it to the host precision of the run afterwards, in memory, as the binary
files were read; for this the class is a friend of `LattField`.

### Number types

| `H5Number` | HDF5 type | numpy |
| --- | --- | --- |
| `Float64` | IEEE double, little-endian | `<f8` |
| `Int64` | 64-bit integer, little-endian | `<i8` |
| `Complex128` | compound `{r: double, i: double}`, little-endian | `<c16` (h5py's type for numpy's complex numbers) |
| `Complex64` | compound `{r: float, i: float}`, little-endian | `<c8` |

| Attribute | HDF5 type | Python value |
| --- | --- | --- |
| `setStringAttribute`, `setStringArrayAttribute` | variable-length UTF-8 string, scalar or array | `str`, array of `str` |
| `setIntAttribute`, `setIntArrayAttribute` | 64-bit integer, scalar or array | `int`, `numpy.int64` array |
| `setRealAttribute` | double | `float` |
| `setBoolAttribute` | an enumeration `{FALSE = 0, TRUE = 1}` on an 8-bit integer, h5py's type for `numpy.bool_` | `numpy.bool_` |

HDF5 2.0 also has a complex type of its own, which older versions of HDF5 cannot read; it is not used. The code
checks at compile time that the host is little-endian, so that the numbers in memory have exactly the bytes of these
types.

### New files

`temporaryName(filename)` gives the name `.<name>.tmp-<tag>` in the same folder, the tag being the SLURM job id of
the run (`SLURM_JOB_ID`) or, outside SLURM, the host name and process id of the primary rank: two jobs that write the
same file at the same time use different temporary files. `commitTemporary(tmp, filename)` renames a complete file
(all ranks call them; they wait for each other, then the primary rank renames). A file under its final name has then
been written completely at least once; a run that stops in between leaves only its temporary file.
`makeParentFolders(filename)` creates the missing folders of a path, `removeFile(filename)` removes a file, and
`isHDF5File(filename)` says whether a file is an HDF5 file that can be opened, without ever stopping the run (for a
look at a file before deciding what to do with it).

## Classes and functions

All are in the namespace `LaphEnv`.

| Name | What it is |
| --- | --- |
| `enum class H5Number`, `h5NumberBytes`, `h5NumberName` | the kinds of numbers ([above](#number-types)), their size in bytes, their name |
| `struct H5Block` | `offset` and `count` of each axis; `numElements()` |
| `HDF5Handler()`, `HDF5Handler(filename, mode, sharing)`, `open`, `close`, `flush` | open, close (also in the destructor, collectively in the `Collective` mode), write HDF5's buffers to disk |
| `isOpen()`, `doesIO()`, `getFileName()`, `getSharing()` | the state; `doesIO()` is true on the ranks that access the file |
| `hasObject`, `getDims`, `getNumber` | whether a dataset or group exists, the shape and the number type of a dataset |
| `createDataset`, `writeSmallDataset`, `writeStringDataset`, `readSmallDataset`, `readStringDataset` | create datasets, write and read small ones whole |
| `writeBlock`, `readBlock`, `writeFlatRange`, `readFlatRange`, `writeLattField`, `readLattField` | the transfers ([above](#datasets)) |
| `lastTransferWasCollective()` | whether the last transfer was collective (always false in a serial build or the `Primary` and `Local` modes) |
| `setStringAttribute`, `setIntAttribute`, `setRealAttribute`, `setBoolAttribute`, `setIntArrayAttribute`, `setStringArrayAttribute` | write (replace) an attribute of the object at a path, `"/"` for the file |
| `hasAttribute`, `getStringAttribute`, `getIntAttribute`, `getBoolAttribute` | read attributes (any string or integer type; a boolean also as an integer) |
| `temporaryName`, `commitTemporary`, `makeParentFolders`, `removeFile`, `isHDF5File` | file helpers ([above](#new-files)) |

## Usage

The handlers of [tier 5](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers) write and read quda_laph's
files with it, through the conventions of [laph_h5_layout](https://github.com/Tag-E/quda_laph/wiki/laph_h5_layout).
A small dataset and an attribute, read on every rank:

```cpp
HDF5Handler h(filename,HDF5Handler::Mode::ReadOnly,HDF5Handler::Sharing::Primary);
std::vector<uint64_t> dims=h.getDims("eigenvalues");                 // (Lt, Nev), on every rank
std::vector<double> lambda(dims[0]*dims[1]);
h.readSmallDataset("eigenvalues",H5Number::Float64,lambda.data());   // read by rank 0, broadcast
std::string header=h.getStringAttribute("/","header_xml");
```

## Notes

- **Parallel HDF5 for a parallel build.** In a parallel build (`ARCH_PARALLEL`) HDF5 must be built with MPI; the
  source stops the compilation otherwise (`#error`), and CMake already refuses such a build
  ([Building](https://github.com/Tag-E/quda_laph/wiki/Building#hdf5)). A serial build needs a serial HDF5.
- **Collective metadata.** In the `Collective` mode the structure of the file (its metadata) is read by one rank and
  broadcast, and written collectively (`H5Pset_all_coll_metadata_ops`, `H5Pset_coll_metadata_write`), so that the
  file system is not asked the same thing by every rank.
- **The steps of a file are kept in order.** The three steps of a file switch between the primary rank alone and
  all ranks, so each step must find the previous one complete on disk. In a parallel build, all ranks therefore
  wait for each other (an MPI barrier) before a file is opened in the `Collective` mode, after it is closed in that
  mode, and before `commitTemporary` renames it. The collective open and close of MPI-IO synchronise the ranks in
  practice, but the MPI standard does not promise it. A barrier is cheap next to the writes it separates.
- **Falling back to independent transfers.** HDF5 does a requested collective transfer independently in some cases.
  The handler checks after each collective transfer (`H5Pget_mpio_actual_io_mode`) and prints once per handler
  `WARNING: HDF5 wrote or read ... independently, not collectively (causes 0x...)`, with HDF5's reasons
  (`H5D_mpio_no_collective_cause_t`).
- **File locking.** HDF5 locks a file it opens with the serial driver, so that two processes cannot write it at the
  same time; a second job that opens a file another job is writing stops with an HDF5 error instead of damaging it.
  On a file system without locks, set the environment variable `HDF5_USE_FILE_LOCKING=FALSE`.
- **Broadcast sizes.** The reads of the `Primary` mode are broadcast with QUDA's `comm_broadcast`, which passes the
  number of bytes to MPI as an `int`: they are meant for metadata and small datasets, well below 2 GiB.
- **Uninitialised elements.** A dataset made by `createDataset` holds whatever bytes were in the file until its
  elements are written. The writers of quda_laph write every element (NaN for what is not computed) before a file
  gets its final name.

## Origin

- **Written for this fork**, December 2026, when quda_laph started to write its output in HDF5 instead of its own
  binary format (the modules io_fm_handler and io_map, removed with the change to HDF5). The HDF5 writers of upstream's `sparse_grid` branch
  (`gauge_field_hdf5.cc` and `perambulator_hdf5.cc`, John Bulava, November 2026, commits
  [4d28eab](https://github.com/cosmon-collaboration/quda_laph/commit/4d28eab) and
  [53c9845](https://github.com/cosmon-collaboration/quda_laph/commit/53c9845)) showed the way for the error checks,
  the collective file access and the variable-length string attributes; their layouts are not this fork's, and no
  code was copied. The number types and the dataset properties follow distillation_workspace's converter
  (`quda-laph-run/scripts/h5_convert.py`, removed after workspace commit 6816368), whose files this fork's files
  reproduce.
- **How this was checked.** A test program built on the sources of tiers 1 to 3, in a serial build and in a parallel
  build with MPICH and parallel HDF5 1.14.6 on 1, 2, 3, 4, 6 and 8 ranks (rank grids split in space and in time, ranks
  numbered x fastest and t fastest), wrote and read lattice fields (color vectors in double and single precision,
  color matrices), row ranges split unevenly over the ranks, blocks, 300 random element ranges, attributes, small and
  string datasets, and the file helpers. Every number was compared with its definition, the transfers were checked
  to be collective, and the files of all runs were compared with each other with h5py (identical), together with
  their types (those of h5py), their layout (contiguous, aligned to 1 MiB) and a `numpy.memmap` of a dataset. Eleven
  error cases stop the run with their messages. Twelve deliberate bugs (mutants) of the module were each caught by
  these tests. The test programs are not part of the repository
  ([Development](https://github.com/Tag-E/quda_laph/wiki/Development#the-c-code)). It has not been run on the
  cluster yet.
