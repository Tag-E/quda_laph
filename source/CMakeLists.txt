#  *******************************************************************************************************************
#  *                                                                                                                 *
#  *   The CMake project of quda_laph: one executable, quda_laph, linked against an installed QUDA.                  *
#  *                                                                                                                 *
#  *   Build it from the root of the repository (wiki/Building.md#building-with-cmake):                              *
#  *                                                                                                                 *
#  *       cmake -S source -B build -DQUDA_DIR=<the install folder of QUDA>                                          *
#  *       cmake --build build --parallel                                                                            *
#  *       cmake --install build --prefix <folder>        (optional: copies the program to <folder>/bin/quda_laph)   *
#  *                                                                                                                 *
#  *   The first command, the "configure" step, runs this file: it finds QUDA and the libraries, checks the          *
#  *   options, and writes the build files into build/. The second compiles. The options are CMake "cache            *
#  *   variables": given as -D<NAME>=<value> to the first command, and remembered in build/CMakeCache.txt for the    *
#  *   next runs. Only QUDA_DIR is required; the others default to what QUDA was built with:                         *
#  *                                                                                                                 *
#  *       QUDA_DIR             the folder that QUDA's own "cmake --install" wrote (with include/ and lib/)          *
#  *       ARCH                 PARALLEL (MPI) or SERIAL; default: PARALLEL if QUDA was built with MPI               *
#  *       HOSTCBLAS            OPENBLAS (any CBLAS with a standard cblas.h; the default) or GSLCBLAS                *
#  *       CBLAS_LIB, CBLAS_INC the CBLAS library file and the folder of its header; searched for if not given       *
#  *       GPUTOOLKIT_DIR       the CUDA (or ROCm) toolkit; default: the one QUDA's CMake package found              *
#  *       GENPERAMB_CONTRACT   HOST (the default) or CUBLAS: where the generalized perambulators are contracted     *
#  *       HDF5_ROOT            the HDF5 installation to use; default: the one whose wrapper h5pcc (parallel build)  *
#  *                            or h5cc (serial build) is on the PATH, as an environment module puts it there        *
#  *       CMAKE_BUILD_TYPE     Release by default                                                                   *
#  *                                                                                                                 *
#  *   It also finds out whether QUDA has the exponentiated clover term (HAVE_CLOVER_EXPONENTIAL). At the end, it    *
#  *   prints a summary of what it chose ("quda_laph configuration").                                                *
#  *                                                                                                                 *
#  *   The build scripts of distillation_workspace (https://github.com/Tag-E/distillation_workspace) pass all of     *
#  *   these options explicitly, and they also read this file: they stop the build unless it has the line that sets  *
#  *   the C++ standard to 20 and the word GENPERAMB_CONTRACT (they patch nothing). Before that, they search source/ *
#  *   for the name of an HDF5 attribute of the generalized perambulators, their sign of a new enough quda_laph.     *
#  *   Neither that name nor the line of the standard is copied into a comment: the searches would find the copy.    *
#  *   Changing any of these is a change of distillation_workspace too                                               *
#  *   (wiki/Development.md#changes-that-concern-distillation_workspace).                                            *
#  *                                                                                                                 *
#  *******************************************************************************************************************

cmake_minimum_required(VERSION 3.18)

project(QudaLaph
    VERSION 1.0
    DESCRIPTION "Lattice QCD applications using QUDA and the stochastic Laph method"
    LANGUAGES CXX C)

#  ---- The C++ standard ----------------------------------------------------------------------------------------------
#  C++20: the QUDA headers that quda_laph includes (util_quda.h, and timer.h with quda_internal.h, device.h and through
#  them array.h) use C++20 concepts and requires-clauses, and fail to compile as C++17; QUDA itself is compiled as
#  C++20. This is a plain set(), not a cache variable, so a -DCMAKE_CXX_STANDARD given on the command line cannot lower
#  it. REQUIRED stops the configuration if the compiler cannot do C++20, instead of silently falling back to an older
#  standard. The GNU extensions stay on (CMake's default), so GCC compiles with -std=gnu++20.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

#  GNUInstallDirs defines the standard install folders (CMAKE_INSTALL_BINDIR = bin, ...) used by install() below.
include(GNUInstallDirs)

#  ---- The build type ------------------------------------------------------------------------------------------------
#  Without a build type, CMake compiles without optimization. An optimized build (Release: -O3 -DNDEBUG with GCC) is
#  the default here. A multi-config generator (e.g. Ninja Multi-Config) has no single build type: it is left alone.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
   set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type: Release (default), RelWithDebInfo, Debug or MinSizeRel" FORCE)
   set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Release RelWithDebInfo Debug MinSizeRel)
endif()

#  The run-time search path (RPATH) of the installed program gets the folders of the libraries it is linked with
#  (QUDA's, the BLAS library's, ...), so that bin/quda_laph finds them without LD_LIBRARY_PATH.
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)

#  *******************************************************************************************************************
#  *   QUDA                                                                                                          *
#  *******************************************************************************************************************
#  QUDA_DIR is the install folder of QUDA: include/ holds quda.h, lib/ the library libquda, and lib/cmake/QUDA/ the
#  "CMake package" of QUDA (QUDAConfig.cmake): a file that tells projects using QUDA how QUDA was built (with MPI or
#  not, for CUDA or HIP, ...) and finds QUDA's own dependencies (MPI, OpenMP, the CUDA toolkit).  The folder of the
#  package file itself, lib/cmake/QUDA, is accepted as well (it is what <Package>_DIR usually means in CMake).
set(QUDA_DIR "" CACHE PATH "The install folder of QUDA (with include/quda.h and lib/cmake/QUDA/QUDAConfig.cmake)")
if(QUDA_DIR STREQUAL "")
   message(FATAL_ERROR "QUDA_DIR must be set: -DQUDA_DIR=<the install folder of QUDA>, the folder that QUDA's "
                       "\"cmake --install\" wrote, with include/quda.h and lib/cmake/QUDA/ "
                       "(wiki/Building.md#building-with-cmake)")
endif()
if(EXISTS "${QUDA_DIR}/QUDAConfig.cmake")
   get_filename_component(QUDA_PREFIX "${QUDA_DIR}/../../.." ABSOLUTE)
else()
   set(QUDA_PREFIX "${QUDA_DIR}")
endif()
if(NOT EXISTS "${QUDA_PREFIX}/lib/cmake/QUDA/QUDAConfig.cmake" OR NOT EXISTS "${QUDA_PREFIX}/include/quda.h")
   message(FATAL_ERROR "QUDA_DIR=${QUDA_DIR} is not an installed QUDA: lib/cmake/QUDA/QUDAConfig.cmake or "
                       "include/quda.h is missing. Give the folder that QUDA's \"cmake --install\" wrote (its "
                       "CMAKE_INSTALL_PREFIX), not QUDA's source or build folder (wiki/Building.md#quda)")
endif()
set(QUDA_LIBDIR ${QUDA_PREFIX}/lib)
set(QUDA_INCDIR ${QUDA_PREFIX}/include)

#  find_package(QUDA) reads QUDAConfig.cmake from the folder named by the variable QUDA_DIR. The normal variable set
#  here hides the cache variable (the install folder given by the user) for the rest of this file, so that the cache
#  keeps the user's value for the next configure run.  QUDA's package sets QUDA_MPI, QUDA_QMP, QUDA_OPENMP,
#  QUDA_TARGET_CUDA and QUDA_TARGET_HIP (how QUDA was built), creates the targets MPI::MPI_CXX (if QUDA_MPI) and
#  OpenMP::OpenMP_CXX (if QUDA_OPENMP), and, for a CUDA build, enables the CUDA language (so the CUDA compiler nvcc
#  must be found, e.g. on the PATH) and finds the CUDA toolkit (CUDAToolkit_FOUND, CUDAToolkit_INCLUDE_DIRS, ...).
set(QUDA_DIR ${QUDA_PREFIX}/lib/cmake/QUDA)
find_package(QUDA REQUIRED)

#  What QUDA was built for, in words, for the messages below.
if(QUDA_TARGET_CUDA)
   set(QUDA_DESCRIPTION "CUDA")
elseif(QUDA_TARGET_HIP)
   set(QUDA_DESCRIPTION "HIP")
else()
   set(QUDA_DESCRIPTION "unknown target")
endif()
if(QUDA_MPI)
   string(APPEND QUDA_DESCRIPTION ", MPI")
elseif(QUDA_QMP)
   string(APPEND QUDA_DESCRIPTION ", QMP")
else()
   string(APPEND QUDA_DESCRIPTION ", no MPI")
endif()

#  *******************************************************************************************************************
#  *   ARCH: a parallel (MPI) or a serial build                                                                      *
#  *******************************************************************************************************************
#  PARALLEL defines ARCH_PARALLEL (the MPI code of quda_laph: MPI-IO, the rank layout, the reductions), and MPI_COMMS
#  and MULTI_GPU, the macros that QUDA's headers expect for a QUDA built with MPI (QUDA's package would add them only
#  to its target QUDA::quda, which is not linked here: libquda is linked by name below). SERIAL defines ARCH_SERIAL.
#  Empty (the default) takes the choice from QUDA: PARALLEL if QUDA was built with MPI, SERIAL otherwise.
#  The two must agree. A parallel quda_laph sets up QUDA's grid of MPI ranks (initCommsGridQuda), which a QUDA
#  without MPI cannot do. A QUDA with MPI stops a serial quda_laph at run time ("When using MPI for communications,
#  initCommsGridQuda() must be called before initQuda()"), and a QUDA with QMP likewise, since only the parallel build
#  sets up that grid.
set(ARCH "" CACHE STRING "PARALLEL (MPI) or SERIAL; empty: PARALLEL if QUDA was built with MPI, SERIAL otherwise")
set_property(CACHE ARCH PROPERTY STRINGS "" PARALLEL SERIAL)
if(ARCH STREQUAL "")
   if(NOT DEFINED QUDA_MPI)
      message(FATAL_ERROR "QUDA's CMake package does not say whether QUDA was built with MPI (no QUDA_MPI): "
                          "set -DARCH=PARALLEL or -DARCH=SERIAL")
   elseif(QUDA_MPI)
      set(LAPH_ARCH "PARALLEL")
      set(LAPH_ARCH_ORIGIN "from QUDA, built with MPI")
   else()
      set(LAPH_ARCH "SERIAL")
      set(LAPH_ARCH_ORIGIN "from QUDA, built without MPI")
   endif()
else()
   set(LAPH_ARCH "${ARCH}")
   set(LAPH_ARCH_ORIGIN "given")
endif()

if(LAPH_ARCH STREQUAL "PARALLEL")
   message(STATUS "parallel build")
   add_compile_definitions(ARCH_PARALLEL)
   add_compile_definitions(MPI_COMMS)
   add_compile_definitions(MULTI_GPU)
   if(DEFINED QUDA_MPI AND NOT QUDA_MPI)
      message(FATAL_ERROR "ARCH=PARALLEL needs a QUDA built with MPI (QUDA_MPI=ON), but the QUDA in "
                          "${QUDA_PREFIX} was built without (${QUDA_DESCRIPTION}). Build QUDA with "
                          "-DQUDA_MPI=ON, or quda_laph with -DARCH=SERIAL (wiki/Building.md#quda)")
   endif()
elseif(LAPH_ARCH STREQUAL "SERIAL")
   message(STATUS "serial build")
   add_compile_definitions(ARCH_SERIAL)
   if(QUDA_MPI OR QUDA_QMP)
      message(FATAL_ERROR "ARCH=SERIAL needs a QUDA built without MPI or QMP, but the QUDA in ${QUDA_PREFIX} "
                          "was built with ${QUDA_DESCRIPTION}: it would stop at run time, since only a parallel "
                          "quda_laph sets up QUDA's grid of MPI ranks. Use -DARCH=PARALLEL, or a QUDA built with "
                          "-DQUDA_MPI=OFF (wiki/Building.md#quda)")
   endif()
else()
   message(FATAL_ERROR "ARCH must be PARALLEL or SERIAL (or empty, to follow QUDA), not \"${ARCH}\"")
endif()

#  *******************************************************************************************************************
#  *   The CBLAS library of the host                                                                                 *
#  *******************************************************************************************************************
#  quda_laph calls a few CBLAS routines on the CPU (cblas_zgemm, cblas_zaxpy, ...), declared by one header:
#    OPENBLAS: the standard cblas.h, which OpenBLAS, FlexiBLAS, the reference CBLAS and others provide (the name is
#              historical: any of them works). Defines USE_OPENBLAS. It must use 32-bit integers (LP64): an
#              "ILP64" OpenBLAS, whose functions carry a 64_ suffix, does not link.
#    GSLCBLAS: gsl_cblas.h of the GNU Scientific Library. Defines USE_GSL_CBLAS.
#  CBLAS_LIB is the library file itself (e.g. .../lib/libflexiblas.so), CBLAS_INC the folder that holds the header
#  (the sources include it as "cblas.h" or "gsl_cblas.h", without a folder). If not given, they are searched for:
#  first in the folders of CMAKE_PREFIX_PATH (which environment modules often set), in their order, then in the
#  system's folders. NAMES_PER_DIR makes the first folder that holds any of the names win (otherwise a FlexiBLAS
#  of the system would be preferred to an OpenBLAS named in CMAKE_PREFIX_PATH). find_library and find_path keep what
#  they find in the cache, so a value given on the command line is never replaced.
set(HOSTCBLAS "OPENBLAS" CACHE STRING "OPENBLAS (any CBLAS with a standard cblas.h) or GSLCBLAS (gsl_cblas.h)")
set_property(CACHE HOSTCBLAS PROPERTY STRINGS OPENBLAS GSLCBLAS)
if(HOSTCBLAS STREQUAL "GSLCBLAS")
   message(STATUS "using GSL cblas on hosts")
   add_compile_definitions(USE_GSL_CBLAS)
   set(CBLAS_SEARCH_NAMES gslcblas)
   set(CBLAS_HEADER gsl_cblas.h)
   set(CBLAS_HEADER_SUFFIXES gsl)
elseif(HOSTCBLAS STREQUAL "OPENBLAS")
   message(STATUS "using OPENblas on hosts")
   add_compile_definitions(USE_OPENBLAS)
   set(CBLAS_SEARCH_NAMES flexiblas openblas cblas)
   set(CBLAS_HEADER cblas.h)
   set(CBLAS_HEADER_SUFFIXES flexiblas openblas)
else()
   message( FATAL_ERROR "Must define HOSTCBLAS to be GSLCBLAS or OPENBLAS" )
endif()

find_library(CBLAS_LIB NAMES ${CBLAS_SEARCH_NAMES} NAMES_PER_DIR
             DOC "The CBLAS library file (e.g. <prefix>/lib/libflexiblas.so)")
find_path(CBLAS_INC NAMES ${CBLAS_HEADER} PATH_SUFFIXES ${CBLAS_HEADER_SUFFIXES}
          DOC "The folder of the CBLAS header (${CBLAS_HEADER})")
if(NOT CBLAS_LIB OR NOT CBLAS_INC)
   message(FATAL_ERROR "No CBLAS library for HOSTCBLAS=${HOSTCBLAS} found (library: ${CBLAS_LIB}, header "
                       "${CBLAS_HEADER}: ${CBLAS_INC}). Give them with -DCBLAS_LIB=<the library file> "
                       "-DCBLAS_INC=<the folder of ${CBLAS_HEADER}>, or add the library's install folder to "
                       "CMAKE_PREFIX_PATH (wiki/Building.md#the-cmake-options)")
endif()

#  *******************************************************************************************************************
#  *   HDF5: the format of the output files                                                                          *
#  *******************************************************************************************************************
#  quda_laph writes every output file (the smeared gauge field, the LapH eigenvectors and eigenvalues, the
#  perambulators) in HDF5, through HDF5's C library (wiki/Output-files.md). A parallel build writes the large data
#  sets from all MPI ranks at once, through MPI-IO, which needs an HDF5 built with MPI ("parallel HDF5"); a serial
#  build needs a serial HDF5 (the header of a parallel one includes mpi.h, which a serial build does not have).
#  CMake's module FindHDF5 does the search, in this order: an hdf5-config.cmake (installed by an HDF5 built with
#  CMake), the compiler wrapper of HDF5 (h5pcc for a parallel HDF5, h5cc for a serial one, which an environment module
#  puts on the PATH; FindHDF5 asks it for its flags with "-show" and for its version and kind with "-showconfig"),
#  then the usual folders. HDF5_ROOT, a CMake or an environment variable, names the installation to take instead.
#  HDF5_PREFER_PARALLEL makes FindHDF5 look for h5pcc before h5cc. Version 1.10 or later is needed (the collective
#  metadata calls of the parallel writers); FindHDF5 compares it with the version that it finds.
#  FindHDF5 sets HDF5_FOUND, HDF5_VERSION, HDF5_IS_PARALLEL, HDF5_INCLUDE_DIRS, HDF5_DEFINITIONS and HDF5_C_LIBRARIES
#  (library files, or HDF5's own imported target when found through hdf5-config.cmake); they are used below, rather
#  than the target hdf5::hdf5, which needs CMake 3.19.
if(LAPH_ARCH STREQUAL "PARALLEL")
   set(HDF5_PREFER_PARALLEL TRUE)
endif()
find_package(HDF5 1.10 COMPONENTS C)
if(NOT HDF5_FOUND)
   message(FATAL_ERROR "No HDF5 library (version 1.10 or later) found: quda_laph writes its output files in HDF5. "
                       "Load an HDF5 module (its compiler wrapper h5pcc, or h5cc for a serial build, on the PATH), "
                       "or give the HDF5 installation with -DHDF5_ROOT=<its install folder> (wiki/Building.md#hdf5)")
endif()
#  The kind of HDF5 must match ARCH. HDF5_IS_PARALLEL is NONE when an hdf5-config.cmake does not say; then the
#  sources check it themselves when they are compiled (H5_HAVE_PARALLEL of HDF5's header).
if(HDF5_IS_PARALLEL STREQUAL "NONE")
   set(LAPH_HDF5_KIND "parallel or serial: not said by its hdf5-config.cmake, checked when compiling")
elseif(HDF5_IS_PARALLEL)
   set(LAPH_HDF5_KIND "parallel")
else()
   set(LAPH_HDF5_KIND "serial")
endif()
if(LAPH_ARCH STREQUAL "PARALLEL" AND LAPH_HDF5_KIND STREQUAL "serial")
   message(FATAL_ERROR "ARCH=PARALLEL needs an HDF5 built with MPI (parallel HDF5, compiler wrapper h5pcc), but the "
                       "HDF5 found (${HDF5_C_LIBRARIES}) is serial. Load the HDF5 module of the MPI toolchain, or "
                       "give a parallel HDF5 with -DHDF5_ROOT=<its install folder> (wiki/Building.md#hdf5)")
elseif(LAPH_ARCH STREQUAL "SERIAL" AND LAPH_HDF5_KIND STREQUAL "parallel")
   message(FATAL_ERROR "ARCH=SERIAL needs a serial HDF5 (compiler wrapper h5cc), but the HDF5 found "
                       "(${HDF5_C_LIBRARIES}) was built with MPI. Give a serial HDF5 with "
                       "-DHDF5_ROOT=<its install folder> (wiki/Building.md#hdf5)")
endif()

#  *******************************************************************************************************************
#  *   GENPERAMB_CONTRACT: where the generalized perambulators are contracted                                        *
#  *******************************************************************************************************************
#  Contraction of the generalized perambulators (LAPH_GENER_PERAMBULATORS):
#    HOST   (default): host CBLAS zgemm on the CPU (works everywhere, also with HIP)
#    CUBLAS          : cuBLAS on the GPU, called from the host code (needs a CUDA build of QUDA)
set(GENPERAMB_CONTRACT "HOST" CACHE STRING "Generalized perambulator contraction: HOST or CUBLAS")
set_property(CACHE GENPERAMB_CONTRACT PROPERTY STRINGS HOST CUBLAS)
if(GENPERAMB_CONTRACT STREQUAL "CUBLAS")
   message(STATUS "generalized perambulator contraction on the GPU with cuBLAS")
   add_compile_definitions(USE_CUBLAS_CONTRACTION)
   if(QUDA_TARGET_HIP)
      message(FATAL_ERROR "GENPERAMB_CONTRACT=CUBLAS needs a CUDA build of QUDA, but the QUDA in ${QUDA_PREFIX} "
                          "was built for HIP: use GENPERAMB_CONTRACT=HOST")
   endif()
elseif(GENPERAMB_CONTRACT STREQUAL "HOST")
   message(STATUS "generalized perambulator contraction on the host with CBLAS")
else()
   message( FATAL_ERROR "GENPERAMB_CONTRACT must be HOST or CUBLAS" )
endif()

#  *******************************************************************************************************************
#  *   The exponentiated clover term: does this QUDA have it?                                                        *
#  *******************************************************************************************************************
#  <ExponentialClover> selects the exponentiated clover term through the field clover_exponential of QUDA's struct
#  QudaInvertParam. Only a QUDA that implements the term has that field; upstream QUDA does not. CMake compiles a tiny
#  test program against QUDA's quda.h to find out, and defines HAVE_CLOVER_EXPONENTIAL if the field is there. Without
#  it, quda_laph is still built, and a run that asks for the exponentiated term stops with an error when its
#  perambulator task sets up the solver (QuarkActionInfo, wiki/Building.md#which-quda).
#  cmake_push_check_state/cmake_pop_check_state keep the include folder given to the test (CMAKE_REQUIRED_INCLUDES)
#  away from any later check. The result is cached by CMake; unset() forgets it first, so that every configure run
#  tests the QUDA of the current QUDA_DIR.
include(CheckStructHasMember)
include(CMakePushCheckState)
cmake_push_check_state(RESET)
set(CMAKE_REQUIRED_INCLUDES ${QUDA_INCDIR})
unset(HAVE_CLOVER_EXPONENTIAL CACHE)
check_struct_has_member("QudaInvertParam" clover_exponential "quda.h" HAVE_CLOVER_EXPONENTIAL LANGUAGE CXX)
cmake_pop_check_state()
if(HAVE_CLOVER_EXPONENTIAL)
   add_compile_definitions(HAVE_CLOVER_EXPONENTIAL)
   set(LAPH_EXPONENTIAL_CLOVER "yes (QUDA's QudaInvertParam has clover_exponential)")
else()
   set(LAPH_EXPONENTIAL_CLOVER "no (QUDA's QudaInvertParam has no clover_exponential: <ExponentialClover> is refused)")
endif()

#  *******************************************************************************************************************
#  *   The GPU toolkit                                                                                               *
#  *******************************************************************************************************************
#  The headers and libraries of the CUDA (or ROCm) toolkit go on the include and library paths of quda_laph. By
#  default they are those of the toolkit that QUDA's package found: CUDA for a CUDA build of QUDA (CUDAToolkit_...),
#  ROCm for a HIP build (ROCM_PATH), the same toolkit QUDA uses. GPUTOOLKIT_DIR, the root folder of a toolkit,
#  overrides this; its include/ and lib64/ are used.
set(GPUTOOLKIT_DIR "" CACHE PATH "Root of the CUDA or ROCm toolkit; empty: the toolkit found by QUDA's package")
if(NOT GPUTOOLKIT_DIR STREQUAL "")
   set(GPUTOOLKIT_INCDIR ${GPUTOOLKIT_DIR}/include)
   set(GPUTOOLKIT_LIBDIR ${GPUTOOLKIT_DIR}/lib64)
   set(GPUTOOLKIT_ORIGIN "GPUTOOLKIT_DIR")
elseif(CUDAToolkit_FOUND)
   set(GPUTOOLKIT_INCDIR ${CUDAToolkit_INCLUDE_DIRS})
   set(GPUTOOLKIT_LIBDIR ${CUDAToolkit_LIBRARY_DIR})
   set(GPUTOOLKIT_ORIGIN "the CUDA toolkit found by QUDA's package")
elseif(QUDA_TARGET_HIP AND ROCM_PATH)
   set(GPUTOOLKIT_INCDIR ${ROCM_PATH}/include)
   set(GPUTOOLKIT_LIBDIR ${ROCM_PATH}/lib)
   set(GPUTOOLKIT_ORIGIN "ROCM_PATH of QUDA's package")
else()
   message(FATAL_ERROR "GPUTOOLKIT_DIR must be set: QUDA's package found no GPU toolkit. Give the root folder of "
                       "the CUDA (or ROCm) toolkit that QUDA was built with, e.g. -DGPUTOOLKIT_DIR=$CUDA_HOME")
endif()

#  *******************************************************************************************************************
#  *   The program                                                                                                   *
#  *******************************************************************************************************************
#  The include and library folders of QUDA and of the GPU toolkit. These directory-wide commands come before
#  add_executable(), so that the target below gets them. libquda is linked by its name (-lquda), found in QUDA_LIBDIR.
include_directories(${QUDA_INCDIR})
include_directories(${GPUTOOLKIT_INCDIR})
link_directories(${QUDA_LIBDIR})
link_directories(${GPUTOOLKIT_LIBDIR})

#  The CBLAS library, as an "imported" target: a library built elsewhere, with its file and its header folder, which
#  target_link_libraries() below passes on to the compile and link commands of quda_laph.
add_library(cblas SHARED IMPORTED)
set_target_properties(cblas PROPERTIES
                      IMPORTED_LOCATION "${CBLAS_LIB}"
                      INTERFACE_INCLUDE_DIRECTORIES "${CBLAS_INC}")

add_executable(quda_laph)

#  The sources are sorted into one folder per tier: a file may include headers of its own
#  tier and of lower tiers, never of a higher one (tests/test_layout.py checks this, and the
#  wiki has a page per tier and per file).  Every .cc file must be listed here, in its folder.
#  The list keeps the order it had before the move to the tier folders (quda_laph.cc first,
#  then almost alphabetical): it is the link order, which fixes the order in which the global objects
#  of different files are initialised, so changing it is not a pure move.  New files are appended.
target_sources(quda_laph PRIVATE
    tier6_tasks/quda_laph.cc
    tier1_infrastructure/byte_handler.cc
    tier5_handlers/dilution_handler.cc
    tier4_info/dilution_scheme_info.cc
    tier5_handlers/field_ops.cc
    tier4_info/field_smearing_info.cc
    tier3_io/filelist_info.cc
    tier5_handlers/gauge_configuration_handler.cc
    tier4_info/gauge_configuration_info.cc
    tier5_handlers/gen_perambulator_kernels.cc
    tier5_handlers/gen_perambulator_gpu.cc
    tier5_handlers/gluon_smearing_handler.cc
    tier4_info/inverter_info.cc
    tier4_info/laph_eigen_info.cc
    tier5_handlers/laph_noise.cc
    tier4_info/laph_noise_info.cc
    tier1_infrastructure/laph_stdio.cc
    tier2_containers/latt_field.cc
    tier2_containers/layout_info.cc
    tier2_containers/momenta.cc
    tier5_handlers/perambulator_handler.cc
    tier4_info/quark_action_info.cc
    tier5_handlers/quark_smearing_handler.cc
    tier4_info/quda_info.cc
    tier5_handlers/read_gauge_field.cc
    tier1_infrastructure/stop_watch.cc
    tier6_tasks/task_quark_perambulators.cc
    tier6_tasks/task_smear_gauge_field.cc
    tier6_tasks/task_smear_quark_field.cc
    tier1_infrastructure/utils.cc
    tier1_infrastructure/verbosity_info.cc
    tier1_infrastructure/xml_handler.cc
    tier3_io/hdf5_handler.cc
    tier3_io/laph_h5_layout.cc
    tier3_io/perambulator_h5_file.cc
    )

#  The local includes name the folder of the header, relative to this directory, e.g.
#  #include "tier1_infrastructure/xml_handler.h", so only this directory goes on the include
#  path, not the tier folders themselves.  This is needed: QUDA has a header array.h of its
#  own, which its headers include as <array.h>, and with the tier folders on the include path
#  either QUDA would pick up tier2_containers/array.h or quda_laph would pick up QUDA's, depending
#  on the order of the paths.  No header lies directly in this directory, so none can clash.
target_include_directories(quda_laph PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(quda_laph PUBLIC cblas)
target_link_libraries(quda_laph PUBLIC quda)

#  MPI (parallel build): quda_laph calls MPI itself (MPI_Init, MPI-IO, reductions). The target MPI::MPI_CXX carries
#  the include folder, libraries and flags of the MPI library, so that a plain compiler (g++) works as well as the MPI
#  wrapper mpicxx (for which it adds nothing new). QUDA's package has normally created it already, from the MPI that
#  QUDA was built with; otherwise CMake's FindMPI looks for one.
if(LAPH_ARCH STREQUAL "PARALLEL")
   if(NOT TARGET MPI::MPI_CXX)
      find_package(MPI REQUIRED COMPONENTS CXX)
   endif()
   target_link_libraries(quda_laph PUBLIC MPI::MPI_CXX)
endif()

#  HDF5: its header folders, the macros its wrapper asks for (target_compile_definitions drops their leading -D), and
#  its library, with the libraries it needs in turn (such as libz), as the wrapper lists them.
target_include_directories(quda_laph PRIVATE ${HDF5_INCLUDE_DIRS})
target_compile_definitions(quda_laph PRIVATE ${HDF5_DEFINITIONS})
target_link_libraries(quda_laph PUBLIC ${HDF5_C_LIBRARIES})

#  OpenMP, if CMake finds it (GCC has it): quda_laph is then compiled with it (-fopenmp), and the host loops of the
#  generalized perambulators (and the reordering of the gauge links read from a CLS file) use OMP_NUM_THREADS threads.
find_package(OpenMP)
if(OpenMP_CXX_FOUND)
   target_link_libraries(quda_laph PUBLIC OpenMP::OpenMP_CXX)
endif()

#  cuBLAS for the GPU contraction.  The CUDA:: targets come from the CUDA toolkit, which
#  find_package(QUDA) has normally found already; otherwise look in GPUTOOLKIT_DIR.
#  Only cuBLAS and the STATIC CUDA runtime are linked: QUDA hands CUDA::cudart_static to its
#  users, and linking the shared runtime (CUDA::cudart) as well would put a second runtime
#  in the program.  gen_perambulator_gpu.cc also takes QUDA's GPU from the CUDA driver, so
#  it uses the right GPU in any case; CUDA::cuda_driver (libcuda) comes with QUDA.
if(GENPERAMB_CONTRACT STREQUAL "CUBLAS")
   if(NOT TARGET CUDA::cublas)
      if(NOT CUDAToolkit_ROOT)
         set(CUDAToolkit_ROOT ${GPUTOOLKIT_DIR})
      endif()
      find_package(CUDAToolkit REQUIRED)
   endif()
   target_link_libraries(quda_laph PUBLIC CUDA::cublas CUDA::cudart_static CUDA::cuda_driver)
endif()

#  "cmake --install build" copies the program to <CMAKE_INSTALL_PREFIX>/bin/quda_laph.
install(TARGETS quda_laph)

#  *******************************************************************************************************************
#  *   Summary                                                                                                       *
#  *******************************************************************************************************************
#  What this configuration chose, in one place: the lines to compare when two builds behave differently.
if(OpenMP_CXX_FOUND)
   set(LAPH_OPENMP "yes (OMP_NUM_THREADS threads in the host loops)")
else()
   set(LAPH_OPENMP "no")
endif()
string(REPLACE ";" ", " LAPH_GPU_INCDIRS "${GPUTOOLKIT_INCDIR}")
message(STATUS "")
message(STATUS "quda_laph configuration:")
message(STATUS "  QUDA                : ${QUDA_PREFIX} (${QUDA_DESCRIPTION})")
message(STATUS "  ARCH                : ${LAPH_ARCH} (${LAPH_ARCH_ORIGIN})")
message(STATUS "  host CBLAS          : ${HOSTCBLAS}, ${CBLAS_LIB} (header in ${CBLAS_INC})")
message(STATUS "  GPU toolkit         : ${LAPH_GPU_INCDIRS}, ${GPUTOOLKIT_LIBDIR} (from ${GPUTOOLKIT_ORIGIN})")
message(STATUS "  HDF5                : ${HDF5_VERSION}, ${LAPH_HDF5_KIND} (${HDF5_C_LIBRARIES})")
message(STATUS "  GENPERAMB_CONTRACT  : ${GENPERAMB_CONTRACT}")
message(STATUS "  exponential clover  : ${LAPH_EXPONENTIAL_CLOVER}")
message(STATUS "  OpenMP              : ${LAPH_OPENMP}")
message(STATUS "  C++ standard        : C++${CMAKE_CXX_STANDARD}")
message(STATUS "  build type          : ${CMAKE_BUILD_TYPE}")
message(STATUS "  install prefix      : ${CMAKE_INSTALL_PREFIX}")
message(STATUS "")
