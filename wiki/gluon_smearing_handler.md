**[Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)** · files: [`source/tier5_handlers/gluon_smearing_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gluon_smearing_handler.h), [`source/tier5_handlers/gluon_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gluon_smearing_handler.cc)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software. This fork has only
> added comments to it ([details](#origin)).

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
   smeared**, the time links are copied unchanged. QUDA measures the plaquette and the topological charge before and
   after, and logs them; quda_laph does not read them back;
5. copies the smeared field from the GPU into HostGlobal (`saveGaugeQuda`, in the host precision);
6. writes it to the file, if a name is given (file ID `Laph--SmearedGaugeField4D`, one record with the four fields:
   [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#the-files));
7. frees the smeared field on the GPU (`QudaInfo::clearDeviceSmearedGaugeConfiguration`). The thin gauge field stays
   on the GPU.

### Getting the smeared field

In read mode, `querySmearedGaugeField()` and `getSmearedGaugeField()` take the field from HostGlobal or, if it is not
there, read the file. The header of the file must hold the same smearing and configuration
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#headers)); otherwise the data handler of
[tier 3](https://github.com/Tag-E/quda_laph/wiki/data_io_handler) stops the run. In write mode the file is never
read. `copyDataToDevice()` loads the field into QUDA as its "smeared" gauge field (`loadGaugeQuda` with
`QUDA_SMEARED_LINKS`), where QUDA's Laplace operator takes it, and sets `QudaInfo::smeared_gauge_on_device`; if that
flag is set, it returns at once.

## Classes and functions

`GluonSmearingHandler` is in the namespace `LaphEnv`; it cannot be copied.

| Member | What it does |
| --- | --- |
| `GluonSmearingHandler(const GluonSmearingInfo&, const GaugeConfigurationInfo&, const std::string& file, bool readmode=true)`, `setInfo(...)` | A handler for one smearing; a file name beginning with `NOM_` counts as empty ([utils](https://github.com/Tag-E/quda_laph/wiki/utils)). |
| `void computeSmearedGaugeField()` | Computes the field ([above](#computing-the-smeared-field)); in read mode it throws `std::runtime_error`. |
| `bool querySmearedGaugeField()` | True if the field is in HostGlobal or could be read from the file (read mode). |
| `const std::vector<LattField>& getSmearedGaugeField()` | The four smeared link fields; stops the run if they cannot be found (`Was unable to get the smeared gauge field`). |
| `void copyDataToDevice()`, `void eraseDataOnDevice()` | Loads the field into QUDA, frees it there. |
| `void clearData()` | Removes the smeared field from HostGlobal (its key stays). |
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
- **Changes in this fork: comments only.** The fork added Doxygen docstrings and one-line comments, in commit
  [9eda312](https://github.com/Tag-E/quda_laph/commit/9eda312), corrected later; the move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed and the include paths written the same way, both files are
  identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b). A test program built on the sources
  of tiers 1 to 5 in a serial build, with QUDA's functions replaced by stand-ins that record their calls and keep a
  copy of the fields "on the GPU", checked the compute path, the file, the two early returns, read mode from the
  file, a header of another smearing (the run stops) and that write mode never reads. What QUDA does (3-D stout
  smearing by default, the anisotropy check) was read in QUDA's source (`develop` branch); the cluster runs a QUDA
  fork.
