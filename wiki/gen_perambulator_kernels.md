**[Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)** · files: [`source/tier5_handlers/gen_perambulator_kernels.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_kernels.h), [`source/tier5_handlers/gen_perambulator_kernels.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_kernels.cc)

> **Origin:** written for this fork; not part of upstream quda_laph. Its validation is ongoing
> ([details](#origin)).

The host kernels of the contraction of the generalized perambulators: the momenta of the current, the phases
$`{e^{-i q\cdot x}}`$, the extraction of time slices, the contraction of the two legs on one time slice, the
assembly of the records, and the MPI sums. The handler of the generalized perambulators,
[perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#genperambulatorhandler), calls
them; the GPU version of the contraction, [gen_perambulator_gpu](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_gpu),
reuses all of them except the matrix product. They need no GPU and no QUDA (except QUDA's host timer, through
[stop_watch](https://github.com/Tag-E/quda_laph/wiki/stop_watch)), so they can be tested on any machine.

## Overview

### What is contracted

The method is described on [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#the-method)
and [Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH#generalized-perambulators).
On an insertion time slice $`{t}`$, with the sink-leg solutions $`{B_a}`$ ($`{a = (s'-1)N_\mathrm{ev} + n}`$, $`{4N_\mathrm{ev}}`$
of them) and a batch of source-leg solutions $`{F_b}`$, the kernels compute for every momentum $`{q}`$ and every spin
matrix $`{M_g}`$ (in the handler, $`{M_g = P\Gamma_g}`$ with $`{P = \gamma_5}`$)

```math
C_{g,q}[a,b] = \sum_{\vec x \in t} B_a(x)^\dagger\, e^{-i q\cdot x}\, M_g\, F_b(x),
```

summed over color and spin, over the sites of the rank only; the caller adds the ranks. The phase multiplies the
side that is not conjugated, so it enters as $`{e^{-iq\cdot x}}`$ itself.

### The spin-resolved contraction

Done directly, this is one complex matrix product (zgemm) per slice, momentum and $`{\Gamma}`$, with inner dimension
$`{12V}`$ ($`{V}`$ sites of the slice on the rank). The kernels instead leave the two spin indices open:

```math
C_{g,q}[a,b] = \sum_{s',s} (M_g)_{s's}\, D_q[(a,s'),(b,s)], \qquad
D_q[(a,s'),(b,s)] = \sum_{\vec x,c} B_a(x)_{s'c}^*\, e^{-iq\cdot x}\, F_b(x)_{sc}.
```

$`{D_q}`$ is **one** matrix product per slice and momentum, $`{(4N_a) \times (4 n_b)}`$ with inner dimension $`{3V}`$, for
all the $`{\Gamma}`$ together; each $`{M_g}`$ of the default list has one non-zero entry per row, so the projection on
the 16 matrices costs a few operations per $`{(a,b)}`$. For the 16 matrices this is 4 times fewer floating-point
operations than one product per $`{\Gamma}`$, and the large sink-leg matrix is read once per momentum instead of 16
times. The matrix products are about all of the work: $`{8 \cdot 4N_a \cdot 4n_b \cdot 3V \cdot N_q}`$ real operations
per slice and batch, which the timers count (`zgemm_flops`).

### Spin-split slices

For the product to be a plain zgemm, the solutions are stored "spin-split": `extractTimeSliceSpinSplit` copies the
time slice of a color-spin field to

```math
\mathrm{out}[\,s \cdot 3V + 3p + c\,] = \mathrm{field}(p)_{s,c},
```

a column-major $`{3V \times 4}`$ matrix whose column $`{s}`$ holds spin $`{s}`$ of the whole slice; $`{p}`$ is the
position of the site in the *extraction order*. Fields stored one after the other form the $`{3V \times 4n}`$ matrices
that the zgemm takes, column $`{4j + s}`$ for field $`{j}`$. Single-precision fields are converted to double.

The extraction order follows the even-odd layout of [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info):
in a local time slice, the sites of each parity are contiguous. `timeSliceSiteRanges` returns the two ranges, one per
parity, with the same arithmetic as the sources of the perambulators; the extraction order is the first range, then
the second.

### Momentum phases

The momenta of the current are all integer vectors $`{n}`$ with $`{n^2 \le q^2_\mathrm{max}}`$, $`{q_i = 2\pi n_i/L_i}`$
(`insertionMomentumList`). Their order defines the momentum index $`{i_q}`$ of the records: increasing $`{n^2}`$, then
lexicographic in $`{(n_x, n_y, n_z)}`$, so $`{i_q = 0}`$ is always $`{(0,0,0)}`$. Their number is 1, 7, 19, 27, 33, 57, 81
for $`{q^2_\mathrm{max} = 0, \dots, 6}`$, and the list is symmetric under $`{n \to -n}`$. Two momenta of the list must
not be the same on the lattice ($`{n_i}`$ and $`{n_i - L_i}`$ give the same phase): with
$`{n_\mathrm{max} = \lfloor\sqrt{q^2_\mathrm{max}}\rfloor}`$, the run stops unless $`{2n_\mathrm{max} < L_i}`$ in
every direction (`... would alias ...`).

The phase at the site with global coordinates $`{(X,Y,Z)}`$ is

```math
e^{-iq\cdot x} = \exp\!\left(-2\pi i\left(\frac{n_x X}{L_x} + \frac{n_y Y}{L_y} + \frac{n_z Z}{L_z}\right)\right),
```

the convention of `makeMomentumPhaseField` of [field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops), and the
global origin is the lattice site 0. `InsertionMomentumPhases` stores, for each momentum, one table per direction
(the products $`{n_i X_i}`$ reduced modulo $`{L_i}`$ in integers first, so that $`{q = 0}`$ gives exactly 1), and finds
which site sits at each position of the extraction order by running the layout routine itself
(`LayoutInfo::lexico_to_evenodd`) on the list of site indices, so the phases and the extracted fields always refer to
the same sites.

### Records and sums

`assembleGenPerambRecord` makes one record from the contracted sums: for sink spin $`{a}`$ it takes the sink-leg column
of the $`{\gamma_5}`$ partner $`{a'}`$ ($`{a' = a+2}`$ for $`{a = 1,2}`$, $`{a-2}`$ for $`{a = 3,4}`$) and the sign
$`{\varepsilon_{a'}}`$ of $`{\gamma_4}`$ ($`{+1}`$ for spins 1, 2, $`{-1}`$ for 3, 4):

```math
\mathrm{rec}[\,i_q N_\mathrm{ev} + n\,] = r^2\, \varepsilon_{a'}\, C_{g,q}[(a'-1)N_\mathrm{ev} + n,\ b],
```

which is $`{[J_\Gamma(t_f,t,t_i;q)\,\gamma_4]_{ab}^{nk}}`$ ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#the-method)).
`allreduceSumInPlace` sums an array over the ranks with `MPI_Allreduce` on `MPI_COMM_WORLD`, in pieces of at most
$`{2^{28}}`$ complex numbers, so that the count of a call fits an `int`; `minMaxOverRanks` gives the smallest and the
largest value of a timer over the ranks. Both are collective, and do nothing in a serial build.

### Threads

The zgemm runs in the host BLAS (`HOSTCBLAS`), which may use several threads (OpenBLAS: `OPENBLAS_NUM_THREADS`). The
loops of the phase multiplication and of the projection are shared among OpenMP threads when OpenMP is enabled;
`hostThreadingInfo()` prints, for the log, the number of OpenMP threads and, with OpenBLAS's own `cblas.h`, the
number of BLAS threads (otherwise it says that it is unknown).

## Classes and functions

Everything is in the namespace `LaphEnv`.

| Function or class | What it does |
| --- | --- |
| `std::vector<Momentum> insertionMomentumList(int q2max)` | The momenta of the current, in canonical order; stops the run if `q2max` < 0 or if they alias. Needs the lattice layout. |
| `void timeSliceSiteRanges(int tloc, int& start1, int& n1, int& start2, int& n2)` | The two site ranges of local time slice `tloc`. |
| `void extractTimeSliceSpinSplit(dcmplx* out, const LattField& f, int tloc)` | Copies a slice, spin-split, in double precision ([above](#spin-split-slices)); `f` must be a color-spin field. |
| `class InsertionMomentumPhases(momenta)` | The phase tables of this rank; `numMomenta()`, `getMomentum(iq)`, `isZeroMomentum(iq)`, `sliceSpatialIndices(tloc)` (the spatial index of the site at each extraction position), `slicePhases(iq, indices, ph)`. |
| `struct SpinMatrixEntries(m)` | The non-zero entries (row, column, value) of a row-major $`{4 \times 4}`$ matrix. |
| `struct ContractionTimers` | Seconds of the parts (`phase`, `zgemm`, `project`, `transfer` for the GPU copies) and `zgemm_flops`; `add()` sums two. |
| `void projectSpinMatrices(D, nq, Na, nb, PG, out, qstride, gstride)` | $`{C_g = \sum (M_g)_{s's} D[(a,s'),(b,s)]}`$ for `nq` momentum blocks of $`{D}`$; the output blocks are overwritten. |
| `void contractTimeSliceAllMomenta(Bs, Na, Fs, nb, V, phases, indices, PG, out, work..., timers)` | The host contraction of one slice for all momenta and matrices: phases, one `cblas_zgemm` per momentum, projection. |
| `void assembleGenPerambRecord(Cg, qstride, nQ, nev, b, a, scale, rec)` | One record ([above](#records-and-sums)). |
| `void allreduceSumInPlace(dcmplx* data, size_t n)`, `void minMaxOverRanks(double v, double& lo, double& hi)` | MPI sum in pieces; min and max over the ranks. |
| `std::string hostThreadingInfo()` | OpenMP and OpenBLAS threads, for the log. |

## Usage

In [`source/tier5_handlers/perambulator_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.cc),
the sink leg is kept spin-split as it is inverted (`computeSinkLeg`), and each batch of the source leg is contracted
on the slices of the rank and summed over the ranks (`contractAndWrite`):

```cpp
       contractTimeSliceAllMomenta(Bslice.data(),Na,Fslice.data(),nbk,V,*momPhases,
                                   sliceSites.at(tg),PG,res.data()+size_t(jt)*tblk,
                                   workF,workD,workPh,&parttimes);
 ...
    allreduceSumInPlace(res.data(),nres);
 ...
                assembleGenPerambRecord(Cg,blk,nMoms,nEigs,b,snkspin,scale,rec);
```

## Notes

- **Momentum conservation.** With the sign $`{e^{-iq\cdot x}}`$ at the current and hadron interpolators
  $`{O(p) = \sum_x e^{-ip\cdot x} O(x)}`$ at the sink (and their conjugates at the source), the record of momentum
  $`{q}`$ contributes to $`{p_f = p_i - q}`$; take the record of $`{-q}`$ for $`{p_f = p_i + q}`$.
- **Global coordinates.** The phases use the global coordinates of the sites, with the origin at lattice site 0;
  the same convention must be used when the records are combined with hadron momenta. Putting the origin at the site $`{d}`$
  (coordinates $`{x - d}`$) multiplies a record by $`{e^{iq\cdot d}}`$, which cancels in a correlation function built
  with one origin throughout.
- **Load balance.** Only the ranks that hold an insertion time slice contract it; with ranks split in time, the
  others wait in the MPI sum. The timing report prints the minimum and maximum over the ranks for this reason. A
  split in space spreads the slices over all the ranks.
- **The MPI sums use `MPI_COMM_WORLD`**, as the other collective functions of quda_laph do
  ([utils](https://github.com/Tag-E/quda_laph/wiki/utils)).

## Origin

- **Author.** Written for this fork by its maintainer, [Tag-E](https://github.com/Tag-E); it is not part of
  upstream quda_laph.
- **Commits.** [5bec64d](https://github.com/Tag-E/quda_laph/commit/5bec64d) (December 2026) created the module with
  the momentum projection, moving the slice ranges out of `perambulator_handler.cc` (where they were
  `time_slice_site_ranges`) and replacing the per-$`{\Gamma}`$ contraction by the spin-resolved one;
  [305cc6c](https://github.com/Tag-E/quda_laph/commit/305cc6c) separated the projection (`projectSpinMatrices`) for the
  GPU version and added the timers; [f8eecd2](https://github.com/Tag-E/quda_laph/commit/f8eecd2) ("Fix review findings
  ...") corrected comments; the move into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1),
  changed the include paths.
- **Why.** To project the generalized perambulators onto the momenta of the current (the open spatial index $`{x}`$,
  $`{L^3}`$ values, would be far too large to store), at a contraction cost that stays small next to the inversions.
- **How this was checked.**
  - *When it was written* (recorded in the design note of 5bec64d, [Development](https://github.com/Tag-E/quda_laph/wiki/Development#the-forks-design-notes)): a host test of the kernels on
    emulated MPI ranks against a brute-force sum in global coordinates, against the earlier per-$`{\Gamma}`$ kernel
    at $`{q = 0}`$, against `makeMomentumPhaseField`, with column chunks, and of the record assembly; differences of
    order $`{10^{-13}}`$, and a control with the opposite phase sign failing.
  - *For these pages*, a test program built on the sources of tiers 1 to 5 checked again: the momentum lists and
    the aliasing errors; the slice ranges and the spin-split extraction against an independent model of the layout,
    on emulated ranks of four decompositions (odd local extents, both start parities); the phases against a direct
    formula and against `makeMomentumPhaseField`; the contraction summed over the emulated ranks against a
    brute-force sum (relative differences below $`{10^{-12}}`$); the projection, the record assembly and the flop
    count. It also ran the whole handler on a toy lattice, where every record agreed with the definition
    ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#validation)). Deliberate
    changes to copies of the kernels (phase sign, conjugation, strides, the sign $`{\varepsilon}`$, the parity of the
    slices, the aliasing bound, the rank offset of the phases) were each caught by the tests. The MPI functions were
    read, not run with several processes.
  - *On the cluster*: the generalized perambulators, with momenta up to $`{q^2_\mathrm{max} = 6}`$, have been computed
    and the runs complete; their values have not yet been checked against another code or a physical quantity.
