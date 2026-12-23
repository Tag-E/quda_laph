#ifndef QUDA_LAPH_TEST_SUPPORT_H
#define QUDA_LAPH_TEST_SUPPORT_H

// *******************************************************************************************************************
// *                                                                                                                 *
// *   Support of the C++ tests of tests/test_source_cpp/: what the stand-ins of QUDA and the test programs share.   *
// *                                                                                                                 *
// *   The test programs compile the real files of source/ unchanged; only QUDA is replaced, by the stand-ins of     *
// *   support/quda_include/ (headers) and support/quda_stand_in.cc (functions). Two things connect the stand-ins    *
// *   with the tests:                                                                                               *
// *                                                                                                                 *
// *     - Abort: QUDA's errorQuda() ends the program. Its stand-in throws an Abort instead, so a test can check     *
// *       that the code stops where it must (errorLaph -> laph_abort -> errorQuda) and then carry on:               *
// *                                                                                                                 *
// *           EXPECT_THROW(LaphEnv::errorLaph("bad input"), quda_laph_test::Abort);                                 *
// *                                                                                                                 *
// *     - quda_calls(): how often each stand-in QUDA function was called, e.g. how often freeGaugeQuda() released   *
// *       the gauge field on the device.                                                                            *
// *                                                                                                                 *
// *   And a helper for the tests: StdoutCapture, which collects what printLaph() and errorLaph() write.             *
// *                                                                                                                 *
// *******************************************************************************************************************

#include <iostream>  // std::cout, whose output StdoutCapture redirects
#include <sstream>   // std::ostringstream, the buffer that collects it
#include <string>

/** @brief The helpers shared by the stand-ins of QUDA and the C++ test programs (nothing of quda_laph itself). */
namespace quda_laph_test {

/** @brief What the stand-in of QUDA's errorQuda() throws, instead of ending the program as QUDA does.
 *
 *  The type deliberately does NOT derive from std::exception. quda_laph catches std::exception in several places
 *  (to turn an error of the XML parser into a message, for example); an Abort passes through all of them, as the end
 *  of the program would, and reaches the test, which catches it by its type with EXPECT_THROW(..., Abort).
 *
 *  The program must not throw it from a destructor, or from any other function that may not throw (noexcept): C++
 *  then ends the program with std::terminate. A test of such a path cannot use the stand-in as it is.
 */
struct Abort {
  std::string message;  ///< the message given to errorQuda(), formatted as printf does
  std::string file;     ///< the source file of the errorQuda() call (the __FILE__ of the call)
  int line;             ///< its line (the __LINE__ of the call)
};

/** @brief Formats an error message as printf does, prints it to stderr, and throws an Abort with it.
 *
 *  The stand-in of QUDA's macro errorQuda(...) (support/quda_include/util_quda.h) calls this function, with the file
 *  and the line of the call. The message goes to stderr as QUDA's would, so that it shows in the output of a failed
 *  test. The function never returns ([[noreturn]]): it always leaves by the exception.
 *
 *  @param file    the source file of the call to errorQuda()
 *  @param line    its line
 *  @param format  a printf format, followed by its arguments
 */
[[noreturn]] void raise_quda_error(const char* file, int line, const char* format, ...)
    __attribute__((format(printf, 3, 4)));  // GCC and Clang check the arguments against the format, as for printf

/** @brief How often each stand-in QUDA function has been called since the test program started. */
struct QudaCallCounts {
  int freeGaugeQuda = 0;         ///< calls of freeGaugeQuda(): the gauge configuration freed on the device
  int freeGaugeSmearedQuda = 0;  ///< calls of freeGaugeSmearedQuda(): the smeared gauge field freed on the device
  int freeCloverQuda = 0;        ///< calls of freeCloverQuda(): the clover field freed on the device
};

/** @brief The counts of the calls of the stand-in QUDA functions (one object for the whole test program).
 *
 *  CTest runs every test in a process of its own, so the counts start from zero in every test.
 */
QudaCallCounts& quda_calls();

/** @brief Collects what is written to std::cout while it exists, instead of printing it.
 *
 *  printLaph() and errorLaph() write to std::cout. A std::ostream writes through a "stream buffer" (rdbuf()); this
 *  class swaps in the buffer of a string stream when it is created and puts the original back when it is destroyed,
 *  at the end of the block (also when an exception leaves the block). Usage:
 *
 *      quda_laph_test::StdoutCapture out;
 *      LaphEnv::printLaph("hello");
 *      EXPECT_EQ(out.str(), "hello\n");
 */
class StdoutCapture {
 public:
  /** @brief Starts collecting: std::cout writes into this object's buffer from now on. */
  StdoutCapture() : original_(std::cout.rdbuf(buffer_.rdbuf())) {}

  /** @brief Stops collecting: std::cout writes to the terminal again. */
  ~StdoutCapture() { std::cout.rdbuf(original_); }

  StdoutCapture(const StdoutCapture&) = delete;             // one capture per object: no copies
  StdoutCapture& operator=(const StdoutCapture&) = delete;

  /** @brief Everything written to std::cout since this object was created. */
  std::string str() const { return buffer_.str(); }

 private:
  std::ostringstream buffer_;  ///< collects the output (declared first: it must exist before original_ is set)
  std::streambuf* original_;   ///< the buffer std::cout had before, put back by the destructor
};

}  // namespace quda_laph_test

#endif
