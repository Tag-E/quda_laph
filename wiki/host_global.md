**[Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)** · file: [`source/tier5_handlers/host_global.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/host_global.h)

> **Origin:** upstream code by Colin Morningstar. This fork has added comments to it and fixed one condition
> ([details](#origin)).

`HostGlobal` (also called `GB`) keeps in host memory the three large data sets that several tasks of one run share:
the gauge configuration, the smeared gauge configuration and the LapH eigenvectors. Each is stored with the Info
object that describes it, and a handler gets it only if its own Info objects match. A run that smears the gauge field,
computes the eigenvectors and then the perambulators therefore reads the configuration once and passes the
eigenvectors from one task to the next in memory, without files. The class has only static members: there is one
store per program, which lives until the program ends.

## Overview

### What is stored

| Data | Type | Key |
| --- | --- | --- |
| the gauge configuration | `std::vector<LattField>`, 4 color-matrix fields (directions $`{x, y, z, t}`$) | `GaugeConfigurationInfo` |
| the smeared gauge configuration | 4 color-matrix fields | `GluonSmearingInfo`, and the gauge configuration |
| the LapH eigenvectors | $`{N_{\mathrm{ev}}}`$ color-vector fields, field $`{k}`$ holding eigenvector $`{k}`$ of every time slice | `QuarkSmearingInfo`, and the two above |

The fields are those of this rank, in the site order and the precision of
[latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field). The keys are compared with the `operator==` of the
Info classes ([Tier 4](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata#comparisons)): the gauge
configuration by ensemble, configuration type and number, Markov chain, anisotropy and fermion boundary condition,
**not** by file name and format; the smearings by their parameters, the reals within $`{10^{-12}}`$.

### The rules

The data form a chain: the smeared field depends on the configuration, the eigenvectors on both.

- **set** returns a reference to the stored vector, for the caller to fill. If the key matches the stored one,
  nothing is changed; otherwise the stored data are cleared first:
  - `setGaugeConfig(g)` with another configuration clears **everything** (gauge field, smeared field, eigenvectors);
  - `setSmearedGaugeConfig(gs, g)` stores `g` if no configuration is set, throws `std::invalid_argument` if another
    one is, and with another smearing clears the smeared field and the eigenvectors;
  - `setLaphEigvecs(qs, gs, g)` does the same for the two upstream keys, and with another quark smearing clears the
    eigenvectors.
- **get** returns a constant reference, and throws `std::invalid_argument` if any key differs or is not stored
  (`Incorrect GaugeConfigurationInfo in getGaugeConfig from HostGlobal`, ...).
- **is set** is true if the keys match and the data are not empty.
- **clear** removes data and keys; **clear data** removes the data and keeps the keys.

Clearing a vector frees the memory of its fields. Nothing here touches the GPU: the device copies are managed by the
handlers and the flags of [quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info).

## Classes and functions

`HostGlobal` is in the namespace `LaphEnv`; `GB` is a `typedef` for it. All members are static; the class cannot be
built or copied. The static data members are defined in `source/tier6_tasks/quda_laph.cc`.

| Member | What it does |
| --- | --- |
| `setGaugeConfig(g)`, `setSmearedGaugeConfig(gs, g)`, `setLaphEigvecs(qs, gs, g)` | Reference to the data, cleared first if the key differs ([above](#the-rules)). |
| `getGaugeConfig(g)`, `getSmearedGaugeConfig(gs, g)`, `getLaphEigvecs(qs, gs, g)` | Constant reference; throws if a key differs. |
| `theGaugeConfigIsSet(g)`, `theSmearedGaugeConfigIsSet(gs, g)`, `theLaphEigvecsAreSet(qs, gs, g)` | True if the keys match and the data are there. |
| `clear()`, `clearGaugeConfig()`, `clearSmearedGaugeConfig()`, `clearLaphEigvecs()` | Remove data and key (`clearGaugeConfig` only the gauge field). |
| `clearData()`, `clearGaugeConfigData()`, `clearSmearedGaugeConfigData()`, `clearLaphEigvecsData()` | Remove the data, keep the keys. |

## Usage

Three handlers use it, each for one data set:

| Handler | Calls |
| --- | --- |
| [gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler) | `theGaugeConfigIsSet`, `getGaugeConfig`, `setGaugeConfig` (before reading the file, and to apply the antiperiodic sign), `clearGaugeConfig` |
| [gluon_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/gluon_smearing_handler) | `theSmearedGaugeConfigIsSet`, `setSmearedGaugeConfig` (after the smearing, or before reading the file), `getSmearedGaugeConfig`, `clearSmearedGaugeConfigData` |
| [quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler) | `setLaphEigvecs` (QUDA's eigensolver writes directly into the fields), `getLaphEigvecs`, `theLaphEigvecsAreSet`, and `theGaugeConfigIsSet` before the eigensolve |

For example, in [`source/tier5_handlers/gauge_configuration_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gauge_configuration_handler.cc):

```cpp
 if (GB::theGaugeConfigIsSet(*m_gauge_info)){
    m_cfg = &GB::getGaugeConfig(*m_gauge_info); }
 else{
    initialize_config();}
```

The data stay in memory until a task works on another configuration or the program ends; nothing clears them
between tasks.

## Notes

- **The file name is not part of the key.** Two inputs that differ only in `<FileName>` or `<FileFormat>` describe the
  same configuration for the store: a later task gets the field read by the first.
- **Host memory.** The gauge field stays in memory for the rest of the run, and the smeared field until the LapH
  eigenvectors have been computed ([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#notes)).
- **Upstream comments.** The banner shows `getSmearedGaugeConfig(gluonsmearinfo)` and
  `getLaphEigvecs(quarksmearinfo)` with one argument; they take two and three. It says that the static members are
  "declared" in `quda_laph.cc`; they are defined there.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph): it replaced the earlier
  `named_obj_map.h` in commit [01534f9](https://github.com/cosmon-collaboration/quda_laph/commit/01534f9) (January
  2025, "Major update: NamedObjMap->HostGlobal"), and was revised in
  [2379c2c](https://github.com/cosmon-collaboration/quda_laph/commit/2379c2c) (April 2025, "global host fixes"). Its
  predecessor, `testing/named_obj_map.h`, is in the first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c). No code of other projects was found
  in the module.
- **Fixed in this fork.** `theLaphEigvecsAreSet` compared the gauge configuration twice
  (`gauge_config_info_matches(gaugeinfo) && gauge_config_info_matches(gaugeinfo)`, upstream since
  [2379c2c](https://github.com/cosmon-collaboration/quda_laph/commit/2379c2c)) and never the gluon smearing; it now
  compares the gluon smearing in its place, as `theSmearedGaugeConfigIsSet` does (December 2026). With eigenvectors
  of another gluon smearing in memory, it answered true, and the following `getLaphEigvecs` stopped the run
  (`Error on Task N: Incorrect GluonSmearingInfo in getLaphEigvecs from HostGlobal`). It now answers false, the
  eigenvector handler tries to read the eigenvectors from their file, and `setLaphEigvecs` stops the run in the same
  way (`... in setLaphEigvecs from HostGlobal`): eigenvectors of another smearing were never used, before or after.
- **Changes in this fork: comments.** The fork added Doxygen docstrings and one-line comments, in commits
  [7521d48](https://github.com/Tag-E/quda_laph/commit/7521d48) and [ffd858a](https://github.com/Tag-E/quda_laph/commit/ffd858a),
  corrected later;
  the move of the sources into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed
  the paths of the `#include` lines.
- **How this was checked.** With the comments removed and the include paths written the same way, the file is
  identical to that of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), apart from the fixed condition. A
  test program built on the sources of tiers 1 to 5 in a serial build checked the keys (the file name not compared,
  the boundary condition compared), the clearing rules, the exceptions and the effect of the upstream condition. The
  C++ unit test [`tests/test_source_cpp/tier5_handlers/test_host_global.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/tests/test_source_cpp/tier5_handlers/test_host_global.cc)
  ([Development](https://github.com/Tag-E/quda_laph/wiki/Development#the-c-unit-tests)) checks that
  `theLaphEigvecsAreSet` compares each of the three keys and needs the data, and that the store refuses the
  eigenvectors of another gluon smearing; the test of the gluon smearing fails with upstream's condition.
