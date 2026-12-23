// *******************************************************************************************************************
// *                                                                                                                 *
// *   Tests of source/tier1_infrastructure/laph_stdio.{h,cc}: building messages (make_str, make_strf), printing     *
// *   them (printLaph) and stopping on an error (errorLaph).                                                        *
// *                                                                                                                 *
// *   The tests are written with GoogleTest. Each TEST(Group, Name) { ... } is one test; its checks are macros:     *
// *     EXPECT_EQ(a, b)          a == b, else the test fails (and goes on, to report every failed check);           *
// *     EXPECT_THROW(code, T)    running "code" throws an exception of type T.                                      *
// *   A failed check prints its file, line and both values. CTest runs every TEST in a process of its own.          *
// *                                                                                                                 *
// *   The tests build the serial code (ARCH_SERIAL), in which there is one rank, the primary one: printLaph prints, *
// *   and errorLaph writes "Error: <message>" without a rank number.                                                *
// *                                                                                                                 *
// *******************************************************************************************************************

#include <gtest/gtest.h>  // GoogleTest: TEST, EXPECT_EQ, EXPECT_THROW, ...

#include <string>

#include "test_support.h"                      // quda_laph_test::Abort, StdoutCapture, quda_calls()
#include "tier1_infrastructure/laph_stdio.h"   // the module under test

// make_str concatenates its arguments with operator<<, as a std::stringstream would print them.
TEST(MakeStr, ConcatenatesItsArguments)
{
  EXPECT_EQ(LaphEnv::make_str("t=", 3, ", x=", 2.5), "t=3, x=2.5");
  EXPECT_EQ(LaphEnv::make_str("only a string"), "only a string");
}

// make_strf formats as printf does, and accepts std::string arguments for %s.
TEST(MakeStrf, FormatsLikePrintf)
{
  EXPECT_EQ(LaphEnv::make_strf("config %04d, residual %.2e", 7, 1.5e-10), "config 0007, residual 1.50e-10");
  EXPECT_EQ(LaphEnv::make_strf("file %s", std::string("eigvecs.h5")), "file eigvecs.h5");
}

// In a serial build every call is on the primary rank, so printLaph prints the message and a newline.
TEST(PrintLaph, PrintsTheMessageOnThePrimaryRank)
{
  quda_laph_test::StdoutCapture out;  // collects std::cout until the end of the test
  LaphEnv::printLaph("hello");
  EXPECT_EQ(out.str(), "hello\n");
}

// errorLaph(message, false) prints the error and returns: the program goes on.
TEST(ErrorLaph, WithoutAbortPrintsAndReturns)
{
  quda_laph_test::StdoutCapture out;
  LaphEnv::errorLaph("a recoverable problem", false);
  EXPECT_EQ(out.str(), "Error: a recoverable problem\n");
}

// errorLaph(message) prints the error and stops the program: laph_abort() frees the device memory through
// QudaInfo::clearDevice() and calls QUDA's errorQuda("aborting"), whose stand-in throws quda_laph_test::Abort.
// Nothing was loaded on the device, so no QUDA free function is called.
TEST(ErrorLaph, StopsTheProgramThroughQuda)
{
  quda_laph_test::StdoutCapture out;
  EXPECT_THROW(LaphEnv::errorLaph("a fatal problem"), quda_laph_test::Abort);
  EXPECT_EQ(out.str(), "Error: a fatal problem\n");
  EXPECT_EQ(quda_laph_test::quda_calls().freeGaugeQuda, 0);
  EXPECT_EQ(quda_laph_test::quda_calls().freeGaugeSmearedQuda, 0);
  EXPECT_EQ(quda_laph_test::quda_calls().freeCloverQuda, 0);
}

// The message that reaches QUDA is laph_abort's own, "aborting" (the error itself was printed by errorLaph).
TEST(ErrorLaph, PassesAbortingToQuda)
{
  quda_laph_test::StdoutCapture out;
  try {
    LaphEnv::errorLaph("a fatal problem");
    FAIL() << "errorLaph returned instead of stopping the program";  // FAIL(): the test fails here and ends
  } catch (const quda_laph_test::Abort& abort) {
    EXPECT_EQ(abort.message, "aborting");
  }
}
