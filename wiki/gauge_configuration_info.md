**[Tier 4: Physics metadata](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata)** · files: [`source/tier4_info/gauge_configuration_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/gauge_configuration_info.h), [`source/tier4_info/gauge_configuration_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/gauge_configuration_info.cc)

> **Origin:** upstream code by Colin Morningstar. This fork has switched off one check, the comparison of the file
> name of CLS configurations with their numbers, and added comments ([details](#origin)).

The class `GaugeConfigurationInfo` says which gauge configuration a task works on: the ensemble, the numbers of the
configuration, its file and the format of that file, the gauge anisotropy and the temporal boundary condition of the
quarks. Every task reads it from the tag `<GaugeConfigurationInfo>`, it is written into the header of every output
file, and it fills the parameters with which QUDA receives the gauge field.

## Overview

### Input

```xml
<GaugeConfigurationInfo>
   <EnsembleName>CLS_E250</EnsembleName>
   <FileFormat>CERN</FileFormat>
   <ConfigType>WilsonImproved</ConfigType>
   <FileName>/path/to/E250r001n244</FileName>
   <ConfigNumber>244</ConfigNumber>
   <MarkovChainNumber>1</MarkovChainNumber>
   <GluonAnisotropy>1.0</GluonAnisotropy>
   <FermionTimeBC>antiperiodic</FermionTimeBC>
</GaugeConfigurationInfo>
```

| Tag | Meaning | If absent | Accepted values |
| --- | --- | --- | --- |
| `<EnsembleName>` | a name for the ensemble; a label | an error | any text |
| `<FileFormat>` | the format of the file, which selects the reader ([below](#file-formats)) | an error | `CERN`, `CLS`, `SCIDAC`, `SZINQIO`, `USQCD` |
| `<ConfigType>` | the gauge action of the ensemble; a label | `WilsonImproved` | `Wilson`, `WilsonImproved` |
| `<FileName>` | the file of the configuration | an error | any text; the file is opened only when the field is read |
| `<ConfigNumber>` | the number of the configuration in its Markov chain; a label | an error | an integer |
| `<MarkovChainNumber>` | the number of the Markov chain (the replica); a label | 0 | an integer |
| `<GluonAnisotropy>` | $`{\xi = a_s/a_t}`$, passed to QUDA | 1 | a real number |
| `<FermionTimeBC>` | the temporal boundary condition of the quark fields | `antiperiodic` | `antiperiodic`, `periodic` |

- The values are case-sensitive and must be written exactly as in the table. A value outside the list stops the
  task with `Invalid <FileFormat> SZIN_SP in GaugeConfigurationInfo` (or `<ConfigType>`, `<FermionTimeBC>`).
- A required tag that is missing, or given twice, gives `seek unique of tag EnsembleName failed: none or plural`; an
  optional tag given twice is ignored and keeps its default. An empty tag gives the message `err`
  ([xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler#reading-values)).
- **Where it must be.** `<GaugeConfigurationInfo>` must be a direct child of the element given to the constructor:
  of `<Task>` in the two smearing tasks, of `<QuarkPerambulatorInfo>` in the perambulator tasks. A deeper one is not
  found (`Bad XML input: Expected one <GaugeConfigurationInfo> tag`).
- These errors are exceptions, which the main program reports as `Error on Task N: ...`.

The four labels (`EnsembleName`, `ConfigType`, `ConfigNumber`, `MarkovChainNumber`) are not used in any
computation. They identify the configuration: they are written into the headers of the output files and compared
when a file is opened again, and the field held in memory is reused by a later task only if they agree
([Notes](#notes)).

### File formats

[read_gauge_field](https://github.com/Tag-E/quda_laph/wiki/read_gauge_field) chooses the reader from the format:

| `<FileFormat>` | Reader |
| --- | --- |
| `CERN`, `CLS` | `GaugeCERNConfigReader`: the format of openQCD, used by CLS |
| `SCIDAC`, `SZINQIO`, `USQCD` | `GaugeSCIDACConfigReader`: SciDAC files in the LIME format |

The two names of each group are synonyms. They are written into the headers, but the comparison of two
`GaugeConfigurationInfo` ignores the format, as it ignores the file name.

### Boundary condition in time

With `antiperiodic` (the default), the handler of the configuration multiplies the temporal links of the last time
slice by $`{-1}`$ on the host, after reading the file
([gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler)), and QUDA is told
`QUDA_ANTI_PERIODIC_T`. The sign changes neither the plaquette nor the spatial smearing nor the LapH eigenvectors,
which use spatial links only. The tasks that compute perambulators (`LAPH_QUARK_PERAMBULATORS`,
`LAPH_GENER_PERAMBULATORS`) require the same condition in the quark action, `<TimeBC>` of
[quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#input), and stop otherwise
(`Inconsistent fermion time boundary conditions in QuarkActionInfo and GaugeConfigurationInfo`).

### From XML to QUDA

`setQudaGaugeParam(QudaGaugeParam&)` fills the fields of QUDA's `QudaGaugeParam` that depend on the configuration;
the handlers call it before they load a gauge field onto the GPU or read it back:

| Field of `QudaGaugeParam` | Value |
| --- | --- |
| `type` | `QUDA_WILSON_LINKS` (the smearing handler changes it to `QUDA_SMEARED_LINKS` for the smeared field) |
| `X[0..3]` | the extents of the sublattice of the rank ([layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info)) |
| `cpu_prec`, `cuda_prec` | the precisions of [quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info) |
| `cuda_prec_sloppy`, `_precondition`, `_eigensolver`, `_refinement_sloppy` | the sloppy precision of quda_info |
| `reconstruct` and the four sloppy variants | `QUDA_RECONSTRUCT_NO`: all 18 real numbers of each link are kept |
| `anisotropy` | `<GluonAnisotropy>` |
| `tadpole_coeff` | 1 (QUDA uses it only for staggered quarks) |
| `gauge_fix` | `QUDA_GAUGE_FIXED_NO` |
| `gauge_order` | `QUDA_QDP_GAUGE_ORDER`: one array per direction, as quda_laph stores the links on the host |
| `t_boundary` | `QUDA_ANTI_PERIODIC_T` or `QUDA_PERIODIC_T`, from `<FermionTimeBC>` |
| `ga_pad` | 0 in a serial build; in a parallel build, half the number of sites of the largest face of the sublattice |
| `struct_size` | the size of the structure, which QUDA checks |

## Classes and functions

`GaugeConfigurationInfo` is in the namespace `LaphEnv`.

| Member | What it does |
| --- | --- |
| `GaugeConfigurationInfo(const XMLHandler& xml)` | Reads `<GaugeConfigurationInfo>` from `xml`: the element itself or one of its children ([Input](#input)). |
| copy constructor, `operator=` | Copy all the values. |
| `getEnsembleName()`, `getConfigType()`, `getFileName()`, `getConfigNumber()`, `getMarkovChainNumber()` | The values of the tags. |
| `isFermionTimeBCAntiPeriodic()` | True for `antiperiodic`. |
| `getTimeExtent()` | The temporal extent of the whole lattice, from [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info): it is not stored in the class. |
| `bool operator==(rhs)` | Compares the ensemble name, the configuration type and numbers, the anisotropy (equal if they differ by less than $`{10^{-12}}`$) and the boundary condition; **ignores the file name and the file format**. |
| `checkEqual(rhs)` | If `operator==` is false, prints `GaugeConfigurationInfo checkEqual failed` and the two XML texts with `printLaph` (on the primary rank), then throws `std::invalid_argument("GaugeConfigurationInfo checkEqual failed")`. |
| `output(int indent=0)`, `output(XMLHandler&)` | The XML of the input, with every tag written, defaults included: the form stored in the file headers. Numbers are written with 12 significant digits. |
| `setQudaGaugeParam(QudaGaugeParam&)` | Fills the QUDA parameters ([above](#from-xml-to-quda)). |
| `check_CLS()` (private) | Compares the file name with the two numbers; no longer called ([Notes](#notes)). |

The reader of the configurations, `GaugeConfigReader`, is a friend of the class and reads the format directly.

## Usage

Every task reads the block from its own XML, here the smearing of the gauge field in
[`source/tier6_tasks/task_smear_gauge_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_smear_gauge_field.cc):

```cpp
 GaugeConfigurationInfo gaugeinfo(xmltask);
 GluonSmearingInfo smear(xmltask);
```

The reader picks the format, in
[`source/tier5_handlers/read_gauge_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/read_gauge_field.cc):

```cpp
 if ((ginfo.file_format=="CERN")||(ginfo.file_format=="CLS")){
    GaugeCERNConfigReader GCCR;
    GCCR.read(U,ginfo.getFileName());
    ginfo.output(gauge_xmlinfo);}
 else if ((ginfo.file_format=="SCIDAC")||(ginfo.file_format=="SZINQIO")
        ||(ginfo.file_format=="USQCD")){
```

and the handler of the configuration loads it onto the GPU, in
[`source/tier5_handlers/gauge_configuration_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gauge_configuration_handler.cc):

```cpp
 QudaGaugeParam gauge_param = newQudaGaugeParam();
 m_gauge_info->setQudaGaugeParam(gauge_param);
 gauge_param.location = QUDA_CPU_FIELD_LOCATION;

      // load onto gpu device (stored in gaugePrecise pointer)
 loadGaugeQuda((void *)gauge_ptrs.data(), &gauge_param); 
```

When a file of the smeared gauge field is opened again, the handler rebuilds the class from the header and compares,
in
[`source/tier5_handlers/gluon_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gluon_smearing_handler.cc):

```cpp
 GaugeConfigurationInfo gauge_check(xmlr);
 GluonSmearingInfo gsmear_check(xmlr);
 try { uPtr->checkEqual(gauge_check); 
       smearPtr->checkEqual(gsmear_check);}
 catch(const std::exception& xp){ 
    return false;}
```

If the header does not match, the data handler of tier 3 stops the run with
`... does not match info in current Handler ... execution aborted ...`
([data_io_handler](https://github.com/Tag-E/quda_laph/wiki/data_io_handler)). The headers
of the perambulators and of the generalized perambulators are compared in the same way
([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler)), and that of the LapH
eigenvalues with `operator==`. The class is also the key under which
[host_global](https://github.com/Tag-E/quda_laph/wiki/host_global) keeps the gauge field, the smeared field and the
LapH eigenvectors in memory between tasks.

## Notes

- **The file is not part of the identity.** `operator==` ignores the file name and the format, so that a file written
  on one machine is recognized on another. The other side: two configurations with the same four labels are the same
  configuration for quda_laph: within one run, a later task that names another file with the same labels can reuse
  the field already in memory instead of reading its file. Give each configuration its own numbers.
- **Nothing checks the numbers against the file any more.** Upstream calls `check_CLS()` for the formats `CERN` and
  `CLS`; this fork has switched the call off ([Origin](#origin)). `check_CLS()` removes the directories from the file
  name, looks for the first `r` and the first `n` of the rest (the `n` must come after the `r`), reads the numbers
  that follow them with `std::stoi`, and requires them to be `<MarkovChainNumber>` and `<ConfigNumber>`:
  `E250r001n244` matches chain 1, configuration 244, the openQCD convention `<run name>n<configuration>`. Any `r` or
  `n` earlier in the name breaks it: an `n` gives `Bad CLS configuration file name` (`conf_E250r001n244`), an `r`
  usually makes `std::stoi` fail with the bare message `stoi` (`rqcd021r000n1`). Without the check, a wrong
  `<ConfigNumber>` goes unnoticed, and it labels every output file. A check that searches the last `r…n…` group of the
  name, or prints a warning instead of stopping, would avoid both problems; it would be a change of the code, with a
  test on the cluster.
- **The LapH eigenvector files are not checked against the configuration.** Their handler compares only the smearing
  parameters; the comparison of `GaugeConfigurationInfo` is commented out there, with the upstream remark
  `TO MATCH USQCD CHANGE LATER!!`
  ([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler)). The other files are
  checked.
- **Twelve digits.** A header stores `<GluonAnisotropy>` with 12 significant digits and the comparison allows
  $`{10^{-12}}`$. An anisotropy of the order of a few, given with more digits than that, can differ after the round
  trip by more than $`{10^{-12}}`$: then a run that opens these files again stops, since their header no longer
  matches. Give at most 12 significant digits. (Checked with a test program: `3.45678901234567` is written
  `3.45678901235`, and the two no longer compare equal.)
- **An anisotropy other than 1 probably stops the smearing.** QUDA accepts an anisotropy only for a gauge field of
  type `QUDA_WILSON_LINKS` (`Anisotropy only supported for Wilson links`, in QUDA's `lib/gauge_field.cpp`), and the
  smeared field is passed to QUDA as `QUDA_SMEARED_LINKS` with the parameters of `setQudaGaugeParam`, anisotropy
  included. With a `<GluonAnisotropy>` other than 1, the task `SMEAR_GAUGE_FIELD` is therefore expected to stop in
  QUDA. This was read in the code of QUDA's `develop` branch, not run.
- **Messages on different ranks.** `checkEqual` of this class prints with `printLaph`, on the primary rank only,
  while those of the smearing classes print on `std::cerr` of every rank
  ([field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info#notes)).
- **Upstream comments.** The banner of the header lists the formats `CERN or CLS` and
  `SZIN_SP or USQCD_SP (DP for double precision)`; the code accepts `CERN`, `CLS`, `SCIDAC`, `SZINQIO` and `USQCD`. In
  `setQudaGaugeParam` the four sloppy `reconstruct` fields are assigned twice, with the same value
  (`QUDA_RECONSTRUCT_NO`). The comment above `check_CLS` calls the second number a trajectory number; in openQCD it
  counts the saved configurations.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his, from July 2024 to June 2025 (the SciDAC formats were added in June 2025), and so is the boxed banner of the
  header.
- **Earlier code.** The module is already in the first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), in `testing/`. Like the rest of the
  tier it comes from the author's earlier LapH software built on Chroma and QDP++
  ([Tier 4](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata#origin)); the format names `SZINQIO` and
  `SCIDAC` are those of Chroma's configuration readers. No code of other projects was found in the module.
- **Changes in this fork.**
  - *The call of `check_CLS()` is commented out* (commit [af6e1c0](https://github.com/Tag-E/quda_laph/commit/af6e1c0),
    August 2026). Why: the file names of the configurations used by the maintainer do not fit the pattern that
    `check_CLS()` parses, so the check stopped every run. The function itself is unchanged, and the check may be
    switched on again, or rewritten ([Notes](#notes)). What it means: `<ConfigNumber>` and `<MarkovChainNumber>`
    are no longer compared with the file name.
  - *Comments*: Doxygen docstrings and one-line comments, in commit
    [c332d09](https://github.com/Tag-E/quda_laph/commit/c332d09), corrected later (what `operator==` ignores,
    `<ConfigType>` as a label); the move of the sources into tier folders,
    [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the same
  way, the header is identical to that of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based, and the
  `.cc` file differs only by the commented-out call:
  [`gauge_configuration_info.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/gauge_configuration_info.h),
  [`gauge_configuration_info.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/gauge_configuration_info.cc).
  A test program built on these files in a serial build, with a copy of QUDA's `quda.h`, checked the tags, defaults,
  errors and their messages, where the block may be, the output, the comparisons, `check_CLS()` on the names quoted
  above, and every field set by `setQudaGaugeParam`. The parallel value of `ga_pad` was only read. The switched-off
  check needs no test on the cluster: no code runs in its place.
