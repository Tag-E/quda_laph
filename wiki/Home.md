**quda_laph** computes the quark building blocks of lattice QCD calculations with Laplacian-Heaviside (LapH)
smeared quarks, the method known as *distillation*, on GPUs with the [QUDA](https://github.com/lattice/quda)
library. For each gauge configuration it smears the gauge field, computes the LapH eigenvectors (the lowest modes of
the gauge-covariant three-dimensional Laplacian on each time slice), and solves the Dirac equation on them to get the
*perambulators*, from which hadron correlation functions are built afterwards.

This wiki documents the fork [Tag-E/quda_laph](https://github.com/Tag-E/quda_laph) of
[cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). Its default branch, `gen-peramb`,
is upstream's `develop` plus:

- the generalized perambulators: a local current inserted between two quark lines, projected onto the momenta of the
  current, and contracted on the CPU or on the GPU;
- the LapH eigenvalues written to a file;
- the exponential clover term;
- docstrings and comments throughout the sources.

The [README](https://github.com/Tag-E/quda_laph#quda_laph) lists the differences. The fork is not endorsed by the
authors of quda_laph.

> This wiki is new: most pages are still placeholders, written one file at a time. Until a page is written, the
> Doxygen comments in the sources are the documentation.

## Where to start

| If you want to… | Read |
| --- | --- |
| build quda_laph | [Building](https://github.com/Tag-E/quda_laph/wiki/Building) |
| run it | [Running](https://github.com/Tag-E/quda_laph/wiki/Running) |
| write an input XML file | [Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML) |
| read the files it writes | [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files) |
| understand the method | [Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH) |
| find your way in the sources | [Source layout](#source-layout) below, then the pages of the tiers and of the files |
| change the code or these pages | [Development](https://github.com/Tag-E/quda_laph/wiki/Development) |

The input XML file lists the tasks to run, in order. There are six: `SMEAR_GAUGE_FIELD`, `SMEAR_QUARK_FIELD` (the
LapH eigenvectors), `LAPH_QUARK_PERAMBULATORS`, `LAPH_GENER_PERAMBULATORS`, `LAPH_CHECK_PERAMBULATORS` and
`LAPH_MERGE_PERAMBULATORS`.

## Source layout

The C++ sources are in [`source/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source), sorted into six folders, one
per *tier*. A tier builds only on the tiers below it: a file may include headers of its own tier and of lower tiers,
never of a higher one. The tiers can therefore be read in order, from the infrastructure up to the tasks, and a change
in one tier can only affect the tiers above it.

| Tier | Folder | What it holds |
| --- | --- | --- |
| 1 | [`source/tier1_infrastructure/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier1_infrastructure) | [Infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure): messages, timers, byte order, utilities, the XML parser |
| 2 | [`source/tier2_containers/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier2_containers) | [Data containers and lattice geometry](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry): arrays, the lattice layout, lattice fields, momenta |
| 3 | [`source/tier3_io/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier3_io) | [I/O infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure): the binary file format (IOMap) and lists of files |
| 4 | [`source/tier4_info/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier4_info) | [Physics metadata](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata): the Info classes, read from the input XML |
| 5 | [`source/tier5_handlers/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier5_handlers) | [Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers): the computations, up to the generalized perambulators |
| 6 | [`source/tier6_tasks/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier6_tasks) | [Tasks and main driver](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver): the tasks and the main program |

Every module, a header together with its implementation file if it has one, has a page of its own. The page of a
tier lists the modules of that tier, and so does the sidebar.

Two technical points:

- The local includes name the folder of the header, relative to `source/`, for example
  `#include "tier1_infrastructure/xml_handler.h"`, and only `source/` is on the include path. The tier folders
  themselves must not be on it: QUDA has an `array.h` of its own, which its headers include as `<array.h>`, and the
  compiler would confuse it with `source/tier2_containers/array.h`.
- `source/CMakeLists.txt` is the CMake project (there is no top-level one). Its `target_sources` list names every
  `.cc` file with its folder.

`tests/test_layout.py` checks the rule, the includes and the list of sources.

## About these pages

These pages are the Markdown files of the [`wiki/`](https://github.com/Tag-E/quda_laph/tree/HEAD/wiki) folder of the
repository: they change together with the code, in the same commits. At every push to the default branch that
changes the folder, the workflow
[`.github/workflows/wiki.yml`](https://github.com/Tag-E/quda_laph/blob/HEAD/.github/workflows/wiki.yml) copies it
to this wiki. So a page is changed by editing its file in `wiki/`, never here: the next publication would overwrite
the change.

The conventions of the pages, checked by `tests/test_wiki.py`:

- The file name is the page name: `wiki/Output-files.md` is the page "Output files". A page has no `# Title` line,
  since the wiki shows the page name as the title. `Home.md` is this page; `_Sidebar.md` and `_Footer.md` are shown
  on every page, and the sidebar lists every page.
- Links to pages of this wiki are full addresses, `https://github.com/Tag-E/quda_laph/wiki/Page-Name#section`, and
  links to files of the repository are `https://github.com/Tag-E/quda_laph/blob/HEAD/<path>` (`HEAD` is the
  default branch).
- A source file has its page under its own name: `source/tier5_handlers/perambulator_handler.h` and `.cc` are
  described on the page [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler).
- Inline formulas are written `` $`{...}`$ `` (with the braces), and display formulas in ` ```math ` blocks outside
  lists and quotes.
- The code points to a page as `wiki/<Page>.md#section`, which can also be read in a clone without a browser.
