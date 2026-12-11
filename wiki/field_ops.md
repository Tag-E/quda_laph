**[Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)** · files: [`source/tier5_handlers/field_ops.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/field_ops.h), [`source/tier5_handlers/field_ops.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/field_ops.cc)

> **Origin:** upstream code by Colin Morningstar. This fork has only added comments to it ([details](#origin)).

Operations on [lattice fields](https://github.com/Tag-E/quda_laph/wiki/latt_field) on the host, without QUDA: inner
products per time slice, constant and phase fields, color contractions, the spatial Laplacian and the Wilson-clover
operator. As the banner says, they are meant "for performing checks on solutions obtained by QUDA" and are "not
particularly fast". In the current code only a few are used: to start and check the LapH eigensolver, and to compare
the fields in the optional solution checks of the perambulator tasks. The others are kept for the stochastic LapH
tasks of the author's earlier software.

## Overview

### Conventions

All functions work on the fields of the rank, in the even-odd site order of
[layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info); a color-spin field has 12 complex numbers per
site, spin outer and color inner ([latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field)). Functions that
need neighbours (shifts, covariant derivatives) exchange the boundary sites with the neighbouring ranks
(`MPI_Sendrecv`) in a parallel build. Momenta and coordinates are global.

The Dirac matrices are those of the DeGrand–Rossi basis, the basis of Chroma and of QUDA's `QUDA_DEGRAND_ROSSI`
($`{\gamma_1, \dots, \gamma_4}`$ hermitian and anticommuting), with

- $`{\gamma_5 = \gamma_4\gamma_1\gamma_2\gamma_3 = \mathrm{diag}(-1,-1,1,1)}`$ (index 5), that is
  $`{-\gamma_1\gamma_2\gamma_3\gamma_4}`$: QUDA's header calls $`{\gamma_1\gamma_2\gamma_3\gamma_4}`$ "gam5", with the
  opposite sign;
- $`{\sigma_{\mu\nu} = \frac{i}{2}[\gamma_\mu, \gamma_\nu]}`$ (indices 6 to 11 for 12, 13, 14, 23, 24, 34).

`convertSpinBasis` changes between the DeGrand–Rossi basis (`GR`), the Dirac–Pauli basis (`DP`, the basis of the
perambulators), the UKQCD (`UK`) and the chiral (`CH`) bases, with real orthogonal matrices $`{T}`$,
$`{\psi_\mathrm{GR} = T \psi_\mathrm{DP}}`$. They equal the transforms that QUDA's `enum_quda.h` documents, for
example $`{T = \frac{i}{\sqrt 2}\begin{pmatrix} \sigma_2 & -\sigma_2 \\ \sigma_2 & \sigma_2 \end{pmatrix}}`$ from
Dirac–Pauli to DeGrand–Rossi, and $`{T^\dagger \gamma_\mu^\mathrm{GR} T}`$ gives the Dirac–Pauli matrices
$`{\gamma_k = \begin{pmatrix} 0 & -i\sigma_k \\ i\sigma_k & 0 \end{pmatrix}}`$, $`{\gamma_4 = \mathrm{diag}(1,1,-1,-1)}`$
used by the generalized perambulators ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#dirac-matrices)).

### The host operators

`applyMinusSpatialLaplacian` applies minus the gauge-covariant spatial Laplacian of the LapH smearing to a color
vector field, with a (smeared) gauge field $`{U}`$:

```math
(-\Delta\psi)(x) = 6\,\psi(x) - \sum_{k=1}^{3}\left[U_k(x)\,\psi(x+\hat k) + U_k^\dagger(x-\hat k)\,\psi(x-\hat k)\right].
```

Its eigenvalues are those of the LapH eigenvectors as written to the eigenvalue file; QUDA's Laplace operator is this
one divided by 6 ([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigenvalues)).

`applyCloverDirac` applies the Wilson-clover operator in the Dirac–Pauli basis, through the DeGrand–Rossi basis
(it converts the field, applies `applyCloverDiracDGR`, converts back):

```math
D\psi = \frac{1}{2\kappa}\psi - \frac12\sum_\mu\left[(1-\gamma_\mu)U_\mu(x)\psi(x+\hat\mu) + (1+\gamma_\mu)U_\mu^\dagger(x-\hat\mu)\psi(x-\hat\mu)\right] + \frac{i c_\mathrm{sw}}{4}\sum_{\mu,\nu}\sigma_{\mu\nu}F_{\mu\nu}\psi,
```

with $`{F_{\mu\nu} = \frac18(Q_{\mu\nu} - Q_{\nu\mu})}`$ and $`{Q_{\mu\nu}}`$ the sum of the four plaquettes of the
clover leaf (`calcCloverLeaves`). This is QUDA's operator in its mass normalization, with the linear clover term.
The antiperiodic boundary condition in time is taken from the sign stored in the gauge field
([gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler#the-gauge-field-on-the-host)).

## Classes and functions

The functions are in the namespace `LaphEnv`. Those of the header:

| Function | What it does | Used by |
| --- | --- | --- |
| `getTimeSlicedInnerProducts(l, r, left_conj=true)` | $`{\sum_{x \in t} l(x)^* \cdot r(x)}`$ (or without the conjugation) for every time $`{t}`$ of the lattice, summed over the ranks | the eigenvector check of [quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler) |
| `setConstantField(f, z)`, `setUnitField(f)`, `setZeroField(f)` | Every number of the field set to $`{z}`$, 1 or 0 | the start vector of the eigensolver (`setConstantField`, `setZeroField`) |
| `makeMomentumPhaseField(f, p)` | A complex field $`{e^{-2\pi i (n_x X/L_x + n_y Y/L_y + n_z Z/L_z)}}`$, global coordinates | none; it defines the phase of the generalized perambulators ([gen_perambulator_kernels](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_kernels#momentum-phases)) |
| `setVariablePhaseField(f, factors, local_phase)` | Element $`{j}`$ at site $`{x}`$: $`{e^{i\sum_{k} f_k x_k} e^{i j\,\phi}}`$ (four factors, time included) | none |
| `doColorContract(res, qbar, q)` | $`{\sum_a \bar q_a^* q_a}`$ per site | none |
| `doColorVectorContract(res, q1, q2)` | $`{\sum_a q_{1a} q_{2a}}`$ per site | none |
| `doColorContract(res, q1, q2, q3)` | $`{\epsilon_{abc}\, q_{1a} q_{2b} q_{3c}}`$ per site | none |
| `doColorCrossProduct(res, q1, q2)` | $`{\epsilon_{abc}\, q_{1a} q_{2b}}`$, a color vector | none |
| `compare_latt_fields(a, b)` | Prints `Fields AGREE within d`, $`{d}`$ the largest difference over all ranks (or `Fields DIFFER in precision or site type`) | the extra solution checks of [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler) |
| `convertSpinBasis(out, in, "DP_to_GR")` | Change of spin basis ([above](#conventions)) | `applyCloverDirac` |
| `applyCloverDirac(out, in, U, gauge, action)` | The Wilson-clover operator ([above](#the-host-operators)) | none |
| `applyMinusSpatialLaplacian(out, in, U)` | $`{-\Delta}`$ on a color vector field | the eigenvector check of quark_smearing_handler |

The `.cc` file also has the helpers on which these are built, with external linkage but not in the header:
products of a color matrix (or its adjoint) with a field, lattice shifts and covariant shifts along a path of links,
products of links along a path, multiplication by $`{\gamma_\mu}`$ or $`{\sigma_{\mu\nu}}`$ (`lattice_spin_multiply`),
the clover leaves, and the spin-basis matrices.

## Usage

In [`source/tier5_handlers/quark_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.cc),
with `<CheckSolution/>` of the eigensolver, each eigenvector is checked on every time slice (abridged, names
shortened):

```cpp
 applyMinusSpatialLaplacian(Lv,laphEigvecs[v],smeared_gauge_field);
 vector<complex<double>> evals=getTimeSlicedInnerProducts(laphEigvecs[v],Lv);
```

and in [`source/tier5_handlers/perambulator_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.cc),
with `<ExtraSolutionChecks/>`, QUDA applies the Dirac operator to the solution and the result is compared with the
source:

```cpp
 MatQuda(sol_checkptr,(void*)(sinkBatchData[iSink].getDataPtr()),&quda_inv_param);
 LaphEnv::compare_latt_fields(sol_check,srcBatchData[iSink]);
```

## Notes

- **`compare_latt_fields` has no tolerance.** It prints "Fields AGREE within $`{d}`$" whatever $`{d}`$ is (a test
  program saw "AGREE within 1" for fields that differ by 1): read the number. It never stops the run.
- **The precision checks cannot fail.** The color contractions, `compare_latt_fields` and other functions compare
  the precision of their fields with `get_cpu_prec_bytes()` or `bytesPerWord()`, which are static members of
  `LattField`: the same value for every field. A field of another precision (possible only through the private
  members of `LattField`) would not be detected.
- **`applyCloverDirac` knows only one action.** It requires `WILSON_CLOVER` and an isotropic action
  (`Current applyCloverDirac only applies for isotropic actions`), uses $`{\kappa}`$ and the space-space
  coefficient $`{c_\mathrm{sw}}`$ only (not `<clovCoeffST>` nor `<Tadpole>`), and builds the linear clover term:
  for an action with `<ExponentialClover>` it is not the operator that QUDA inverts
  ([quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#notes)). No task calls it.
- **`convertSpinBasis` with an unknown name gives zeros** without a message (the transform matrix stays zero). It
  reads and writes the field site by site with a broadcast per site, so it is slow in parallel runs.
- **Upstream comments.** The error messages of `doColorVectorContract` and `doColorCrossProduct` name
  `doColorContract`; a comment writes "sigma[mu,nu] (i/2) [gamma_mu, gamma_nu]" without the equal sign.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph): it first appears in commit
  [2ad84cb](https://github.com/cosmon-collaboration/quda_laph/commit/2ad84cb) (November 2024, "Initial serious
  commit"), with changes in January and April 2025. Unlike most modules of this tier, it is not among the files of
  the first commit, [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c).
- **Conventions of other projects.** No code was copied from another project, but the module follows their
  conventions: the even-odd site order of QDP++, the DeGrand–Rossi matrices of Chroma and QUDA, and QUDA's matrices
  between the spin bases (checked with a test program, [above](#conventions)).
- **Changes in this fork: comments only.** The fork added Doxygen docstrings and one-line comments, in commit
  [5ece2cf](https://github.com/Tag-E/quda_laph/commit/5ece2cf), corrected later, including the marks "the error message here is
  wrong"; the move of the sources into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1),
  changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed and the include paths written the same way, both files are
  identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b). A test program built on the sources
  of tiers 1 to 5 in a serial build checked the Clifford algebra of the matrices, $`{\gamma_5}`$ and
  $`{\sigma_{\mu\nu}}`$, the transform to the Dirac–Pauli basis and its agreement with QUDA's, the Laplacian on plane
  waves with unit links (eigenvalue $`{\sum_k (2 - 2\cos p_k)}`$), the inner products per time slice, the momentum
  phases, `compare_latt_fields`, `convertSpinBasis` with an unknown name, and the refusal of anisotropic actions.
  The operators with neighbours were run on one rank only.
