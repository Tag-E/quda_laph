**Tier 1 of 6**, in the folder [`source/tier1_infrastructure/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier1_infrastructure): general-purpose services used by the rest of the code: string formatting and messages, verbosity levels, timers, byte swapping and checksums, utilities (file tests, MPI communication helpers), and the XML parser of the input file.

A file of this tier may include headers of this tier only, since there is no tier below it. The rule and the other tiers are described on the [Home page](https://github.com/Tag-E/quda_laph/wiki#source-layout).

## Files

Each module (a header and its implementation, if it has one) has a page of its own.

| Page | Files |
| --- | --- |
| [laph_stdio](https://github.com/Tag-E/quda_laph/wiki/laph_stdio) | [`laph_stdio.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/laph_stdio.h), [`laph_stdio.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/laph_stdio.cc) |
| [verbosity_info](https://github.com/Tag-E/quda_laph/wiki/verbosity_info) | [`verbosity_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/verbosity_info.h), [`verbosity_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/verbosity_info.cc) |
| [stop_watch](https://github.com/Tag-E/quda_laph/wiki/stop_watch) | [`stop_watch.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/stop_watch.h), [`stop_watch.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/stop_watch.cc) |
| [byte_handler](https://github.com/Tag-E/quda_laph/wiki/byte_handler) | [`byte_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/byte_handler.h), [`byte_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/byte_handler.cc) |
| [utils](https://github.com/Tag-E/quda_laph/wiki/utils) | [`utils.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/utils.h), [`utils.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/utils.cc) |
| [xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler) | [`xml_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/xml_handler.h), [`xml_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/xml_handler.cc) |

## Overview

*To be written.*

---

Next: [Tier 2: Data containers and lattice geometry](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry)
