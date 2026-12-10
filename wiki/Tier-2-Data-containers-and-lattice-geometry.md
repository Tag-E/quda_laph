**Tier 2 of 6**, in the folder [`source/tier2_containers/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier2_containers): the N-dimensional arrays, the lattice geometry and its distribution over the MPI ranks, lattice fields on the host, momenta, gauge paths, and comparison helpers.

A file of this tier may include headers of this tier and of tier 1, never of a higher tier. The rule and the other tiers are described on the [Home page](https://github.com/Tag-E/quda_laph/wiki#source-layout).

> **Origin:** all six modules of this tier are upstream code by Colin Morningstar. This fork has changed only their
> comments and, when the sources were sorted into tiers, the paths of their `#include` lines. Each page says how
> this was checked. Two short functions of [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#origin)
> follow functions of QUDA.

## Files

Each module (a header and its implementation, if it has one) has a page of its own.

| Page | Files | In one line |
| --- | --- | --- |
| [array](https://github.com/Tag-E/quda_laph/wiki/array) | [`array.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/array.h) | an N-dimensional array, stored column-major |
| [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info) | [`layout_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/layout_info.h), [`layout_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/layout_info.cc) | the lattice, its division among the MPI ranks, the orders of the sites |
| [latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field) | [`latt_field.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/latt_field.h), [`latt_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/latt_field.cc) | a lattice field in the memory of the host, in the layout QUDA expects |
| [momenta](https://github.com/Tag-E/quda_laph/wiki/momenta) | [`momenta.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/momenta.h), [`momenta.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/momenta.cc) | a three-momentum as three integers |
| [dir_path](https://github.com/Tag-E/quda_laph/wiki/dir_path) | [`dir_path.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/dir_path.h) | a path of hops on the lattice; included by no file, so not compiled |
| [multi_compare](https://github.com/Tag-E/quda_laph/wiki/multi_compare) | [`multi_compare.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/multi_compare.h) | lexicographic comparisons for keys made of several values |

## Overview

The tier holds the data structures in which the rest of the code is written. Two modules describe the lattice:
[layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info) knows its geometry and how it is divided among
the MPI ranks, and [latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field) holds the fields that live in
the memory of the host. The others are general containers: arrays of several indices, momenta, comparisons for the
keys of maps, and gauge paths, which the current code does not use.

### Conventions

| Topic | Convention | Page |
| --- | --- | --- |
| directions | 0, 1, 2, 3 for x, y, z, t, in every vector of four values | [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#overview) |
| dimensions | always four | [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#overview) |
| MPI ranks | a grid of `-npartitions` ranks; every rank holds a sublattice of the same shape, whose extents are even and at least 4 | [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#input) |
| sites in memory | per rank, even-odd: the even sites first, then the odd ones, each half in lexicographic order (x fastest) | [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#site-orderings) |
| sites in files | lexicographic, on the global lattice | [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#site-orderings) |
| data of a site | spin, then color, with color fastest; color matrices row by row; a complex number as real, then imaginary part | [latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field#memory-layout) |
| precision of the host fields | one for all fields: double, unless `<CPUPrecision>single</CPUPrecision>` | [latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field#precision) |
| arrays | column-major: the first index fastest | [array](https://github.com/Tag-E/quda_laph/wiki/array#overview) |
| momenta | integers $`{n_i}`$, with $`{p_i = 2\pi n_i / L_i}`$ | [momenta](https://github.com/Tag-E/quda_laph/wiki/momenta#overview) |

The memory layout of the fields is the one QUDA expects for host fields (`QUDA_DIRAC_ORDER` for quark fields,
`QUDA_QDP_GAUGE_ORDER` for gauge fields), so they are handed to QUDA without reordering.

### Dependencies

| Module | Uses, in tiers 1 and 2 | Needs from outside |
| --- | --- | --- |
| array | nothing | the standard library |
| layout_info | xml_handler, utils, laph_stdio | MPI, in a parallel build |
| latt_field | layout_info, utils, laph_stdio | the standard library |
| momenta | multi_compare | the standard library |
| dir_path | xml_handler, laph_stdio | the standard library |
| multi_compare | nothing | the standard library |

No file of the tier includes a header of QUDA. `layout_info.cc` and `latt_field.cc` call functions of
[utils](https://github.com/Tag-E/quda_laph/wiki/utils#ranks-and-mpi) that wrap QUDA's in a parallel build, and
`printLaph` and `errorLaph`, so a test program on a computer without QUDA needs small stand-ins for these, and for
MPI to test the parallel code; the pages of this tier say what was checked that way.

### Setting up

The main program, [`source/tier6_tasks/quda_laph.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/quda_laph.cc),
sets the tier up in this order:

1. after `MPI_Init`, `LayoutInfo::getMPIRankDistributionOnNodes` finds how the ranks are placed on the nodes, and
   the main program passes the matching rank map to QUDA's `initCommsGridQuda`;
2. after reading the input file, `LayoutInfo::init` reads `<LatticeLayoutInfo>` and the partitions;
3. if the input has `<QudaInfo>`, `QudaInfo::init` sets the precision of the host fields;
4. the tasks then create their fields.

A `LattField` takes its size from `LayoutInfo` and its precision from `QudaInfo` when it is created: a field created
before the second step would have no data, and one created before the third the default precision.

### Collective calls

Continuing the [table of tier 1](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure#collective-calls),
these functions must be called by every MPI rank, at the same point of the program:

| Function | Page | Why every rank must call it |
| --- | --- | --- |
| `LayoutInfo::init` (parallel build) | [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info) | an `MPI_Allreduce` builds the map of the ranks |
| `LayoutInfo::getMPIRankDistributionOnNodes` | [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info) | rank 0 receives the names of the nodes of all ranks, and sends them the result |
| `LattField::getSiteData` | [latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field) | the rank that holds the site broadcasts its data |

The other functions of the tier are local: the questions about the geometry, the reordering of the sites,
`LattField::putSiteData` and `LayoutInfo::print_comm_map`.

### Serial and parallel builds

| Function | Parallel build | Serial build |
| --- | --- | --- |
| `LayoutInfo::init` | takes the rank and its coordinates from QUDA; the partitions are those of `-npartitions` | one rank, at coordinates 0; the partitions must be `1 1 1 1` (or absent) |
| `LayoutInfo::getMPIRankDistributionOnNodes`, `lex_rank_from_commcoord_x_fastest`, `lex_rank_from_commcoord_t_fastest` | exist | do not exist |
| `LayoutInfo::print_comm_map` | prints the map of the ranks | prints nothing |
| `LattField::getSiteData` | broadcasts from the rank that holds the site | copies locally |

### Errors

| Module | Problem | Result |
| --- | --- | --- |
| layout_info | `<XYZTExtents>` missing or invalid, partitions that do not match the ranks | an exception, reported by the main program only as `Problem reading contents of <LatticeLayoutInfo>` |
| layout_info | a lattice that cannot be divided into equal sublattices with even extents of at least 4 | `errorLaph`, with the reason |
| latt_field | a file with an unknown number of bytes per site | `errorLaph` |
| latt_field | `putSiteData` with data of the wrong size | `std::runtime_error` |
| array | a size below 1 in `resize`, a key already present in `map_insert_new` | `std::invalid_argument` |
| array | an index out of range, arrays of different shapes | not checked, unless compiled with `SAFETY_FLAG` |
| dir_path | an invalid direction, more than ten hops | `errorLaph` |

---

Previous: [Tier 1: Infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure) · next: [Tier 3: I/O infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure)
