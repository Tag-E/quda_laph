cmake_minimum_required(VERSION 3.18)

project(QudaLaph
    VERSION 1.0
    DESCRIPTION "Lattice QCD applications using QUDA and the stochastic Laph method"
    LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
include(GNUInstallDirs)
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)

set(ARCH "INVALID" CACHE STRING "Must set either -DARCH=PARALLEL or -DARCH=SERIAL" )
if(ARCH STREQUAL "PARALLEL")
   message(STATUS "parallel build")
   add_compile_definitions(ARCH_PARALLEL)
   add_compile_definitions(MPI_COMMS)
   add_compile_definitions(MULTI_GPU)
elseif(ARCH STREQUAL "SERIAL")
   message(STATUS "serial build")
   add_compile_definitions(ARCH_SERIAL)
else()
   message( FATAL_ERROR "Must define ARCH to be PARALLEL or SERIAL" )
endif()

set(HOSTCBLAS "INVALID" CACHE STRING "Must define HOSTCBLAS")
if(HOSTCBLAS STREQUAL "GSLCBLAS")
   message(STATUS "using GSL cblas on hosts")
   add_compile_definitions(USE_GSL_CBLAS)
elseif(HOSTCBLAS STREQUAL "OPENBLAS")
   message(STATUS "using OPENblas on hosts")
   add_compile_definitions(USE_OPENBLAS)
else()
   message( FATAL_ERROR "Must define HOSTCBLAS to be GSLCBLAS or OPENBLAS" )
endif()

#  Contraction of the generalized perambulators (LAPH_GENER_PERAMBULATORS):
#    HOST   (default): host CBLAS zgemm on the CPU (works everywhere, also with HIP)
#    CUBLAS          : cuBLAS on the GPU, called from the host code (needs a CUDA build of QUDA)
set(GENPERAMB_CONTRACT "HOST" CACHE STRING "Generalized perambulator contraction: HOST or CUBLAS")
if(GENPERAMB_CONTRACT STREQUAL "CUBLAS")
   message(STATUS "generalized perambulator contraction on the GPU with cuBLAS")
   add_compile_definitions(USE_CUBLAS_CONTRACTION)
elseif(GENPERAMB_CONTRACT STREQUAL "HOST")
   message(STATUS "generalized perambulator contraction on the host with CBLAS")
else()
   message( FATAL_ERROR "GENPERAMB_CONTRACT must be HOST or CUBLAS" )
endif()

if(NOT GPUTOOLKIT_DIR)
   message(FATAL_ERROR "GPUTOOLKIT_DIR must be set")
endif()
if(NOT QUDA_DIR)
   message(FATAL_ERROR "QUDA_DIR must be set")
endif()

set(CMAKE_SKIP_RPATH FALSE)
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)
set(QUDA_LIBDIR ${QUDA_DIR}/lib)
set(QUDA_INCDIR ${QUDA_DIR}/include)

#  Include the GPUTOOLKIT library
set(GPUTOOLKIT_INCDIR ${GPUTOOLKIT_DIR}/include)
set(GPUTOOLKIT_LIBDIR ${GPUTOOLKIT_DIR}/lib64)
add_library(gputoolkitlib INTERFACE IMPORTED )
set_target_properties( gputoolkitlib PROPERTIES IMPORTED_LOCATION ${GPUTOOLKIT_LIBDIR} )

include_directories(${QUDA_INCDIR})
include_directories(${GPUTOOLKIT_INCDIR})
link_directories(${QUDA_LIBDIR})
link_directories(${GPUTOOLKIT_LIBDIR})

#  openmp library
#set(OMP_LIB /usr/lib64/libgomp.so.1)
#add_library(omplib SHARED IMPORTED)
#set_target_properties( omplib PROPERTIES IMPORTED_LOCATION ${OMP_LIB} )

#  CBLAS library
add_library(cblas SHARED IMPORTED)
set_target_properties(cblas PROPERTIES
                      IMPORTED_LOCATION ${CBLAS_LIB}
                      INTERFACE_INCLUDE_DIRECTORIES ${CBLAS_INC})

set(QUDA_DIR ${QUDA_DIR}/lib/cmake/QUDA)
find_package(QUDA REQUIRED)
#find_package(MPI REQUIRED)

add_executable(quda_laph)

#  The sources are sorted into one folder per tier: a file may include headers of its own
#  tier and of lower tiers, never of a higher one (tests/test_layout.py checks this, and the
#  wiki has a page per tier and per file).  Every .cc file must be listed here, in its folder.
#  The list keeps the order it had before the move to the tier folders (quda_laph.cc first,
#  then almost alphabetical): it is the link order, which fixes the order in which the global objects
#  of different files are initialised, so changing it is not a pure move.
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
    tier3_io/io_fm_handler.cc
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
    )

#  The local includes name the folder of the header, relative to this directory, e.g.
#  #include "tier1_infrastructure/xml_handler.h", so only this directory goes on the include
#  path, not the tier folders themselves.  This is needed: QUDA has a header array.h of its
#  own, which its headers include as <array.h>, and with the tier folders on the include path
#  either QUDA would pick up tier2_containers/array.h or quda_laph would pick up QUDA's, depending
#  on the order of the paths.  No header lies directly in this directory, so none can clash.
target_include_directories(quda_laph PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(quda_laph PUBLIC cblas)
target_link_libraries(quda_laph PUBLIC gputoolkitlib)
target_link_libraries(quda_laph PUBLIC quda)

#  OpenMP (threads in the host loops of the contraction; the build script also passes -fopenmp)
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

install(TARGETS quda_laph)
