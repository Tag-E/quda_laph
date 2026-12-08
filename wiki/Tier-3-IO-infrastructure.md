**Tier 3 of 6**, in the folder [`source/tier3_io/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier3_io): the binary file format in which results are written and read (the IOMap, on top of MPI-IO or C++ file streams), the multi-file readers, and lists of files.

A file of this tier may include headers of this tier and of tiers 1 to 2, never of a higher tier. The rule and the other tiers are described on the [Home page](https://github.com/Tag-E/quda_laph/wiki#source-layout).

## Files

Each module (a header and its implementation, if it has one) has a page of its own.

| Page | Files |
| --- | --- |
| [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler) | [`io_fm_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/io_fm_handler.h), [`io_fm_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/io_fm_handler.cc) |
| [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map) | [`io_map.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/io_map.h) |
| [data_io_handler](https://github.com/Tag-E/quda_laph/wiki/data_io_handler) | [`data_io_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/data_io_handler.h) |
| [filelist_info](https://github.com/Tag-E/quda_laph/wiki/filelist_info) | [`filelist_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/filelist_info.h), [`filelist_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/filelist_info.cc) |

## Overview

*To be written.*

---

Previous: [Tier 2: Data containers and lattice geometry](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry) · next: [Tier 4: Physics metadata](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata)
