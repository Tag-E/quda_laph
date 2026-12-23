// *******************************************************************************************************************
// *                                                                                                                 *
// *   Stand-ins for the QUDA functions that the files of source/ under test call, for the C++ tests only            *
// *   (tests/test_source_cpp/), and the helpers declared in support/test_support.h.                                 *
// *                                                                                                                 *
// *   The real functions are in QUDA's library (libquda), which needs a GPU. The stand-ins have the declarations    *
// *   of QUDA's quda.h (the real header), so a call in source/ links to them unchanged. They do no work: they       *
// *   count their calls (quda_calls()), so that a test can check that the code called them.                         *
// *                                                                                                                 *
// *   A file of source/ added to the tests (QUDA_LAPH_SOURCES_UNDER_TEST in CMakeLists.txt) that calls another      *
// *   QUDA function fails to link ("undefined reference to ..."): add its stand-in here.                            *
// *                                                                                                                 *
// *******************************************************************************************************************

#include "test_support.h"

#include <quda.h>  // QUDA's public C interface: the declarations of the functions defined below

#include <cstdarg>  // va_list, va_start, va_copy, va_end: the variable arguments of raise_quda_error
#include <cstdio>   // std::vsnprintf, std::fprintf
#include <string>

namespace quda_laph_test {

// Formats the message as printf would, prints it and throws it (see test_support.h).
void raise_quda_error(const char* file, int line, const char* format, ...)
{
  // The "..." arguments are read through a va_list. vsnprintf is called twice: first with no buffer, which only
  // returns the length of the formatted message, then to write it into a string of that length. A va_list can be
  // used only once, hence the copy for the first call.
  va_list arguments;
  va_start(arguments, format);
  va_list arguments_copy;
  va_copy(arguments_copy, arguments);
  const int length = std::vsnprintf(nullptr, 0, format, arguments_copy);
  va_end(arguments_copy);
  std::string message(length > 0 ? length : 0, '\0');
  if (length > 0) {
    // length + 1: vsnprintf also writes the terminating '\0', which goes where std::string keeps its own
    std::vsnprintf(message.data(), message.size() + 1, format, arguments);
  }
  va_end(arguments);

  // To stderr, as QUDA prints its errors, so that the message shows in the output of a test that fails.
  std::fprintf(stderr, "ERROR (stand-in of QUDA's errorQuda, %s:%d): %s\n", file, line, message.c_str());
  throw Abort{message, file, line};
}

// The counts live in a function-local static object, created at the first call (see test_support.h).
QudaCallCounts& quda_calls()
{
  static QudaCallCounts counts;
  return counts;
}

}  // namespace quda_laph_test

// ---- QUDA's C interface (quda.h) ----------------------------------------------------------------------------------
// quda.h declares these functions inside extern "C" { ... }, so these definitions get C linkage too (no C++ name
// mangling), as in libquda. They are called by QudaInfo::clearDevice() (source/tier4_info/quda_info.cc), which
// laph_abort() calls before every stop of the program.

/** @brief Stand-in for QUDA's freeGaugeQuda(), which frees the gauge configuration on the device: counts the call. */
void freeGaugeQuda(void) { ++quda_laph_test::quda_calls().freeGaugeQuda; }

/** @brief Stand-in for QUDA's freeGaugeSmearedQuda(), which frees the smeared gauge field on the device: counts the
 *  call. */
void freeGaugeSmearedQuda(void) { ++quda_laph_test::quda_calls().freeGaugeSmearedQuda; }

/** @brief Stand-in for QUDA's freeCloverQuda(), which frees the clover field on the device: counts the call. */
void freeCloverQuda(void) { ++quda_laph_test::quda_calls().freeCloverQuda; }
