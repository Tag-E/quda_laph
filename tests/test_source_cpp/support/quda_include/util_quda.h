#pragma once

// *******************************************************************************************************************
// *                                                                                                                 *
// *   Stand-in for QUDA's util_quda.h, for the C++ tests only (tests/test_source_cpp/).                             *
// *                                                                                                                 *
// *   QUDA's util_quda.h declares QUDA's printing and error functions, and pulls in much of QUDA's internals        *
// *   (communication, memory, tuning), which need a GPU build. quda_laph includes it in                             *
// *   source/tier1_infrastructure/utils.cc and uses only:                                                           *
// *                                                                                                                 *
// *     - the namespace quda (utils.cc says "using namespace quda;");                                               *
// *     - errorQuda(...), which prints an error and ends the program (laph_abort(), the end of every errorLaph).    *
// *                                                                                                                 *
// *   Here errorQuda(...) throws quda_laph_test::Abort instead of ending the program, so that a test can check      *
// *   that the code stops, and go on (support/test_support.h). In a parallel build utils.cc also calls QUDA's       *
// *   communication functions (quda::comm_rank, ...); the tests build the serial code only (ARCH_SERIAL), which     *
// *   does not.                                                                                                     *
// *                                                                                                                 *
// *   A file of source/ that needs more of util_quda.h (getVerbosity, setVerbosity, ...) does not compile until     *
// *   the stand-in declares it, here or in support/quda_stand_in.cc.                                                *
// *                                                                                                                 *
// *******************************************************************************************************************

#include "test_support.h"  // quda_laph_test::raise_quda_error, which the macro below calls

/** @brief QUDA's namespace: declared (empty) so that "using namespace quda;" in utils.cc compiles. */
namespace quda {}

/** @brief Stand-in for QUDA's errorQuda(format, ...): formats the message as printf does, prints it to stderr and
 *  throws quda_laph_test::Abort (QUDA's own macro prints it and ends the program). __FILE__ and __LINE__ are the
 *  file and the line of the call, which the Abort records.
 */
#define errorQuda(...) ::quda_laph_test::raise_quda_error(__FILE__, __LINE__, __VA_ARGS__)
