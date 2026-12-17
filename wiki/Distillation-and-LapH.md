The method that quda_laph implements, its conventions, and where each part sits in the code: the LapH smearing of the
quarks, the perambulators, the generalized perambulators added by this fork, and the stochastic variant, whose classes
exist but which no task uses. The pages of the modules give the details; this page gives the physics and the
conventions they share.

## LapH smearing

The quark fields of the hadron operators are smeared with the **Laplacian-Heaviside** (LapH) projector
(M. Peardon et al., Phys. Rev. D 80, 054506 (2009)). On each time slice $`{t}`$, let $`{\Delta}`$ be the
gauge-covariant spatial Laplacian built from a smeared gauge field $`{\tilde U}`$:

```math
(-\Delta\,\psi)(\vec x) = 6\,\psi(\vec x) - \sum_{k=1}^{3}\left[\tilde U_k(\vec x)\,\psi(\vec x + \hat k) + \tilde U_k^\dagger(\vec x - \hat k)\,\psi(\vec x - \hat k)\right].
```

Its eigenvectors $`{v_n(t)}`$, with the $`{N_\mathrm{ev}}`$ smallest eigenvalues $`{\lambda_n(t)}`$ of $`{-\Delta}`$, are
the columns of a matrix $`{V(t)}`$ (color and space by $`{N_\mathrm{ev}}`$), and the smearing operator is the projector
$`{\mathcal S(t) = V(t)V^\dagger(t)}`$ onto them. It acts on color and space only, not on spin.

| Step | In quda_laph | Page |
| --- | --- | --- |
| the smeared field $`{\tilde U}`$: stout smearing of the spatial links only, `<LinkIterations>` steps of weight `<LinkStapleWeight>` | `SMEAR_GAUGE_FIELD`, with QUDA | [gluon_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/gluon_smearing_handler), [field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info#the-stout-smearing) |
| the eigenvectors: QUDA's thick-restarted Lanczos method on all time slices at once, $`{N_\mathrm{ev}}`$ = `<NumberLaphEigvecs>` | `SMEAR_QUARK_FIELD` | [quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigensolve), [laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info) |

Three conventions matter for the results:

- **The number of eigenvectors is fixed.** The LapH cutoff $`{\sigma_s}`$ (`<LaphSigmaCutoff>`) is a label written
  into the headers; the projector keeps $`{N_\mathrm{ev}}`$ eigenvectors on every slice
  ([field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info#the-laph-smearing)).
- **The phase of each eigenvector** is free on each time slice; the code makes the color component 0 at the spatial
  site $`{(0,0,0)}`$ real and positive ([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-phase-convention)).
  Perambulators computed with eigenvectors of another program differ by these phases.
- **The scale of the eigenvalues.** QUDA's Laplace operator is $`{-\Delta/6}`$. The eigenvalue file of this fork and the
  printout store $`{\lambda_n(t)}`$ of $`{-\Delta}`$ itself, in lattice units
  ([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigenvalues)).

## Perambulators

With the smeared quark $`{\tilde\psi(t) = V(t)V^\dagger(t)\,\psi(t)}`$, every quark line of a correlation function
reduces to the **perambulator**, the propagator $`{M^{-1}}`$ between the LapH subspaces of two time slices:

```math
\tau(t', t) = V^\dagger(t')\, M^{-1}(t', t)\, V(t),
```

a matrix in sink and source spin $`{(a, b)}`$ and sink and source eigenvector $`{(n, k)}`$:
$`{\tau_{ab}^{nk}(t',t) = \eta_{n,a}(t')^\dagger M^{-1} \eta_{k,b}(t)}`$ with the distillation sources
$`{\eta_{k,b}(t) = v_k(t) \otimes e_b}`$. One source time costs $`{4N_\mathrm{ev}}`$ solves of the Dirac equation, one for each
source eigenvector and spin; the solution is then projected onto the eigenvectors of every time slice.

The conventions of the files ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#what-the-files-hold))
start with the **Dirac–Pauli basis**, spins numbered 1 to 4:

```math
\gamma_k = \begin{pmatrix} 0 & -i\sigma_k \\ i\sigma_k & 0 \end{pmatrix}, \quad
\gamma_4 = \begin{pmatrix} 1 & 0 \\ 0 & -1 \end{pmatrix}, \quad
\gamma_5 = \gamma_4\gamma_1\gamma_2\gamma_3 = \begin{pmatrix} 0 & 1 \\ 1 & 0 \end{pmatrix}.
```

QUDA is told to use this basis (`QUDA_DIRAC_PAULI_GAMMA_BASIS`); its header writes $`{\gamma_5 = \gamma_1\gamma_2\gamma_3\gamma_4}`$,
the opposite sign. Further:

- **The trailing γ4.** The source is $`{\gamma_4\,\eta_{k,b}}`$: the quark lines start from
  $`{\bar\psi\gamma_4 = \psi^\dagger}`$, so the computed quantity is $`{\langle\psi\,\psi^\dagger\rangle = M^{-1}\gamma_4}`$
  projected, $`{[\tau\gamma_4]_{ab}^{nk} = \varepsilon_b\,\tau_{ab}^{nk}}`$, with $`{\varepsilon_b = +1}`$ for $`{b = 1, 2}`$ and
  $`{-1}`$ for $`{b = 3, 4}`$. Changing the sign of the entries with source spin 3, 4 gives $`{\tau}`$: the HDF5
  perambulator files hold $`{\tau}`$ itself, the sign is changed when a record is stored
  ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#perambulators)); the binary files of the
  generalized perambulators hold $`{J_\Gamma\gamma_4}`$.
- **Normalization.** $`{M}`$ is the Wilson-clover operator of QUDA's "mass normalization",
  $`{M = 4 + m_0 - \frac12 D_\mathrm{hop} + \text{clover term}}`$ with $`{4 + m_0 = 1/(2\kappa)}`$
  ([field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops#the-host-operators),
  [quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info)); the solutions are multiplied by
  $`{r = 1}`$.
- **Boundary condition.** Antiperiodic in time by default, carried by the sign of the time links of the last time
  slice ([gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler#the-gauge-field-on-the-host)).

## Generalized perambulators

A three-point function has a quark line that passes through the current $`{\bar\psi\,\Gamma\,\psi}`$ at time $`{t}`$. In
distillation this line is the **generalized perambulator** (Peardon et al., Eq. 22), here projected to a momentum
$`{q}`$ of the current:

```math
J_\Gamma(t_f, t, t_i; q) = \sum_{\vec x} e^{-iq\cdot x}\; V^\dagger(t_f)\, M^{-1}(t_f; \vec x, t)\, \Gamma\, M^{-1}(\vec x, t; t_i)\, V(t_i),
```

with $`{\vec x}`$ the global spatial coordinate (origin at lattice site 0) and $`{q = 2\pi(n_x/L_x, n_y/L_y, n_z/L_z)}`$.
The other quark lines of the three-point function are ordinary perambulators. This fork computes $`{J_\Gamma}`$ for
all 16 matrices $`{\Gamma_g = \gamma_1^i\gamma_2^j\gamma_3^k\gamma_4^l}`$ (a basis: any local Dirac structure is
$`{\pm 1}`$ or $`{\pm i}`$ times one of them), all insertion times between $`{t_i}`$ and $`{t_f}`$, and all integer
momenta with $`{n^2 \le q^2_\mathrm{max}}`$ (task `LAPH_GENER_PERAMBULATORS`,
[perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#genperambulatorhandler)).

**The two-sided method.** $`{M^{-1}(\vec x, t; t_i)V(t_i)}`$ is an ordinary perambulator solve from $`{t_i}`$, the
*source leg*. The factor $`{V^\dagger(t_f)M^{-1}(t_f;\vec x,t)}`$, a propagator from every point $`{\vec x}`$, follows from
solves from $`{t_f}`$, the *sink leg*, through $`{\gamma_5}`$-hermiticity of the Wilson-clover operator,
$`{M^{-1}(y;x) = \gamma_5\,M^{-1}(x;y)^\dagger\,\gamma_5}`$:

```math
\eta_{n,a}(t_f)^\dagger\, M^{-1}(t_f; x) = \left[\gamma_5\, M^{-1}(x; t_f)\, \gamma_5\, \eta_{n,a}(t_f)\right]^\dagger
= \left[M^{-1}(x;t_f)\,\eta_{n,a'}(t_f)\right]^\dagger \gamma_5 ,
```

since $`{\gamma_5}`$ swaps spins 1 and 3, 2 and 4 ($`{a' = a \pm 2}`$). Both $`{\gamma_5}`$ act outside the inverse: the sink
leg is the ordinary solve of source time $`{t_f}`$, and the sign convention of $`{\gamma_5}`$ cancels. The ordinary
perambulators $`{\tau(\cdot, t_f)}`$ that the sink leg also gives therefore do not rely on $`{\gamma_5}`$-hermiticity,
which only glues the two legs; a $`{\gamma_5}`$ inside a solve would appear only in other methods, a sequential source
or solves with $`{M^\dagger = \gamma_5 M \gamma_5}`$, whose inverse is $`{\gamma_5 M^{-1} \gamma_5}`$. The contraction
is then local on the slice $`{t}`$, a sum over its sites, color and spin:

```math
[J_\Gamma(t_f,t,t_i;q)\,\gamma_4]_{ab}^{nk} = \varepsilon_{a'} \sum_{\vec x \in t} e^{-iq\cdot x}\, B_{n,a'}(x)^\dagger\, \gamma_5\Gamma\, F_{k,b}(x),
\qquad B = M^{-1}\gamma_4\eta(t_f),\quad F = M^{-1}\gamma_4\eta(t_i).
```

| | Cost |
| --- | --- |
| solves | $`{4N_\mathrm{ev}}`$ per sink time (shared by the computations with that sink time), $`{4N_\mathrm{ev}}`$ per computation $`{(t_i, t_f)}`$ for the source leg (not shared between computations), whatever the number of $`{\Gamma}`$, momenta and insertion times |
| contraction | one complex matrix product per insertion time and momentum, for all 16 $`{\Gamma}`$ ([gen_perambulator_kernels](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_kernels#the-spin-resolved-contraction)), on the CPU or the GPU |
| by-product | the same solves give the ordinary perambulators of source times $`{t_i}`$ and $`{t_f}`$, which the task writes too |

The alternative, a sequential source through the current, would need new solves for every $`{\Gamma}`$, momentum and
insertion time, but gives all sink times at once.

**Momentum.** With hadron operators $`{O(p) = \sum_x e^{-ip\cdot x} O(x)}`$ at the sink and their conjugates at the
source, the record of momentum $`{q}`$ contributes to the momentum transfer $`{p_f = p_i - q}`$; the list of momenta
contains $`{-q}`$ with $`{q}`$. Momenta that are equal on the lattice ($`{n_i}`$ and $`{n_i - L_i}`$) are refused.
`<InsertionMomentumSquaredMax>` counts $`{n^2 = n_x^2 + n_y^2 + n_z^2}`$ with $`{q_i = 2\pi n_i/L_i}`$, not $`{(aq)^2}`$ in
lattice units. For scale, in a cubic box with
$`{L = 24a}`$ and $`{a \approx 0.1}`$ fm, $`{2\pi/L \approx 0.52}`$ GeV, so $`{n^2 = 6}`$ is $`{\vert q\vert^2 \approx 1.6}`$
GeV². $`{Q^2}`$ itself is invariant, but the $`{Q^2}`$ that a given $`{\vert q\vert^2}`$ gives depends on the hadron
momenta. For the same hadron, of mass $`{M}`$, before and after the current: $`{Q^2 = \vert q\vert^2}`$ in the Breit
frame, and $`{Q^2 = 2M\,(\sqrt{M^2 + \vert q\vert^2} - M)}`$ when the hadron is at rest before the current (1.3 GeV²
for $`{M = 1.2}`$ GeV and $`{\vert q\vert^2 = 1.6}`$ GeV²).

## Checks

Relations that the results must satisfy, useful to validate runs; both follow from
$`{M^{-1}(y;x) = \gamma_5 M^{-1}(x;y)^\dagger\gamma_5}`$. With the computed records ($`{R = \tau\gamma_4}`$ and
$`{J\gamma_4}`$; the HDF5 perambulator files hold $`{\tau = R\gamma_4}`$), $`{\bar a = a \pm 2}`$ the $`{\gamma_5}`$
partner of a spin and $`{\varepsilon_a}`$ as above:

```math
R(t', t)_{ab}^{nk} = -\,\varepsilon_a\,\varepsilon_b \left[R(t, t')_{\bar b \bar a}^{kn}\right]^*,
```

```math
\left[J_\Gamma(t_f, t, t_i; q)_{ab}^{nk}\right]^* = J_{\gamma_5\Gamma^\dagger\gamma_5}(t_i, t, t_f; -q)_{\bar b \bar a}^{kn},
```

where $`{J}`$ is obtained from the record by the factor $`{\varepsilon_b}`$ of its source spin, and
$`{\gamma_5\Gamma_g^\dagger\gamma_5 = \pm\Gamma_g}`$ for each default matrix (the sign is $`{(-1)^{m(m+1)/2}}`$ for $`{m}`$ factors). The first
relation compares the ordinary perambulators of two source times; the second a computation $`{(t_i, t_f)}`$ with the
swapped one $`{(t_f, t_i)}`$, for the common insertion times. A test program checked both on records written by
quda_laph's code with a $`{\gamma_5}`$-hermitian toy propagator
([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#validation)). They test the solves,
the spin bookkeeping and the $`{\gamma_5}`$ gluing, but not the momentum phases (a consistent relabelling of the sites
satisfies them too).

Other checks of the fork's additions that runs can make: the ordinary perambulators of `LAPH_GENER_PERAMBULATORS`
against those of `LAPH_QUARK_PERAMBULATORS`, the GPU contraction against the host one, $`{q^2_\mathrm{max} = 0}`$ against
the zero-momentum part of a run with momenta, and runs with different numbers of ranks; and, for the physics, a
conserved charge, such as the vector current between equal states.

## Stochastic LapH

Exact distillation needs $`{4N_\mathrm{ev}}`$ solves per source time, which grows with the volume. Stochastic LapH
(C. Morningstar et al., Phys. Rev. D 83, 114505 (2011)) replaces the full LapH subspace by random noise vectors
$`{\rho(t, s, v)}`$ in it, with components in $`{Z_N}`$, and reduces the variance by **dilution**: the noise is split by
projectors in time, spin and eigenvector index (none, full, block or interlace), and one solve is made per projector.
quda_laph keeps the classes of this method, carried over from the author's earlier software, but **no task uses
them** in this version:

| Class | Page |
| --- | --- |
| the noise: $`{N}`$ and the seed | [laph_noise_info](https://github.com/Tag-E/quda_laph/wiki/laph_noise_info) |
| the noise generator (Mersenne Twister, $`{Z_N}`$) | [laph_noise](https://github.com/Tag-E/quda_laph/wiki/laph_noise) |
| the dilution scheme | [dilution_scheme_info](https://github.com/Tag-E/quda_laph/wiki/dilution_scheme_info) |
| the dilution projectors | [dilution_handler](https://github.com/Tag-E/quda_laph/wiki/dilution_handler) |

## References

- M. Peardon, J. Bulava, J. Foley, C. Morningstar, J. Dudek, R. G. Edwards, B. Joó, H.-W. Lin, D. G. Richards and
  K. J. Juge (Hadron Spectrum Collaboration), *Novel quark-field creation operator construction for hadronic physics
  in lattice QCD*, Phys. Rev. D 80, 054506 (2009): distillation, perambulators, and the generalized perambulator of its
  Eq. (22).
- C. Morningstar et al., *Improved stochastic estimation of quark propagation with Laplacian Heaviside smearing in
  lattice QCD*, Phys. Rev. D 83, 114505 (2011): LapH smearing, stochastic LapH, dilution.
- C. Morningstar and M. Peardon, *Analytic smearing of SU(3) link variables in lattice QCD*, Phys. Rev. D 69, 054501
  (2004): stout smearing.
