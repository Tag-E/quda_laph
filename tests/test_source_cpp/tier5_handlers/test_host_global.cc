// *******************************************************************************************************************
// *                                                                                                                 *
// *   Tests of source/tier5_handlers/host_global.h: HostGlobal (also called GB), the store in host memory of the    *
// *   gauge configuration, the smeared gauge configuration and the LapH eigenvectors that the tasks of one run      *
// *   share. Each data set is kept with the Info objects that describe it (its "keys"), and a handler gets it only  *
// *   if its own Info objects match them.                                                                           *
// *                                                                                                                 *
// *   These tests check the keys of the LapH eigenvectors: the gauge configuration (GaugeConfigurationInfo), the    *
// *   gluon smearing of the Laplacian (GluonSmearingInfo) and the quark smearing (QuarkSmearingInfo, the number of  *
// *   eigenvectors and the cutoff). theLaphEigvecsAreSet() must compare all three; upstream compared the gauge      *
// *   configuration twice and never the gluon smearing (fixed in this fork; wiki/host_global.md#origin).            *
// *                                                                                                                 *
// *   GoogleTest's checks used here (see also tier1_infrastructure/test_xml_handler.cc):                            *
// *     EXPECT_TRUE(c), EXPECT_FALSE(c)   the condition c is true, or false;                                        *
// *     EXPECT_THROW(code, T)             running "code" throws an exception of type T;                             *
// *     EXPECT_NO_THROW(code)             running "code" throws nothing.                                            *
// *   TEST_F(Fixture, Name) is a test that runs with the set-up of the class Fixture (here: an empty store).        *
// *                                                                                                                 *
// *******************************************************************************************************************

#include <gtest/gtest.h>  // GoogleTest: TEST_F, EXPECT_TRUE, EXPECT_THROW, ...

#include <memory>     // std::unique_ptr: the Info objects of the store
#include <stdexcept>  // std::invalid_argument: what the store throws when a key differs
#include <string>
#include <vector>

#include "tier1_infrastructure/xml_handler.h"  // XMLHandler: the Info objects are read from XML, as in the program
#include "tier5_handlers/host_global.h"        // the module under test

namespace LaphEnv {

// The static data members of HostGlobal. The class declares them; a program must define them once, outside the class.
// quda_laph defines them in source/tier6_tasks/quda_laph.cc, which is not part of the tests, so this test program
// defines them in the same way. They start empty: no data and no keys.
std::vector<LattField> HostGlobal::theGaugeConfig;
std::vector<LattField> HostGlobal::theSmearedGaugeConfig;
std::vector<LattField> HostGlobal::theLaphEigvecs;
std::unique_ptr<GaugeConfigurationInfo> HostGlobal::theGaugeConfigInfoPtr;
std::unique_ptr<GluonSmearingInfo> HostGlobal::theGluonSmearingInfoPtr;
std::unique_ptr<QuarkSmearingInfo> HostGlobal::theQuarkSmearingInfoPtr;

}  // namespace LaphEnv

using LaphEnv::GaugeConfigurationInfo;
using LaphEnv::GB;  // GB is a typedef for HostGlobal, the name the handlers use
using LaphEnv::GluonSmearingInfo;
using LaphEnv::QuarkSmearingInfo;

namespace {  // names visible in this file only

/** @brief Reads an XML document from a string, as the program reads its input file. */
XMLHandler xml_from(const std::string& text)
{
  XMLHandler xml;
  xml.set_from_string(text);
  return xml;
}

/** @brief The key of configuration number @p number of a made-up ensemble, as an input file would give it.
 *
 *  The configuration number is one of the values that GaugeConfigurationInfo::operator== compares; the file name is
 *  not (wiki/host_global.md#what-is-stored), so it is the same for every configuration here.
 */
GaugeConfigurationInfo gauge_info(int number)
{
  return GaugeConfigurationInfo(xml_from(
      "<Task><GaugeConfigurationInfo>"
      "  <EnsembleName>test_ensemble</EnsembleName>"
      "  <FileFormat>CERN</FileFormat>"
      "  <FileName>/path/to/configuration</FileName>"
      "  <ConfigNumber>" + std::to_string(number) + "</ConfigNumber>"
      "</GaugeConfigurationInfo></Task>"));
}

/** @brief The key of a stout smearing of the gauge field with @p iterations steps of weight 0.1. */
GluonSmearingInfo gluon_smearing(int iterations)
{
  return GluonSmearingInfo(xml_from(
      "<Task><GluonStoutSmearingInfo>"
      "  <LinkIterations>" + std::to_string(iterations) + "</LinkIterations>"
      "  <LinkStapleWeight>0.1</LinkStapleWeight>"
      "</GluonStoutSmearingInfo></Task>"));
}

/** @brief The key of a LapH quark smearing with @p n_eigvecs eigenvectors and the cutoff 0.5. */
QuarkSmearingInfo quark_smearing(int n_eigvecs)
{
  return QuarkSmearingInfo(xml_from(
      "<Task><QuarkLaphSmearingInfo>"
      "  <LaphSigmaCutoff>0.5</LaphSigmaCutoff>"
      "  <NumberLaphEigvecs>" + std::to_string(n_eigvecs) + "</NumberLaphEigvecs>"
      "</QuarkLaphSmearingInfo></Task>"));
}

/** @brief The set-up of every test below: an empty store, before and after the test.
 *
 *  HostGlobal has only static members, so its content would otherwise pass from one test to the next when the tests
 *  run in one process (CTest runs each in a process of its own, but the test program can also be run directly).
 */
class HostGlobalTest : public ::testing::Test {
 protected:
  void SetUp() override { GB::clear(); }     // GoogleTest calls SetUp() before each test ...
  void TearDown() override { GB::clear(); }  // ... and TearDown() after it

  /** @brief Stores one LapH eigenvector under the keys (@p q, @p g, @p u), as QuarkSmearingHandler does.
   *
   *  setLaphEigvecs() stores the keys and returns the (empty) vector of eigenvectors for the caller to fill. The
   *  content of the field does not matter here, only that the vector is no longer empty: a default LattField has no
   *  site type and holds no data, so the test needs no lattice layout (LayoutInfo).
   */
  static void store_eigenvectors(const QuarkSmearingInfo& q, const GluonSmearingInfo& g,
                                 const GaugeConfigurationInfo& u)
  {
    GB::setLaphEigvecs(q, g, u).resize(1);
  }
};

}  // namespace

// With the keys they were stored with, the eigenvectors are there; before anything is stored, they are not.
TEST_F(HostGlobalTest, EigenvectorsAreSetForTheirOwnKeys)
{
  EXPECT_FALSE(GB::theLaphEigvecsAreSet(quark_smearing(32), gluon_smearing(10), gauge_info(100)));
  store_eigenvectors(quark_smearing(32), gluon_smearing(10), gauge_info(100));
  EXPECT_TRUE(GB::theLaphEigvecsAreSet(quark_smearing(32), gluon_smearing(10), gauge_info(100)));
}

// Eigenvectors of the Laplacian of another gluon smearing are other eigenvectors: the check must say no. Upstream's
// theLaphEigvecsAreSet compared the gauge configuration twice instead, and said yes.
TEST_F(HostGlobalTest, EigenvectorCheckComparesTheGluonSmearing)
{
  store_eigenvectors(quark_smearing(32), gluon_smearing(10), gauge_info(100));
  EXPECT_FALSE(GB::theLaphEigvecsAreSet(quark_smearing(32), gluon_smearing(20), gauge_info(100)));
}

// The two other keys: another configuration, or another quark smearing (number of eigenvectors).
TEST_F(HostGlobalTest, EigenvectorCheckComparesTheOtherKeys)
{
  store_eigenvectors(quark_smearing(32), gluon_smearing(10), gauge_info(100));
  EXPECT_FALSE(GB::theLaphEigvecsAreSet(quark_smearing(32), gluon_smearing(10), gauge_info(101)));
  EXPECT_FALSE(GB::theLaphEigvecsAreSet(quark_smearing(64), gluon_smearing(10), gauge_info(100)));
}

// Matching keys are not enough: the eigenvectors themselves must be there. clearLaphEigvecsData() removes the data and
// keeps the keys.
TEST_F(HostGlobalTest, EigenvectorCheckNeedsTheData)
{
  store_eigenvectors(quark_smearing(32), gluon_smearing(10), gauge_info(100));
  GB::clearLaphEigvecsData();
  EXPECT_FALSE(GB::theLaphEigvecsAreSet(quark_smearing(32), gluon_smearing(10), gauge_info(100)));
}

// What stops a run that asks for the eigenvectors of another gluon smearing: getLaphEigvecs() refuses them (the path of
// the program before the fix, when the check said yes), and so does setLaphEigvecs() (the path after it, when the
// handler tries to read them from the file instead). Either way, eigenvectors of another smearing are never used.
TEST_F(HostGlobalTest, EigenvectorsOfAnotherGluonSmearingAreRefused)
{
  store_eigenvectors(quark_smearing(32), gluon_smearing(10), gauge_info(100));
  EXPECT_NO_THROW(GB::getLaphEigvecs(quark_smearing(32), gluon_smearing(10), gauge_info(100)));
  EXPECT_THROW(GB::getLaphEigvecs(quark_smearing(32), gluon_smearing(20), gauge_info(100)), std::invalid_argument);
  EXPECT_THROW(GB::setLaphEigvecs(quark_smearing(32), gluon_smearing(20), gauge_info(100)), std::invalid_argument);
}
