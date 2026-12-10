**[Tier 2: Data containers and lattice geometry](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry)** · files: [`source/tier2_containers/momenta.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/momenta.h), [`source/tier2_containers/momenta.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/momenta.cc)

> **Origin:** upstream code by Colin Morningstar. This fork has only added comments to it ([details](#origin)).

The struct `Momentum` holds a three-momentum on the lattice as three integers. In this fork it labels the momenta
$`{\mathbf{q}}`$ of the current of the generalized perambulators.

## Overview

On a lattice with periodic boundary conditions in space, a plane wave $`{e^{i \mathbf{p} \cdot \mathbf{X}}}`$ is
single-valued only if each component of the momentum is a multiple of $`{2\pi/L_i}`$, with $`{L_i}`$ the extent of
the lattice in direction $`{i}`$:

```math
p_i = \frac{2\pi}{L_i}\, n_i, \qquad n_i \in \mathbb{Z}.
```

A `Momentum` stores the integers $`{(n_x, n_y, n_z)}`$ in its members `x`, `y` and `z`. The physical momentum, in
lattice units, follows from the extents of [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info),
which may differ between directions. Since $`{n_i}`$ and $`{n_i + L_i}`$ give the same plane wave on the lattice,
two momenta can be the same physical momentum; the struct does not know the lattice, so its users check this.

The struct has a total order, lexicographic in $`{(n_x, n_y, n_z)}`$, built with
[multi_compare](https://github.com/Tag-E/quda_laph/wiki/multi_compare), so that momenta can be keys of a
`std::map` or elements of a `std::set`. It does not fix the sign of the phase: the code that builds phases uses
$`{e^{-i \mathbf{p} \cdot \mathbf{X}}}`$ (see [Usage](#usage)).

## Classes and functions

`Momentum`, in the namespace `LaphEnv`:

| Member | What it does |
| --- | --- |
| `int x, y, z` | The components $`{n_x, n_y, n_z}`$, public. |
| `Momentum()` | A momentum with undefined components: they are not initialised. |
| `Momentum(int px, int py, int pz)` | The momentum $`{(p_x, p_y, p_z)}`$, in units of $`{2\pi/L_i}`$. |
| `Momentum(const Momentum&)`, `operator=` | Copy the three components. |
| `bool operator<(const Momentum&) const` | Lexicographic order: `x` first, then `y`, then `z`. |
| `bool operator==(const Momentum&) const`, `bool operator!=(const Momentum&) const` | Component by component. |
| `std::vector<int> getMomentumVec() const` | The vector `{x, y, z}`. |

## Usage

The momenta of the current of the generalized perambulators
([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler)) are all those with
$`{\mathbf{n}^2 \le q^2_{\max}}`$, where $`{q^2_{\max}}`$ is the optional tag `<InsertionMomentumSquaredMax>` of a
`<ComputationSet>` of the task `LAPH_GENER_PERAMBULATORS` (0, zero momentum only, if absent).
`insertionMomentumList`, in
[`source/tier5_handlers/gen_perambulator_kernels.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_kernels.cc),
lists them. It refuses a $`{q^2_{\max}}`$ for which two momenta of the list would alias on the lattice, and sorts
the list by $`{\mathbf{n}^2}`$ first and by `Momentum::operator<` second, so that the position of a momentum in the
list, its index `iq`, is fixed:

```cpp
std::sort(moms.begin(),moms.end(),[](const Momentum& a, const Momentum& b){
             int a2=a.x*a.x+a.y*a.y+a.z*a.z;
             int b2=b.x*b.x+b.y*b.y+b.z*b.z;
             if (a2!=b2) return a2<b2;
             return a<b;});
```

The index `iq = 0` is therefore always $`{(0,0,0)}`$. The handler writes the list, with each index and its
components, into the header of its files (`<InsertionMomenta>`), and finds the index of a momentum with
`std::find`, which compares with `operator==`. The tables of phases $`{e^{-2\pi i\, n_i X_i / L_i}}`$ of
`InsertionMomentumPhases`, in the same file, are built from the components of each momentum.

Upstream's [field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops) has `makeMomentumPhaseField`, which fills
a `Complex` field with $`{e^{-i \mathbf{p} \cdot \mathbf{X}}}`$ for a `Momentum`; no code calls it.

## Notes

- **The default constructor leaves the components undefined.** Write `Momentum(0,0,0)` for zero momentum.
- **`operator<` does not sort by the size of the momentum.** $`{(-1,0,0)}`$ comes before $`{(0,0,0)}`$. Code that
  wants momenta sorted by their square, like `insertionMomentumList`, sorts by $`{\mathbf{n}^2}`$ itself.
- **Commented-out code.** The header and the `.cc` file keep, commented out, a function `getMomentumRay` (with a
  helper `eval_gcd`), which would have named the direction of a momentum, for example `mom_ray_+00`, by dividing the
  components by their greatest common divisor.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph), in April 2025 (upstream
  commit [ba18458](https://github.com/cosmon-collaboration/quda_laph/commit/ba18458), "Added momenta class"), the
  only upstream commit of these files up to `e74c74b`. The fork's generalized perambulators are its main users.
- **Changes in this fork: comments only.** The fork added a Doxygen docstring and one-line comments, in commit
  [b254471](https://github.com/Tag-E/quda_laph/commit/b254471), and corrected one of them later; the move of the
  sources into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the
  `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`momenta.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/momenta.h),
  [`momenta.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/momenta.cc). The order and
  the comparisons were checked with a test program built on these files.
