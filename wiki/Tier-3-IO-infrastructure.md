**Tier 3 of 6**, in the folder [`source/tier3_io/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier3_io): the access to HDF5 files, the layout of quda_laph's output files, the perambulator files held in memory while they are computed, and the stub and mode of the output files of a task.

A file of this tier may include headers of this tier and of tiers 1 to 2, never of a higher tier. The rule and the other tiers are described on the [Home page](https://github.com/Tag-E/quda_laph/wiki#source-layout).

> **Origin:** `filelist_info` is upstream code by Colin Morningstar, carried over from his earlier LapH software. The
> three HDF5 modules were written for this fork, December 2026. Upstream's binary file format (the modules
> io_fm_handler, io_map and data_io_handler) was removed with the change to HDF5. Each page says how this was checked.

## Files

Each module (a header and its implementation, if it has one) has a page of its own.

| Page | Files | In one line |
| --- | --- | --- |
| [filelist_info](https://github.com/Tag-E/quda_laph/wiki/filelist_info) | [`filelist_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/filelist_info.h), [`filelist_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/filelist_info.cc) | the stub and the mode (protect or overwrite) of the output files of a task, read from the input |
| [hdf5_handler](https://github.com/Tag-E/quda_laph/wiki/hdf5_handler) | [`hdf5_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/hdf5_handler.h), [`hdf5_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/hdf5_handler.cc) | HDF5 files, written and read serially or by all MPI ranks at once (this fork) |
| [laph_h5_layout](https://github.com/Tag-E/quda_laph/wiki/laph_h5_layout) | [`laph_h5_layout.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/laph_h5_layout.h), [`laph_h5_layout.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/laph_h5_layout.cc) | the layout of quda_laph's HDF5 files: datasets, axes, attributes, file names (this fork) |
| [perambulator_h5_file](https://github.com/Tag-E/quda_laph/wiki/perambulator_h5_file) | [`perambulator_h5_file.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/perambulator_h5_file.h), [`perambulator_h5_file.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/perambulator_h5_file.cc) | an HDF5 file of (generalized) perambulators held in memory, split over the MPI ranks, written whole at checkpoints (this fork) |

## Overview

The tier writes and reads all the output files of quda_laph, which are described on
[Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files):

```text
tier 5            the handlers: smeared gauge field, LapH eigenvectors and eigenvalues, perambulators
                     |   which file, which attributes, what to compute
perambulator_h5_file PerambulatorH5File: a file of perambulators in memory, rows split over the ranks
laph_h5_layout       LaphH5Layout: dataset names, axes, attribute texts, file names
                     |   create, write, read
hdf5_handler         HDF5Handler: HDF5's C library, serial or MPI-IO (parallel HDF5)
```

### Dependencies

| Module | Uses, in tiers 1 to 3 | Needs from outside |
| --- | --- | --- |
| filelist_info | xml_handler, utils, laph_stdio | the standard library |
| hdf5_handler | utils, laph_stdio, layout_info, latt_field | HDF5's C library (parallel HDF5 and MPI in a parallel build) |
| laph_h5_layout | hdf5_handler, utils, laph_stdio, layout_info | the standard library |
| perambulator_h5_file | hdf5_handler, laph_h5_layout, utils, laph_stdio | MPI, in a parallel build (the sums over the ranks, the ranks of a node) |

No file of the tier includes a header of QUDA.

### Collective calls

Continuing the tables of [tier 1](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure#collective-calls)
and [tier 2](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry#collective-calls),
these functions must be called by every MPI rank, at the same point of the program:

| Function | Page | Why every rank must call it |
| --- | --- | --- |
| `HDF5Handler`: opening and closing in the `Collective` and `Primary` modes, the transfers, the reads in the `Primary` mode, `temporaryName`, `commitTemporary`, `makeParentFolders`, `removeFile`, `isHDF5File` | [hdf5_handler](https://github.com/Tag-E/quda_laph/wiki/hdf5_handler) | MPI-IO opens and transfers on all ranks; in the `Primary` mode the primary rank reads and sends the result |
| the constructor of `PerambulatorH5File`, `load`, `write`, `mergeFrom`; `putRecord` with the same records on all ranks | [perambulator_h5_file](https://github.com/Tag-E/quda_laph/wiki/perambulator_h5_file#classes-and-functions) | the memory check and the table of missing records are summed over the ranks; the file is read and written by all ranks at once |

The `Local` mode of `HDF5Handler` is used by one rank alone, and `FileListInfo` and `LaphH5Layout` (but `writtenAt`,
which sends the primary rank's time) are local.

### Errors

| Module | Problem | Result |
| --- | --- | --- |
| hdf5_handler | any failed HDF5 call | HDF5's error stack, then `errorLaph` with the file and the operation |
| perambulator_h5_file | an invalid layout, too little memory on a node, an existing file that is not HDF5 or does not match (shape, the owner's check) | a message, then `errorLaph` |
| laph_h5_layout | a file name stub with an unknown placeholder | `errorLaph` |
| filelist_info | invalid input | an exception, reported by the main program as `Error on Task N: ...` |

---

Previous: [Tier 2: Data containers and lattice geometry](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry) · next: [Tier 4: Physics metadata](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata)
