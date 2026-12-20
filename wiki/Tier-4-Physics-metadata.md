**Tier 4 of 6**, in the folder [`source/tier4_info/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier4_info): the Info classes: each holds the parameters of one ingredient of the computation (gauge configuration, smearing, eigenvectors, noise, quark action, dilution, inverter, QUDA settings), read from the input XML.

A file of this tier may include headers of this tier and of tiers 1 to 3, never of a higher tier. The rule and the
other tiers are described on the [Home page](https://github.com/Tag-E/quda_laph/wiki#source-layout).

> **Origin:** upstream code by Colin Morningstar, with the charm quark of the quark action added by John Bulava;
> most of it carried over from his earlier LapH software built on Chroma and QDP++. Unlike the lower tiers, this fork
> has changed code here: an option for the exponentiated clover term, a check switched off, and two declarations
> of access for the generalized perambulators ([Changes in this fork](#changes-in-this-fork)). Each page says what,
> why and how it was checked.

## Files

Each module (a header and its implementation, if it has one) has a page of its own.

| Page | Files | In one line |
| --- | --- | --- |
| [gauge_configuration_info](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info) | [`gauge_configuration_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/gauge_configuration_info.h), [`gauge_configuration_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/gauge_configuration_info.cc) | which gauge configuration: labels, file, format, anisotropy, boundary condition |
| [field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info) | [`field_smearing_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/field_smearing_info.h), [`field_smearing_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/field_smearing_info.cc) | the stout smearing of the links and the LapH smearing of the quarks |
| [laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info) | [`laph_eigen_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/laph_eigen_info.h), [`laph_eigen_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/laph_eigen_info.cc) | the eigensolver of the LapH eigenvectors |
| [laph_noise_info](https://github.com/Tag-E/quda_laph/wiki/laph_noise_info) | [`laph_noise_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/laph_noise_info.h), [`laph_noise_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/laph_noise_info.cc) | a $`{Z_N}`$ noise of stochastic LapH and its seed (not used) |
| [quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info) | [`quark_action_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/quark_action_info.h), [`quark_action_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/quark_action_info.cc) | the Wilson-clover action of the quarks, with the exponentiated clover term of this fork |
| [dilution_scheme_info](https://github.com/Tag-E/quda_laph/wiki/dilution_scheme_info) | [`dilution_scheme_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/dilution_scheme_info.h), [`dilution_scheme_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/dilution_scheme_info.cc) | a dilution scheme of stochastic LapH (not used by any task) |
| [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info) | [`inverter_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/inverter_info.h), [`inverter_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/inverter_info.cc) | the solver of the Dirac equation, multigrid included |
| [quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info) | [`quda_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/quda_info.h), [`quda_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/quda_info.cc) | the precisions for QUDA and the fields on the GPU |

## Overview

An Info class turns one block of the input file into checked values, and then serves them in three ways:

```text
input XML      <GaugeConfigurationInfo>  <GluonStoutSmearingInfo>  <QuarkActionInfo>  <InverterInfo> ...
                    |  constructor: reads the tags, applies the defaults, checks the values
Info objects   GaugeConfigurationInfo, GluonSmearingInfo, QuarkSmearingInfo, LaphEigenSolverInfo,
               QuarkActionInfo, InverterInfo; QudaInfo for the whole run
                    |                          |                              |
               output(): the log and      checkEqual, ==: a file          setQuda...(): QUDA's parameter
               the headers of the files   opened again, memory reused     structures, before each QUDA call
```

- **Output.** `output()` writes the block back as XML, with the defaults written out (an absent `<ExponentialClover>`
  and the Chebyshev tags of an eigensolver without acceleration are left out). The handlers of tier 5 put it into the
  header of each file they write ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#headers)), and
  the tasks print it in the log.
- **Comparison.** When a handler opens an existing file, it builds the Info objects again from the header and compares
  them with its own (from the attribute `header_xml`); if they do not match, the handler refuses the file
  ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#headers)). The eigenvalue file of this fork is
  checked with `operator==`. [host_global](https://github.com/Tag-E/quda_laph/wiki/host_global) keeps the
  gauge field, the smeared field and the LapH eigenvectors in memory under their Info objects, and gives them to a
  later task whose objects compare equal.
- **QUDA.** The `setQuda...` members fill the fields of QUDA's parameter structures that depend on the input; the
  handlers fill the rest (locations, pointers) and call QUDA.

### The blocks and the tasks

| Block | Read by | Where it must be | Page |
| --- | --- | --- | --- |
| `<QudaInfo>` | the main program | a child of the root `<QudaLaph>`; optional | [quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info#input) |
| `<GaugeConfigurationInfo>`, `<GluonStoutSmearingInfo>` | every task | a direct child of `<Task>` in `SMEAR_GAUGE_FIELD` and `SMEAR_QUARK_FIELD`, of `<QuarkPerambulatorInfo>` in the perambulator tasks | [gauge_configuration_info](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info#input), [field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info#input) |
| `<QuarkLaphSmearingInfo>` | `SMEAR_QUARK_FIELD` and the perambulator tasks | the same | [field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info#input) |
| `<LaphEigenSolverInfo>` | `SMEAR_QUARK_FIELD` | a direct child of `<Task>` | [laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info#input) |
| `<QuarkActionInfo>` | the perambulator tasks | anywhere inside `<QuarkPerambulatorInfo>`, once | [quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#input) |
| `<InverterInfo>` | `LAPH_QUARK_PERAMBULATORS`, `LAPH_GENER_PERAMBULATORS` | anywhere inside `<QuarkPerambulatorInfo>`, once | [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info#input) |
| `<LaphNoiseInfo>`, `<LaphDilutionScheme>` | no task | | [laph_noise_info](https://github.com/Tag-E/quda_laph/wiki/laph_noise_info), [dilution_scheme_info](https://github.com/Tag-E/quda_laph/wiki/dilution_scheme_info) |

The perambulator tasks are `LAPH_QUARK_PERAMBULATORS` and `LAPH_GENER_PERAMBULATORS`. The difference between "a direct child" and "anywhere" comes from the two ways of
searching of [xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler#the-two-subtree-constructors): most
classes call `xml_tag_assert`, which looks at the element given and its children, while `QuarkActionInfo`,
`InverterInfo` and `QudaInfo` build a handler from a string literal, which searches the whole tree.

### Conventions

| Topic | Convention |
| --- | --- |
| required tags | read with `xmlread`: missing or given twice is an error, `seek unique of tag X failed: none or plural`; an empty one gives `err` |
| optional tags | read only if given once; given twice, most keep their default without a message (the exceptions, such as `<ExponentialClover>` and `<CheckSolution/>`, are on their pages). The optional tags of `InverterInfo` also fall back to their default when their value cannot be read, except the choices `<NullSpaceDim>` and `<Verbosity>`, which are errors ([utils](https://github.com/Tag-E/quda_laph/wiki/utils#ql-parameter-vectors)) |
| values | case-sensitive (`double`, not `Double`); blanks at both ends removed |
| errors | exceptions, mostly `std::invalid_argument` with a message followed by the XML of the block; the main program prints `Error on Task N: ...` and stops ([Errors](#errors)) |
| reals in headers | written with 12 significant digits; compared within $`{10^{-12}}`$, so give at most 12 significant digits |
| copies | every class can be copied and assigned, except `QudaInfo`, which has no objects |

### Comparisons

| Class | `operator==` compares | `checkEqual` prints |
| --- | --- | --- |
| `GaugeConfigurationInfo` | ensemble name, configuration type and numbers, anisotropy, boundary condition; **not** the file name and format | on the primary rank (`printLaph`) |
| `GluonSmearingInfo`, `QuarkSmearingInfo` | both values | on `std::cerr` of every rank |
| `QuarkActionInfo` | every stored value, the exponentiated clover term included | nothing |
| `LaphNoiseInfo` | $`{N}`$ and the seed | nothing |
| `DilutionSchemeInfo` | the three kinds | on `std::cerr` of every rank |
| `InverterInfo` | every value (not used: the solver is not recorded in the files) | nothing |

Reals are equal if they differ by less than $`{10^{-12}}`$. `LaphEigenSolverInfo` and `QudaInfo` have no
comparison: their values are not stored in the files. One check does not use `GaugeConfigurationInfo::operator==`: that
of the LapH eigenvector file compares only the ensemble name, the configuration number and the Markov chain number,
since the eigenvectors do not depend on the other fields
([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#notes)).

### QUDA's parameters

| Member | Fills | Used before |
| --- | --- | --- |
| `GaugeConfigurationInfo::setQudaGaugeParam` | `QudaGaugeParam` | loading or saving a gauge field, plain or smeared |
| `GluonSmearingInfo::setQudaGaugeSmearParam` | `QudaGaugeSmearParam` | the stout smearing (`performGaugeSmearQuda`) |
| `LaphEigenSolverInfo::setQudaParam` | `QudaInvertParam`, `QudaEigParam` | the LapH eigensolver (`eigensolveQuda`) |
| `QuarkActionInfo::setQudaInvertParam` | the operator part of `QudaInvertParam` | (called by `InverterInfo`) |
| `InverterInfo::setQudaInvertParam` | `QudaInvertParam`; for the multigrid also `QudaMultigridParam` and `QudaEigParam` | the clover term, the multigrid set-up and the solves of the perambulators |

The precisions in all of them come from `QudaInfo`, except the half precision that the multigrid fixes for itself.

### Dependencies

| Module | Uses, in tiers 1 to 4 | Needs from outside |
| --- | --- | --- |
| gauge_configuration_info | xml_handler, laph_stdio, layout_info, quda_info | QUDA's `quda.h` |
| field_smearing_info | xml_handler | QUDA's `quda.h` |
| laph_eigen_info | xml_handler, verbosity_info, layout_info, field_smearing_info, quda_info | QUDA's `quda.h` and `getVerbosity` |
| laph_noise_info | xml_handler, laph_stdio, gauge_configuration_info | QUDA's `quda.h`, through `gauge_configuration_info.h` |
| quark_action_info | xml_handler, quda_info | QUDA's `quda.h`; `clover_exponential` from a QUDA fork ([below](#changes-in-this-fork)) |
| dilution_scheme_info | xml_handler, laph_stdio, multi_compare | the standard library |
| inverter_info | xml_handler, utils, verbosity_info, layout_info, quark_action_info, quda_info | QUDA's `quda.h` and `util_quda.h` |
| quda_info | xml_handler, laph_stdio, latt_field | QUDA's `quda.h` and its free functions |

Tier 1 has one known upward dependency on this tier: `utils.cc` includes `quda_info.h`, so that `laph_abort` can
free the GPU before it stops the program ([utils](https://github.com/Tag-E/quda_laph/wiki/utils)).

### Collective calls

No function of this tier communicates through MPI. Every rank reads the same input and builds the same Info objects;
`checkEqual` and the output functions are local. `QudaInfo::clearDevice` frees fields through QUDA, and the main
program calls it on every rank at the same point, at the end of the run.

### Serial and parallel builds

The tier is the same in both builds, except for two values: the padding `ga_pad` of
[`setQudaGaugeParam`](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info#from-xml-to-quda), 0 in a
serial build and half the largest face of the sublattice in a parallel one, and the device ordinal of
[quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info#settings-that-are-not-inputs). The test programs of
these pages ran in a serial build.

### Errors

| Problem | Result |
| --- | --- |
| a required tag missing, or given twice | `seek unique of tag X failed: none or plural`, a `std::invalid_argument`; `Error on Task N: ...` |
| a value out of range or not in the list | the message of the class (often followed by `*****ERROR**** ... constructor failed on XML content:` and the XML), a `std::invalid_argument`; `Error on Task N: ...` |
| an empty tag read as a value | `err` |
| a block missing or in the wrong place | `Bad XML input ... Expected one <Tag> tag`, or `seek unique of tag ... failed` |
| an invalid spin dilution | messages on `std::cerr`, then `errorLaph`: the program stops ([dilution_scheme_info](https://github.com/Tag-E/quda_laph/wiki/dilution_scheme_info#input)) |
| an invalid precision in `<QudaInfo>` | an exception that nothing catches: `std::terminate` ([quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info#notes)) |
| a multigrid with a sloppy precision other than single | `Multigrid preconditioner only supports sloppy single precision`, when the solver is set up |
| an unreadable optional value of `InverterInfo` (not a choice) | the default, without a message ([inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info#input)) |

### Limits

| What | Limit | Page |
| --- | --- | --- |
| significant digits of a real in a file header | 12 | [Conventions](#conventions) |
| `<MaxEigenvalue>`, `<CutoffEigenvalue>` | at least 12; from 0.03 to the maximum minus 0.9 | [laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info#input) |
| `<MaxIterations>`, `<KrylovDimension>` of the eigensolver | at least 4 and 6 (QUDA: at least $`{N_v + 6}`$) | [laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info#input) |
| multigrid levels | 2 to 4 | [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info#the-multigrid-solver) |
| multigrid block volume | 4 to 1024 (the proposed blocks: at most 864, and 8 per direction) | [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info#the-blocks) |
| precisions | `single` or `double` | [quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info#input) |
| $`{Z_N}`$, seed, configuration number of a noise | $`{N}`$ = 1, 4, 8, 32; 0 to 65535; 0 to 65535 | [laph_noise_info](https://github.com/Tag-E/quda_laph/wiki/laph_noise_info#input) |
| spin dilution | none, full, or 2 projectors | [dilution_scheme_info](https://github.com/Tag-E/quda_laph/wiki/dilution_scheme_info#input) |

## Changes in this fork

| Change | Files, commits | Why | How it was tested |
| --- | --- | --- | --- |
| the optional tag `<ExponentialClover>`, which sets `QudaInvertParam::clover_exponential` | `quark_action_info.h`, `.cc`; [e97e4e8](https://github.com/Tag-E/quda_laph/commit/e97e4e8), revised in [49dae75](https://github.com/Tag-E/quda_laph/commit/49dae75) | to compute perambulators on ensembles generated with the exponentiated clover term | on the cluster, with the QUDA fork: runs, solves converge below $`{10^{-11}}`$; no physics check yet. Locally: a test program of the input, headers and QUDA fields ([quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#the-exponentiated-clover-term)) |
| `clover_exponential` set only in a build against a QUDA that has it (`HAVE_CLOVER_EXPONENTIAL`, defined by CMake); otherwise an action with `<ExponentialClover>` stops the run at the set-up of the solver | `quark_action_info.h`, `.cc`, `source/CMakeLists.txt`; December 2026 | so that quda_laph can be built against a public QUDA | locally: CMake's test against QUDA's `quda.h` with and without the field; the real main program with a stand-in QUDA, built with and without the macro ([quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#origin)) |
| the call of `check_CLS()` commented out | `gauge_configuration_info.cc`; [af6e1c0](https://github.com/Tag-E/quda_laph/commit/af6e1c0) | the names of the configuration files in use do not fit its pattern | nothing runs in its place; `check_CLS()` itself was tested locally ([gauge_configuration_info](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info#notes)) |
| `friend class GenPerambulatorHandler;` | `inverter_info.h`, `quda_info.h`; [49eb768](https://github.com/Tag-E/quda_laph/commit/49eb768) | the handler of the generalized perambulators sets up the multigrid and the clover term as the perambulator handler does | a syntax check: without the lines, exactly those uses fail to compile ([inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info#origin)) |
| Doxygen docstrings and comments, later corrected; the include paths of the tier move | every file | documentation | with the comments removed, the other files are identical to upstream's |

The exponentiated clover term needs a QUDA with the field `clover_exponential`, which upstream QUDA does not have:
it comes from a QUDA fork by a colleague of the maintainer, not public yet
([Building](https://github.com/Tag-E/quda_laph/wiki/Building#which-quda)). Against another QUDA, quda_laph is built
without the term (CMake finds out, and defines `HAVE_CLOVER_EXPONENTIAL` only if the field is there), and a run that
asks for it stops when its perambulator task sets up the solver
([quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#the-exponentiated-clover-term)). QUDA must also be built with its options
`QUDA_CLOVER_DYNAMIC` and `QUDA_CLOVER_RECONSTRUCT` off
([Clover term build options](https://github.com/Tag-E/distillation_workspace/wiki/Clover-term-build-options) in the
wiki of distillation_workspace).

## Origin

- **Authors.** Colin Morningstar wrote the modules of this tier for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph), from July 2024 to June 2025;
  John Bulava added the charm quark to `QuarkActionInfo`
  ([b5bb040](https://github.com/cosmon-collaboration/quda_laph/commit/b5bb040)).
- **Earlier code.** As in [tier 3](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure), most of the tier
  comes from the author's earlier LapH software, built on [Chroma](https://github.com/JeffersonLab/chroma) and
  [QDP++](https://github.com/usqcd-software/qdpxx). The first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), already holds all the modules of the
  tier, in `testing/`, together with a file `translations` that maps QDP++ calls to their QUDA replacements
  (`QDPIO::cout` to `printfQuda`, `QDP_abort` to `errorQuda`). The banner of `field_smearing_info.h` and a comment of
  `laph_eigen_info.cc` still name Chroma's `XmlReader`, the noise class compares its generator with that of
  Chroma/QDP++ and befriends hadron handlers of that software, and the format names `SZINQIO` and `SCIDAC` are
  Chroma's. The QUDA parameters, and `QudaInfo`, were written for quda_laph.
- **Code of other projects.** A comment block of `inverter_info.cc`, on QUDA's solution and solve types, is quoted
  from QUDA ([inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info#origin)).
- **How this was checked.** Each page compares its files, with the comments removed, with upstream's `develop`
  branch at commit [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), and says which
  behaviour a test program checked. The test programs were built on the files of the tier in a serial build, with a
  copy of QUDA's `quda.h` to which `clover_exponential` was added and with QUDA's functions replaced by stand-ins;
  they were checked themselves by making deliberate changes to copies of the sources, each of which had to make a
  test fail. Nothing of QUDA ran: what QUDA does with the parameters was read in its code (`develop` branch).

---

Previous: [Tier 3: I/O infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure) · next: [Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)
