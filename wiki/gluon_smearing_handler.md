**[Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)** · files: [`source/tier5_handlers/gluon_smearing_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gluon_smearing_handler.h), [`source/tier5_handlers/gluon_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gluon_smearing_handler.cc)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software. This fork has ported
> upstream fixes of the smearing, writes the smeared field to an HDF5 file, and added comments ([details](#origin)).

The class `GluonSmearingHandler` computes the stout-smeared gauge field with QUDA (task `SMEAR_GAUGE_FIELD`), keeps
it in [HostGlobal](https://github.com/Tag-E/quda_laph/wiki/host_global), optionally writes it to a file, and gives it
to the LapH eigensolver, from memory or from that file. The smeared field defines the gauge-covariant Laplacian whose
eigenvectors are the LapH eigenvectors
([Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH#laph-smearing)).

## Overview

A handler is made for one smearing, [GluonSmearingInfo](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info),
of one configuration, [GaugeConfigurationInfo](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info), with
a file name that may be empty, in **write mode** (to compute) or **read mode** (to get the field).

### Computing the smeared field

`computeSmearedGaugeField()`, in write mode:

1. returns at once if HostGlobal already holds the smeared field of this smearing and configuration;
2. returns at once if a file name is given and the file exists (`file ... already exists`,
   `will not overwrite; no output written`): nothing is computed, and nothing is loaded;
3. brings the gauge field into HostGlobal and onto the GPU
   ([gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler));
4. calls QUDA's `performGaugeSmearQuda` with the parameters of `GluonSmearingInfo::setQudaGaugeSmearParam`: stout
   smearing, `<LinkIterations>` steps of weight `<LinkStapleWeight>`
   ([field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info#the-stout-smearing)). The
   direction to leave out keeps QUDA's default, which for stout smearing means "time": **only the spatial links are
   smeared**, the time links are copied unchanged. QUDA does not project the links onto SU(3) (`su_project` is off:
   the time links of the last time slice carry the antiperiodic sign of the quarks, determinant $`{-1}`$, which
   QUDA's projection would turn into a random $`{Z(3)}`$ multiple of the link; stout smearing keeps the links in
   SU(3) anyway). QUDA measures the plaquette before and after, and logs it;
   quda_laph does not read it back. The topological charge is not measured: QUDA would build the field-strength
   tensor, six color-matrix fields, on the GPU for it, which does not fit next to the gauge fields on large lattices;
5. frees the unsmeared links on the GPU (`freeUniqueGaugeQuda(QUDA_WILSON_LINKS)`: QUDA's precise, sloppy and
   extended copies; the smeared links stay), copies the smeared field from the GPU into HostGlobal (`saveGaugeQuda`,
   in the host precision), and loads the unsmeared links again from HostGlobal. `saveGaugeQuda` needs room for a copy
   of the smeared field and a reordering buffer, which on large lattices does not fit next to the unsmeared links;
   they are loaded again because later tasks need them, also those that work with the smeared links (QUDA's
   `eigensolveQuda` checks that the gauge field is loaded). With `remove_unsmeared` (the task's
   `<RemoveUnsmearedGaugeField/>`) they are not loaded again, and their data is removed from HostGlobal too; their
   `GaugeConfigurationInfo` stays there, since it also identifies the smeared field and the eigenvectors, and a later
   `GaugeConfigurationHandler::setData` reads the configuration again from its file;
6. removes the antiperiodic sign of the quarks from the smeared time links of the last time slice, if the
   configuration has antiperiodic boundary conditions in time
   ([gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler) puts it on the
   unsmeared links, and the smearing copies the time links unchanged): the smeared field holds pure gauge links,
   whatever the boundary condition, as chroma_laph's does. Only its spatial links enter the LapH Laplacian, so the
   eigenvectors do not depend on this, but the file of the smeared field does;
7. writes it to the file, if a name is given (`writeSmearedGaugeFile`): an HDF5 file, the name with `.h5` appended if
   missing, with the dataset `gauge` $`{(4, L_t, L_z, L_y, L_x, 3, 3)}`$, the four directions one after the other
   ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#smeared-gauge-field)). The primary rank creates
   it under a temporary name, every rank writes its sublattice of each direction, all at once through MPI-IO
   ([hdf5_handler](https://github.com/Tag-E/quda_laph/wiki/hdf5_handler#lattice-fields)), and the complete file is
   renamed;
8. frees the smeared field on the GPU (`QudaInfo::clearDeviceSmearedGaugeConfiguration`). The thin gauge field stays
   on the GPU, unless `remove_unsmeared`.

### Getting the smeared field

In read mode, `querySmearedGaugeField()` and `getSmearedGaugeField()` take the field from HostGlobal or, if it is not
there, read the file: every rank its sublattice of the four directions, collectively, in the precision of the file
(converted to that of the run if they differ). The header of the file (its attribute `header_xml`) must hold the same
smearing and configuration, and its dataset `gauge` the four directions; otherwise the field is not read
(`the header of the smeared gauge field file ... does not match`), `querySmearedGaugeField()` returns false, and the
caller stops the run (`Unable to get the smeared gauge field: cannot continue` in `SMEAR_QUARK_FIELD`). In write mode the file is never
read. `copyDataToDevice()` loads the field into QUDA as its "smeared" gauge field (`loadGaugeQuda` with
`QUDA_SMEARED_LINKS`), where QUDA's Laplace operator takes it, and sets `QudaInfo::smeared_gauge_on_device`; if that
flag is set, it returns at once.

## Classes and functions

`GluonSmearingHandler` is in the namespace `LaphEnv`; it cannot be copied.

| Member | What it does |
| --- | --- |
| `GluonSmearingHandler(const GluonSmearingInfo&, const GaugeConfigurationInfo&, const std::string& file, bool readmode=true)`, `setInfo(...)` | A handler for one smearing; a file name beginning with `NOM_` counts as empty ([utils](https://github.com/Tag-E/quda_laph/wiki/utils)). |
| `void computeSmearedGaugeField(bool remove_unsmeared=false)` | Computes the field ([above](#computing-the-smeared-field)); with `true`, the unsmeared gauge field is removed from the GPU and HostGlobal afterwards; in read mode it throws `std::runtime_error`. |
| `bool querySmearedGaugeField()` | True if the field is in HostGlobal or could be read from the file (read mode). |
| `const std::vector<LattField>& getSmearedGaugeField()` | The four smeared link fields; stops the run if they cannot be found (`Was unable to get the smeared gauge field`). |
| `void copyDataToDevice()`, `void eraseDataOnDevice()` | Loads the field into QUDA, frees it there. |
| `void clearData()` | Removes the smeared field from HostGlobal (its key stays). |
| private: `writeSmearedGaugeFile`, `loadSmearedGaugeField`, `writeHeader`, `checkHeader` | The HDF5 file: its writing and reading, its header (`<SmearedGaugeField>`, the attribute `header_xml`) and the check of a header read back. |
| `getGluonSmearingInfo()`, `getGaugeConfigurationInfo()`, `getFileName()`, `isInfoSet()`, `clear()` | Getters, state. |

## Usage

The task `SMEAR_GAUGE_FIELD`, in
[`source/tier6_tasks/task_smear_gauge_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_smear_gauge_field.cc),
computes it in write mode, with the file of the optional tag `<SmearedGaugeFileName>`:

```cpp
 GluonSmearingHandler G(smear,gaugeinfo,smeared_filename,false);
 ...
 G.computeSmearedGaugeField();
```

[quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigensolve) uses it in read
mode before the eigensolve (`querySmearedGaugeField`, `copyDataToDevice`), and frees it afterwards (`clearData`,
`eraseDataOnDevice`).

## Notes

- **Both early returns skip the work**, the first silently, the second with only the `already exists` notice. With
  the field already in HostGlobal, no file is written, even if a
  file name is given and the file does not exist. With an existing output file, the field is neither computed nor
  loaded, and the file's header is not compared with the input: a later `SMEAR_QUARK_FIELD` reads the file and checks
  it then. Both were seen with a test program.
- **The smeared field leaves memory after the eigensolve.** `SMEAR_QUARK_FIELD` removes it from HostGlobal and from
  the GPU; a later `SMEAR_QUARK_FIELD` in the same run must read it from `<SmearedGaugeFileName>`, or have a
  `SMEAR_GAUGE_FIELD` compute it again before, or it stops (`Unable to get the smeared gauge field`). The task's comments say that the smeared field remains on the GPU and in
  HostGlobal; after the task it is in HostGlobal only (unless the file existed), and the thin field is on the GPU.
- **Anisotropic configurations.** For links other than `QUDA_WILSON_LINKS`, QUDA's `develop` branch stops with
  `Anisotropy only supported for Wilson links` when `<GluonAnisotropy>` is not 1; the smeared field is loaded and
  saved as `QUDA_SMEARED_LINKS`, so the smearing would stop there.
- **Time links and the boundary condition.** Since the time links are not smeared, the smeared field keeps the
  thin time links, with the antiperiodic sign of the last time slice. The LapH Laplacian uses only the spatial links.
- The smeared-gauge file is written in the host precision of the run and read in either precision.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph), with upstream commits from July
  2024 to April 2025.
- **Earlier code.** The module is in the first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), in `testing/`, and comes from the
  author's earlier LapH software built on Chroma and QDP++; the QUDA calls were written for quda_laph. No code of
  other projects was found in the module.
- **Ported from upstream.** The topological charge is no longer measured, and the unsmeared links are freed on the
  GPU while the smeared field is copied back, as in commit
  [4d28eab](https://github.com/cosmon-collaboration/quda_laph/commit/4d28eab) of upstream's `sparse_grid` branch
  (John Bulava, November 2026), where the smearing of the $`{96^3 \times 192}`$ E250 configuration ran out of GPU
  memory; they are loaded again afterwards, as in the follow-up commit
  [53c9845](https://github.com/cosmon-collaboration/quda_laph/commit/53c9845) (without it, `SMEAR_QUARK_FIELD` after
  `SMEAR_GAUGE_FIELD` fails in QUDA's eigensolver). The two were ported together, so that no commit of this fork
  has the failure. The argument `remove_unsmeared` comes from commit
  [cd1b5e7](https://github.com/cosmon-collaboration/quda_laph/commit/cd1b5e7); the projection switched off and the
  sign removed from the smeared time links come from
  [44aa7be](https://github.com/cosmon-collaboration/quda_laph/commit/44aa7be). Before it, the smeared time links of
  the last time slice were wrong (a $`{Z(3)}`$ multiple, with the quark sign) in the field and in its file; upstream
  checked the result against chroma_laph (all links agree to $`{7 \cdot 10^{-15}}`$).
- **Changes in this fork: the HDF5 file** (December 2026). The smeared field is written to and read from an HDF5 file
  (`writeSmearedGaugeFile`, `loadSmearedGaugeField`) instead of a binary file of ID `Laph--SmearedGaugeField4D`, with
  the same order of the numbers; the dummy record key and the `friend` declarations of the binary data handlers were
  removed. A header that does not match now makes the read return false (the caller stops the run) instead of
  stopping the run inside the data handler. Checked on the host: the file of a whole run holds exactly the field of the
  binary file of the earlier code (apart from the sign of the time links of the last time slice, see above), and the
  test program of tier 5 read it back.
- **Changes in this fork: comments.** The fork added Doxygen docstrings and one-line comments, in commit
  [9eda312](https://github.com/Tag-E/quda_laph/commit/9eda312), corrected later; the move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed and the include paths written the same way, both files are
  identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), apart from the ported lines and those
  of the HDF5 file. A test program built on the sources of tiers 1 to 5 in a serial build, with QUDA's functions replaced by stand-ins that record their calls and keep a
  copy of the fields "on the GPU", checked the compute path, the file, the two early returns, read mode from the
  file, a header of another smearing (the run stops) and that write mode never reads. The ported changes were run
  the same way: the order of the calls on the GPU (smear, free the unsmeared links, copy back, load them again),
  `<RemoveUnsmearedGaugeField/>` (the configuration is read again by `SMEAR_QUARK_FIELD`; eigenvectors and
  perambulators identical to a run without the flag), and the smeared field, identical for periodic and antiperiodic
  boundary conditions, differing from the earlier one only by the sign of the time links of the last time slice. What QUDA does (3-D stout
  smearing by default, the anisotropy check) was read in QUDA's source (`develop` branch); the cluster runs a QUDA
  fork.
