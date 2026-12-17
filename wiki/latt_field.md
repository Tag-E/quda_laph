**[Tier 2: Data containers and lattice geometry](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry)** · files: [`source/tier2_containers/latt_field.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/latt_field.h), [`source/tier2_containers/latt_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/latt_field.cc)

> **Origin:** upstream code by Colin Morningstar. This fork has only added comments to it ([details](#origin)).

The class `LattField` holds a lattice field in the memory of the host (the CPU side of a node): the data of all the
sites of this MPI rank, as raw bytes. The fields that quda_laph keeps on the host are of this class: the gauge
field and the smeared gauge field (one `LattField` per direction), the LapH eigenvectors, the quark sources and
solutions exchanged with QUDA, and every field read from or written to a file.

## Overview

A `LattField` has a *site type*, which says how many complex numbers it has on each site, and stores them, for the
sites of this rank, in one `std::vector<char>`. Apart from a change of sign and of precision, the class does no
arithmetic: the operations on fields are free functions of
[field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops) or run on the GPU in QUDA.

| `FieldSiteType` | Complex numbers per site | Bytes per site, double / single | Used for |
| --- | --- | --- | --- |
| `Complex` | 1 | 16 / 8 | scalar fields: color contractions, momentum phases |
| `ColorVector` | 3 | 48 / 24 | the LapH eigenvectors |
| `ColorMatrix` | 9 | 144 / 72 | the gauge links of one direction |
| `ColorSpinVector` | 12 | 192 / 96 | quark fields (sources and solutions) |
| `Unknown` | 0 | no data | an empty field |

The constants `FieldNcolor` (3) and `FieldNspin` (4), in the namespace `LaphEnv`, give the counts.

### Precision

All the fields share one precision, the number of bytes of a complex number, a static member of the class: 16
(double) by default, 8 (single) if the input file has `<QudaInfo><CPUPrecision>single</CPUPrecision></QudaInfo>`,
which [`QudaInfo::init`](https://github.com/Tag-E/quda_laph/wiki/quda_info) copies into `LattField` at the start
of the program. Only the readers of files create fields of another precision for a while: they read in the
precision of the file and then convert with `to_quda_precision` (see [Usage](#usage)).

### Memory layout

On each rank, the sites are in the even-odd order described on
[layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#site-orderings): first the even sites, then the
odd ones, each half in lexicographic order. The data of a site are contiguous, with the color index fastest:

```text
ColorSpinVector site:  spin 0: c0 c1 c2 | spin 1: c0 c1 c2 | spin 2: c0 c1 c2 | spin 3: c0 c1 c2
ColorMatrix site:      U00 U01 U02 U10 U11 U12 U20 U21 U22        (row by row)
```

and each complex number is its real part followed by its imaginary part. This is the "QDP++" layout of the comments,
and it is the layout QUDA expects for host fields passed with `QUDA_DIRAC_ORDER` ("even-odd, color inside spin")
and, one `LattField` per direction, with `QUDA_QDP_GAUGE_ORDER` ("even-odd, spacetime, row-column color"), the
orders that the Info classes of tier 4 give QUDA. A pointer to the data can therefore be handed to QUDA as it is.

In files, [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler) writes a field in the
lexicographic order of the global lattice, preceded by the number of dimensions, the four extents and the bytes per
site ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#earlier-binary-files) says where the format is described).

### Memory needed

On each rank, a field takes its bytes per site times $`{V}`$, the number of sites of the rank. For the whole
lattice, in double precision:

| Field | Per site | $`{24^3 \times 48}`$ lattice | $`{64^3 \times 192}`$ lattice |
| --- | --- | --- | --- |
| one `ColorVector` (one LapH eigenvector, all time slices) | 48 bytes | 30.4 MiB | 2.25 GiB |
| one `ColorSpinVector` | 192 bytes | 121.5 MiB | 9 GiB |
| a gauge field (four `ColorMatrix`) | 576 bytes | 364.5 MiB | 27 GiB |

Divide by the number of ranks for the memory of each rank, and by two in single precision. The LapH eigenvectors
kept on the host take $`{N_{\mathrm{ev}}}`$ times the first row.

## Classes and functions

`LattField`, the enum `FieldSiteType` and the constants are in the namespace `LaphEnv`.

### Creating and resizing

| Member | What it does |
| --- | --- |
| `LattField(FieldSiteType sitetype=Unknown)` | A field of the given type, sized for the sites of this rank in the global precision, with all bytes zero. The constructor is not `explicit`, so a site type converts to a field: `std::vector<LattField> v(n, FieldSiteType::ColorVector)` makes `n` fields. |
| `LattField(const LattField&)`, `operator=` | Copy the whole data. |
| `LattField& reset(FieldSiteType sitetype)` | Changes the site type and resizes the data. The bytes that remain keep their old values, and new ones are zero: the content is to be overwritten. |
| `LattField& clear()` | Makes the field `Unknown`, without data. |

### Reading the field

| Member | Returns |
| --- | --- |
| `FieldSiteType getFieldSiteType()` | the site type |
| `size_t elemsPerSite()`, `size_t bytesPerSite()` | the complex numbers and the bytes of one site |
| `static size_t bytesPerWord()`, `static int get_cpu_prec_bytes()` | the bytes of one complex number in the global precision (16 or 8) |
| `char* getDataPtr()`, `const char* getDataConstPtr()` | a pointer to the data |
| `std::vector<char>& getDataRef()`, `const std::vector<char>& getDataConstRef()` | the vector of the data |

### One site at a time

| Member | What it does |
| --- | --- |
| `std::vector<char> getSiteData(const std::vector<int>& latt_coords) const` | Returns the bytes of the site of global coordinates `latt_coords` on every rank: the rank that holds the site copies them, then broadcasts them. **Collective**: every rank must call it, with the same coordinates. |
| `void putSiteData(const std::vector<int>& latt_coords, const std::vector<char>& siteData)` | The rank that holds the site writes `siteData` there; the other ranks do nothing. Throws `std::runtime_error` if `siteData` does not have `bytesPerSite()` bytes. Not collective. |

Both find the site with
[`LayoutInfo::getCommInfoFromLatticeCoords`](https://github.com/Tag-E/quda_laph/wiki/layout_info#sites-and-ranks).
They are slow and meant for checks.

### For the readers and QUDA

These members are private, for the friend classes `IOFMHandler`, `GaugeCERNConfigReader`, `GaugeSCIDACConfigReader`,
`QudaInfo`, `GaugeConfigurationHandler` and `GluonSmearingHandler` (which removes the fermion sign from the smeared
temporal links: [gluon_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/gluon_smearing_handler#computing-the-smeared-field)). Compiled with the macro `TESTING`, which the build never defines, they
become public, for tests.

| Member | What it does |
| --- | --- |
| `static int cpu_prec_bytes` | The global precision, in bytes per complex number; set by `QudaInfo::init`. |
| `LattField& reset_by_precision(FieldSiteType sitetype, char prec)` | Like `reset`, in single (`'S'`) or double (`'D'`) precision whatever the global one; another letter throws `std::invalid_argument`. |
| `LattField& reset_by_bytes_per_site(int bytes_per_site)` | Sets the site type and the precision from the bytes per site of a file: 8 or 16 for `Complex`, 24 or 48 for `ColorVector`, 72 or 144 for `ColorMatrix`, 96 or 192 for `ColorSpinVector`. Any other number calls `errorLaph`. |
| `LattField& to_quda_precision()` | Converts the data from double to single or from single to double, to the global precision (the second prints `WARNING: converting lattice field from single to double precision`). Does nothing if the precision is already right. |
| `void applyFermionTemporalAntiPeriodic()` | Negates every value of the field on the last time slice of the lattice, $`{t = L_t - 1}`$. Only the ranks of the last time slab change their data. |

## Usage

The fields that live between tasks are vectors of `LattField` in
[host_global](https://github.com/Tag-E/quda_laph/wiki/host_global). The LapH eigenvectors are made, in
[`source/tier5_handlers/quark_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.cc),
as

```cpp
laphEigvecs.resize(nEigvecs,FieldSiteType::ColorVector);
```

The reader of CERN gauge configurations,
[`source/tier5_handlers/read_gauge_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/read_gauge_field.cc),
reads the links in double precision and lexicographic order, then reorders them and converts them to the global
precision:

```cpp
LattField temp;
temp.reset_by_precision(FieldSiteType::ColorMatrix,'D');
LayoutInfo::lexico_to_evenodd((char*)(temp.getDataPtr()),links,su3bytes);
u[dir].getDataRef()=std::move(temp.getDataRef());
u[dir].to_quda_precision();
```

[`source/tier5_handlers/gauge_configuration_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gauge_configuration_handler.cc)
gives the quarks antiperiodic boundary conditions in time by negating the temporal links $`{U_t(x, L_t-1)}`$: the
hopping term of the Dirac operator that crosses the boundary changes sign.

```cpp
    // if the fermion field is antiperiodic in time, then multiply the temporal
    // links on the last time slice by -1.  This does not change the plaquette
    // nor any spatial smearing or hadron operators defined on single time slices.
if (m_gauge_info->isFermionTimeBCAntiPeriodic()){
   applyFermionTemporalAntiPeriodic();}
...
the_config[Tdir].applyFermionTemporalAntiPeriodic();
```

The change of spin basis of [field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops), `convertSpinBasis`,
goes through every site of the lattice with `getSiteData` and `putSiteData`.

## Notes

- **Create fields after `LayoutInfo::init`.** The size of a field is taken from
  [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info) when it is created or reset; a field created
  before `LayoutInfo::init` has no data, and stays so.
- **The precision is global.** `bytesPerWord()` and `get_cpu_prec_bytes()` are static: they give the global
  precision, not that of a given field. Code that reads the data as `double` or `float` according to
  `bytesPerWord()`, such as `applyFermionTemporalAntiPeriodic` and many functions of field_ops, assumes that the
  field is in the global precision, which holds outside the readers. For the same reason, the check of
  `doColorContract` in field_ops that its two fields have the same precision compares a number with itself.
- **Copies are deep, and moves are copies.** Since the class declares its copy constructor and assignment, the
  compiler gives it no move constructor: `std::move` of a field copies it, and a `std::vector<LattField>` that grows
  beyond its capacity copies all its fields. Size such vectors once, as the code does.
- **Site access is slow.** `getSiteData` makes one broadcast per site, so going through the lattice site by site,
  as `convertSpinBasis` does, is only for checks. It and `putSiteData` store the byte offset of the site in an `int`,
  which cannot hold offsets beyond 2 GiB of data on one rank.
- **`#if ARCH_PARALLEL`.** `getSiteData` tests the macro with `#if`, where the rest of the code uses `#ifdef`; it
  works because CMake defines the macro with the value 1.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his (November 2024 to June 2025), and so is the boxed banner of the header.
- **Ported from upstream.** In `to_single_precision`, `to_double_precision` and `applyFermionTemporalAntiPeriodic`, the
  counts of reals and the site offsets are `size_t` instead of `int`, as in commit
  [4d28eab](https://github.com/cosmon-collaboration/quda_laph/commit/4d28eab) of upstream's `sparse_grid` branch (John
  Bulava, November 2026). With `int` they overflow when a rank holds more than about
  $`{2^{31}/18 \approx 1.2 \cdot 10^8}`$ sites of a color-matrix field, e.g. a $`{96^3 \times 192}`$ lattice on one rank
  (upstream changed them together with the overflows of the gauge reader, which happen already on 4 ranks). The declaration `friend class GluonSmearingHandler` comes from commit
  [44aa7be](https://github.com/cosmon-collaboration/quda_laph/commit/44aa7be) of the same branch.
- **Changes in this fork: comments.** The fork added the Doxygen docstrings and one-line comments, in commit
  [561fa7b](https://github.com/Tag-E/quda_laph/commit/561fa7b), and corrected some of them later; the move of the
  sources into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the
  `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based, apart from
  the lines ported from 4d28eab, which are those of that commit:
  [`latt_field.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/latt_field.h),
  [`latt_field.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/latt_field.cc). The
  sizes, the conversions of precision, the site access (also with simulated MPI ranks), the antiperiodic sign and
  the copies were checked with a test program built on these files.
