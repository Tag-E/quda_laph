**[Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)** · files: [`source/tier5_handlers/gauge_configuration_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gauge_configuration_handler.h), [`source/tier5_handlers/gauge_configuration_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gauge_configuration_handler.cc)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software. This fork has only
> added comments to it ([details](#origin)).

The class `GaugeConfigurationHandler` brings the gauge configuration described by a
[GaugeConfigurationInfo](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info) into host memory and onto
the GPU. On the host it keeps the field in [HostGlobal](https://github.com/Tag-E/quda_laph/wiki/host_global), so that
it is read from its file once per run; on the GPU it loads it into QUDA, which needs it for the smearing, the
eigensolver and the Dirac operator.

## Overview

### The gauge field on the host

`setData()` takes the field from HostGlobal if its
[key](https://github.com/Tag-E/quda_laph/wiki/host_global#what-is-stored) matches; otherwise it reads the file with
[read_gauge_field](https://github.com/Tag-E/quda_laph/wiki/read_gauge_field) into HostGlobal (which clears the data
of another configuration first). After reading, if `<FermionTimeBC>` is `antiperiodic` (the default), it multiplies
the time links $`{U_t(\vec x, L_t - 1)}`$ of the last time slice by $`{-1}`$: the antiperiodic boundary condition of
the quarks is carried by the links, on the host and then on the GPU. QUDA is told the same through `t_boundary` of
its gauge parameters ([gauge_configuration_info](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info#from-xml-to-quda)),
which is how QUDA's own test programs pass such a field.

The field stays in HostGlobal after the handler is destroyed, until another configuration is set or the program
ends.

### The gauge field on the GPU

`copyDataToDevice()` loads the four link fields into QUDA (`loadGaugeQuda`, with the parameters of
`GaugeConfigurationInfo::setQudaGaugeParam`, the host fields in QDP order), sets the flag
`QudaInfo::gauge_config_on_device`, and prints the plaquette that QUDA measures on it:

```text
Gauge configuration copied to the device
 Computed mean plaquette =  0.xxxxxxxxxxxx
  spatial mean plaquette =  ...
 temporal mean plaquette =  ...
```

If the flag is already set, it returns at once: it does not load, and does not print the plaquette
([Notes](#notes)). The field leaves the GPU when the eigensolver of the LapH eigenvectors ends
([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigensolve)), when the
program ends or stops (`QudaInfo::clearDevice`), or through `eraseDataOnDevice()`, which no code calls.

## Classes and functions

`GaugeConfigurationHandler` is in the namespace `LaphEnv`. It cannot be copied (the copy constructor and assignment
are private and not defined).

| Member | What it does |
| --- | --- |
| `GaugeConfigurationHandler()`, `GaugeConfigurationHandler(const GaugeConfigurationInfo&)`, `setInfo(...)` | Empty, or with the configuration to handle. |
| `void setData()` | Brings the field into HostGlobal ([above](#the-gauge-field-on-the-host)). |
| `const std::vector<LattField>& getData()` | The four link fields, after `setData()` if needed. |
| `void copyDataToDevice(bool removeFromHost=false)` | Loads the field into QUDA, unless a field is already there (then it does nothing); with `true`, also removes it from HostGlobal. |
| `void eraseDataOnDevice()`, `bool isDataOnDevice()` | Frees QUDA's gauge field (`freeGaugeQuda`) and clears the flag; the flag. |
| `void eraseDataOnHost()` | Removes the field and its key from HostGlobal. |
| `void applyFermionTemporalAntiPeriodic()` | Multiplies the time links of the last time slice by $`{-1}`$ (on the ranks that hold it). |
| `getGaugeConfigurationInfo()`, `getXMLInfo(xml)`, `isInfoSet()`, `isDataSet()`, `clear()` | The Info, its XML, the state; `clear()` forgets the Info and leaves the data in HostGlobal. |

## Usage

Every task that needs the configuration builds a handler on the fly. The stout smearing, in
[`source/tier5_handlers/gluon_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gluon_smearing_handler.cc):

```cpp
 GaugeConfigurationHandler GH(*uPtr);
 GH.setData();
 ...
 GH.copyDataToDevice();
```

The perambulator handlers keep one in a static pointer and call the same three functions at the start of their
computations ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler)); the LapH
eigensolver loads the field when it is not in HostGlobal, because QUDA's eigensolver requires a gauge field on the
GPU ([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigensolve)).

## Notes

- **The device field can belong to another configuration.** The flag of
  [quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info#notes) says that a gauge field is on the GPU, not
  which one, and `copyDataToDevice()` returns when it is set. The smearing and the perambulator tasks leave the field
  on the GPU, and nothing frees it when a task moves to another configuration. In a run whose tasks cover two
  configurations (for example `SMEAR_GAUGE_FIELD` of A, then of B), the later task computes with A's field, while
  the host, the files and their headers say B. A test program with QUDA replaced by stand-ins showed exactly this
  sequence (one load, the smeared field of B made from A's links). One configuration per run, as the inputs of
  distillation_workspace have, is safe. A run on the cluster would confirm it: without the bug, the plaquette lines
  above appear for each configuration.
- **The antiperiodic sign is applied when the file is read**, and only then: the field taken from HostGlobal keeps
  its sign. `applyFermionTemporalAntiPeriodic()` is public and flips the sign each time it is called.
- **`eraseDataOnHost()` leaves the handler pointing to the emptied store**: `isDataSet()` stays true and `getData()`
  returns an empty vector. No code calls it (`copyDataToDevice(true)` would).
- **Upstream comments.** An example in the banner uses a type of QDP++, `multi1d<LatticeColorMatrix>`, left from
  the earlier software; `getData()` returns a `std::vector<LattField>`.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph), with upstream commits from July
  2024 to April 2025.
- **Earlier code.** The module is in the first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), in `testing/`, and comes from the
  author's earlier LapH software built on Chroma and QDP++ (its banner still shows a QDP++ type); the QUDA part was
  written for quda_laph. No code of other projects was found in the module.
- **Changes in this fork: comments only.** The fork added Doxygen docstrings and one-line comments, in commit
  [921a2e2](https://github.com/Tag-E/quda_laph/commit/921a2e2), corrected later; the move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed and the include paths written the same way, both files are
  identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b). A test program built on the sources
  of tiers 1 to 5 in a serial build, with QUDA's functions replaced by stand-ins that record their calls, read a
  CERN file through the handler and checked the antiperiodic sign, the load and the plaquette print, and the early
  return with a second configuration. What QUDA does with the field was read in QUDA's source (`develop` branch).
