**[Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)** · files: [`source/tier5_handlers/read_gauge_field.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/read_gauge_field.h), [`source/tier5_handlers/read_gauge_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/read_gauge_field.cc)

> **Origin:** upstream code by Colin Morningstar; the CERN format is the export format of openQCD, the SciDAC format
> that of the USQCD software (QIO, Chroma). This fork has ported upstream's fix of integer overflows in the CERN
> reader, and added comments ([details](#origin)).

The readers of the gauge configurations. They read a file in one of two formats and return the four link fields
$`{U_x, U_y, U_z, U_t}`$ of the rank, ready for [HostGlobal](https://github.com/Tag-E/quda_laph/wiki/host_global) and
QUDA. The format is chosen by `<FileFormat>` of
[`<GaugeConfigurationInfo>`](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info#input):

| `<FileFormat>` | Reader | Files |
| --- | --- | --- |
| `CERN`, `CLS` | `GaugeCERNConfigReader` | the export format of openQCD, used by CLS and OpenLat ensembles |
| `SCIDAC`, `SZINQIO`, `USQCD` | `GaugeSCIDACConfigReader` | ILDG-style files in LIME records, as written by QIO (Chroma, ...) |

Only [gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler) calls them,
when a task needs a configuration that is not yet in memory.

## Overview

### The result

`u` has four color-matrix [lattice fields](https://github.com/Tag-E/quda_laph/wiki/latt_field): `u[0]` to `u[3]` are
the links in the directions $`{x, y, z, t}`$, $`{U_\mu(x)}`$ stored at the site $`{x}`$, each a $`{3 \times 3}`$ complex
matrix row by row. The sites are those of the rank, in the even-odd order of
[layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info), and the numbers are in the host precision of the
run. The readers do not apply the antiperiodic sign of the fermions; the handler does
([gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler#the-gauge-field-on-the-host)).
All the extents of the lattice must be even.

### The CERN format

Little-endian, 4-byte integers and 8-byte doubles, no checksum:

| Bytes | Content |
| --- | --- |
| 0–15 | four int32: $`{N_0, N_1, N_2, N_3}`$ = $`{L_t, L_x, L_y, L_z}`$; must equal the extents of the run |
| 16–23 | a double, the average plaquette: printed, divided by 3, as `readCERN: plaq read: ...`; not checked |
| 24– | for each **odd** site in the order $`{ix = x_3 + N_3\,(x_2 + N_2\,(x_1 + N_1 x_0))}`$, that is $`{z}`$ fastest, then $`{y, x, t}`$: eight matrices, 18 doubles each, row by row with real and imaginary parts |

Directions are numbered 0 = $`{t}`$, 1 = $`{x}`$, 2 = $`{y}`$, 3 = $`{z}`$. The eight matrices of an odd site $`{x}`$
are, in this order, $`{U_0(x), U_0(x-\hat 0), U_1(x), U_1(x-\hat 1), U_2(x), U_2(x-\hat 2), U_3(x), U_3(x-\hat 3)}`$:
the forward link from $`{x}`$ and the forward link that ends at $`{x}`$ ("no Hermitian conjugate is implied", as
the comment says). Each link joins an odd and an even site, so every link of the lattice is stored once. The reader
puts the links $`{U_\mu(x - \hat\mu)}`$ at the even neighbour, with periodic wrapping.

### The SciDAC format

A sequence of seven LIME records. Each record starts with a header of 144 bytes, big-endian:

| Bytes | Content |
| --- | --- |
| 0–3 | the magic number (not checked) |
| 4–5 | the LIME version |
| 6–7 | flags (skipped) |
| 8–15 | the length of the data, uint64 |
| 16–143 | the type of the record, a string ended by a zero byte |

The data follow, padded with zeros to a multiple of 8 bytes. The reader expects seven records, as QIO writes them:
`scidac-private-file-xml`, `scidac-file-xml`, `scidac-private-record-xml`, `scidac-record-xml`, `ildg-format`,
`ildg-binary-data`, `scidac-checksum`. Only two types are checked: an `ildg-format` record must be among the first five, and the sixth must be
`ildg-binary-data`. The other records are read as XML, which must contain a zero byte within the padded record; the
reader blanks the attributes of the tags and renames tags beginning with "xml" so that its
[XML parser](https://github.com/Tag-E/quda_laph/wiki/xml_handler) accepts them. Among the first five, the
`ildg-format` record must give `<field>su3gauge</field>`, the four extents of the run (`<lx>`, `<ly>`, `<lz>`,
`<lt>`) and `<precision>` 32 or 64. The sixth record must be `ildg-binary-data`, of exactly
$`{V \cdot 4 \cdot 18}`$ reals of that precision, big-endian: the sites in lexicographic order ($`{x}`$ fastest, then
$`{y, z, t}`$), and at each site the four links $`{U_x, U_y, U_z, U_t}`$, 18 reals each. The checksum record is read
and parsed, but the checksums are not compared.

### Serial and parallel reading

In a serial build each reader opens the file with `std::ifstream` and reads it whole. In a parallel build all ranks
open it with MPI-IO and each reads only its own part, collectively (`MPI_File_read_all`):

- **CERN.** Each rank reads its odd sites, through a file view of one block per row of the sublattice. The links of
  its odd sites that point backwards across a face of the sublattice belong to the neighbouring rank, which receives
  them with `MPI_Sendrecv`, one exchange per partitioned direction.
- **SciDAC.** Each rank parses the XML records itself, then reads its sublattice through a file view made by
  `MPI_Type_create_subarray`; no exchange is needed, since every site holds its four forward links.

The header of a CERN file is read by every rank.

## Classes and functions

The classes are in the namespace `LaphEnv`; they cannot be copied.

| Member | What it does |
| --- | --- |
| `GaugeConfigReader::read(u, xmlinfo, G)` | Reads the file `<FileName>` of `G` with the reader of its `<FileFormat>`, and sets `xmlinfo` to the XML of `G` (not to the metadata of the file). Returns true. |
| `GaugeCERNConfigReader::read(u, file)` | Reads a CERN file ([above](#the-cern-format)). |
| `GaugeSCIDACConfigReader::read(u, file)` | Reads a SciDAC file ([above](#the-scidac-format)). |

Errors stop the run with `errorLaph`: an empty file name, a file that cannot be opened
(`Error open CERN gauge configuration file ...`), an odd extent, other extents in the file
(`readCERN: Lattice size mismatch`, `Metadata checks did NOT pass in SCIDAC gauge configuration read`), a sixth record
of another type or size, and failures of MPI-IO.

## Usage

In [`source/tier5_handlers/gauge_configuration_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gauge_configuration_handler.cc),
when the configuration is not in memory:

```cpp
    std::vector<LattField>& the_config(GB::setGaugeConfig(*m_gauge_info));
    GaugeConfigReader GR;
    XMLHandler gauge_xmlinfo;
    GR.read(the_config,gauge_xmlinfo,*m_gauge_info);
```

## Notes

- **`lime_version` is swapped as 4 bytes.** `get_lime_record_header` reverses the bytes of the 2-byte LIME version
  with a size of 4 (`sizeof(uint32_t)`), so on a little-endian machine it writes 2 bytes past the variable, for every
  record of every SciDAC file. A test program built with AddressSanitizer stops there with a stack-buffer-overflow;
  without it, the reads gave the right links (the version is not used). The fix is `sizeof(uint16_t)`.
- **Single-precision SciDAC files take twice the memory.** `lexico_to_evenodd` builds its temporary field in double
  precision, and the data of a 32-bit file keep that buffer: each link field holds twice the bytes of its data
  (checked: 288 bytes per site instead of 144 in a run with double host precision). The values are right.
- **What is not checked.** The plaquette of a CERN file (it is printed; quda_laph prints the plaquette that QUDA computes on the
  loaded field, `Computed mean plaquette = ...`, which can be compared by hand), the SciDAC checksums, the LIME magic number, the unitarity of the links, and,
  in a serial build, whether the reads succeeded (a short file leaves zeros).
- **The SciDAC record order is fixed.** The binary data must be the sixth record, after five XML records that include
  `ildg-format`; plain ILDG files, with fewer records before the data, are not read.
- **The order of the numbers of a SciDAC link.** The banner says that the data are ordered
  "(color_row, color_col, dir, x, y, z, t) leftmost indices varying most rapidly", which would put the row index
  fastest; the code copies the 18 reals unchanged into a row-major matrix, column index fastest, as for CERN files.
  The tests here used files written in the code's order. If a file had the other order, every link would be
  transposed, and the plaquette that quda_laph prints after loading would differ from the one in the file's metadata.
- **Messages.** Several MPI error messages of the readers say `Bad read of lattice size` for other reads, and one
  of the SciDAC reader says `CERN`; the message for an empty file name of the SciDAC reader names
  `GaugeSZINConfigReader`, a class name that does not exist in quda_laph.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). The CERN reader is in the first
  commit, [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c) (July 2024, in `testing/`,
  with a test program); the SciDAC reader came in
  [8db57e4](https://github.com/cosmon-collaboration/quda_laph/commit/8db57e4) (June 2025, "Support for reading SCIDAC
  configs added"), followed by a clean-up.
- **Formats of other projects.** No code of other projects was found in the module. The CERN format and the comment
  that describes it follow the description of the export format of openQCD, the program of M. Lüscher and collaborators
  (the site index $`{ix}`$, the eight links of each odd point, "no Hermitian conjugate"). The SciDAC format is that
  of the USQCD libraries QIO and LIME, used by [Chroma](https://github.com/JeffersonLab/chroma); `SZINQIO` is Chroma's
  name for it. LIME records are parsed by hand; no LIME library is used.
- **Ported from upstream.** In the CERN reader, the site and link offsets are `std::ptrdiff_t` and the buffer sizes
  `size_t` instead of `int`, as in commit [4d28eab](https://github.com/cosmon-collaboration/quda_laph/commit/4d28eab) of
  upstream's `sparse_grid` branch (John Bulava, November 2026): with `int` they overflowed when the
  $`{96^3 \times 192}`$ configuration of the CLS ensemble E250 was read on 4 ranks.
- **Changes in this fork: comments.** The fork added Doxygen docstrings and one-line comments, in commit
  [6ad8813](https://github.com/Tag-E/quda_laph/commit/6ad8813), corrected later; the move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed and the include paths written the same way, both files are
  identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), apart from the lines ported from
  4d28eab, which are those of that commit. A test program built on the sources
  of tiers 1 to 5 in a serial build wrote small files by hand (a $`{4^4}`$ lattice, CERN; SciDAC with 64-bit and
  32-bit reals) from a known field and checked that every link of the result is at its place, the backward links of
  the CERN format included, the size of the buffers, the errors for a missing file and for other extents, and the
  stack overflow above with AddressSanitizer. The MPI-IO readers were read, not run.
