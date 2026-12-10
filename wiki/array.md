**[Tier 2: Data containers and lattice geometry](https://github.com/Tag-E/quda_laph/wiki/Tier-2-Data-containers-and-lattice-geometry)** · files: [`source/tier2_containers/array.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier2_containers/array.h)

> **Origin:** upstream code by Colin Morningstar. This fork has only added comments to it ([details](#origin)).

The class template `Array<T>` is a multi-dimensional array: a block of numbers with several indices, such as a
matrix or the four-index table of a perambulator computation, stored in one `std::vector<T>`. The header also has a
small helper for maps, `map_insert_new`.

## Overview

An `Array<T>` keeps its shape, the extent of each index, next to its elements. The number of indices is not a
template parameter, so arrays of any rank have the same type; the banner of the header explains this by the
contractions of hadron "operator end lines", whose number of indices depends on how many quark lines they contract.
Elements are reached with as many integer indices as the array has, from 0, or with one flat index.

The storage is **column-major**: the first index varies fastest. For an array of shape
$`{(n_0, n_1, \ldots, n_{N-1})}`$, the element $`{(i_0, i_1, \ldots, i_{N-1})}`$ is at the flat position

```math
i_0 + n_0 \left( i_1 + n_1 \left( i_2 + \cdots + n_{N-2}\, i_{N-1} \right) \right).
```

This is the order of Fortran, and the reverse of C's: an `Array<T>` of shape $`{(n_0, \ldots, n_{N-1})}`$ has the
memory layout of the C array `T[n_{N-1}]...[n_0]`, with the indices in the opposite order. The code relies on this
when it hands the data of an `Array` to a C interface (see [Usage](#usage)).

The range checks are compiled only if the macro `SAFETY_FLAG` is defined before the header is included. It is not
(its `#define` in the header is commented out), so by default no index is checked.

## Classes and functions

`Array<T>` and `map_insert_new` are in the namespace `LaphEnv`. `T` is a number type: `double`, `int`,
`std::complex<double>`, and so on.

### Creating and resizing

| Member | What it does |
| --- | --- |
| `Array()` | An empty array: no index, no element. |
| `Array(int n0)`, `Array(int n0, int n1)`, ..., up to eight sizes | An array of that shape, with every element zero (value-initialised). |
| `Array(const std::vector<int>& sizes)`, `Array(const std::vector<unsigned int>& sizes)` | The same, for any number of indices. |
| `Array(sizes, const T& initial_value)` | The same, with every element set to `initial_value`. |
| `Array(const Array<T>&)`, `operator=(const Array<T>&)` | Copy the shape and all the elements. |
| `resize(n0, ...)`, `resize(sizes)` | Gives the array a new shape. Throws `std::invalid_argument("Invalid Array size")` if a size is below 1, whatever `SAFETY_FLAG`. The elements keep their flat positions, not their indices, and new ones are zero. |
| `resize()`, `clear()` | Make the array empty. |

### Elements

| Member | What it does |
| --- | --- |
| `operator()(i0)`, `operator()(i0, i1)`, ..., up to eight indices | The element, by reference (also `const`). The number of indices must be that of the array. |
| `operator()(const std::vector<int>& ind)`, `operator()(const std::vector<unsigned int>& ind)` | The same, for any number of indices. Throws `std::invalid_argument` on an empty array, also without `SAFETY_FLAG`. |
| `operator[](int k)` | The element at flat position `k`, whatever the number of indices. |
| `const T* data() const` | A pointer to the flat storage. |
| `T& getFront()` | The element at flat position 0. |

### Shape

| Member | Returns |
| --- | --- |
| `unsigned int size()` | the number of elements, the product of the extents |
| `unsigned int size(int i)` | the extent of index `i` |
| `unsigned int numDimensions()` | the number of indices |
| `const std::vector<unsigned int>& sizes()` | the extents |
| `unsigned int rightmostSize()` | the extent of the last index |

### Arithmetic

| Member | What it does |
| --- | --- |
| `operator=(const T&)`, `+=`, `-=`, `*=`, `/=` with a `T` | Sets every element, or combines every element with the number. |
| `+=`, `-=`, `*=`, `/=` with an `Array<T>` | Element by element: `*=` is not a matrix product. The two arrays must have the same shape, which is checked only with `SAFETY_FLAG`. |
| `Array<T>& conj()` | Replaces every element by its complex conjugate. Only for complex `T`: for a real type the call does not compile, since `std::conj` of a real number returns a `std::complex`. |

### Helper

| Function | What it does |
| --- | --- |
| `V* map_insert_new(std::map<K,V>& the_map, const K& key, const V& value)` | Inserts `(key, value)` into the map and returns a pointer to the value in the map. Throws `std::invalid_argument("Map insertions failed: key already in map")` if the key is already there; the map is then unchanged. |

### In files

The class names `IOFMHandler` of [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler) as a
friend, which can write an `Array` and read it back: the number of indices, then the extents and the elements, each
as a vector preceded by its length
([io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#what-can-be-written)). No file of quda_laph
contains one: the records of the perambulator files, for example, are `std::vector`s.

## Usage

The projection of the quark solutions onto the LapH eigenvectors, in
[`source/tier5_handlers/perambulator_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.cc),
lets QUDA write its result directly into an `Array`. QUDA's `laphSinkProject` fills a C array ordered as
`[nQuark][nEv][Lt][nSpin]`, so the `Array` takes the same indices in the reverse order, as its comment says:

```cpp
Array<dcmplx> qudaRes(Nspin, Textent, nEigs, nSinks);   // quda laph reversing major order
__complex__ double* qudaResPtr = (__complex__ double*)(&qudaRes(0,0,0,0));
...
quark_sink[iEv] = soln_rescale*qudaRes(iSpin, t, iEv, iSink);
```

The check of the LapH eigenvectors in
[`source/tier5_handlers/quark_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.cc)
keeps the eigenvalues per eigenvector and time slice:

```cpp
Array<double> block_eigvals(nEigvecs,nTime);
...
block_eigvals(v,t)=real(eigvals[t])/real(norm[t]);
```

Other users: the spin-basis matrices of [field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops)
(`Array<double> transmat(4,4)`), the noise of stochastic LapH in
[laph_noise](https://github.com/Tag-E/quda_laph/wiki/laph_noise) (an `Array<cmplx>` of time, spin and
eigenvector), and `PerambulatorHandler::getFullData`, which returns one block of a perambulator as an
`Array<std::complex<double>>` matrix. `map_insert_new` is not used.

## Notes

- **No range checks by default.** Without `SAFETY_FLAG`, an index out of range, a wrong number of indices or two
  arrays of different shapes in `+=` read or write outside the data, without a message. The constructors do not
  check their sizes either: `Array<int>(-2,3)` has 6 elements, while its first extent, stored as unsigned, becomes
  4294967294. To look for such a mistake, define `SAFETY_FLAG` in a test build.
- **A limit on the size.** The products of the extents are computed in `int`, so an array has at most
  $`{2^{31}-1}`$ elements.
- **`resize` reshapes the flat storage.** Changing the shape of a filled array moves its elements to other indices;
  only the flat order is kept.
- **Copies, not moves.** The class declares its copy constructor and destructor, so the compiler gives it no move
  constructor: `std::move` of an `Array` copies it. Returning a local `Array` by value, as `getFullData` does, is
  usually free all the same, since the compiler builds the result in place.
- **An empty array.** `rightmostSize()` and `getFront()` on an array without elements read outside the data.
- **The name `array.h`.** QUDA has an `array.h` of its own, which its headers include as `<array.h>`; this is why
  only `source/` is on the include path (see [Home](https://github.com/Tag-E/quda_laph/wiki#source-layout)).

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his (November 2024 and January 2025), and so is the boxed banner of the header.
- **Changes in this fork: comments only.** The fork added Doxygen docstrings and one-line comments, in commit
  [74f98f6](https://github.com/Tag-E/quda_laph/commit/74f98f6), and corrected two of them later; the move of the
  sources into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed its path.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`), the file is identical to that of
  upstream's `develop` branch at commit [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b),
  on which this fork is based:
  [`array.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/array.h). A test program built
  on it checked the column-major formula for one to eight indices and for the vector indices, the zero
  initialisation, `resize`, the arithmetic, the copies, `map_insert_new`, the checks compiled with `SAFETY_FLAG`, and
  that `conj()` does not compile for `double`.
