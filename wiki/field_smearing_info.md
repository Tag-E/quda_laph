**[Tier 4: Physics metadata](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata)** · files: [`source/tier4_info/field_smearing_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/field_smearing_info.h), [`source/tier4_info/field_smearing_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/field_smearing_info.cc)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software. This fork has only
> added comments to it ([details](#origin)).

Two small classes describe the two smearings of distillation. `GluonSmearingInfo` holds the stout smearing of the
gauge links, read from `<GluonStoutSmearingInfo>`; `QuarkSmearingInfo` holds the LapH smearing of the quarks, read
from `<QuarkLaphSmearingInfo>`, whose one number that matters is the number of LapH eigenvectors $`{N_v}`$. Both are
written into the headers of the files that depend on them, and compared when the files are opened again.

## Overview

### Input

```xml
<GluonStoutSmearingInfo>
   <LinkIterations>48</LinkIterations>
   <LinkStapleWeight>0.1</LinkStapleWeight>
</GluonStoutSmearingInfo>
<QuarkLaphSmearingInfo>
   <LaphSigmaCutoff>0.077</LaphSigmaCutoff>
   <NumberLaphEigvecs>768</NumberLaphEigvecs>
</QuarkLaphSmearingInfo>
```

| Tag | Meaning | If absent | Accepted values |
| --- | --- | --- | --- |
| `<LinkIterations>` | $`{n_\rho}`$, the number of stout steps | an error | an integer, at least 0 |
| `<LinkStapleWeight>` | $`{\rho}`$, the weight of the staples in each step | an error | a real number, at least 0 |
| `<LaphSigmaCutoff>` | $`{\sigma_s}`$ of the LapH smearing; a label ([below](#the-laph-smearing)) | an error | a real number, larger than 0 |
| `<NumberLaphEigvecs>` | $`{N_v}`$, the number of LapH eigenvectors on each time slice | an error | an integer, at least 1 |

- Each block must be the element given to the constructor or one of its children: a direct child of `<Task>` in the
  smearing tasks, of `<QuarkPerambulatorInfo>` in the perambulator tasks. Otherwise:
  `Bad XML input to GluonSmearingInfo` and `Expected one <GluonStoutSmearingInfo> tag` (or the same for
  `QuarkSmearingInfo` and `<QuarkLaphSmearingInfo>`).
- Values out of range give `invalid smearing scheme parameters in GluonSmearingInfo`, followed by the XML of the
  block, or `error: invalid smearing scheme parameters in QuarkSmearingInfo`. A missing tag gives
  `seek unique of tag LinkIterations failed: none or plural`, an empty one `err`. All of these are exceptions,
  reported by the main program as `Error on Task N: ...`.

### The stout smearing

Each step replaces every spatial link by $`{U \to e^{iQ} U}`$, where $`{Q}`$ is built from the sum of the staples
around the link weighted by $`{\rho}`$ (stout smearing, C. Morningstar and M. Peardon, Phys. Rev. D 69, 054501
(2004)). QUDA does the steps on the GPU, with the parameters set by `setQudaGaugeSmearParam`:

| Field of `QudaGaugeSmearParam` | Value |
| --- | --- |
| `smear_type` | `QUDA_GAUGE_SMEAR_STOUT` |
| `n_steps` | `<LinkIterations>` |
| `rho` | `<LinkStapleWeight>` |
| `meas_interval` | `<LinkIterations>`, or 1 if it is 0: QUDA measures the observables that [gluon_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/gluon_smearing_handler#computing-the-smeared-field) asks for, the plaquette, before the first step and after the last |
| `struct_size` | the size of the structure, which QUDA checks |

The smearing is **three-dimensional**, as LapH requires: only the spatial links are smeared, with spatial staples.
quda_laph does not say so itself: it leaves the field `dir_ignore` at the value of QUDA's `newQudaGaugeSmearParam()`,
which is negative, and QUDA's `performGaugeSmearQuda` then ignores the direction $`{t}`$ for the stout smearing.
A QUDA that changed this default would change the smearing without notice.

### The LapH smearing

The LapH smearing of the quarks is the projector $`{\Theta(\sigma_s^2 + \Delta)}`$, written in the basis of the
eigenvectors of the gauge-covariant spatial Laplacian $`{\Delta}`$ built from the smeared links: it keeps the
eigenvectors of $`{-\Delta}`$ with eigenvalues below $`{\sigma_s^2}`$. The code computes and uses a fixed number of
them, $`{N_v}`$ = `<NumberLaphEigvecs>`, on every time slice
([laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info)); **`<LaphSigmaCutoff>` is not used
in any computation**. It is a label, written into the headers and compared like the other values. Which convention
it follows ($`{\sigma_s}`$, as the banner of the header says, or $`{\sigma_s^2}`$) is up to the user; upstream's
sample input
[`aux/input_perambulators_E250.xml`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/aux/input_perambulators_E250.xml)
gives it a value close to the cutoff of the eigenvalue solver.

## Classes and functions

Both classes are in the namespace `LaphEnv`, can be copied and assigned, and have the same output functions:
`output(int indent=0)` and `output(XMLHandler&)` give the XML of the input, which goes into the file headers
(numbers with 12 significant digits); `getHeader()` and `getHeader(XMLHandler&)` give the same, but nothing calls
them.

### GluonSmearingInfo

| Member | What it does |
| --- | --- |
| `GluonSmearingInfo(const XMLHandler& xml)` | Reads `<GluonStoutSmearingInfo>` from `xml`. |
| `getNumberOfLinkIterations()`, `getLinkStapleWeight()` | $`{n_\rho}`$ and $`{\rho}`$. |
| `getSmearingType()` | `"STOUT"`. |
| `operator==` | Equal if the numbers of steps are equal and the weights differ by less than $`{10^{-12}}`$. |
| `checkEqual(rhs)` | If not equal, prints `GluonSmearingInfo checkEqual failed` and the two XML texts on `std::cerr`, then throws `std::invalid_argument("GluonSmearingInfo checkEqual failed...")`. |
| `setQudaGaugeSmearParam(QudaGaugeSmearParam&)` | Fills the QUDA parameters ([above](#the-stout-smearing)). |

### QuarkSmearingInfo

| Member | What it does |
| --- | --- |
| `QuarkSmearingInfo(const XMLHandler& xml)` | Reads `<QuarkLaphSmearingInfo>` from `xml`. |
| `getNumberOfLaplacianEigenvectors()`, `getLaphSigmaCutoff()` | $`{N_v}`$ and the cutoff. |
| `getSmearingType()` | `"LAPH"`. |
| `operator==` | Equal if the numbers of eigenvectors are equal and the cutoffs differ by less than $`{10^{-12}}`$. |
| `checkEqual(rhs)` | As for the gluon smearing: `QuarkSmearingInfo checkEqual failed` on `std::cerr`, then `std::invalid_argument("QuarkSmearingInfo checkEqual failed...")`. |
| `checkOK(rhs)` | Throws in the same way (`QuarkSmearingInfo checkOK failed`) only if `rhs` has fewer eigenvectors than this object; the cutoff is not compared. Not used. |
| `increaseUpdate(rhs)` | Takes both values of `rhs` if it has more eigenvectors. Not used. |

## Usage

The task of the LapH eigenvectors reads both blocks from its XML, in
[`source/tier6_tasks/task_smear_quark_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_smear_quark_field.cc):

```cpp
 GaugeConfigurationInfo gaugeinfo(xmltask);
 GluonSmearingInfo gsmear(xmltask);
 ...
 QuarkSmearingInfo qsmear(xmltask);
```

The smearing handler passes the stout parameters to QUDA, in
[`source/tier5_handlers/gluon_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gluon_smearing_handler.cc):

```cpp
 QudaGaugeSmearParam gauge_smear_param = newQudaGaugeSmearParam();
 smearPtr->setQudaGaugeSmearParam(gauge_smear_param);

 int calcobs=gauge_smear_param.n_steps/gauge_smear_param.meas_interval+1;
```

and the handler of the LapH eigenvectors checks the header of an eigenvector file when it opens it, in
[`source/tier5_handlers/quark_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.cc):

```cpp
    GluonSmearingInfo gsmear_check(xmlr);
    gSmearPtr->checkEqual(gsmear_check);
    QuarkSmearingInfo qsmear_check(xmlr);
    if (m_read_mode){
       qSmearPtr->checkEqual(qsmear_check);
```

The headers in which the two blocks appear are listed on
[Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#headers): `<GluonStoutSmearingInfo>` in all
of them, `<QuarkLaphSmearingInfo>` in those of the eigenvectors, the eigenvalues and the perambulators.
[host_global](https://github.com/Tag-E/quda_laph/wiki/host_global) keeps the smeared field and the eigenvectors in
memory under these values, so that a later task with the same values does not compute them again.

## Notes

- **The same number of eigenvectors everywhere.** The header of an eigenvector file must have the
  `<QuarkLaphSmearingInfo>` of the task, number of eigenvectors included, or the run stops: a perambulator task cannot
  use the first 64 vectors of a computation of 96.
- **`<LaphSigmaCutoff>` is only a label** ([above](#the-laph-smearing)); but a different value (by more than
  $`{10^{-12}}`$) makes a run stop on the files of the other value.
- **Messages on every rank.** `checkEqual` and `checkOK` print on `std::cerr` of every rank before they throw. The
  handlers catch the exception and report a mismatch, and the data handler then stops the run; the eigenvalue file of
  this fork is compared with `operator==` instead, to print one message rather than one per rank.
- **Upstream comments.** The banner of the header calls the classes by their names, `GluonSmearingInfo` and
  `QuarkSmearingInfo`, while the XML tags are `<GluonStoutSmearingInfo>` and `<QuarkLaphSmearingInfo>`; its example
  builds them from an `XmlReader` (a class of Chroma) and says that `checkEqual` throws a string, while it throws
  `std::invalid_argument`. The comment of `checkOK` calls it "the same as `checkEqual`, but" with fewer eigenvectors
  allowed; it does not compare the cutoff.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his, from July 2024 to November 2024, and so is the boxed banner of the header.
- **Earlier code.** The module comes from the author's earlier LapH software, built on
  [Chroma](https://github.com/JeffersonLab/chroma) and [QDP++](https://github.com/usqcd-software/qdpxx): it is in the
  first commit of upstream, [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), and the
  example of its banner still builds the classes from Chroma's `XmlReader`. No code of other projects was found in
  the module.
- **Changes in this fork: comments only.** The fork added Doxygen docstrings and one-line comments, in commit
  [b909d69](https://github.com/Tag-E/quda_laph/commit/b909d69), and corrected them later (`getHeader` and
  `increaseUpdate` are not used); the move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the same
  way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`field_smearing_info.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/field_smearing_info.h),
  [`field_smearing_info.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/field_smearing_info.cc).
  A test program built on these files in a serial build, with a copy of QUDA's `quda.h`, checked the tags, the checks
  and their messages, the output and its round trip, the comparisons and where they print, and the QUDA parameters.
  The three-dimensional smearing was read in the code of QUDA's `develop` branch (`performGaugeSmearQuda`,
  `STOUTStep`), not run.
