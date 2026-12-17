**[Tier 4: Physics metadata](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata)** · files: [`source/tier4_info/quda_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/quda_info.h), [`source/tier4_info/quda_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/quda_info.cc)

> **Origin:** upstream code by Colin Morningstar. This fork has given the handler of the generalized perambulators
> access to the class, as the perambulator handler already had, and added comments ([details](#origin)).

The class `QudaInfo` holds the settings that every call to QUDA needs: the floating-point precision of the fields on
the host, of the computations on the GPU and of the sloppy (inner) parts of the solvers, and the way the gauge links
are stored. It also records which fields are currently on the GPU, and frees them. The precisions are read once, at
the start of the program, from the optional tag `<QudaInfo>` of the input file.

## Overview

`QudaInfo` is a *singleton*: all its data and functions are `static`, its constructor is private, and no object of
the class is ever created. The code calls its functions through the class name, `QudaInfo::get_cuda_prec()`.

### Input

`<QudaInfo>` is a child of the root of the input file, like `<LatticeLayoutInfo>`, and may be left out:

```xml
<QudaLaph>
   <LatticeLayoutInfo>
      <XYZTExtents>24 24 24 48</XYZTExtents>
   </LatticeLayoutInfo>
   <QudaInfo>
      <CPUPrecision>double</CPUPrecision>
      <CUDAPrecision>double</CUDAPrecision>
      <CUDASloppyPrecision>single</CUDASloppyPrecision>
   </QudaInfo>
   ...
</QudaLaph>
```

| Tag | Meaning | If absent | Accepted values |
| --- | --- | --- | --- |
| `<CPUPrecision>` | the precision of the fields on the host, and of the lattice fields in the files (smeared gauge field, LapH eigenvectors); perambulators are always stored in double precision | `double` | `single`, `double` |
| `<CUDAPrecision>` | the precision of the computations on the GPU | `double` | `single`, `double` |
| `<CUDASloppyPrecision>` | the precision of the inner (sloppy) iterations of the solvers, and of the copies of the gauge field and of the clover term that they use | `double` | `single`, `double` |

- The values are case-sensitive; blanks around them are removed. A tag given twice is ignored.
- Any other value throws `std::invalid_argument("Unsupported CPUPrecision")` (`Unsupported CUDAPrecision` for both
  GPU tags). The main program calls `QudaInfo::init` outside its error handling, so the program then ends through
  `std::terminate` ([Notes](#notes)).
- The multigrid solver needs `single` for `<CUDASloppyPrecision>`
  ([inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info#the-multigrid-solver)).
- With `<EchoXML/>` in the input, the values used are printed: `Quda Precisions:` and the XML of the three tags.

The host precision also sets the size of the values of the lattice fields
([latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field#precision)). The main program reads `<QudaInfo>`
right after `<LatticeLayoutInfo>` ([layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#setting-up)),
before it starts QUDA and before any task creates a field.

### Settings that are not inputs

| Value | Meaning |
| --- | --- |
| `link_recon`, `link_recon_sloppy` | `QUDA_RECONSTRUCT_NO`: all 18 real numbers of each link are stored, in every precision |
| `cpu_prec_bytes` | the bytes of a complex number in the host precision: 16 or 8 |
| `device_ordinal` | the GPU that QUDA's `initQuda` should take: $`{-1}`$ in a parallel build (QUDA chooses one GPU per rank), 0 in a serial build |

### The fields on the GPU

Three flags record whether a field of each kind is on the GPU; the handlers that load or free a field set them:

| Flag | Set by | Freed by |
| --- | --- | --- |
| `gauge_config_on_device` | [gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler), when it loads the configuration | the handler of the LapH eigenvectors, after the eigensolver; [gluon_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/gluon_smearing_handler#computing-the-smeared-field), while it copies the smeared field back (it loads the configuration again right after); `clearDevice` |
| `smeared_gauge_on_device` | [gluon_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/gluon_smearing_handler), after the smearing or a load | the same handler; `clearDevice` |
| `clover_on_device` | the [perambulator handlers](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler), after QUDA computed the clover term | the same handlers, when they are cleared ("in case next task uses different kappa"); `clearDevice` |

`clearDevice()` frees all three with QUDA's `freeGaugeQuda`, `freeGaugeSmearedQuda` and `freeCloverQuda`; the main
program calls it at the end of the run, and so does `laph_abort` before it stops the program
([utils](https://github.com/Tag-E/quda_laph/wiki/utils)).

## Classes and functions

`QudaInfo` is in the namespace `LaphEnv`; every member is `static`.

| Member | What it does |
| --- | --- |
| `init(const XMLHandler& xml, bool echo=true)` | Reads `<QudaInfo>`, found anywhere in `xml` ([Input](#input)); a tag that is absent keeps the current value. Prints the result if `echo`. Sets the size of the host field values. |
| `get_cpu_prec()`, `get_cuda_prec()`, `get_cuda_prec_sloppy()` | The three precisions, as QUDA's `QudaPrecision`. |
| `get_cpu_prec_bytes()` | The bytes of a complex number on the host. |
| `get_link_recon()`, `get_link_recon_sloppy()` | `QUDA_RECONSTRUCT_NO`. |
| `getDeviceOrdinal()` | $`{-1}`$ or 0 ([above](#settings-that-are-not-inputs)). |
| `clearDevice()` | Frees every field marked as on the GPU and clears its flag. |
| `clearDeviceGaugeConfiguration()`, `clearDeviceSmearedGaugeConfiguration()`, `clearDeviceCloverField()` | The same for one kind of field. |

The data members are private. The classes that read the precisions or the flags directly are friends:
`GaugeConfigurationInfo`, `GaugeConfigurationHandler`, `GluonSmearingHandler`, `QuarkSmearingHandler`,
`PerambulatorHandler` and, in this fork, `GenPerambulatorHandler`. `QuarkHandler` is named too: the handler of the
quark sources and sinks of stochastic LapH, whose files upstream deleted in June 2025. The copy constructors and
assignments are deleted.

## Usage

The main program,
[`source/tier6_tasks/quda_laph.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/quda_laph.cc),
reads the precisions if `<QudaInfo>` is there, then starts QUDA on the chosen GPU, and frees the GPU at the end:

```cpp
 if (qudainfo){
    QudaInfo::init(xml_qudainfo,echo);}
 ...
 initQuda(QudaInfo::getDeviceOrdinal());
 ...
 QudaInfo::clearDevice();
```

The Info classes take the precisions from it when they fill QUDA's parameters, for example in
[`source/tier4_info/quark_action_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/quark_action_info.cc):

```cpp
 invParam.clover_cpu_prec = QudaInfo::get_cpu_prec();
 invParam.clover_cuda_prec = QudaInfo::get_cuda_prec();
 invParam.clover_cuda_prec_sloppy = QudaInfo::get_cuda_prec_sloppy();
```

and the perambulator handler computes the clover term only if it is not on the GPU yet, in
[`source/tier5_handlers/perambulator_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.cc):

```cpp
    if (!QudaInfo::clover_on_device){
       rolex.reset(); rolex.start();
       loadCloverQuda(NULL, NULL, &quda_inv_param);  // allocates space for and compute clover field
```

## Notes

- **An invalid precision ends the program abruptly.** `init` throws a `std::invalid_argument`, and the main program
  calls it outside the `try` blocks that turn exceptions into messages: the C++ runtime calls `std::terminate`, which
  prints `terminate called after throwing an instance of 'std::invalid_argument'` with the message, and aborts. All
  the ranks read the same input, so all of them stop this way.
- **The flags say "a field", not "which field".** A handler that finds the flag of the gauge field set does not load
  the field again, whatever configuration is on the GPU. The handler of the LapH eigenvectors frees the gauge field
  after its eigensolver; the smearing of the gauge field and the perambulator tasks leave it on the GPU, and nothing
  frees it when a task moves to another configuration. In an input whose tasks cover more than one configuration,
  a later task may therefore work with the gauge field of an earlier configuration. This was found by reading the
  handlers of tier 5 and is still to be confirmed with a run; one configuration per run is safe.
- **No half precision.** QUDA supports half precision for sloppy fields; `QudaInfo` accepts only `single` and
  `double`. The multigrid uses half precision internally, set by
  [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info#the-multigrid-solver), not here.
- **A second call of `init` keeps the earlier values** of the tags it does not find, and resets the size of the host
  field values even if `<CPUPrecision>` is absent. The program calls it once.
- **Upstream comments.** The banner of the header says that the class clears the device at the end of the program; it
  is the main program that calls `clearDevice()`, since no object of the class exists whose destructor could. The
  message for an invalid `<CUDASloppyPrecision>` names `CUDAPrecision`.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his, from July 2024 to January 2025, and so is the boxed banner of the header.
- **Earlier code.** The module is in the first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), in `testing/`, and was written for
  QUDA. No code of other projects was found in the module.
- **Changes in this fork.**
  - *`friend class GenPerambulatorHandler;`* in the header (commit
    [49eb768](https://github.com/Tag-E/quda_laph/commit/49eb768), September 2026, which added the generalized
    perambulators; its title says that it was written with Claude and not yet revised). Why: the handler of the
    generalized perambulators manages the clover term on the GPU exactly as the perambulator handler does, through
    `clover_on_device`. Checked with a syntax check of `perambulator_handler.cc` against QUDA's headers
    ([inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info#origin)).
  - *Comments*: Doxygen docstrings and one-line comments, in commit
    [29f7b99](https://github.com/Tag-E/quda_laph/commit/29f7b99), corrected later (no object exists, so the
    destructor never runs); the move of the sources into tier folders,
    [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, the `.cc` file is identical to that of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based, and the
  header differs only by the friend line:
  [`quda_info.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/quda_info.h),
  [`quda_info.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/quda_info.cc).
  A test program built on these files in a serial build, with QUDA's free functions replaced by counters, checked the
  defaults, the input, the errors, the echo, the size of the host values and the freeing of the fields. The handling
  of the error in the main program and the use of the flags by the handlers were read in the code.
