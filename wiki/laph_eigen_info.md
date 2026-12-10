**[Tier 4: Physics metadata](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata)** · files: [`source/tier4_info/laph_eigen_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/laph_eigen_info.h), [`source/tier4_info/laph_eigen_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/laph_eigen_info.cc)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software. This fork has only
> added comments to it ([details](#origin)).

The class `LaphEigenSolverInfo` holds the parameters of the eigensolver that computes the LapH eigenvectors: the
$`{N_v}`$ lowest eigenvectors of $`{-\Delta}`$, the gauge-covariant Laplacian in the three spatial directions built
from the smeared links, on every time slice. QUDA computes them with a thick-restarted Lanczos method that works on
all time slices at once, optionally accelerated by Chebyshev polynomials. The class is read from
`<LaphEigenSolverInfo>` by the task `SMEAR_QUARK_FIELD`; the number $`{N_v}`$ itself comes from
[`<QuarkLaphSmearingInfo>`](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info#input).

## Overview

### Input

```xml
<LaphEigenSolverInfo>
   <ResidualTolerance>1.0e-12</ResidualTolerance>
   <MaxIterations>200</MaxIterations>
   <KrylovDimension>1024</KrylovDimension>
   <ChebyshevOrder>32</ChebyshevOrder>
   <MaxEigenvalue>12.01</MaxEigenvalue>
   <CutoffEigenvalue>0.085</CutoffEigenvalue>
   <StartingVectorType>equal_components</StartingVectorType>
   <CheckSolution/>
</LaphEigenSolverInfo>
```

| Tag | Meaning | If absent | Checks |
| --- | --- | --- | --- |
| `<ResidualTolerance>` | the tolerance on the residual of the eigenvectors | an error | larger than 0 |
| `<MaxIterations>` | the maximum number of **restarts** of the Lanczos method | an error | at least 4 |
| `<KrylovDimension>` | the size of the Krylov space | an error | at least 6 here; QUDA's 3-D Lanczos requires at least $`{N_v + 6}`$ |
| `<ChebyshevOrder>` | the degree of the Chebyshev polynomial; 1 or less: no acceleration | 1 | below 1 becomes 1 |
| `<MaxEigenvalue>` | $`{L}`$, an upper bound of the spectrum of $`{-\Delta}`$ | 15; required if `<ChebyshevOrder>` is above 1 | at least 12, whenever it is given |
| `<CutoffEigenvalue>` | $`{C}`$, just above the largest eigenvalue wanted | 0.5; required if `<ChebyshevOrder>` is above 1 | from 0.03 to $`{L - 0.9}`$, whenever it is given |
| `<StartingVectorType>` | the starting vector: `equal_components` or `random` | `equal_components` | one of the two |
| `<CheckSolution/>` | a flag: check the eigenvectors on the host afterwards | off | any content: present means on |

- The block must be a direct child of `<Task>` (`Bad XML input: Expected one <LaphEigenSolverInfo> tag`
  otherwise).
- The optional tags are read only if they appear once. Given twice, `<ChebyshevOrder>` and `<StartingVectorType>` keep
  their default; `<MaxEigenvalue>` and `<CutoffEigenvalue>` count as absent, which is an error when Chebyshev
  acceleration is on; `<CheckSolution>` is on.
- Errors give a message followed by the XML of the block: `invalid input parameters in LaphEigenSolverInfo` (for the
  first three tags), `invalid MaxEigenvalue in LaphEigenSolverInfo: should exceed 12`,
  `invalid CutoffEigenvalue in LaphEigenSolverInfo`,
  `when Chebyshev acceleration used, must supply a maximum eigenvalue` (or `a cutoff eigenvalue`),
  `Invalid <StartingVectorType> tag in LaphEigenSolverInfo`. They are exceptions, reported by the main program as
  `Error on Task N: ...`.

### The Chebyshev acceleration

The eigenvalues of $`{A = -\Delta = 6 - H}`$ lie between 0 and 12, since the hopping term $`{H}`$, the sum of the
six parallel transports to the neighbours, has a norm of at most 6.
The wanted part of the spectrum is $`{[0, C]}`$, the unwanted part $`{[C, L]}`$. The banner of the header describes
the method: the map

```math
A \;\to\; 1 - \frac{2\,(A - C)}{L - C}
```

sends the unwanted part to $`{[-1, 1]}`$ and the wanted part above 1, where a Chebyshev polynomial
$`{T_n}`$ of degree $`{n}`$ = `<ChebyshevOrder>` grows fast while it stays between $`{-1}`$ and 1 on the unwanted
part. The lowest eigenvalue of $`{A}`$ becomes the largest, and the gaps between the wanted eigenvalues are spread
out, which speeds up the convergence. QUDA builds the polynomial from the two bounds `a_min` and `a_max` of the
unwanted part.

### From XML to QUDA

`setQudaParam(QudaInvertParam& invParam, QudaEigParam& eigParam, const QuarkSmearingInfo& qsmear)` fills both
structures from scratch (they start from `newQudaInvertParam()` and `newQudaEigParam()`). The operator is QUDA's
Laplacian with `kappa` $`{= 1/6}`$ and mass 0, which is $`{M = 1 - H/6 = -\Delta/6}`$ ($`{H}`$ is the sum of the six
spatial hopping terms): its eigenvalues are those of $`{-\Delta}`$ divided by 6, and so are the Chebyshev bounds.

| Field | Value |
| --- | --- |
| `invParam.dslash_type` | `QUDA_LAPLACE_DSLASH` |
| `invParam.laplace3D` | 3: the direction $`{t}`$ is left out, the Laplacian is spatial |
| `invParam.mass`, `kappa`, `mass_normalization` | 0, $`{1/6}`$, `QUDA_MASS_NORMALIZATION` |
| `invParam.cpu_prec`, `cuda_prec`, `cuda_prec_sloppy`, `cuda_prec_eigensolver` | from [quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info); the eigensolver works in `cuda_prec` |
| `invParam.input_location`, `output_location` | the host |
| `invParam.verbosity` | QUDA's current level ([verbosity_info](https://github.com/Tag-E/quda_laph/wiki/verbosity_info)) |
| `invParam.inv_type`, `tol`, `maxiter`, `reliable_delta` | CG, the tolerance, `<MaxIterations>`, 0.1: the parameters of a solver, which the eigensolver does not need |
| `eigParam.eig_type` | `QUDA_EIG_TR_LANCZOS_3D`: thick-restarted Lanczos on each time slice |
| `eigParam.spectrum` | `QUDA_SPECTRUM_SR_EIG`: the smallest real eigenvalues |
| `eigParam.n_conv`, `n_ev` | $`{N_v}`$, from `QuarkSmearingInfo` |
| `eigParam.n_kr` | `<KrylovDimension>` |
| `eigParam.max_restarts` | `<MaxIterations>` |
| `eigParam.tol` | `<ResidualTolerance>` |
| `eigParam.use_poly_acc`, `poly_deg` | on if `<ChebyshevOrder>` is above 1; the order |
| `eigParam.a_min`, `a_max` | $`{C/6}`$ and $`{L/6}`$ |
| `eigParam.ortho_dim`, `ortho_dim_size_local` | 3 and the local temporal extent: the vectors are orthonormalized on each time slice |
| `eigParam.use_smeared_gauge` | true: the operator uses the smeared links |
| `eigParam.block_size` | 1 |
| `eigParam.require_convergence` | true |
| `eigParam.use_norm_op`, `use_dagger`, `use_pc`, `compute_gamma5`, `compute_svd`, `use_eigen_qr` | false |
| `eigParam.preserve_deflation`, `preserve_evals` | false: nothing is kept on the GPU afterwards |
| `eigParam.n_ev_deflate` | 0 |

The starting vector is not a QUDA parameter: the handler writes it into the first eigenvector before the call
([Usage](#usage)). With `equal_components`, every component of the field is $`{1/(3V)}`$, $`{V}`$ the number of
sites of the lattice; with `random`, the field is zero, and QUDA replaces a zero starting vector by uniform noise from
its own random generator, seeded with a fixed number, so that the result is reproducible.

## Classes and functions

`LaphEigenSolverInfo` is in the namespace `LaphEnv`.

| Member | What it does |
| --- | --- |
| `LaphEigenSolverInfo(const XMLHandler& xml)` | Reads `<LaphEigenSolverInfo>` from `xml` ([Input](#input)). |
| copy constructor, `operator=` | Copy all the values. |
| `getResidualTolerance()`, `getMaximumIterations()`, `getKrylovDimension()`, `getChebyshevOrder()`, `getMaximumEigenvalue()`, `getCutoffEigenvalue()`, `getStartingVectorType()`, `doCheckSolution()` | The values, defaults included. |
| `output(int indent=0)`, `output(XMLHandler&)` | The XML of the values. The three Chebyshev tags are written only if the order is above 1; `<CheckSolution>` is written `true` or `false`. |
| `setQudaParam(invParam, eigParam, qsmear)` | Fills the QUDA parameters ([above](#from-xml-to-quda)). |

The class has no comparison: its values are not stored in the files. The headers of the eigenvector and eigenvalue
files hold the gauge configuration and the two smearings, not the parameters of the solver
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#headers)).

## Usage

The task reads the block, in
[`source/tier6_tasks/task_smear_quark_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_smear_quark_field.cc):

```cpp
 LaphEigenSolverInfo eigsolveinfo(xmltask);
```

and the handler of the LapH eigenvectors sets up QUDA, writes the starting vector and calls the eigensolver, in
[`source/tier5_handlers/quark_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.cc):

```cpp
 QudaInvertParam eig_inv_param;
 QudaEigParam eig_param;
 solver_info.setQudaParam(eig_inv_param,eig_param,*qSmearPtr);
 ...
 if (solver_info.getStartingVectorType()=="equal_components"){
    complex<double> z(1.0/double(FieldNcolor*LayoutInfo::getLatticeNumSites()),0.0);
    setConstantField(laphEigvecs[0],z);}
 else{
    setZeroField(laphEigvecs[0]);}


   // now determine the eigenvectors!!

 eigensolveQuda(h_evecs.data(), h_evals, &eig_param);
```

The eigenvalues that QUDA returns are multiplied by 6 before they are printed (`<PrintEigenvalues/>`) or written to
the eigenvalue file of this fork
([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler)). With `<CheckSolution/>`,
the handler then applies $`{-\Delta}`$ to the eigenvectors on the host and prints, for each time slice, the largest
off-diagonal element $`{|\langle v' | {-\Delta} | v \rangle|}`$ and the eigenvalues, flagging those out of order.

## Notes

- **`<MaxIterations>` counts restarts**, not iterations: each restart of the thick-restarted Lanczos method extends
  the Krylov space up to `<KrylovDimension>` vectors.
- **`<KrylovDimension>` must exceed the number of eigenvectors by at least 6**: the class checks only that it is at
  least 6, and QUDA's 3-D Lanczos stops with `n_kr=... must be greater than n_ev+6=...` otherwise. Upstream's example
  uses 1024 for 768 eigenvectors.
- **The bounds are checked even without Chebyshev.** The banner says that `<MaxEigenvalue>` and
  `<CutoffEigenvalue>` are ignored when `<ChebyshevOrder>` is 1 or less; they are not written to the output then,
  but if given they must still pass their checks.
- **`<CheckSolution>` is a flag.** Its content is not read: `<CheckSolution>false</CheckSolution>` turns the check
  on. Since `output()` writes `<CheckSolution>false</CheckSolution>` when it is off, reading the output back turns it
  on. The output is only printed to the log, so this matters only to someone who copies it into an input file.
- **The solver parameters are not recorded** in the files. Two computations with different tolerances or methods
  give files with the same headers.
- **Upstream comments.** The banner says that a reasonable estimate of the largest eigenvalue is needed; the code
  refuses anything below 12, which is a bound for $`{-\Delta}`$ with unit-norm links. The commented-out lines in
  `setQudaParam` (`use_smeared_gauge` on the inverter, `ortho_block_size`, ...) are upstream's.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his, from July 2024 to January 2025, and so is the boxed banner of the header, which explains the method.
- **Earlier code.** The class comes from the author's earlier LapH software, built on
  [Chroma](https://github.com/JeffersonLab/chroma) and [QDP++](https://github.com/usqcd-software/qdpxx): it is in the
  first commit of upstream, [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), and the
  constructor is still called the "XmlReader constructor", after Chroma's class. The QUDA parameters were written for
  quda_laph. No code of other projects was found in the module.
- **Changes in this fork: comments only.** The fork added Doxygen docstrings and one-line comments, in commit
  [ef9ec0c](https://github.com/Tag-E/quda_laph/commit/ef9ec0c), and corrected them later (the factor 6 concerns the
  Chebyshev bounds; `<MaxIterations>` counts restarts; what `<CheckSolution/>` checks); the move of the sources into
  tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include`
  lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`laph_eigen_info.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/laph_eigen_info.h),
  [`laph_eigen_info.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/laph_eigen_info.cc).
  A test program built on these files in a serial build, with a copy of QUDA's `quda.h`, checked the tags, the
  defaults, every check and its message, the output, and every field set by `setQudaParam`. The normalization of
  QUDA's Laplacian, the starting vector and the condition on `n_kr` were read in the code of QUDA's `develop` branch.
