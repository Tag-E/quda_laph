**[Tier 4: Physics metadata](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata)** · files: [`source/tier4_info/inverter_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/inverter_info.h), [`source/tier4_info/inverter_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/inverter_info.cc)

> **Origin:** upstream code by Colin Morningstar; one comment quotes QUDA. This fork has given the handler of the
> generalized perambulators access to the class, as the perambulator handler already had, and added comments
> ([details](#origin)).

The class `InverterInfo` chooses the solver with which QUDA inverts the Dirac operator for the perambulators, and
holds its parameters: a Krylov method (CGNE, BiCGStab or GCR) or GCR preconditioned by adaptive multigrid, the
tolerance, the iteration limits and, for the multigrid, the parameters of every level and of an optional deflation
on the coarsest one. The two perambulator tasks read it from `<InverterInfo>`, and `setQudaInvertParam` merges it
with the [quark action](https://github.com/Tag-E/quda_laph/wiki/quark_action_info) into the parameters that QUDA's
solver needs.

## Overview

### The solvers

| `<Name>` | QUDA solver | Method |
| --- | --- | --- |
| `CGNE` | `QUDA_CGNE_INVERTER` | conjugate gradient on the normal error equations: $`{M M^\dagger u = b}`$, then $`{x = M^\dagger u}`$ |
| `BICGSTAB` | `QUDA_BICGSTAB_INVERTER` | stabilized biconjugate gradient |
| `GCR` | `QUDA_GCR_INVERTER` | generalized conjugate residual, restarted |
| `GCR_MULTIGRID` | `QUDA_GCR_INVERTER` preconditioned by `QUDA_MG_INVERTER` | GCR with adaptive multigrid ([below](#the-multigrid-solver)) |

All of them solve $`{M x = b}`$ (`QUDA_MAT_SOLUTION`) through the even-odd preconditioned system
(`QUDA_DIRECT_PC_SOLVE`, `QUDA_MATPC_EVEN_EVEN`): QUDA prepares the source, solves on the even sites and rebuilds the
solution on all sites. They work in mixed precision: the iterations run in the sloppy precision of
[quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info) and the residual is recomputed in full precision when
it has dropped by the factor `<ReliableDelta>` (`<RestartDelta>` for GCR). The tolerance applies to the relative
residual $`{|r|/|b|}`$; QUDA computes the true residual at the end (`compute_true_res`). As the banner of the header
explains, a tolerance reached on the preconditioned system can mean a residual a few times larger on the full one.

### Input

```xml
<InverterInfo>
   <Name>GCR</Name>
   <Tolerance>1.0e-10</Tolerance>
   <MaxIterations>5000</MaxIterations>
   <NKrylov>16</NKrylov>
   <RestartDelta>1.0e-4</RestartDelta>
</InverterInfo>
```

Only `<Name>` is required; the other tags take these defaults:

| Tag | `CGNE` | `BICGSTAB` | `GCR` | Field of `QudaInvertParam` |
| --- | --- | --- | --- | --- |
| `<Tolerance>` | `1e-10` | `1e-10` | `1e-10` | `tol` |
| `<MaxIterations>` | 10000 | 6000 | 5000 | `maxiter` |
| `<ReliableDelta>` | 0.01 | 0.01 | | `reliable_delta` |
| `<NKrylov>` | | | 16 | `gcrNkrylov`: the size of the Krylov space before a restart |
| `<RestartDelta>` | | | `1e-4` | `reliable_delta` |

- `<InverterInfo>` may be anywhere inside `<QuarkPerambulatorInfo>`, but only once: the constructor searches the
  whole tree it is given. An unknown name gives `Unsupported name in InverterInfo`, followed by the XML.
- **A wrong value is not an error.** The optional tags are read with the "QL" functions of
  [utils](https://github.com/Tag-E/quda_laph/wiki/utils#ql-parameter-vectors): a value that cannot be read, an empty
  tag or a tag given twice silently gives the default. For example `<MaxIterations>1e4</MaxIterations>` (not an
  integer) means 5000 for GCR. The output of the class in the log (`Inverter Info:`) shows the values actually used.

The other fields that the simple solvers set: `cpu_prec`, `cuda_prec` and the sloppy precisions from
[quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info) (`cuda_prec_eigensolver` in full precision), the input
and output on the host, `verbosity` from QUDA's current level, `dagger` off, `pipeline` 0, `preserve_source` off, and
those of the [quark action](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#from-xml-to-quda).

### The multigrid solver

Adaptive multigrid builds, from near-null vectors of the Dirac operator, a coarse version of it on a blocked lattice,
and uses the solution there to precondition the outer GCR on the fine lattice; with more levels the construction is
repeated. The two boxed banners of the files explain the method, the set-up and the cycle in detail. The input:

```xml
<InverterInfo>
   <Name>GCR_MULTIGRID</Name>
   <Tolerance>1.0e-12</Tolerance>
   <MaxIterations>2000</MaxIterations>
   <NKrylov>24</NKrylov>
   <MGPreconditioner>
      <NumLevels>2</NumLevels>
      <Level0>
         <XYZTBlockExtents>8 4 4 6</XYZTBlockExtents>
         <NullSpaceDim>S</NullSpaceDim>
         <NullSpaceSolveSteps>500</NullSpaceSolveSteps>
         <CoarseSolverTolerance>0.25</CoarseSolverTolerance>
         <CoarseSolverMaxIterations>50</CoarseSolverMaxIterations>
         <NumPreSmooth>0</NumPreSmooth>
         <NumPostSmooth>8</NumPostSmooth>
      </Level0>
      <Level1>
         <CoarseSolverTolerance>0.1</CoarseSolverTolerance>
         <CoarseSolverMaxIterations>50</CoarseSolverMaxIterations>
         <TRLMDeflation>
            <NumVectors>1024</NumVectors>
            <Tolerance>1.0e-06</Tolerance>
            <MaxIterations>200</MaxIterations>
            <ChebyshevOrder>16</ChebyshevOrder>
            <CutoffEigenvalue>0.1</CutoffEigenvalue>
         </TRLMDeflation>
      </Level1>
      <RunVerify>false</RunVerify>
   </MGPreconditioner>
</InverterInfo>
```

(shortened from upstream's sample input
[`aux/input_perambulators_E250.xml`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/aux/input_perambulators_E250.xml),
for a $`{96^3 \times 192}`$ lattice). All the tags but `<Name>` are optional, read as above with the QL functions;
`<MGPreconditioner>` is a child of `<InverterInfo>`, and
the `<LevelN>` blocks are children of `<MGPreconditioner>`, numbered from 0, the finest.

| Tag | Default | Meaning |
| --- | --- | --- |
| `<Tolerance>`, `<MaxIterations>` | `1e-11`, 200 | of the outer GCR |
| `<NKrylov>`, `<RestartDelta>` | 24, `1e-4` | of the outer GCR |
| `<NumLevels>` | 2 | the number of levels, 2 to 4 |
| **Each level but the coarsest** | | |
| `<XYZTBlockExtents>` | [computed](#the-blocks) | four integers: the size of a block in x, y, z, t, in sites of this level |
| `<NullSpaceDim>` | `S` | `S` for 24 near-null vectors, `L` for 32 |
| `<NullSpaceSolveSteps>` | 500 | the iterations of the set-up solver for each near-null vector |
| `<CoarseSolverTolerance>`, `<CoarseSolverMaxIterations>` | 0.25, 50 | of the solver on this level; not used for `<Level0>` ([Notes](#notes)) |
| `<NumPreSmooth>`, `<NumPostSmooth>` | 0, 4 | the smoothing iterations before and after the coarse correction |
| **The coarsest level** | | |
| `<CoarseSolverTolerance>`, `<CoarseSolverMaxIterations>` | 0.25, 50 | of the solver on this level |
| `<TRLMDeflation>` | absent: no deflation | deflate the solver of this level with its low modes; `<TRLMDeflation/>` uses the defaults below |
| `<NumVectors>` | 128 | the number of deflation vectors |
| `<Tolerance>`, `<MaxIterations>` | `1e-6`, 100 | of the eigensolver (thick-restarted Lanczos; the iterations are restarts) |
| `<ChebyshevOrder>`, `<CutoffEigenvalue>` | 8, 0.1 | its Chebyshev acceleration (on if the order is above 1) and the bound of the unwanted spectrum |
| **Whole preconditioner** | | |
| `<LoadNullVectors>` | `false` | `true` would load the near-null vectors instead of computing them |
| `<GenerateAllLevels>` | `true` | generate the near-null vectors on every level, not only on the finest |
| `<PreOrthoNullVectors>`, `<PostOrthoNullVectors>` | `true`, `true` | orthonormalize the near-null vectors before and after the set-up |
| `<RunVerify>` | `true` | check the multigrid set-up (costs time; the banner recommends it for first runs) |
| `<Verbosity>` | `none` | of QUDA's multigrid: `none`, `low`, `medium` or `med`, `high` or `full` |

Errors, all exceptions reported by the main program: `Unsupported number of levels in MultiGrid inverter`,
`Invalid level 0 block extents 5 4 4 4 in MultiGrid inverter: 24 not divisible by 5` (or
`Block volume 2048 outside range 4-1024`), `Deflation only allowed on coarsest level`, and for a `<Verbosity>` or
`<NullSpaceDim>` outside the list `Invalid QL enum read: Not one of the allowed selections`. When the handler sets the
solver up, a sloppy precision other than single stops the run with
`Multigrid preconditioner only supports sloppy single precision`.

#### The blocks

The block extents of a level must divide the extents of the sublattice of one rank on that level, and the block
volume must lie between 4 and 1024. If `<XYZTBlockExtents>` is absent, the class proposes blocks: it splits each
local extent into prime factors and hands them out direction by direction (x, y, z, t, x, ...), as long as no block
extent exceeds 8 and the block volume stays at most 864; a direction whose next factor does not fit receives no
more. The next level starts from the coarse extents, the local extents divided by the blocks. A test program gave:

| Local extents | Proposed blocks | Coarse extents |
| --- | --- | --- |
| 24 24 24 48 | 8 4 4 4 | 3 6 6 12 |
| 16 16 16 32 | 8 4 4 4 | 2 4 4 8 |
| 12 12 12 24 | 4 4 4 8 | 3 3 3 3 |
| 6 6 6 12 | 6 6 6 4 | 1 1 1 3 |
| 3 6 6 12 (a second level) | 3 6 6 4 | 1 1 1 3 |

The blocks depend on the extents of a rank, hence on `-npartitions`.

#### From XML to QUDA

`setQudaInvertParam` sets the outer solver in `invParam` and fills three structures kept inside the object: the
parameters of the operator of the multigrid (`mg_inv_param`), those of the multigrid itself (`mg_param`) and those of
the deflation (`coarse_deflate_param`).

| Where | Values |
| --- | --- |
| outer solver | GCR with `inv_type_precondition` `QUDA_MG_INVERTER`; `tol`, `maxiter`, `gcrNkrylov`, `reliable_delta` from the input; sloppy precision single (required), `cuda_prec_precondition` half; `verbosity_precondition` from `<Verbosity>`; `preconditioner` empty until the handler creates the multigrid |
| operator of the multigrid | the [quark action](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#from-xml-to-quda) (with `clover_exponential`), in the DeGrand-Rossi basis, which QUDA's multigrid needs; GCR, `QUDA_DIRECT_SOLVE`, the tolerance and limits of the outer solver, `reliable_delta` 0.01 |
| set-up of each level | CGNR, one pass, tolerance $`{10^{-10}}`$ so that it runs `<NullSpaceSolveSteps>` iterations; 24 or 32 vectors in half precision; spin blocks of 2 on the finest level, 1 below; aggregation, block orthonormalization in two passes |
| solver of each coarse level | GCR, on the coarsest level communication-avoiding GCR (Chebyshev basis of size 4); tolerance and limit from the input; `QUDA_MATPC_SOLUTION` |
| smoother | communication-avoiding GCR, power basis, `QUDA_DIRECT_PC_SOLVE`, tolerance $`{10^{-6}}`$ so that it runs its iterations; `<NumPreSmooth>`, `<NumPostSmooth>`, $`{\omega = 1}`$ |
| cycle | recursive, on the GPU, global reductions, verbosity from `<Verbosity>` |
| deflation (coarsest level) | thick-restarted Lanczos on the normal operator, smallest eigenvalues; $`{N+1}`$ wanted and converged vectors and a Krylov space of $`{3N/2}`$ for $`{N}`$ = `<NumVectors>`, $`{N}`$ used to deflate; tolerance and restarts from the input; Chebyshev bounds `<CutoffEigenvalue>` and a maximum found by power iterations; convergence not required |

The verbosity maps as in [verbosity_info](https://github.com/Tag-E/quda_laph/wiki/verbosity_info): `none` to
`QUDA_SILENT`, `low` to `QUDA_SUMMARIZE`, `medium` to `QUDA_VERBOSE`, `high` to `QUDA_DEBUG_VERBOSE`.

#### Who creates the multigrid

The class only prepares the parameters. The perambulator handlers, which are friends of the class, call QUDA's
`newMultigridQuda` with the `mg_param` kept inside their copy of the `InverterInfo`, put the result into
`invParam.preconditioner`, and destroy it with `destroyMultigridQuda` when they are cleared. A copy of an
`InverterInfo` has no multigrid parameters until `setQudaInvertParam` is called on it, and a new call replaces them:
the pointers inside `mg_param` (to `mg_inv_param` and to the deflation parameters) are valid only as long as the
object that made them, and until its next call.
QUDA's multigrid keeps a reference to `mg_param` until it is destroyed, and reads it while it is destroyed
(`MG::~MG`), so the `InverterInfo` must outlive it: the handlers destroy the multigrid before they delete their
`InverterInfo`, in `clear()` and in `setInverter`, which replaces it. (Upstream's handlers deleted the `InverterInfo`
first, so QUDA read freed memory at the end of every task with the multigrid solver; this fork changed the order,
[perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#changes-in-this-fork-to-perambulatorhandler).)

## Classes and functions

`InverterInfo` is in the namespace `LaphEnv`.

| Member | What it does |
| --- | --- |
| `InverterInfo(const XMLHandler& xml)` | Reads the unique `<InverterInfo>` found anywhere in `xml` ([Input](#input)). |
| copy constructor, `operator=` | Copy the values, not the multigrid parameters. |
| `getName()` | The name of the solver. |
| `getMaxIterations()` | `<MaxIterations>` (of the outer solver). |
| `bool operator==(rhs)`, `checkEqual(rhs)` | Compare all values (reals within $`{10^{-12}}`$); `checkEqual` throws `std::invalid_argument("InverterInfo contents do not match")`. Not used: the solver is not recorded in the files. |
| `output(int indent=0)`, `output(XMLHandler&)` | The XML of the values, every default included; it goes to the log. |
| `setQudaInvertParam(QudaInvertParam& invParam, const QuarkActionInfo& action)` | Starts from `newQudaInvertParam()`, sets the operator from `action`, then the solver ([above](#the-solvers)). |

The class keeps its values in three vectors, as
[quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#the-values-in-the-class) does:
`svalues[0]` is the name; `ivalues` holds the integers, booleans (0 or 1) and choices (their position in the list),
`rvalues` the reals, both in the order in which the tags are read, so that the multigrid vectors grow with the number
of levels and with the deflation. `QudaMGInfo`, a private structure, holds the three multigrid structures.

## Usage

The perambulator tasks read the block, in
[`source/tier6_tasks/task_quark_perambulators.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_quark_perambulators.cc):

```cpp
 InverterInfo invinfo(xmlr);
```

The handler keeps its own copy and sets the solver up, in
[`source/tier5_handlers/perambulator_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.cc):

```cpp
    invertPtr = new InverterInfo(invinfo);
 ...
 invertPtr->setQudaInvertParam(quda_inv_param,*qactionPtr);
```

then creates the multigrid before the first solve:

```cpp
 if (invertPtr->getName()=="GCR_MULTIGRID"){
    if (invertPtr->QudaMGInfoPtr){
       if (preconditioner){
          destroyMultigridQuda(preconditioner);}
       printLaph("Initializing the fabulous Multigrid preconditioner!");
       preconditioner=newMultigridQuda(&invertPtr->QudaMGInfoPtr->mg_param);
       invParam.preconditioner=preconditioner;
```

After each batch of solves it compares the iteration count with the limit:

```cpp
       if (!((quda_inv_param.iter>0)&&(quda_inv_param.iter<int(invertPtr->getMaxIterations())))){
          printLaph("\n\nSome inversions in this batch FAILED to converge before max iteration reached");
```

The handler of the generalized perambulators does the same
([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler)).

## Notes

- **The defaults are those of the code, not of the banners.** The banners give `<RestartDelta>` 0.01 for GCR (the
  code: $`{10^{-4}}`$), `<RunVerify>false</RunVerify>` (the code: `true`), `low` as the default verbosity of the
  multigrid (the banner of the `.cc` file; that of the header and the code say `none`), and 200 or 100 iterations for
  the deflation (the code: 100). The banners of the `.cc` file also call the tag `<InvertInfo>`; it is
  `<InverterInfo>`.
- **Silent defaults.** Besides the QL functions ([Input](#input)), two `<TRLMDeflation>` blocks on the coarsest level
  mean no deflation, and `<XYZTBlockExtents>` with fewer than four integers keeps the proposed blocks.
- **The solver is not recorded.** `InverterInfo` is not written into the headers of the perambulator files; the log
  of the run is the only record of the solver used.
- **The coarse-solver values of `<Level0>` have no effect.** QUDA takes the solver of level $`{L}`$ from the entries
  $`{L}`$ of `coarse_solver_tol` and `coarse_solver_maxiter`, while level 0 is solved by the outer GCR; the class
  stores the values of `<LevelN>` at entry $`{N}`$. So `<CoarseSolverTolerance>` and `<CoarseSolverMaxIterations>` of
  `<LevelN>` set the solver on level $`{N}`$, and those of `<Level0>` are ignored, although the banners present them
  as parameters of the next coarser level (read in QUDA's `lib/multigrid.cpp`, not run).
- **A batch at the limit counts as failed.** The handler takes `iter < MaxIterations` as success. With several sources
  per solve (the default, `<UseMultiSrcInverter>`), a batch that needs exactly the last allowed iteration is reported
  as failed, and only the solutions whose own residual is above the tolerance are not written; with one source per
  solve, such a solution is not written.
- **The proposed blocks are smaller than the limit.** The comments of `do_blocking` speak of QUDA's limit of 1024 for
  the block volume; the proposal stops at 864, while `<XYZTBlockExtents>` may go up to 1024. `factorize`, which
  serves the proposal, refuses extents above 1024 (`Cannot factorize for value > 1024`).
- **The written verbosity.** `med` and `full` are written back as `medium` and `high`, the same levels.
- **Friends.** Besides the perambulator handlers, the class befriends `QuarkHandler`, the handler of the quark
  sources and sinks of stochastic LapH, whose files upstream deleted in June 2025.
- **Upstream comments.** The comment block on `solution_type` and `solve_type` in the `.cc` file is QUDA's
  ([Origin](#origin)); it lists the cases that QUDA supports, of which quda_laph uses `MAT` with `DIRECT_PC`. The
  commented-out alternatives (`QUDA_CGNR_INVERTER` for the coarse solver with the remark `CHOICE HERE ????`,
  `QUDA_CA_CGNR_INVERTER` for the smoother) are upstream's.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his, from July 2024 (a first version, in `testing/`) to May 2025 (the reliable and restart deltas were made inputs,
  and the CG solver became CGNE, in May 2025), and so are the boxed banners, which explain the solvers and the
  multigrid.
- **Earlier code.** A first version of the class, with the author's notes on the fields of QUDA's
  `QudaInvertParam` and on the set-up of its multigrid (`testing/help_QudaInvertParam.txt`,
  `testing/help_Multigrid.txt`), is in the first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), in `testing/`; the class was written
  for QUDA. Code of other projects: the comment block on `solution_type` and `solve_type` in the `.cc` file is the
  comment of QUDA's `lib/solve.cpp`, and the definitions of the enums quoted below it are QUDA's `enum_quda.h`
  ([QUDA](https://github.com/lattice/quda)).
- **Changes in this fork.**
  - *`friend class GenPerambulatorHandler;`* in the header (commit
    [49eb768](https://github.com/Tag-E/quda_laph/commit/49eb768), September 2026, which added the generalized
    perambulators; its title says that it was written with Claude and not yet revised). Why: the handler of the
    generalized perambulators sets up the multigrid exactly as the perambulator handler does, through the private
    `QudaMGInfoPtr`; the line gives it the same access, and changes nothing else. Checked with a syntax check of
    `perambulator_handler.cc` against QUDA's headers: without the friend lines of this class and of
    [quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info), exactly the uses of `QudaMGInfoPtr` and of
    `QudaInfo::clover_on_device` in `GenPerambulatorHandler` fail to compile, and with them no error is reported in
    the files of quda_laph (QUDA's own headers give their usual errors under this host check).
  - *Comments*: Doxygen docstrings and one-line comments, in commit
    [bb7eee9](https://github.com/Tag-E/quda_laph/commit/bb7eee9), corrected later (CGNE works on the normal *error*
    equations); the move of the sources into tier folders,
    [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, the `.cc` file is identical to that of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based, and the
  header differs only by the friend line:
  [`inverter_info.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/inverter_info.h),
  [`inverter_info.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/inverter_info.cc).
  A test program built on these files in a serial build, with a copy of QUDA's `quda.h`, checked the four solvers,
  the defaults, the silent defaults, the errors, the proposed and checked blocks, the layout of the values for two
  and three levels with and without deflation, the output and its round trip, and every field of the outer solver,
  of the multigrid and of the deflation; the meaning of these fields was read in QUDA's code, not run.
