#  *******************************************************************************************************************
#  *                                                                                                                 *
#  *   The C++ tests of quda_laph: test programs that compile files of source/ and check what they do.               *
#  *                                                                                                                 *
#  *   This is a CMake project of its own, separate from the program's (source/CMakeLists.txt), which it leaves      *
#  *   untouched: the program needs QUDA and a GPU, the tests need neither. Build and run them from the root of the  *
#  *   repository (wiki/Development.md#the-c-unit-tests):                                                            *
#  *                                                                                                                 *
#  *       cmake -S tests/test_source_cpp -B build/tests                                                             *
#  *       cmake --build build/tests --parallel                                                                      *
#  *       ctest --test-dir build/tests --output-on-failure                                                          *
#  *                                                                                                                 *
#  *   (with the cmake and ctest of the development venv, .venv/bin/, on a computer without CMake).                  *
#  *                                                                                                                 *
#  *   How the tests are built:                                                                                      *
#  *     - The files of source/ are compiled unchanged, as a serial build (ARCH_SERIAL) in C++20, like the program.  *
#  *       Only QUDA is replaced: its public C header quda.h is the real one, downloaded from QUDA's repository at a *
#  *       fixed commit; the internal QUDA headers that quda_laph includes (util_quda.h, timer.h) and the QUDA       *
#  *       functions it calls are stand-ins, in support/ (support/quda_include/ and support/quda_stand_in.cc).       *
#  *     - The tests are written with GoogleTest, a C++ test library, downloaded at a fixed release.                 *
#  *     - Every file tier<N>_<name>/test_<module>.cc is a test program, which tests source/tier<N>_<name>/<module>. *
#  *       It is found automatically: a new test file needs no change here, only a new configure run (which the      *
#  *       build does by itself when the folder changes).                                                            *
#  *     - CTest, CMake's test runner, runs every test (every TEST(...) of the files) in a process of its own.       *
#  *     - The code is checked at run time by AddressSanitizer (memory errors: out-of-bounds accesses, use after     *
#  *       free, leaks) and UndefinedBehaviorSanitizer (integer overflow, invalid shifts, ...), which turn such an   *
#  *       error into a failed test, and by the bounds checks of the standard library (_GLIBCXX_ASSERTIONS).         *
#  *                                                                                                                 *
#  *   The options (cmake -D<NAME>=<value> at the configure step):                                                   *
#  *       QUDA_LAPH_TEST_SANITIZERS   ON (default) or OFF: the run-time checks above                                *
#  *       CMAKE_BUILD_TYPE            Debug by default (no optimization, debugging information)                     *
#  *                                                                                                                 *
#  *   The first configure run downloads GoogleTest and QUDA's headers (network needed); they are kept in the build  *
#  *   folder, so later runs work offline. Both are pinned by their SHA256 checksum: a download that differs from    *
#  *   the expected file stops the configuration.                                                                    *
#  *                                                                                                                 *
#  *******************************************************************************************************************

#  3.24: the oldest CMake with every command used here (DOWNLOAD_EXTRACT_TIMESTAMP of FetchContent).
cmake_minimum_required(VERSION 3.24)

project(QudaLaphTests
    DESCRIPTION "The C++ tests of quda_laph: files of source/ compiled against stand-ins of QUDA"
    LANGUAGES CXX)

#  The folder source/ of the repository (two levels above this file), whose files are tested.
get_filename_component(QUDA_LAPH_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../source" ABSOLUTE)

#  ---- The C++ standard: the program's (source/CMakeLists.txt) ------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

#  ---- The build type -----------------------------------------------------------------------------------------------
#  Debug (no optimization, debugging information) unless another is given: the sanitizers' reports then name the
#  lines of the code. A multi-config generator (e.g. Ninja Multi-Config) has no single build type: it is left alone.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
   set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type: Debug (default), RelWithDebInfo, Release or MinSizeRel" FORCE)
   set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug RelWithDebInfo Release MinSizeRel)
endif()

#  ---- The run-time checks ------------------------------------------------------------------------------------------
#  -fsanitize=address,undefined: the compiler adds checks of every memory access and of the operations whose result C++
#  leaves undefined; a failed check prints where it happened and ends the program, so the test fails.
#  -fno-sanitize-recover=all makes every UndefinedBehaviorSanitizer report end the program (by default some only
#  print a message, which a passing test would hide). -fno-omit-frame-pointer gives complete call stacks in the
#  reports. _GLIBCXX_ASSERTIONS turns on the checks of GCC's standard library (an index out of the range of a
#  std::vector, front() of an empty container, ...); it does not change the layout of the library's types.
#  The flags are set for the whole folder, before GoogleTest is added below, so that GoogleTest gets them too.
option(QUDA_LAPH_TEST_SANITIZERS "Check memory accesses and undefined behaviour at run time (ASan, UBSan)" ON)
if(QUDA_LAPH_TEST_SANITIZERS)
   add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
   add_link_options(-fsanitize=address,undefined)
   add_compile_definitions(_GLIBCXX_ASSERTIONS)
endif()

#  *******************************************************************************************************************
#  *   GoogleTest                                                                                                    *
#  *******************************************************************************************************************
#  GoogleTest (https://github.com/google/googletest, BSD-3-Clause) provides the macros the tests are written with
#  (TEST, EXPECT_EQ, EXPECT_THROW, ...) and a main() that runs them (the library gtest_main). FetchContent downloads
#  the release archive at the configure step, checks its SHA256 checksum, and adds GoogleTest's own CMake project to
#  this one, so it is compiled with the tests. To move to a newer release, change the version in the address and the
#  checksum (sha256sum of the new archive), and run the tests.
#  INSTALL_GTEST=OFF: "cmake --install" would otherwise copy GoogleTest; BUILD_GMOCK=OFF: GoogleTest's library of mock
#  objects (gMock) is not used. As cache variables, they can still be changed with -D on the command line.
include(FetchContent)
set(INSTALL_GTEST OFF CACHE BOOL "Install GoogleTest along with the tests (not needed)")
set(BUILD_GMOCK OFF CACHE BOOL "Build gMock, GoogleTest's library of mock objects (not used by the tests)")
FetchContent_Declare(googletest
    URL https://github.com/google/googletest/releases/download/v1.18.0/googletest-1.18.0.tar.gz
    URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(googletest)

#  *******************************************************************************************************************
#  *   QUDA's public C headers                                                                                       *
#  *******************************************************************************************************************
#  The files of source/ include quda.h, QUDA's C interface, for its types (QudaPrecision, QudaInvertParam, ...), its
#  enumerations (QUDA_SILENT, ...) and the declarations of its functions. The real header is used, with the two it
#  includes (enum_quda.h, quda_constants.h), downloaded from QUDA's repository (lattice/quda, branch develop) at the
#  commit QUDA_HEADERS_COMMIT. That QUDA has no exponentiated clover term (no field clover_exponential): the tests
#  build quda_laph as for upstream QUDA, without HAVE_CLOVER_EXPONENTIAL (wiki/Building.md#which-quda).
#  The headers go into <build folder>/quda_headers/. A file that is already there with the expected checksum is not
#  downloaded again; file(DOWNLOAD ... EXPECTED_HASH) refuses a file with another checksum. To move to another QUDA
#  commit, change QUDA_HEADERS_COMMIT and the three checksums (sha256sum of the files at that commit).
set(QUDA_HEADERS_COMMIT 914b462d802e515eb20b7313f2cd9d0b1264b8f4)
set(QUDA_HEADERS_DIR "${CMAKE_CURRENT_BINARY_DIR}/quda_headers")
set(QUDA_HEADERS
    "quda.h=6e59fbd1e7a5ede4786daa883e93b9d25a52a44dcb0b60523e7743884b8fb4a3"
    "enum_quda.h=24bec2f820dde10889b43f164976ef0279e99741cbe37f90c0b338c54c36d3a6"
    "quda_constants.h=a64e56c7700ab6aa7f7db3a00b12fcfa4f300eec1a74f55f5924a72d111e3061")
foreach(entry IN LISTS QUDA_HEADERS)
   #  Split "name=checksum" at the "=".
   string(REPLACE "=" ";" entry "${entry}")
   list(GET entry 0 header_name)
   list(GET entry 1 header_sha256)
   set(header_path "${QUDA_HEADERS_DIR}/${header_name}")
   set(header_actual "")
   if(EXISTS "${header_path}")
      file(SHA256 "${header_path}" header_actual)
   endif()
   if(NOT header_actual STREQUAL header_sha256)
      set(header_url "https://raw.githubusercontent.com/lattice/quda/${QUDA_HEADERS_COMMIT}/include/${header_name}")
      message(STATUS "Downloading ${header_url}")
      file(DOWNLOAD "${header_url}" "${header_path}" EXPECTED_HASH SHA256=${header_sha256} TLS_VERIFY ON
           STATUS header_status)
      #  STATUS is a list "<code>;<message>": a code other than 0 is a failed download (no network, wrong address).
      list(GET header_status 0 header_code)
      if(NOT header_code EQUAL 0)
         list(GET header_status 1 header_message)
         message(FATAL_ERROR "Could not download QUDA's ${header_name} from ${header_url}: ${header_message}. "
                             "The first configure run of the tests needs a network connection.")
      endif()
   endif()
endforeach()

#  *******************************************************************************************************************
#  *   The stand-ins of QUDA (support/)                                                                              *
#  *******************************************************************************************************************
#  A static library: support/quda_stand_in.cc defines the QUDA functions that the files under test call, and the
#  helpers of support/test_support.h. Whatever links to it gets its include folders, in this order:
#    support/               test_support.h, for the stand-ins and the tests;
#    support/quda_include/  the stand-ins of QUDA's headers util_quda.h and timer.h, and of the quda_define.h that
#                           quda.h includes (QUDA's CMake would write it);
#    quda_headers/          the real quda.h, enum_quda.h and quda_constants.h, as a SYSTEM folder (-isystem): the
#                           compiler searches it after the others and reports no warnings from its headers.
add_library(quda_laph_test_support STATIC support/quda_stand_in.cc)
target_include_directories(quda_laph_test_support PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/support"
    "${CMAKE_CURRENT_SOURCE_DIR}/support/quda_include")
target_include_directories(quda_laph_test_support SYSTEM PUBLIC "${QUDA_HEADERS_DIR}")
target_compile_options(quda_laph_test_support PRIVATE -Wall -Wextra)

#  *******************************************************************************************************************
#  *   The files of source/ under test                                                                               *
#  *******************************************************************************************************************
#  The files of source/ that compile and link against the stand-ins, as one static library: a test program links only
#  the parts it uses. The list is explicit, not every file of source/: a file joins it when the stand-ins it needs
#  exist. The other files, and what they wait for:
#    tier 3: hdf5_handler.cc, laph_h5_layout.cc, perambulator_h5_file.cc: the HDF5 library (libhdf5-dev on Ubuntu);
#    tier 4: the other Info classes: stand-ins of more QUDA functions (newQudaInvertParam, ...);
#    tier 5: the handlers: CBLAS, HDF5, a toy QUDA solver, and CUDA (gen_perambulator_gpu.cc); the header-only
#            host_global.h needs none of these;
#    tier 6: the tasks and the main program: all of the above.
#  quda_info.cc (tier 4) is here because laph_abort() (tier1_infrastructure/utils.cc) calls QudaInfo::clearDevice().
#  gauge_configuration_info.cc and field_smearing_info.cc (tier 4) hold the keys of HostGlobal (host_global.h); they
#  use QUDA's types and the QudaInfo values of quda_info.cc, but call no QUDA function.
#  The program's include rule applies: only source/ is on the include path (#include "tier1_infrastructure/...").
#  The files of source/ get it as an ordinary folder (PRIVATE); the test programs get it as a SYSTEM folder
#  (INTERFACE: for what links to the library), so that the warnings of the test programs (-Wall -Wextra, below) are
#  about the test code only, not about the headers of source/ they include. ARCH_SERIAL builds the serial code of
#  quda_laph, which does not use MPI; PUBLIC passes it on to the test programs too, which read the same headers.
set(QUDA_LAPH_SOURCES_UNDER_TEST
    tier1_infrastructure/byte_handler.cc
    tier1_infrastructure/laph_stdio.cc
    tier1_infrastructure/stop_watch.cc
    tier1_infrastructure/utils.cc
    tier1_infrastructure/verbosity_info.cc
    tier1_infrastructure/xml_handler.cc
    tier2_containers/latt_field.cc
    tier2_containers/layout_info.cc
    tier2_containers/momenta.cc
    tier3_io/filelist_info.cc
    tier4_info/field_smearing_info.cc
    tier4_info/gauge_configuration_info.cc
    tier4_info/quda_info.cc)
list(TRANSFORM QUDA_LAPH_SOURCES_UNDER_TEST PREPEND "${QUDA_LAPH_SOURCE_DIR}/")
add_library(quda_laph_sources STATIC ${QUDA_LAPH_SOURCES_UNDER_TEST})
target_include_directories(quda_laph_sources PRIVATE "${QUDA_LAPH_SOURCE_DIR}")
target_include_directories(quda_laph_sources SYSTEM INTERFACE "${QUDA_LAPH_SOURCE_DIR}")
target_compile_definitions(quda_laph_sources PUBLIC ARCH_SERIAL)
target_link_libraries(quda_laph_sources PUBLIC quda_laph_test_support)

#  *******************************************************************************************************************
#  *   The test programs                                                                                             *
#  *******************************************************************************************************************
#  One program per test file tier<N>_<name>/test_<module>.cc, named after the file (test_<module>; the names are
#  unique because the module names of source/ are). It links the files under test and gtest_main, GoogleTest's main(),
#  which runs the TESTs of the file. -Wall -Wextra: the compiler's warnings, for the test files only (the files of
#  source/ are compiled as the program compiles them).
#  CONFIGURE_DEPENDS makes the build re-run the configure step when a test file is added or removed.
#  gtest_discover_tests (CMake's module GoogleTest) asks each program, after it is built, for the list of its TESTs,
#  and registers every one with CTest as "<tier folder>.<test group>.<test name>", e.g.
#  "tier1_infrastructure.XMLHandler.ReadsTagsOfEachType". CTest then runs each in a process of its own: the singletons
#  of quda_laph (LayoutInfo, QudaInfo, ...) start fresh in every test. A TEST that runs longer than TIMEOUT seconds
#  fails (an endless loop cannot block the checks).
enable_testing()
include(GoogleTest)
file(GLOB QUDA_LAPH_TEST_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tier*/test_*.cc")
foreach(test_file IN LISTS QUDA_LAPH_TEST_FILES)
   get_filename_component(test_name "${test_file}" NAME_WE)       # test_xml_handler
   get_filename_component(test_folder "${test_file}" DIRECTORY)
   get_filename_component(test_tier "${test_folder}" NAME)        # tier1_infrastructure
   add_executable(${test_name} "${test_file}")
   target_link_libraries(${test_name} PRIVATE quda_laph_sources GTest::gtest_main)
   target_compile_options(${test_name} PRIVATE -Wall -Wextra)
   gtest_discover_tests(${test_name} TEST_PREFIX "${test_tier}." PROPERTIES TIMEOUT 60)
endforeach()

#  ---- Summary ------------------------------------------------------------------------------------------------------
list(LENGTH QUDA_LAPH_TEST_FILES QUDA_LAPH_TEST_COUNT)
message(STATUS "")
message(STATUS "quda_laph tests configuration:")
message(STATUS "  test files          : ${QUDA_LAPH_TEST_COUNT} (tier*/test_*.cc)")
message(STATUS "  QUDA headers        : lattice/quda at ${QUDA_HEADERS_COMMIT}")
message(STATUS "  sanitizers          : ${QUDA_LAPH_TEST_SANITIZERS}")
message(STATUS "  C++ standard        : C++${CMAKE_CXX_STANDARD}")
message(STATUS "  build type          : ${CMAKE_BUILD_TYPE}")
message(STATUS "")
