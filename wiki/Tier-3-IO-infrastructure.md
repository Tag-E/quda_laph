**Tier 3 of 6**, in the folder [`source/tier3_io/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier3_io): the access to HDF5 files and the layout of quda_laph's HDF5 output files; the binary file format in which results were written and read before (the IOMap, on top of MPI-IO or C++ file streams), the multi-file readers, and lists of files.

A file of this tier may include headers of this tier and of tiers 1 to 2, never of a higher tier. The rule and the other tiers are described on the [Home page](https://github.com/Tag-E/quda_laph/wiki#source-layout).

> **Origin:** the four modules of the binary format are upstream code by Colin Morningstar, carried over from his
> earlier LapH software built on Chroma and QDP++. This fork has changed only their comments and, when the sources were
> sorted into tiers, the paths of their `#include` lines. The three HDF5 modules were written for this fork. Each page
> says how this was checked.

## Files

Each module (a header and its implementation, if it has one) has a page of its own.

| Page | Files | In one line |
| --- | --- | --- |
| [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler) | [`io_fm_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/io_fm_handler.h), [`io_fm_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/io_fm_handler.cc) | binary files read and written at any position, with C++ streams or MPI-IO |
| [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map) | [`io_map.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/io_map.h) | a map from keys to values kept in a file: the format of every output file |
| [data_io_handler](https://github.com/Tag-E/quda_laph/wiki/data_io_handler) | [`data_io_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/data_io_handler.h) | the writers and readers of one file or of a list of files, with checked headers and a cache |
| [filelist_info](https://github.com/Tag-E/quda_laph/wiki/filelist_info) | [`filelist_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/filelist_info.h), [`filelist_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/filelist_info.cc) | a numbered list of files, `stub.min` to `stub.max`, read from the input |
| [hdf5_handler](https://github.com/Tag-E/quda_laph/wiki/hdf5_handler) | [`hdf5_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/hdf5_handler.h), [`hdf5_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/hdf5_handler.cc) | HDF5 files, written and read serially or by all MPI ranks at once (this fork) |
| [laph_h5_layout](https://github.com/Tag-E/quda_laph/wiki/laph_h5_layout) | [`laph_h5_layout.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/laph_h5_layout.h), [`laph_h5_layout.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/laph_h5_layout.cc) | the layout of quda_laph's HDF5 files: datasets, axes, attributes, file names (this fork) |
| [perambulator_h5_file](https://github.com/Tag-E/quda_laph/wiki/perambulator_h5_file) | [`perambulator_h5_file.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/perambulator_h5_file.h), [`perambulator_h5_file.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/perambulator_h5_file.cc) | an HDF5 file of perambulators held in memory, split over the MPI ranks, written whole at checkpoints (this fork) |

## Overview

The tier writes and reads all the binary files of quda_laph, which are described on
[Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files). It has three layers, each built on the one
below it:

```text
tier 5       the handlers: smeared gauge field, LapH eigenvectors and eigenvalues, perambulators
                 |   putData / getData, by file key and record key
data_io_handler  DataPutHandlerMF/SF, DataGetHandlerMF/SF: header checks, choice of the file, cache
                 |   (filelist_info: the names of the files of a list)
                 |   put / get by key, one IOMap per open file
io_map           IOMap<K,V>: header, records, map of the keys at the end of the file
                 |   read / write / seek
io_fm_handler    IOFMHandler: std::fstream (serial build) or MPI-IO (parallel build)
```

- [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler) gives every file a byte order and a file
  ID, and reads and writes values: numbers, strings, vectors and lattice fields, the latter spread over the MPI
  ranks.
- [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map) organizes a file as a header, records and a map of
  their keys, so that the records can be read back in any order.
- [data_io_handler](https://github.com/Tag-E/quda_laph/wiki/data_io_handler) checks the header of each file against
  the parameters of the run, picks the file of a *file key* in a [list](https://github.com/Tag-E/quda_laph/wiki/filelist_info)
  of files, and caches the records it reads.

### Conventions

| Topic | Convention | Page |
| --- | --- | --- |
| start of a file | a byte-order character (`L` or `B`) and a file ID of at most 32 characters; the data start at byte 33, and every stored position counts from there | [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#the-start-of-a-file) |
| byte order | quda_laph writes little-endian files (`L`); it reads either order | [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#byte-order) |
| sizes | `int` of 4 bytes, `size_t` and the positions of 8 bytes (checked at compile time) | [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#a-file) |
| lattice fields in files | the whole lattice in lexicographic order, whatever the number of ranks; in the precision of the run, read in either precision | [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#what-can-be-written) |
| headers | an XML document that describes the content; checked when a file is opened again | [data_io_handler](https://github.com/Tag-E/quda_laph/wiki/data_io_handler#the-template-parameters) |
| keys | a fixed number of 32-bit words per key | [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#keys) |
| files of a list | `stub.N`; `N` is the lowest free number, and the file key is in the header | [data_io_handler](https://github.com/Tag-E/quda_laph/wiki/data_io_handler#file-keys-and-suffixes) |
| checksums | possible, never used by quda_laph | [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#checksums) |

### Dependencies

| Module | Uses, in tiers 1 to 3 | Needs from outside |
| --- | --- | --- |
| io_fm_handler | byte_handler, utils, laph_stdio, array, layout_info, latt_field | MPI, in a parallel build |
| io_map | io_fm_handler, utils, laph_stdio, layout_info | the standard library |
| data_io_handler | io_map, filelist_info | the standard library |
| filelist_info | xml_handler, utils, laph_stdio | the standard library |
| hdf5_handler | utils, laph_stdio, layout_info, latt_field | HDF5's C library (parallel HDF5 and MPI in a parallel build) |
| laph_h5_layout | hdf5_handler, utils, laph_stdio, layout_info | the standard library |
| perambulator_h5_file | hdf5_handler, laph_h5_layout, utils, laph_stdio | MPI, in a parallel build (the sums over the ranks, the ranks of a node) |

No file of the tier includes a header of QUDA. `io_map.h` and `data_io_handler.h` are templates, compiled in the
files that use them; only `io_fm_handler.cc` and `filelist_info.cc` are compiled on their own.

### Global and local mode

Every object of the tier is created in *global* mode (the default) or *local* mode
([io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#global-and-local-mode)). In global mode the
object exists on every rank, all the ranks use the same file together, and the primary rank reads and writes the
values that are the same on all ranks. In local mode one rank uses a file alone. quda_laph uses the global mode,
except for the check of perambulators, where every rank reads the files by itself.

### Collective calls

Continuing the tables of [tier 1](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure#collective-calls)
and [tier 2](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry#collective-calls),
these functions must be called by every MPI rank, at the same point of the program, when the object is in global
mode:

| Function | Page | Why every rank must call it |
| --- | --- | --- |
| the opening functions of `IOFMHandler` (and its constructors that open a file), `close`, the destructor | [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler) | `MPI_File_open` and `MPI_File_close` on all ranks; the primary rank tests the file, reads or writes the ID, and sends the result |
| every `read` and `write` of `IOFMHandler`, `printFileID`, `peekString` | [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler) | the primary rank reads or writes and sends the result; a lattice field is read or written by all ranks at once |
| the opening functions of `IOMap`, `put`, `get`, `flush`, `close`, `getHeader`, `peekHeader`, the destructor | [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map) | they read and write through `IOFMHandler` |
| the constructors of the data handlers, `getData` of a record not yet cached, `queryData` and `getKeys` when they open a file, `open`, `putData`, `flush`, `close`, `closeAll`, `clearData`, `outputKeys`, the destructors | [data_io_handler](https://github.com/Tag-E/quda_laph/wiki/data_io_handler) | they read and write through `IOMap` |
| `FileListInfo::getFirstAvailableSuffix`, also in local mode | [filelist_info](https://github.com/Tag-E/quda_laph/wiki/filelist_info#notes) | `fileExists`: the primary rank looks and sends the answer |
| the constructor of `PerambulatorH5File`, `load`, `write`, `mergeFrom`; `putRecord` with the same records on all ranks | [perambulator_h5_file](https://github.com/Tag-E/quda_laph/wiki/perambulator_h5_file#classes-and-functions) | the memory check and the table of missing records are summed over the ranks; the file is read and written by all ranks at once |

The other functions are local: the questions about an object (`isOpen`, `exist`, `size`, `queryFile`,
`getFileKeys`, ...), `getChecksum`, `removeData`, and the members of `FileListInfo` other than
`getFirstAvailableSuffix`. The seeks are local too, since each rank has its own file pointer; but the ranks must
seek together to keep their pointers in step, which is why every rank calls every operation of a file in global
mode.

### Serial and parallel builds

| | Parallel build | Serial build |
| --- | --- | --- |
| file access | MPI-IO | `std::fstream` |
| global mode | the primary rank reads and writes the common values and sends them; lattice fields with collective MPI-IO | a single rank: global and local mode are the same |
| striping hints of new files | passed to MPI-IO | ignored |
| file positions | `MPI_Offset` | the position and offset types of the C++ streams |
| an error of `IOFMHandler` | the primary rank prints the message and the error string of MPI | the message is printed by `errorLaph` |

The test programs of these pages ran in a serial build; the parallel code was only read.

### Errors

| Module | Problem | Result |
| --- | --- | --- |
| io_fm_handler | any: a missing file, a wrong ID, a failed read or write, a value that is too large | `IOFMHandler error with file NAME:` and the reason; `errorLaph` |
| io_map | the opening of a file, its map (including an [incomplete file](https://github.com/Tag-E/quda_laph/wiki/Output-files#complete-and-incomplete-files)) | `IOMap error:` and the reason; `errorLaph` |
| io_map | `put` and `get`: a missing record, a record that may not be overwritten, a wrong size or checksum | `IOMap error:` and the reason, then a `std::string` is thrown, which nothing catches: the run ends through `std::terminate` ([io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#notes)) |
| data_io_handler | a header that does not match the run, two files with one file key, an unknown file key, no free file number, a file created by another job | a message, then `errorLaph` |
| filelist_info | invalid input | an exception, reported by the main program as `Error on Task N: ...` |
| filelist_info | invalid values given to the constructor | `errorLaph` |
| perambulator_h5_file | an invalid layout, too little memory on a node, an existing file that is not HDF5 or does not match (shape, the owner's check) | a message, then `errorLaph` |

### Limits

| What | Limit | Page |
| --- | --- | --- |
| a file ID | 32 characters | [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#opening-and-closing) |
| a string or a vector read from a file | 16777216 ($`{2^{24}}`$) entries | [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#notes) |
| an `Array`, a vector of lattice fields, read from a file | 128 indices, 1024 fields | [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#notes) |
| the map of a file, when it is read | $`{2^{24}}`$ records, keys of 1024 bytes | [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#notes) |
| one value other than a lattice field, in a parallel build | below 2 GiB | [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#notes) |

---

Previous: [Tier 2: Data containers and lattice geometry](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry) · next: [Tier 4: Physics metadata](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata)
