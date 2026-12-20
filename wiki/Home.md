**quda_laph** computes the quark building blocks of lattice QCD calculations with Laplacian-Heaviside (LapH)
smeared quarks, the method known as *distillation*, on GPUs with the [QUDA](https://github.com/lattice/quda)
library. For each gauge configuration it smears the gauge field, computes the LapH eigenvectors (the lowest modes of
the gauge-covariant three-dimensional Laplacian on each time slice), and solves the Dirac equation on them to get the
*perambulators*, from which hadron correlation functions are built afterwards.

This wiki documents the fork [Tag-E/quda_laph](https://github.com/Tag-E/quda_laph) of
[cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). Its default branch, `gen-peramb`,
is upstream's `develop` plus:

- the generalized perambulators: a local current inserted between two quark lines, projected onto the momenta of the
  current, and contracted on the CPU or on the GPU (CMake option `GENPERAMB_CONTRACT`); the ordinary perambulators
  are written by the same task, from the same solves;
- the LapH eigenvalues written to a file;
- the exponential clover term;
- docstrings and comments throughout the sources.

The [README](https://github.com/Tag-E/quda_laph#quda_laph) lists the differences. The fork is not endorsed by the
authors of quda_laph, who are credited [below](#credits).

> **These pages are written with the help of AI tools**, and their validation is ongoing. Where a page and the code
> disagree, the code is right; please tell the maintainer of the fork, [Tag-E](https://github.com/Tag-E). How the
> pages are written and checked is explained [below](#how-these-pages-are-written).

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
| see what could be improved | [Proposed improvements](https://github.com/Tag-E/quda_laph/wiki/Proposed-improvements) |

The input XML file lists the tasks to run, in order. There are four: `SMEAR_GAUGE_FIELD`, `SMEAR_QUARK_FIELD` (the
LapH eigenvectors), `LAPH_QUARK_PERAMBULATORS` and `LAPH_GENER_PERAMBULATORS`. Production runs them in two jobs per
configuration, the eigenvectors and then the perambulators
([Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#production-two-jobs-per-configuration)).

## Source layout

The C++ sources are in [`source/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source), sorted into six folders, one
per *tier*. A tier builds only on the tiers below it: a file may include headers of its own tier and of lower tiers,
never of a higher one. The tiers can therefore be read in order, from the infrastructure up to the tasks, and a change
in one tier can only affect the tiers above it.

| Tier | Folder | What it holds |
| --- | --- | --- |
| 1 | [`source/tier1_infrastructure/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier1_infrastructure) | [Infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure): messages, timers, byte order, utilities, the XML parser |
| 2 | [`source/tier2_containers/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier2_containers) | [Data containers and lattice geometry](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry): arrays, the lattice layout, lattice fields, momenta |
| 3 | [`source/tier3_io/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier3_io) | [I/O infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure): HDF5 files, their layout, the perambulator files held in memory, the stub and mode of the output files |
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

### How these pages are written

The pages are drafted with the help of AI tools, as are parts of the fork's code and comments (the README and the
commit messages say which). A page is written only after its source files have been read in full, together with
the places where the rest of the code uses them. Its statements are checked against the sources; where a page says
so, a behaviour was also checked with a small test program built from the source files on a computer without GPU.
Mistakes remain possible: the code is the reference.

The page of a module follows the same plan:

- a line under the title that says where the code comes from;
- **Overview**: what the module is for, for a reader who knows the physics but not necessarily C++, MPI or QUDA;
- **Classes and functions**: the interface, in tables;
- **Usage**: examples taken from the code, and where the module is used;
- **Notes**: pitfalls, limitations, and the places where the comments of the sources and the code disagree;
- **Origin**: who wrote the module, what this fork changed in it, and how that was checked.

## Credits

- **quda_laph** was written by the [cosmon collaboration](https://github.com/cosmon-collaboration). The history of
  upstream's `develop` branch, on which this fork is based, credits most of the code to Colin Morningstar, with
  contributions by John Bulava. The file I/O of
  [tier 3](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure), most of the Info classes of
  [tier 4](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata#origin) and most handlers of
  [tier 5](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers#origin) come from Colin Morningstar's
  earlier LapH software, built on Chroma and QDP++ ("the chroma_laph code", as the banner of
  [dilution_handler](https://github.com/Tag-E/quda_laph/wiki/dilution_handler#origin) calls it). The upstream README acknowledges that the software "has been
  developed using support from the U.S. National Science Foundation under awards OAC 2311430 and 2608348". If you use
  quda_laph, please cite and acknowledge it as its authors ask.
- **[QUDA](https://github.com/lattice/quda)** does most of the work on the GPUs: the Dirac solvers, the eigensolver,
  the smearing and the LapH projections.
- **Code of other projects** in the sources: the byte-order and CRC-32 routines of
  [byte_handler](https://github.com/Tag-E/quda_laph/wiki/byte_handler) come from
  [QDP++](https://github.com/usqcd-software/qdpxx) (USQCD), and its CRC-32 from [zlib](https://zlib.net) (Jean-loup
  Gailly and Mark Adler); the two functions of
  [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#origin) that order the MPI ranks for QUDA follow
  functions of QUDA's `communicator_quda.h`, and a comment of
  [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info#origin) quotes QUDA's `lib/solve.cpp`. The
  random number generator of [laph_noise](https://github.com/Tag-E/quda_laph/wiki/laph_noise#origin) is the C++
  Mersenne Twister of Richard J. Wagner, based on code by Makoto Matsumoto, Takuji Nishimura and Shawn Cokus.
- **Formats and conventions of other projects**: the gauge configuration readers of
  [read_gauge_field](https://github.com/Tag-E/quda_laph/wiki/read_gauge_field#origin) read the export format of
  openQCD and the SciDAC/ILDG format of the USQCD libraries (QIO, LIME, as written by Chroma); the Dirac matrices and
  spin bases of [field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops#origin) are those of QUDA.
- **The additions of this fork**, and these pages, are by its maintainer, [Tag-E](https://github.com/Tag-E), with the
  help of AI tools.
