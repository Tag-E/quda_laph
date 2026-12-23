**[Tier 2: Data containers and lattice geometry](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry)** · files: [`source/tier2_containers/layout_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/layout_info.h), [`source/tier2_containers/layout_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/layout_info.cc)

> **Origin:** upstream code by Colin Morningstar; two short functions follow functions of QUDA. This fork has only
> added comments to it ([details](#origin)).

The class `LayoutInfo` knows the geometry of the lattice and how it is divided among the MPI ranks: the global and
the local extents, the position of each rank in the grid of ranks, which rank holds a given site, and in which order
a rank stores its sites. The rest of the code asks it all of this. It is set up once, at the start of the program,
from the tag `<LatticeLayoutInfo>` of the input file and the option `-npartitions` of the command line.

## Overview

`LayoutInfo` is a *singleton*: all its data and functions are `static`, its constructors are private, and it can be
neither created nor copied. The code calls its functions through the class name, `LayoutInfo::getLattExtents()`.

The lattice is always four-dimensional (`LayoutInfo::Ndim` is 4), and the directions are numbered x, y, z, t, from 0
to 3, in every vector of the class. The MPI ranks form a grid of $`{P_x \times P_y \times P_z \times P_t}`$ ranks, the
*partitions*, and each rank holds a sublattice of $`{N_\mu = L_\mu / P_\mu}`$ sites in direction $`{\mu}`$, where
$`{L_\mu}`$ is the global extent. All the sublattices have the same shape. The position of a rank in the grid, its
*comm coordinates* $`{(c_x, c_y, c_z, c_t)}`$ with $`{0 \le c_\mu < P_\mu}`$, says which sites it holds: the site of
global coordinate $`{X_\mu = c_\mu N_\mu + x_\mu}`$, where $`{0 \le x_\mu < N_\mu}`$ is the local coordinate.

### Input

The extents come from the tag `<LatticeLayoutInfo>`, a child of the root of the input file:

```xml
<QudaLaph>
   <LatticeLayoutInfo>
      <XYZTExtents>24 24 24 48</XYZTExtents>
   </LatticeLayoutInfo>
   ...
</QudaLaph>
```

and the partitions from the command line of a parallel build, which must give four positive integers, for example
(from upstream's README, quoted at the end of the
[README](https://github.com/Tag-E/quda_laph#upstream-readme)):

```sh
mpirun -n 4 quda_laph -npartitions 1 1 2 2 -i input.xml
```

A serial build has one rank; `-npartitions` may be left out there, and if given must be `1 1 1 1`. What is checked,
and what happens when a check fails:

| Requirement | Checked by | If it fails |
| --- | --- | --- |
| `<LatticeLayoutInfo>` is a child of the root | the main program | `No <LatticeLayoutInfo> tag was found as child of root tag` |
| `<XYZTExtents>` is a child of `<LatticeLayoutInfo>` and holds four integers, each at least 1 | `init` | an exception; the main program stops with `Problem reading contents of <LatticeLayoutInfo>` |
| `-npartitions` has four positive integers (parallel build) | the main program | `Invalid command line options: should be -i <inputxmlfile> -npartitions <nx> <ny> <nz> <nt>` |
| the product of the partitions is the number of ranks | QUDA's `initCommsGridQuda` (parallel), then `init` | QUDA: `Communication grid size declared via initCommsGridQuda() does not match ...`; serial: as in the second row |
| each extent is divisible by its number of partitions | `init` | `errorLaph`: `Lattice is not partitioned into identical sublattices` |
| each local extent is at least 4 | `init` | `errorLaph`: `An extent in any direction on each MPI rank cannot be less than 4` |
| each local extent is even | `init` | `errorLaph`: `QUDA does not support an odd extent in any direction on each MPI rank` |

The last two are requirements of QUDA. They are enabled by the macro `QUDA_RESTRICT`, which `layout_info.cc`
always defines.

### Site orderings

Two orders of the sites appear in the code. In the *lexicographic* order, x varies fastest and t slowest. On a rank,
the local site $`{(x,y,z,t)}`$ has the index

```math
i_{\mathrm{lex}} = x + N_x \left( y + N_y \left( z + N_z\, t \right) \right),
```

and the files use the same order on the global lattice, with $`{X_\mu}`$ and $`{L_\mu}`$. In the *even-odd*
(checkerboard) order, a rank stores first all its even sites, those with $`{X+Y+Z+T}`$ even, then all its odd
sites, each half in lexicographic order. With $`{V = N_x N_y N_z N_t}`$ the number of local sites,

```math
i_{\mathrm{eo}} = \left\lfloor \frac{i_{\mathrm{lex}}}{2} \right\rfloor + \frac{V}{2} \left[ (s + x + y + z + t) \bmod 2 \right],
```

where $`{s}`$, the *start parity*, is the parity on the global lattice of the local site (0,0,0,0). Put differently,
the even-odd index of a site is the number of sites of the same parity that precede it in the lexicographic order,
plus $`{V/2}`$ for an odd site. The comments of `layout_info.cc` derive the formula, also for an odd $`{N_x}`$; it
only needs $`{V}`$ even. Since every local extent is even, $`{c_\mu N_\mu}`$ is even and **the start parity is 0 on
every rank**: the parity of a site is the same in local and in global coordinates.

Where each order is used:

| Data | Order |
| --- | --- |
| lattice fields in the memory of the host ([latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field)) | even-odd, per rank. It is the site order of `QUDA_DIRAC_ORDER` and `QUDA_QDP_GAUGE_ORDER`, the orders in which the Info classes of tier 4 tell QUDA to expect the host fields, so the fields are handed to QUDA without reordering. |
| lattice fields in the files of quda_laph ([hdf5_handler](https://github.com/Tag-E/quda_laph/wiki/hdf5_handler)) | lexicographic, on the global lattice: the I/O converts with `evenodd_to_lexico` before writing and `lexico_to_evenodd` after reading. |
| the loops of the code over sites | usually lexicographic in the local coordinates, with the even-odd position computed by the formula above. |

### The grid of ranks

The comm coordinates of each rank are QUDA's (`commCoords`, see
[utils](https://github.com/Tag-E/quda_laph/wiki/utils#ranks-and-mpi)). They are fixed when the main program calls
QUDA's `initCommsGridQuda` with a *rank map*, a function that gives the rank number of each comm coordinate. The
`comm_map` of `LayoutInfo` is the inverse: every rank knows the rank at every comm coordinate. `init` builds it with
one `MPI_Allreduce`, in which each rank contributes its own coordinates.

The main program chooses the rank map from the way `mpirun` or `srun` has placed the ranks on the nodes (the
compute servers), which `getMPIRankDistributionOnNodes` finds from the names of the nodes:

| Distribution | Placement of the ranks | Rank map | Rank of $`{(c_x,c_y,c_z,c_t)}`$ |
| --- | --- | --- | --- |
| `'B'`, block | consecutive ranks on one node until it is full, then the next node | `lex_rank_from_commcoord_x_fastest` | $`{c_x + P_x (c_y + P_y (c_z + P_z\, c_t))}`$ |
| `'C'`, cyclic | consecutive ranks on consecutive nodes, round-robin | `lex_rank_from_commcoord_t_fastest` | $`{c_t + P_t (c_z + P_z (c_y + P_y\, c_x))}`$ |
| `'O'`, other | anything else, e.g. different numbers of ranks per node | none: QUDA's default, which is t fastest | as for `'C'` |

A single node, or one rank per node, counts as block. The main program prints the result
(`MPI rank distribution is block (consecutive ranks on same node)`, and so on).

The aim, as upstream's comments explain it, is that the ranks of one node hold sublattices that differ only in
space, with the same time slices: the work done time slice by time slice, such as the LapH eigenvectors, can then
use the fast peer-to-peer communication between the GPUs of a node. The upstream README adds that a bug of QUDA's
split-grid communicator is avoided "by using an MPI rank distribution that does not keep separate time slices on
the same node". Whether the aim is reached depends on the partitions too. With $`{n}`$ nodes and $`{k}`$ ranks per
node, every node holds a single time slab of the lattice exactly when

| Distribution | Condition |
| --- | --- |
| block | $`{k}`$ divides $`{P_x P_y P_z}`$ |
| cyclic | $`{n}`$ is a multiple of $`{P_t}`$ |

For example, on 4 nodes with 4 GPUs each, `-npartitions 1 2 2 4` keeps each node within one time slab with either
distribution, while `-npartitions 1 1 2 8` with a block distribution puts two time slabs on every node. (This rule
was checked with the test program described in [Origin](#origin) on every layout of up to 6 nodes with up to 6 ranks
each.)

## Classes and functions

`LayoutInfo`, in the namespace `LaphEnv`; every member is `static`.

### Setting up

| Member | What it does |
| --- | --- |
| `void init(const XMLHandler& xml_in, const std::vector<int> npartitions, bool echo=true)` | Reads `<XYZTExtents>` from the children of the current node of `xml_in`, checks the layout (see [Input](#input)), sets every quantity below and builds `comm_map`. An empty `npartitions` means `1 1 1 1`. With `echo`, prints the layout as XML (`Lattice Layout Information:`); in a parallel build the printed XML also has `<XYZTCommNumPartitions>` and `<XYZTExtentsEachRank>`. It can run only once: a second call throws. Collective in a parallel build. |
| `void print_comm_map()` | Prints the rank of every comm coordinate, one line each, such as `Sublattice at comm coord (  0,   0,   1,   1) is on rank 3`. Prints nothing in a serial build. The main program calls it at `<Verbosity>high</Verbosity>`. |

### The geometry

| Member | Returns |
| --- | --- |
| `getLattExtents()` | the global extents $`{(L_x,L_y,L_z,L_t)}`$, a `const std::vector<int>&` |
| `getCommNumPartitions()` | the partitions $`{(P_x,P_y,P_z,P_t)}`$ |
| `getRankLattExtents()` | the local extents $`{(N_x,N_y,N_z,N_t)}`$ |
| `getMyCommCoords()` | the comm coordinates of this rank |
| `getMyRank()`, `getNumRanks()` | the number of this rank, and the number of ranks |
| `getLatticeNumSites()`, `getRankLatticeNumSites()` | the number of sites of the lattice, and of each rank ($`{V}`$) |
| `getMyStartParity()` | the start parity $`{s}`$ of this rank: always 0 |
| `Ndim` | the number of dimensions, the constant 4 |

### Sites and ranks

| Member | What it does |
| --- | --- |
| `void getCommInfoFromLatticeCoords(const std::vector<int>& latt_coords, int& rank, int& rank_site_linear_index)` | For a site of global coordinates `latt_coords`, gives the rank that holds it and the even-odd index of the site on that rank. |
| `int getRankFromLatticeCoords(const std::vector<int>& latt_coords)` | The rank that holds the site. |
| `std::vector<int> getCommCoordsFromLatticeCoords(const std::vector<int>& latt_coords)` | The comm coordinates of that rank. |
| `int getRankFromLexicoLinearIndex(int i)` | The rank that holds the site of global lexicographic index `i`. |
| `int getRankFromCommCoords(const std::vector<int>& comm_coords)` | The rank at the given comm coordinates. |

None of them checks its argument: see [Notes](#notes).

### Reordering the sites of a rank

| Member | What it does |
| --- | --- |
| `void lexico_to_evenodd(char* dest, const char* src, int sitebytes)` | Copies the data of the sites of this rank from `src`, in lexicographic order, to `dest`, in even-odd order. Each site has `sitebytes` bytes; the two buffers must be distinct and hold $`{V}`$ sites each. |
| `void evenodd_to_lexico(char* dest, const char* src, int sitebytes)` | The inverse. |

The data of a site are moved as a whole, whatever they are: a color vector, a spinor, or a single `int`, as in the
[example](#usage) below.

### Only in a parallel build

| Member | What it does |
| --- | --- |
| `char getMPIRankDistributionOnNodes()` | Returns `'B'`, `'C'` or `'O'` ([above](#the-grid-of-ranks)). Rank 0 collects the node names (`MPI_Get_processor_name`), classifies them and sends the result to all: a collective call. It uses MPI directly, so it works before QUDA is set up, which is when the main program calls it. |
| `int lex_rank_from_commcoord_x_fastest(const int* comm_coord, void* partitions)`, `int lex_rank_from_commcoord_t_fastest(const int* comm_coord, void* partitions)` | The two rank maps, with the signature QUDA asks for (`QudaCommsMap`); `partitions` points to the four partitions. |

The private helpers are `set_up_comm_map`, `rank_encode` (the key of a comm coordinate in `comm_map`, x fastest),
`get_comm_ranksite_coords`, `get_linear_index` (the formula above) and `check_pattern` (used to classify the
distribution); `linearSiteIndex_lexico` and `linearSiteIndex_evenodd` are not used.

## Usage

The main program, [`source/tier6_tasks/quda_laph.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/quda_laph.cc),
chooses the rank map before QUDA sets up its communication, and sets up `LayoutInfo` after it, when it has read the
input file:

```cpp
char comm_dist=LayoutInfo::getMPIRankDistributionOnNodes();
QudaCommsMap commfunc=nullptr;
void *commfuncdata=nullptr;
if (comm_dist=='B'){
   commfunc=LayoutInfo::lex_rank_from_commcoord_x_fastest;
   commfuncdata=npartitions.data();}
else if (comm_dist=='C'){
   commfunc=LayoutInfo::lex_rank_from_commcoord_t_fastest;
   commfuncdata=npartitions.data();}
...
initCommsGridQuda(LayoutInfo::Ndim,npartitions.data(),commfunc,commfuncdata);
...
LayoutInfo::init(xml_layoutinfo,npartitions,echo);
```

The lattice I/O, [`source/tier3_io/hdf5_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/hdf5_handler.cc),
converts a field to the lexicographic order of its sublattice before writing it as one block of the file:

```cpp
vector<char> lex(size_t(LayoutInfo::getRankLatticeNumSites())*bps);
LayoutInfo::evenodd_to_lexico(lex.data(),field.getDataConstPtr(),int(bps));
transfer(true,path,kind,&block,0,0,lex.data());
```

The momentum phases of the generalized perambulators,
[`source/tier5_handlers/gen_perambulator_kernels.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_kernels.cc),
use the reordering to find which site is stored where: each site carries its own lexicographic index, an `int`, and
after the reordering the table tells the lexicographic index of the site at each even-odd position.

```cpp
vector<int> lexico(nsites);
for (int i=0;i<nsites;++i) lexico[i]=i;
eoToLexico.assign(nsites,-1);
LayoutInfo::lexico_to_evenodd(reinterpret_cast<char*>(eoToLexico.data()),
                              reinterpret_cast<const char*>(lexico.data()),int(sizeof(int)));
```

The shifts of fields between neighbouring ranks,
[`source/tier5_handlers/field_ops.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/field_ops.cc),
find the neighbours in the grid of ranks, with periodic wrapping:

```cpp
vector<int> rank_coord(LayoutInfo::getMyCommCoords());  // rank coords of this node
if (rank_coord[dir]>0) rank_coord[dir]--;
else rank_coord[dir]=LayoutInfo::getCommNumPartitions()[dir]-1;
send_to=LayoutInfo::getRankFromCommCoords(rank_coord);
```

Other users: [latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field) sizes its data with
`getRankLatticeNumSites` and finds sites with `getCommInfoFromLatticeCoords`; the Info classes of tier 4 give QUDA
the local extents ([gauge_configuration_info](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info),
[laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info),
[inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info)); the checksum of a lattice file follows
the sites from rank to rank with `getRankFromLexicoLinearIndex` (see
[utils](https://github.com/Tag-E/quda_laph/wiki/utils#usage)); and the handlers of tier 5 loop over the local
sites and time slices.

## Notes

- **An error in `<LatticeLayoutInfo>` gives a vague message.** The exceptions of `init` (extents missing, not four,
  not integers or below 1) are caught by the main program, which prints only
  `Problem reading contents of <LatticeLayoutInfo>`, without the reason. The checks of divisibility and of QUDA's
  requirements, on the other hand, stop the program with a message of their own.
- **No argument is checked.** A coordinate outside the lattice gives a wrong rank and index without a message: for
  comm coordinates outside the grid, `getRankFromCommCoords` returns 0, since `std::map::operator[]` inserts a new
  entry, with value 0, for a key it does not hold. The vectors must have four elements.
- **The start parity is always 0.** The code keeps the general formula, which would also serve a QUDA that allowed
  odd local extents.
- **Three-dimensional lattices are not possible.** The banner of the header suggests a fourth extent of 1 for a
  three-dimensional lattice, but every local extent must be at least 4.
- **The echo changes the input document.** `init` works on a handler that shares its document with the caller's
  (see [xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler#creating-a-handler)). In a parallel build,
  with `echo`, the two tags it adds for printing are therefore added to `<LatticeLayoutInfo>` in the input document
  of the main program too. Nothing reads them there.
- **`init` must come first.** Before it, every extent is empty and every count 0: a
  [LattField](https://github.com/Tag-E/quda_laph/wiki/latt_field) created then has no data.
- **Messages and comments of upstream.** The error message `XYZTCommNumPartitions in invalid` names a tag that the
  input does not have: the partitions come from the command line. In the boxed "proof" of the header,
  `getting (Ne/2)*Nother odd and (Ne/2)*Nother odd` should read "even" for the first "odd".

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his (November 2024 to June 2025), and so are the boxed banners of the header and the derivation of the even-odd
  formula in the `.cc` file.
- **Code that follows QUDA.** The bodies of `lex_rank_from_commcoord_x_fastest` and
  `lex_rank_from_commcoord_t_fastest` are those of `lex_rank_from_coords_dim_x` and `lex_rank_from_coords_dim_t` in
  [`include/communicator_quda.h`](https://github.com/lattice/quda/blob/develop/include/communicator_quda.h) of
  [QUDA](https://github.com/lattice/quda) (the QUDA developers, MIT licence), up to the names of the arguments.
- **Ported from upstream.** In `lexico_to_evenodd` and `evenodd_to_lexico`, the byte offset of the odd half is computed
  in `size_t` instead of `int`, as in commit [4d28eab](https://github.com/cosmon-collaboration/quda_laph/commit/4d28eab)
  of upstream's `sparse_grid` branch (John Bulava, November 2026): with `int` it overflowed for a $`{96^3 \times 192}`$
  lattice on 4 ranks.
- **Changes in this fork: comments.** The fork added the Doxygen docstrings and one-line comments, in commit
  [817b1a8](https://github.com/Tag-E/quda_laph/commit/817b1a8), which also corrected two typos in upstream's
  comments (`</XYTZExtents>` and "blockdize"), and corrected some of its docstrings later; the move of the sources
  into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the
  `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based, apart from
  the two lines ported from 4d28eab, which are those of that commit:
  [`layout_info.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/layout_info.h),
  [`layout_info.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/layout_info.cc). The
  behaviour described on this page was checked with a test program built on these files, without GPU or MPI: the
  checks of `init`, and, with each rank of a grid simulated in turn, the rank and the even-odd index of every site
  against the counting definition above, the reordering, `comm_map`, the classification of the distributions and
  the time-slab rule.
