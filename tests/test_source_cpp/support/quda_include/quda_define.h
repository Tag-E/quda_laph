#pragma once

// *******************************************************************************************************************
// *                                                                                                                 *
// *   Stand-in for QUDA's quda_define.h, for the C++ tests only (tests/test_source_cpp/).                           *
// *                                                                                                                 *
// *   QUDA's public header quda.h, which the tests use as it is (downloaded by                                      *
// *   tests/test_source_cpp/CMakeLists.txt), includes quda_define.h. That file is not part of QUDA's sources:       *
// *   QUDA's own CMake writes it when QUDA is configured, with the options of that build (the GPU architecture, the *
// *   Dirac operators built, ...). quda.h itself uses none of its macros (checked at the commit QUDA_HEADERS_COMMIT *
// *   of that CMakeLists.txt), so an empty file is enough here.                                                     *
// *                                                                                                                 *
// *******************************************************************************************************************
