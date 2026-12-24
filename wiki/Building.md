How to build quda_laph: what it needs, the QUDA and the HDF5 it needs, the build with CMake, and the build on JURECA with
[distillation_workspace](https://github.com/Tag-E/distillation_workspace), which is how the maintainer builds it. How
to run the program is on [Running](https://github.com/Tag-E/quda_laph/wiki/Running).

## In short

With QUDA installed (see [QUDA](#quda)) and an HDF5 that CMake finds (see [HDF5](#hdf5)), from the root of a clone of
this repository:

```sh
cmake -S source -B build -DQUDA_DIR=/path/to/quda-install
cmake --build build --parallel
```

The program is `build/quda_laph`. `QUDA_DIR` is the only required option: the rest (MPI or not, the GPU toolkit) is
taken from QUDA, and a CBLAS library and HDF5 are searched for. The first command ends with a summary of what it chose
([below](#what-the-configuration-prints)): check it.

## Requirements

| What | Notes |
| --- | --- |
| a C++20 compiler | the one QUDA was built with (GCC 14.3 on JURECA). QUDA's headers need C++20 |
| CMake 3.18 or later | |
| an installed QUDA | built with the options [below](#the-options-quda-must-be-built-with) |
| the GPU toolkit of that QUDA | CUDA, with its compiler `nvcc` on the `PATH`: QUDA's CMake package turns CUDA on in every project that uses it, so CMake must find `nvcc` although quda_laph has no CUDA source. A HIP build of QUDA needs ROCm instead; this fork was never built with HIP |
| MPI, for a parallel build | the MPI that QUDA was built with |
| a CBLAS library | for a few BLAS calls on the CPU: FlexiBLAS, OpenBLAS, or another library with the standard `cblas.h`, or the CBLAS of GSL. It must use 32-bit integers (LP64): an "ILP64" OpenBLAS, whose functions carry the suffix `64_`, does not link |
| HDF5, 1.10 or later | the format of every output file ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files)): an HDF5 built with MPI ("parallel HDF5") for a parallel build, a serial one for a serial build ([below](#hdf5)) |
| OpenMP | optional (GCC has it): threads in some host loops ([below](#the-contraction-of-the-generalized-perambulators)) |

No other library is needed: none of the USQCD libraries (QIO, QMP, QDP++, Chroma).

## QUDA

### Which QUDA

quda_laph calls functions that only recent versions of QUDA have (such as `laphSinkProject`, which projects the
solutions onto the LapH eigenvectors): upstream's README asks for QUDA's `develop` branch.

**The exponentiated clover term** (`<ExponentialClover>`,
[quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#the-exponentiated-clover-term)) needs a
QUDA whose `QudaInvertParam` has the field `clover_exponential`. Upstream QUDA does not have it (checked on its
`develop` branch in June 2026): it comes from a fork of QUDA that implements the exponentiated clover term, by a
colleague of the maintainer, which is not public yet. The README of upstream, which asks for QUDA's `develop` branch,
predates this option.

quda_laph builds with either QUDA. The configure step compiles a small test program against QUDA's `quda.h` and
reports the result as `exponential clover : yes` or `no` in its summary:

- **yes**: CMake defines `HAVE_CLOVER_EXPONENTIAL`, and `<ExponentialClover>` works.
- **no** (upstream QUDA): everything works with the usual, linear clover term. An action with `<ExponentialClover>`
  stops the run when its perambulator task sets up the solver, before any solve, with
  `<ExponentialClover> needs a QUDA with the exponentiated clover term ...`. Files of such an action can still be
  read, by a `PerambulatorHandler` in `ReadOnly` mode or by scripts.

### The options QUDA must be built with

QUDA is built with CMake too. The options that matter for quda_laph:

| QUDA option | Value | Why | QUDA's default |
| --- | --- | --- | --- |
| `QUDA_INTERFACE_QDP` | `ON` | quda_laph hands its fields to QUDA in the order of QDP (`QUDA_QDP_GAUGE_ORDER`), as upstream's README says | `ON` |
| `QUDA_MPI` | `ON` for a parallel quda_laph, `OFF` for a serial one | it must agree with quda_laph's `ARCH`, which CMake checks ([below](#the-cmake-options)) | `OFF` |
| `QUDA_DIRAC_WILSON`, `QUDA_DIRAC_CLOVER` | `ON` | Wilson-clover quarks, the only action of quda_laph | `ON`, unless `QUDA_DIRAC_DEFAULT_OFF=ON` |
| `QUDA_DIRAC_LAPLACE` | `ON` | the LapH eigenvectors are those of QUDA's Laplace operator ([laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info)) | as above |
| `QUDA_MULTIGRID` | `ON` | for the inverter `GCR_MULTIGRID` ([inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info)) | `OFF` |
| `QUDA_CLOVER_DYNAMIC`, `QUDA_CLOVER_RECONSTRUCT` | both `OFF` | with `RECONSTRUCT=ON` the exponentiated clover term is silently wrong, and with `DYNAMIC=ON` alone the linear one too ([Clover term build options](https://github.com/Tag-E/distillation_workspace/wiki/Clover-term-build-options) in the wiki of distillation_workspace) | `ON`, `ON` |
| `QUDA_BUILD_SHAREDLIB` | `ON` | quda_laph links QUDA's library by its name, `libquda`, so QUDA's own dependencies (the CUDA libraries) must come with the shared library | `ON` |
| `QUDA_GPU_ARCH` | the GPUs' architecture | e.g. `sm_80` for A100, `sm_90` for H100 | |

QUDA sets C++20 itself. The other Dirac operators (staggered, domain wall, twisted mass, ...) can be turned off
with `QUDA_DIRAC_DEFAULT_OFF=ON`, which shortens QUDA's build a lot. A minimal build for a parallel quda_laph, from
a clone of QUDA in `quda/`:

```sh
cmake -S quda -B quda-build -DCMAKE_INSTALL_PREFIX=/path/to/quda-install -DCMAKE_BUILD_TYPE=RELEASE \
      -DCMAKE_C_COMPILER=mpicc -DCMAKE_CXX_COMPILER=mpicxx -DQUDA_GPU_ARCH=sm_80 \
      -DQUDA_MPI=ON -DQUDA_MULTIGRID=ON -DQUDA_INTERFACE_QDP=ON \
      -DQUDA_DIRAC_DEFAULT_OFF=ON -DQUDA_DIRAC_WILSON=ON -DQUDA_DIRAC_CLOVER=ON -DQUDA_DIRAC_LAPLACE=ON \
      -DQUDA_CLOVER_DYNAMIC=OFF -DQUDA_CLOVER_RECONSTRUCT=OFF
cmake --build quda-build --parallel
cmake --install quda-build
```

The folder of `CMAKE_INSTALL_PREFIX` is the `QUDA_DIR` of quda_laph. distillation_workspace builds QUDA with these
options and a few more (QUDA's tests, Eigen downloaded during the configuration, ...): its full list, with the reason
for each flag, is on [Building QUDA](https://github.com/Tag-E/distillation_workspace/wiki/Building-QUDA#cmake-configuration).

## HDF5

quda_laph writes all its output files in HDF5, through HDF5's C library: the smeared gauge field, the LapH
eigenvectors and eigenvalues, the perambulators ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files)).
The large data sets are written by all MPI ranks at the same time, through MPI-IO, so:

- **a parallel build needs a parallel HDF5**, built with MPI (`--enable-parallel`, or `HDF5_ENABLE_PARALLEL=ON` with
  CMake), with the MPI that QUDA was built with. Its compiler wrapper is called `h5pcc`;
- **a serial build needs a serial HDF5** (wrapper `h5cc`): the header of a parallel HDF5 includes `mpi.h`;
- version 1.10 or later (JURECA's module has 1.14).

CMake's module FindHDF5 finds it, in this order: through an `hdf5-config.cmake` (installed by an HDF5 built with CMake),
through the wrapper `h5pcc` (parallel build) or `h5cc` (serial build), which an environment module puts on the `PATH`,
and in the usual folders. `-DHDF5_ROOT=<install folder>` (or the environment variable `HDF5_ROOT`) takes the HDF5 of
that folder instead. The summary of the configure step shows the HDF5 it took (`HDF5 : 1.14.6, parallel (...)`).
An HDF5 that does not fit `ARCH` stops the configure step (`ARCH=PARALLEL needs an HDF5 built with MPI ...`,
`ARCH=SERIAL needs a serial HDF5 ...`), and so does none (`No HDF5 library (version 1.10 or later) found`).

On JURECA, `module load HDF5` after the MPI module gives the parallel HDF5 of that MPI; distillation_workspace's
`setup_env.sh` loads it already.

## Building with CMake

The CMake project is `source/CMakeLists.txt` (there is no `CMakeLists.txt` at the root). From the root of a clone:

```sh
cmake -S source -B build -DQUDA_DIR=/path/to/quda-install            # configure
cmake --build build --parallel                                       # compile: build/quda_laph
cmake --install build --prefix /path/to/quda_laph-install           # optional: <prefix>/bin/quda_laph
```

- **Configure.** The first command reads `source/CMakeLists.txt`, finds QUDA, MPI, the CBLAS library, HDF5 and the
  GPU toolkit, checks the options, and writes the build files into the folder `build` (any name and place will do; one
  folder per configuration, e.g. `build-host` and `build-cublas`). It compiles nothing of quda_laph.
- **Compile.** The second runs the compiler; `--parallel` compiles the files at the same time (`--parallel 8`
  limits it to 8 at once).
- **Install** (optional). The third copies the program to `<prefix>/bin/quda_laph`. The program in the build folder
  works as well. Both find QUDA's library and the CBLAS library through their run path (RPATH), without
  `LD_LIBRARY_PATH`; the libraries those need in turn (CUDA's, MPI's) come from the environment, so run the program
  with the modules of the build loaded.

The options are given as `-D<NAME>=<value>` to the first command. CMake keeps them in `build/CMakeCache.txt`, so
running the first command again with one new `-D` changes that option and keeps the others. To start from scratch,
delete the build folder (or add `--fresh`, with CMake 3.24 or later).

By default CMake uses the compilers `cc` and `c++` of the `PATH`. Use the compiler QUDA was built with; the MPI
wrappers work too (`-DCMAKE_C_COMPILER=mpicc -DCMAKE_CXX_COMPILER=mpicxx`, as distillation_workspace does). A
parallel build links MPI through CMake's `MPI::MPI_CXX`, so a plain compiler finds MPI as well.

### The CMake options

| Option | Default | Meaning |
| --- | --- | --- |
| `QUDA_DIR` | required | QUDA's install folder, the one that QUDA's `cmake --install` wrote, with `include/quda.h` and `lib/cmake/QUDA/` (the folder `lib/cmake/QUDA` itself is accepted too). Not QUDA's source or build folder |
| `ARCH` | from QUDA: `PARALLEL` if QUDA was built with MPI, `SERIAL` otherwise | `PARALLEL` defines `ARCH_PARALLEL` (and QUDA's `MPI_COMMS`, `MULTI_GPU`) and links MPI; `SERIAL` defines `ARCH_SERIAL`. A value that disagrees with QUDA stops CMake: a parallel quda_laph needs QUDA's MPI grid, and a QUDA with MPI stops a serial quda_laph at run time |
| `HOSTCBLAS` | `OPENBLAS` | `OPENBLAS`: any CBLAS with the standard `cblas.h` (FlexiBLAS, OpenBLAS, ...); the name is historical. Defines `USE_OPENBLAS`. `GSLCBLAS`: the CBLAS of GSL, `gsl_cblas.h`; defines `USE_GSL_CBLAS` |
| `CBLAS_LIB` | searched for: `libflexiblas`, `libopenblas`, `libcblas` (`OPENBLAS`), or `libgslcblas` (`GSLCBLAS`) | the library file itself, e.g. `<prefix>/lib/libflexiblas.so` |
| `CBLAS_INC` | searched for: `cblas.h`, also in the subfolders `flexiblas/` and `openblas/`; `gsl_cblas.h` in `gsl/` | the folder that holds the header (the sources include it without a folder) |
| `GPUTOOLKIT_DIR` | the CUDA toolkit found by QUDA's package (`ROCM_PATH` for a HIP build) | the root of the CUDA or ROCm toolkit; its `include/` and `lib64/` go on the search paths of the compiler and linker |
| `GENPERAMB_CONTRACT` | `HOST` | where the generalized perambulators are contracted, `HOST` or `CUBLAS` ([below](#the-contraction-of-the-generalized-perambulators)) |
| `HDF5_ROOT` | the environment variable of that name; without it, the HDF5 whose wrapper `h5pcc` (parallel build) or `h5cc` (serial build) is on the `PATH` | the install folder of the HDF5 to take ([above](#hdf5)) |
| `CMAKE_BUILD_TYPE` | `Release` | `Release` optimizes (`-O3 -DNDEBUG` with GCC); `RelWithDebInfo` adds debugging information, `Debug` does not optimize |
| `CMAKE_INSTALL_PREFIX` | `/usr/local` | where `cmake --install` puts `bin/quda_laph` (or give `--prefix` to that command) |
| `CMAKE_PREFIX_PATH` | the environment variable of that name | folders in which CMake looks for the CBLAS library (and HDF5's wrapper, in their `bin/`), before the system's folders; module systems often set it |

The values are compared as written: `HOST`, not `host`. The C++ standard is not an option: the file sets C++20
(`-std=gnu++20` with GCC).

The CBLAS library is looked for in the folders of `CMAKE_PREFIX_PATH`, in their order, then in the system's folders;
the first folder that holds one of the names wins. What is found is kept in the cache, like a value given with
`-D`: to change the library afterwards, give `CBLAS_LIB` and `CBLAS_INC`, or use a new build folder.

### What the configuration prints

The first command ends with a summary, for example:

```text
-- quda_laph configuration:
--   QUDA                : /path/to/quda-install (CUDA, MPI)
--   ARCH                : PARALLEL (from QUDA, built with MPI)
--   host CBLAS          : OPENBLAS, /path/to/flexiblas/lib/libflexiblas.so (header in /path/to/flexiblas/include/flexiblas)
--   GPU toolkit         : /path/to/cuda/include, /path/to/cuda/lib64 (from the CUDA toolkit found by QUDA's package)
--   HDF5                : 1.14.6, parallel (/path/to/hdf5/lib/libhdf5.so;...)
--   GENPERAMB_CONTRACT  : HOST
--   exponential clover  : yes (QUDA's QudaInvertParam has clover_exponential)
--   OpenMP              : yes (OMP_NUM_THREADS threads in the host loops)
--   C++ standard        : C++20
--   build type          : Release
--   install prefix      : /usr/local
```

Check it before compiling: these are the lines to compare when two builds behave differently. Above it, CMake prints
`parallel build` (or `serial build`), and `generalized perambulator contraction on the GPU with cuBLAS` (or
`… on the host with CBLAS`).

### Examples

**A cluster with environment modules.** Load the modules of the compiler, CUDA, MPI and the BLAS library that QUDA
was built with, then configure and compile as above. On JURECA, the modules are those of
[`quda-laph-build/aux_scripts/setup_env.sh`](https://github.com/Tag-E/distillation_workspace/blob/HEAD/quda-laph-build/aux_scripts/setup_env.sh)
of distillation_workspace; in December 2026:

```sh
module --force purge
module load Stages/2026 GCC/14.3.0 CMake CUDA OpenMPI MPI-settings/CUDA HDF5 FlexiBLAS
cmake -S source -B build -DQUDA_DIR=/path/to/quda-install \
      -DCMAKE_C_COMPILER=mpicc -DCMAKE_CXX_COMPILER=mpicxx -DGENPERAMB_CONTRACT=CUBLAS
cmake --build build --parallel
```

If the summary shows another CBLAS library than FlexiBLAS, or none is found, give it as distillation_workspace does:
`-DCBLAS_LIB=$EBROOTFLEXIBLAS/lib/libflexiblas.so -DCBLAS_INC=$EBROOTFLEXIBLAS/include`. Run the program with the
same modules loaded.

**A serial build**, for a single GPU, needs a QUDA built without MPI (`QUDA_MPI=OFF`) and a serial HDF5; `ARCH` then
follows QUDA:

```sh
cmake -S source -B build-serial -DQUDA_DIR=/path/to/quda-serial-install -DHDF5_ROOT=/path/to/hdf5-serial-install
cmake --build build-serial --parallel
build-serial/quda_laph -i input.xml
```

## The contraction of the generalized perambulators

The CMake option `GENPERAMB_CONTRACT` of `source/CMakeLists.txt`, added by this fork, chooses where the task
`LAPH_GENER_PERAMBULATORS` contracts its two legs:

| Value | Contraction | Needs |
| --- | --- | --- |
| `HOST` (default) | on the CPU, with the host BLAS of `HOSTCBLAS` ([gen_perambulator_kernels](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_kernels)) | nothing more; works with a CUDA or a HIP build of QUDA |
| `CUBLAS` | on the GPU, with cuBLAS ([gen_perambulator_gpu](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_gpu)) | a CUDA build of QUDA (CMake refuses it for a HIP build); links cuBLAS, the static CUDA runtime (the one QUDA uses) and the CUDA driver |

Any other value stops CMake. The results are the same up to rounding; `CUBLAS` is much faster when the contraction
matters (many momenta, insertion times or eigenvectors). If CMake finds OpenMP, it is linked, and the loops of the host
contraction use its threads (`OMP_NUM_THREADS`), as does the reordering of the gauge links read from a CLS file. The
build script of [distillation_workspace](https://github.com/Tag-E/distillation_workspace) passes the option
(`GENPERAMB_CONTRACT=HOST` or `CUBLAS`; its default is `CUBLAS`).

## Building on JURECA with distillation_workspace

[distillation_workspace](https://github.com/Tag-E/distillation_workspace) is the maintainer's workspace for the
cluster JURECA (JSC). Its scripts build QUDA and quda_laph with the modules of the machine, write the input files and
SLURM scripts of quda_laph jobs and submit them, check the HDF5 files that the jobs write, merge the results of
production runs, compare runs and analyse the perambulators. Its wiki starts at
[Getting started](https://github.com/Tag-E/distillation_workspace/wiki/Getting-started). Building with it:

```sh
git clone https://github.com/Tag-E/distillation_workspace.git
cd distillation_workspace
./quda-build/build-quda.sh                          # QUDA
./quda-laph-build/build-quda-laph.sh                # quda_laph: the workspace's known-good commit of gen-peramb
```

- **QUDA.** `build-quda.sh` builds a pinned commit of upstream QUDA's `develop` by default, with the options of the
  table above and more ([Building QUDA](https://github.com/Tag-E/distillation_workspace/wiki/Building-QUDA)). A QUDA
  with `clover_exponential` ([above](#which-quda)) is built from its repository with `--repo-url` or from a clone
  with `--repo-path`.
- **quda_laph.** The script builds only this fork, branch `gen-peramb`, and fetches it itself: by default the
  known-good commit that the workspace pins (`quda-laph-build/aux_scripts/versions.sh`), with `--commit latest` the
  newest commit of the branch, with `--commit <sha>` a given commit (its full SHA). `--repo-path /path/to/quda_laph`
  builds a local checkout instead, which the script copies first (the checkout itself is not changed). A change of
  this repository therefore reaches the default build only once the workspace moves its known-good commit; until
  then, build it with `--commit latest` or `--repo-path`. A commit older than the workspace's
  [minimum version](https://github.com/Tag-E/distillation_workspace/wiki/Build-variant-detection#the-minimum-version)
  is refused. If QUDA is not installed yet, the script offers to build it first
  ([Building quda_laph](https://github.com/Tag-E/distillation_workspace/wiki/Building-quda_laph)).
- **What the scripts add** to the commands of this page: they load the modules (`setup_env.sh`); they give every
  option of quda_laph explicitly (`ARCH=PARALLEL`, `HOSTCBLAS=OPENBLAS`, `CBLAS_LIB` and `CBLAS_INC` of FlexiBLAS,
  `GPUTOOLKIT_DIR`, `CMAKE_BUILD_TYPE=RELEASE`, the MPI wrappers as compilers, and `GENPERAMB_CONTRACT`, by default
  `CUBLAS`, or `HOST` with `--genperamb-contract HOST`) except `HDF5_ROOT`, so that the HDF5 is that of the loaded
  HDF5 module ([HDF5](#hdf5)); they keep a log of every build; and they install the program
  to `quda-laph-build/install/quda_laph/bin/quda_laph`, which their job scripts run
  ([Building quda_laph](https://github.com/Tag-E/distillation_workspace/wiki/Building-quda_laph)).
- **The C++ standard.** QUDA's headers need C++20, which this fork's `CMakeLists.txt` sets itself. The script checks
  that the file has the line `set(CMAKE_CXX_STANDARD 20)` and stops without it; it changes nothing in the file.
  Older versions of quda_laph, upstream's among them, set C++17; the workspace refuses them all, as older than its
  minimum version (above).
- **On another machine.** Only the two files `quda-build/aux_scripts/setup_env.sh` and
  `quda-laph-build/aux_scripts/setup_env.sh` of the workspace hold what is specific to JURECA: the modules, the
  compilers, the GPU architecture (`GPU_ARCH`) and the BLAS library. Porting the workspace starts there
  ([Configuring the build scripts](https://github.com/Tag-E/distillation_workspace/wiki/Configuring-the-build-scripts)).

## Troubleshooting

| Message | Cause | What to do |
| --- | --- | --- |
| `QUDA_DIR must be set`, `... is not an installed QUDA` | no `QUDA_DIR`, or a folder that is not QUDA's install folder | give the folder of QUDA's `CMAKE_INSTALL_PREFIX` |
| `No CMAKE_CUDA_COMPILER could be found` | QUDA's package turns CUDA on, and CMake does not find `nvcc` | load the CUDA module, or put `nvcc` on the `PATH` |
| `ARCH=PARALLEL needs a QUDA built with MPI`, `ARCH=SERIAL needs a QUDA built without MPI or QMP` | `ARCH` and QUDA disagree | leave `ARCH` out, or build QUDA with the matching `QUDA_MPI` |
| `No CBLAS library for HOSTCBLAS=... found` | no CBLAS library where CMake looks | give `CBLAS_LIB` and `CBLAS_INC`, or add the library's folder to `CMAKE_PREFIX_PATH` |
| `No HDF5 library (version 1.10 or later) found` | no HDF5 module loaded, or an HDF5 older than 1.10 | load an HDF5 module, or give `-DHDF5_ROOT=<install folder>` |
| `ARCH=PARALLEL needs an HDF5 built with MPI`, `ARCH=SERIAL needs a serial HDF5` | the HDF5 found does not fit `ARCH` | load the HDF5 module of the MPI toolchain (parallel build), or give the right one with `HDF5_ROOT` |
| errors inside QUDA's `array.h`, such as `expected constructor, destructor, or type conversion before 'constexpr'` | compiled as C++17: an older `CMakeLists.txt` | use this fork's `source/CMakeLists.txt`, which sets C++20 |
| at run time: `<ExponentialClover> needs a QUDA with the exponentiated clover term ...` | a build against a QUDA without that term (the summary says `exponential clover : no`) | build against the QUDA that has it ([Which QUDA](#which-quda)) |
| `'QudaInvertParam' ... has no member named 'clover_exponential'` | an older `CMakeLists.txt`, which does not check for the field, and a QUDA without it | use this fork's `source/CMakeLists.txt` |
| `undefined reference to 'cblas_zgemm'` (or another `cblas_` function) | an ILP64 BLAS (functions named with `64_`), or a library without the CBLAS interface | use FlexiBLAS or an LP64 OpenBLAS |
| `undefined reference` to functions of CUDA, when linking | QUDA built as a static library | build QUDA with `QUDA_BUILD_SHAREDLIB=ON` |
| at run time: `When using MPI for communications, initCommsGridQuda() must be called before initQuda()` | a serial quda_laph with a QUDA built with MPI (CMake now refuses this pair) | rebuild with `ARCH` following QUDA |
| at run time: `error while loading shared libraries` | the program does not find a library it was linked with | run it with the modules of the build loaded |

## Origin

**Upstream's build scripts.** Upstream built QUDA and quda_laph with two interactive Ruby scripts in the folder
`aux`, `build_quda.rb` and `build_quda_laph.rb`. They recognised upstream's machines by their host names, held their
folders and modules, and wrote the CMake commands: for QUDA its flags, which distillation_workspace's `build-quda.sh`
took over, and for quda_laph the options `ARCH`, `HOSTCBLAS`, `CBLAS_LIB`, `CBLAS_INC`, `QUDA_DIR` and
`GPUTOOLKIT_DIR`, all of which had to be given. This fork never used them, and removed them in December 2026, then
the rest of the folder (an older copy of upstream's README and its sample inputs). They can still be read from the
history, e.g. `git show e74c74b:aux/build_quda_laph.rb`.

**This fork's changes of `source/CMakeLists.txt`:**

- [305cc6c](https://github.com/Tag-E/quda_laph/commit/305cc6c): the option `GENPERAMB_CONTRACT`, OpenMP, and cuBLAS
  for the `CUBLAS` contraction;
- [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1): the sources in one folder per tier, listed with
  their folders;
- December 2026: a build with only `QUDA_DIR`. The file now sets C++20 itself, defaults to `Release`, takes `ARCH`
  and the GPU toolkit from QUDA's package, searches for the CBLAS library, links MPI through `MPI::MPI_CXX`, stops
  with a message when `ARCH` and QUDA disagree or `CUBLAS` meets a HIP QUDA, and prints the summary. The meaning of
  every option is unchanged.
- December 2026: the test for the field `clover_exponential` (`HAVE_CLOVER_EXPONENTIAL`), so that quda_laph can be
  built against a public QUDA
  ([quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#origin)).
- December 2026: HDF5, required since quda_laph writes its output files in HDF5. The search follows commit
  [3ea69f2](https://github.com/cosmon-collaboration/quda_laph/commit/3ea69f2) of upstream's `sparse_grid` branch
  (John Bulava, November 2026): FindHDF5 with `HDF5_PREFER_PARALLEL` for a parallel build, and an error for a serial
  HDF5 in a parallel build. This fork added the minimum version, the error for a parallel HDF5 in a serial build,
  the messages, the summary line, and `HDF5_ROOT` in the documentation.

**How the build was checked.** No QUDA can be built on a computer without GPU, so the configure step is checked by
`tests/test_cmake.py` against a stand-in for QUDA's CMake package, on GitHub after every push and on any computer
with CMake ([Development](https://github.com/Tag-E/quda_laph/wiki/Development#the-checks-of-the-repository)). With
distillation_workspace's options, the compile and link commands of the old and the new `CMakeLists.txt` were
compared against that stand-in: they are identical. All sources were compiled as C++20 on such a computer (against
QUDA's headers, and in host test programs with stand-ins for QUDA). With the field present, the compile commands
differ from those before the test only by `-DHAVE_CLOVER_EXPONENTIAL`. The search for HDF5 was also run against real
installations of HDF5 1.14.6, a serial and a parallel one (built with MPICH), found through `HDF5_ROOT` and through
the wrapper on the `PATH`; `tests/test_cmake.py` checks it against a stand-in for HDF5's wrapper. The build of this
version on JURECA, with distillation_workspace and by hand, is still to be checked.
