**Tier 2 of 6**, in the folder [`source/tier2_containers/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier2_containers): the N-dimensional arrays, the lattice geometry and its distribution over the MPI ranks, lattice fields on the host, momenta, gauge paths, and comparison helpers.

A file of this tier may include headers of this tier and of tier 1, never of a higher tier. The rule and the other tiers are described on the [Home page](https://github.com/Tag-E/quda_laph/wiki#source-layout).

## Files

Each module (a header and its implementation, if it has one) has a page of its own.

| Page | Files |
| --- | --- |
| [array](https://github.com/Tag-E/quda_laph/wiki/array) | [`array.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/array.h) |
| [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info) | [`layout_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/layout_info.h), [`layout_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/layout_info.cc) |
| [latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field) | [`latt_field.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/latt_field.h), [`latt_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/latt_field.cc) |
| [momenta](https://github.com/Tag-E/quda_laph/wiki/momenta) | [`momenta.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/momenta.h), [`momenta.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/momenta.cc) |
| [dir_path](https://github.com/Tag-E/quda_laph/wiki/dir_path) | [`dir_path.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/dir_path.h) |
| [multi_compare](https://github.com/Tag-E/quda_laph/wiki/multi_compare) | [`multi_compare.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/multi_compare.h) |

## Overview

*To be written.*

---

Previous: [Tier 1: Infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure) · next: [Tier 3: I/O infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure)
