**[Tier 4: Physics metadata](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata)** · files: [`source/tier4_info/quark_action_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/quark_action_info.h), [`source/tier4_info/quark_action_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/quark_action_info.cc)

> **Origin:** upstream code by Colin Morningstar, with the charm quark added by John Bulava. This fork has added the
> option of an exponentiated clover term, `<ExponentialClover>`, and comments ([details](#origin)).

The class `QuarkActionInfo` describes the action of the valence quarks: the Wilson-clover action with its mass or
hopping parameter $`{\kappa}`$ and its clover coefficient $`{c_\mathrm{sw}}`$, and, in this fork, whether the
clover term is exponentiated. The perambulator tasks read it from `<QuarkActionInfo>`, it is written into the header
of every perambulator file, and it fills the part of QUDA's solver parameters that defines the Dirac operator.

## Overview

### Input

```xml
<QuarkActionInfo>
   <Name>WILSON_CLOVER</Name>
   <Flavor>ud</Flavor>
   <Kappa>0.137232867</Kappa>
   <clovCoeff>1.8248654</clovCoeff>
   <TimeBC>antiperiodic</TimeBC>
   <ExponentialClover/>
</QuarkActionInfo>
```

| Tag | Meaning | If absent | Accepted values |
| --- | --- | --- | --- |
| `<Name>` | the action | an error | `WILSON_CLOVER` only |
| `<Flavor>` | the quark flavour; a label | an error | `ud`, `light`, `u`, `d`, `l`; `s`, `strange`; `c`, `charm` |
| `<Kappa>` | the hopping parameter $`{\kappa}`$ | from `<Mass>` | a real number |
| `<Mass>` | the bare mass $`{m_0}`$ | from `<Kappa>` | a real number |
| `<Anisotropy>` | the anisotropy of the action; stored, not used ([Notes](#notes)) | 1 | a real number |
| `<clovCoeff>` | $`{c_\mathrm{sw}}`$, if the anisotropy is 1 | an error | a real number |
| `<clovCoeffSS>`, `<clovCoeffST>` | the space-space and space-time clover coefficients, if the anisotropy is not 1 | an error | real numbers |
| `<Tadpole>` | the tadpole factor $`{u_0}`$; stored, not used | 1 | a real number |
| `<TimeBC>` | the temporal boundary condition | `antiperiodic` | `antiperiodic`, `periodic` |
| `<ExponentialClover>` | the exponentiated clover term (this fork, [below](#the-exponentiated-clover-term)) | the usual, linear term | empty, `true` or `false` |

- At least one of `<Mass>` and `<Kappa>` must be given (`At least one of <Mass> or <Kappa> must be presented`);
  the other follows from $`{m_0 = 1/(2\kappa) - 4}`$. If both are given, both are kept as they are.
- Other errors: `Unsupported name in QuarkActionInfo`, `Invalid flavor`, `Invalid temporal boundary condition`, and,
  for the tags read with `xmlread`, `seek unique of tag clovCoeff failed: none or plural`. The class messages are
  followed by the XML of the block. All are exceptions, reported by the main program as `Error on Task N: ...`.
- `<Mass>` and `<Kappa>` are read only if they appear once: given twice, they count as absent.
- **Where it must be.** The constructor searches the whole tree it is given, so `<QuarkActionInfo>` may be anywhere
  inside `<QuarkPerambulatorInfo>`, but only once (`seek unique of tag QuarkActionInfo failed: none or plural`).
- `<TimeBC>` must agree with `<FermionTimeBC>` of
  [gauge_configuration_info](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info#boundary-condition-in-time):
  the tasks that compute perambulators (`LAPH_QUARK_PERAMBULATORS`, `LAPH_GENER_PERAMBULATORS`) stop otherwise, with
  `Inconsistent fermion time boundary conditions in QuarkActionInfo and GaugeConfigurationInfo`. The condition given
  to QUDA is the one of the gauge configuration.

### The values in the class

The class keeps its values in three vectors, whose layout depends on the action. The first entries are common to all
actions:

| Entry | `WILSON_CLOVER` |
| --- | --- |
| `svalues[0]` | the name, `WILSON_CLOVER` |
| `ivalues[0]` | the flavour: 0 light, 1 strange, 2 charm |
| `ivalues[1]` | the boundary condition: 0 antiperiodic, 1 periodic |
| `ivalues[2]` | the clover term: 0 linear, 1 exponentiated (this fork) |
| `rvalues[0]` | the factor by which the solutions are multiplied: always 1 |
| `rvalues[1]`, `rvalues[2]` | the mass and $`{\kappa}`$ |
| `rvalues[3]` | the anisotropy |
| `rvalues[4]`, `rvalues[5]` | the space-space and space-time clover coefficients (both $`{c_\mathrm{sw}}`$ if isotropic) |
| `rvalues[6]` | the tadpole factor |

### From XML to QUDA

`setQudaInvertParam(QudaInvertParam&)` sets the fields of QUDA's `QudaInvertParam` that define the operator;
[inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info) calls it first and then adds the solver:

| Field of `QudaInvertParam` | Value |
| --- | --- |
| `dslash_type` | `QUDA_CLOVER_WILSON_DSLASH` |
| `gamma_basis`, `dirac_order` | `QUDA_DIRAC_PAULI_GAMMA_BASIS` (the basis of quda_laph), `QUDA_DIRAC_ORDER` |
| `mass_normalization` | `QUDA_MASS_NORMALIZATION` |
| `kappa`, `mass` | $`{\kappa}`$ and $`{m_0}`$; QUDA's clover operator uses $`{\kappa}`$ |
| `clover_coeff` | $`{c_\mathrm{sw}\,\kappa}`$, with the space-space coefficient |
| `clover_exponential` | 0 or 1, from `<ExponentialClover>` (a field of the QUDA fork, [below](#the-exponentiated-clover-term)); set only in a build against such a QUDA (`HAVE_CLOVER_EXPONENTIAL`) |
| `clover_rho` | 0 |
| `clover_order`, `clover_location` | `QUDA_PACKED_CLOVER_ORDER`, the GPU |
| `clover_cpu_prec`, `clover_cuda_prec` | the host and GPU precisions of [quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info) |
| `clover_cuda_prec_sloppy`, `_refinement_sloppy`, `_precondition`, `_eigensolver` | the sloppy precision |
| `compute_clover`, `compute_clover_inverse`, `compute_clover_trlog` | 1: QUDA computes the clover term, its inverse and its trace log from the gauge field |
| `Ls` | 1 |

The flavour, the anisotropy, `<clovCoeffST>` and `<Tadpole>` do not reach QUDA: two actions that differ only in
these give the same parameters.

### The exponentiated clover term

The Wilson-clover operator adds to the Wilson operator $`{D_\mathrm{w}}`$ the clover term, built from the clover-leaf
field strength $`{\hat F_{\mu\nu}}`$:

```math
D = D_\mathrm{w} + c_\mathrm{sw}\,\frac{i}{4}\,\sigma_{\mu\nu}\hat F_{\mu\nu}.
```

On each site, the diagonal part of $`{D}`$ is $`{4 + m_0}`$ plus the clover term. The exponentiated variant replaces
it by an exponential, which is positive definite for any gauge field (if $`{4 + m_0 > 0}`$), since
$`{i\sigma_{\mu\nu}\hat F_{\mu\nu}}`$ is Hermitian:

```math
4 + m_0 + c_\mathrm{sw}\,\frac{i}{4}\,\sigma_{\mu\nu}\hat F_{\mu\nu}
\;\longrightarrow\;
(4 + m_0)\,\exp\!\left(\frac{c_\mathrm{sw}}{4 + m_0}\,\frac{i}{4}\,\sigma_{\mu\nu}\hat F_{\mu\nu}\right).
```

The two agree to first order in $`{c_\mathrm{sw}}`$, and both serve the $`{O(a)}`$ improvement, each with the value
of $`{c_\mathrm{sw}}`$ determined for it. This is the clover term of the *stabilised Wilson fermions* of openQCD
(A. Francis, P. Fritzsch, M. Lüscher and A. Rago, Comput. Phys. Commun. 255 (2020) 107355), with which ensembles such
as those of the OpenLat initiative are generated. The valence quarks must use the action of the sea quarks of such an
ensemble, hence the option.

**How to select it.** `<ExponentialClover/>`, `<ExponentialClover></ExponentialClover>` (or with blanks only) and
`<ExponentialClover>true</ExponentialClover>` select the exponentiated term;
`<ExponentialClover>false</ExponentialClover>` and no tag give the linear term. Anything else (`True`, `yes`, ...) is
an error, `Invalid <ExponentialClover> value: must be empty, true or false`, and so is a second tag,
`At most one <ExponentialClover> tag is allowed`. Only a direct child of `<QuarkActionInfo>` counts: a tag deeper
inside is ignored.

**In the files.** The header of a perambulator file contains `<ExponentialClover>true</ExponentialClover>` if the term
is exponentiated, and no such tag otherwise, as written by upstream's code. So files of the two actions are never
mixed: a run with the other action stops when it finds them in its file list, and the files written before this
option, or by upstream, count as linear.

**What it needs from QUDA.**

- The field `clover_exponential` of `QudaInvertParam` is not part of upstream QUDA (it is absent from QUDA's
  `develop` branch as checked in June 2026). It comes from a fork of QUDA that implements the exponentiated clover
  term, by a colleague of the maintainer, which is not public yet.
- **A build without it.** CMake compiles a test program against the `quda.h` of the QUDA it builds against, and
  defines `HAVE_CLOVER_EXPONENTIAL` if the field is there; its summary says `exponential clover : yes` or `no`
  ([Building](https://github.com/Tag-E/quda_laph/wiki/Building#which-quda)). Only with the macro does
  `setQudaInvertParam` set the field. Without it, quda_laph is built and runs as usual with the linear term, and an
  action with `<ExponentialClover>` stops the run when a perambulator task sets up its solver (`setInverter`, after
  the task has printed its parameters and before any solve), on every rank, with
  `<ExponentialClover> needs a QUDA with the exponentiated clover term (the field clover_exponential of QudaInvertParam), but this build of quda_laph uses a QUDA without it`. The check is made there, and not
  where the tag is read, because the same reader also reads the headers of existing files: a handler in `ReadOnly`
  mode, which solves nothing, still reads files of the exponentiated term in such a build.
- QUDA must be built with `QUDA_CLOVER_DYNAMIC` and `QUDA_CLOVER_RECONSTRUCT` off, otherwise the exponentiated term
  is silently wrong: see
  [Clover term build options](https://github.com/Tag-E/distillation_workspace/wiki/Clover-term-build-options) in the
  wiki of distillation_workspace, whose build script turns both off by default.
- The flag reaches every operator built from the action, including the inner operator of the multigrid
  preconditioner ([inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info#the-multigrid-solver)).
  quda_laph passes the same coefficient `clover_coeff` $`{= c_\mathrm{sw}\,\kappa}`$ for both forms; how the
  exponential is built from it is defined by the QUDA fork.

**Validation.** The option was built and run on the cluster with that QUDA fork, and the solves converged to a
residual below $`{10^{-11}}`$. This shows that QUDA inverts the operator it built; it does not show that this operator
is the exponentiated clover term with the conventions of openQCD. A comparison with openQCD, or a physics check on an
ensemble with this action, is still to be done.

## Classes and functions

`QuarkActionInfo` is in the namespace `LaphEnv`.

| Member | What it does |
| --- | --- |
| `QuarkActionInfo(const XMLHandler& xml)` | Reads the unique `<QuarkActionInfo>` found anywhere in `xml` ([Input](#input)). |
| copy constructor, `operator=` | Copy the three vectors. |
| `getName()` | `WILSON_CLOVER`. |
| `isFermionTimeBCAntiPeriodic()` | True for `antiperiodic`. |
| `getSolutionRescaleFactor()` | `rvalues[0]`, always 1. |
| `getRValues()` | The vector of real values ([above](#the-values-in-the-class)). |
| `bool operator==(rhs)` | Compares the strings and the integers exactly, the reals within $`{10^{-12}}`$. |
| `checkEqual(rhs)` | Throws `std::invalid_argument("QuarkActionInfo contents do not match")` if not equal, without printing anything. |
| `output(int indent=0)`, `output(XMLHandler&)` | The XML of the action, the form stored in the headers: all the tags, `<Mass>` and `<Kappa>` both, `<clovCoeff>` or the pair `<clovCoeffSS>`, `<clovCoeffST>`, and `<ExponentialClover>true</ExponentialClover>` if set. Reals with 12 significant digits. |
| `setQudaInvertParam(QudaInvertParam&)` | Fills the QUDA parameters of the operator ([above](#from-xml-to-quda)). In a build without `HAVE_CLOVER_EXPONENTIAL`, stops the run (`errorLaph`) if the action asks for the exponentiated clover term ([above](#the-exponentiated-clover-term)). |

## Usage

The perambulator tasks read the block from `<QuarkPerambulatorInfo>`, in
[`source/tier6_tasks/task_quark_perambulators.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_quark_perambulators.cc):

```cpp
 QuarkActionInfo quark(xmlr);
```

[inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info) starts the solver parameters from the action,
in
[`source/tier4_info/inverter_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/inverter_info.cc):

```cpp
 invParam=newQudaInvertParam();
 qactioninfo.setQudaInvertParam(invParam);
```

and the perambulator handler checks the boundary condition, then has QUDA compute the clover term once, in
[`source/tier5_handlers/perambulator_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.cc):

```cpp
 bool tbc1=qactionPtr->isFermionTimeBCAntiPeriodic();
 bool tbc2=uPtr->isFermionTimeBCAntiPeriodic();
 if (tbc1!=tbc2){
    errorLaph("Inconsistent fermion time boundary conditions in QuarkActionInfo and GaugeConfigurationInfo",true);}
 ...
 if (quda_inv_param.dslash_type == QUDA_CLOVER_WILSON_DSLASH){
    if (!QudaInfo::clover_on_device){
       ...
       loadCloverQuda(NULL, NULL, &quda_inv_param);  // allocates space for and compute clover field
```

When it opens an existing perambulator file, the handler rebuilds the action from the header and calls
`qactionPtr->checkEqual(qaction_check)`; if the actions differ, the data handler stops the run.

## Notes

- **Only the isotropic, untadpoled action is complete.** `<Anisotropy>`, `<clovCoeffST>` and `<Tadpole>` are read,
  stored in the headers and compared, but never passed to QUDA, and the relation between $`{m_0}`$ and $`{\kappa}`$
  is that of an isotropic lattice. For an anisotropic or tadpole-improved action, the operator inverted is not the
  one described by the input. (The gauge anisotropy of
  [gauge_configuration_info](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info#from-xml-to-quda) is
  passed to QUDA separately.)
- **`<Mass>` and `<Kappa>` together are not checked.** QUDA uses $`{\kappa}`$; a `<Mass>` that does not match it
  only goes into the headers. Give one of the two.
- **Twelve digits.** The headers store the reals with 12 significant digits, and the comparison allows $`{10^{-12}}`$.
  A coefficient of order 1 given with more digits can come back different by more than that: a test program found
  `1.824865432144` written as `1.82486543214`, after which a run that opens its own files again stops on them. Values
  below 1, such as $`{\kappa}`$, are safe. Give at most 12 significant digits.
- **`rvalues[0]` is always 1.** The line that set it to $`{2\kappa}`$ (another normalization of the solutions) is
  commented out upstream; the perambulators have QUDA's normalization.
- **The comparison assumes one action.** `operator==` walks through the vectors of the left-hand side and indexes
  those of the right-hand side; it is safe because every object has the layout of `WILSON_CLOVER`.
- **The host operator knows only the linear term.** `applyCloverDirac` of
  [field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops), which applies the Wilson-clover operator on the
  host and refuses anisotropic actions, ignores `<ExponentialClover>`; no task uses it (the solution checks of the
  perambulator tasks apply QUDA's operator).
- **Upstream comments.** The banner of the header expects one object for the light quarks and one for the strange
  quarks; the charm quark came later. The comment above the boundary-condition check in the perambulator handler
  mentions `InverterInfo`; the check uses `QuarkActionInfo`.

## Origin

- **Authors.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph), with upstream commits from July
  2024 to February 2025, and the boxed banner of the header. John Bulava added the charm quark, in upstream commit
  [b5bb040](https://github.com/cosmon-collaboration/quda_laph/commit/b5bb040) (February 2025, "Added support for a
  charm quark").
- **Earlier code.** The module is already in the first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), in `testing/`; like the rest of the
  tier it comes from the author's earlier LapH software
  ([Tier 4](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata#origin)). Its QUDA parameters were written
  for quda_laph. No code of other projects was found in the module.
- **Changes in this fork.**
  - *The exponentiated clover term.* Why: to compute perambulators on ensembles generated with that clover term.
    Commit [e97e4e8](https://github.com/Tag-E/quda_laph/commit/e97e4e8) (August 2026) added `ivalues[2]`, the tag,
    read then by its presence only, the line in the headers and the field `clover_exponential`. Commit
    [49dae75](https://github.com/Tag-E/quda_laph/commit/49dae75) (November 2026), from a code review made with an AI
    tool (its title is "Daily Claude Code Review"), made the class read the value of the tag, so that `false` means
    false, and refuse other values and a second tag; the files it writes did not change.
  - *Builds against a QUDA without the term.* Why: before, `quark_action_info.cc` did not compile against any public
    QUDA, so nobody without the QUDA fork could build quda_laph at all. A change of December 2026 sets
    `clover_exponential` only when CMake has defined `HAVE_CLOVER_EXPONENTIAL`, and otherwise stops a run that asks
    for the term ([above](#the-exponentiated-clover-term)). Builds against the QUDA fork are unchanged: their compile
    commands differ only by the new macro.
  - *Comments*: Doxygen docstrings and one-line comments, in commit
    [999eaaf](https://github.com/Tag-E/quda_laph/commit/999eaaf), with later corrections; the lines of the banner
    and of the comment on `ivalues` that describe the new tag; the move of the sources into tier folders,
    [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the same
  way, the header is identical to that of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based, and the
  `.cc` file differs only by the lines of the exponentiated clover term:
  [`quark_action_info.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/quark_action_info.h),
  [`quark_action_info.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/quark_action_info.cc).
  A test program built on these files in a serial build, with a copy of QUDA's `quda.h` to which the field
  `clover_exponential` was added, checked the tags, the defaults, the errors and their messages, every form of
  `<ExponentialClover>`, the headers and their round trip (with old headers without the tag), the comparisons, and
  every QUDA field set, also through the multigrid solver. On the cluster the option was run as described under
  [Validation](#the-exponentiated-clover-term). The builds without the term were checked on a computer without GPU:
  CMake's test finds the field in a copy of QUDA's `quda.h` with it added and not in QUDA's own; the file compiles
  against both; and the real main program, built serially with a stand-in for QUDA with and without
  `HAVE_CLOVER_EXPONENTIAL`, computed perambulators with `<ExponentialClover/>` in the first build, stopped with the
  message above, before any solve and without writing a file, in the second, ran the linear action there, and checked
  the files of the first build there with `LAPH_CHECK_PERAMBULATORS` (a task removed since).
