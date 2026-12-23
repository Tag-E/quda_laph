// *******************************************************************************************************************
// *                                                                                                                 *
// *   Tests of source/tier1_infrastructure/xml_handler.{h,cc}: XMLHandler, quda_laph's XML parser, and xmlread,     *
// *   which reads the value of a tag. Every task of the input file is read with them.                               *
// *                                                                                                                 *
// *   GoogleTest's checks used here (see also tier1_infrastructure/test_laph_stdio.cc):                             *
// *     EXPECT_EQ(a, b), EXPECT_DOUBLE_EQ(a, b)   equality (the second for doubles, up to rounding);                *
// *     EXPECT_THROW(code, T)                     running "code" throws an exception of type T;                     *
// *     EXPECT_NE(a, b)                           a != b.                                                           *
// *                                                                                                                 *
// *******************************************************************************************************************

#include <gtest/gtest.h>  // GoogleTest: TEST, EXPECT_EQ, EXPECT_THROW, ...

#include <stdexcept>  // std::invalid_argument, std::runtime_error: what xmlread throws
#include <string>
#include <vector>

#include "test_support.h"                       // quda_laph_test::Abort, StdoutCapture
#include "tier1_infrastructure/xml_handler.h"   // the module under test (XMLHandler and xmlread: global namespace)

namespace {  // names visible in this file only

/** @brief A small input document: one tag of each kind of value, and a repeated tag. */
const std::string kDocument =
    "<Task>"
    "  <Number>42</Number>"
    "  <Mass>0.125</Mass>"
    "  <Name>eigvecs</Name>"
    "  <TimeSlices>0 4 8</TimeSlices>"
    "  <Item>a</Item>"
    "  <Item>b</Item>"
    "</Task>";

}  // namespace

// xmlread finds the tag among the children of the current element and converts its text to the type of the variable.
TEST(XMLHandler, ReadsTagsOfEachType)
{
  XMLHandler xml;
  xml.set_from_string(kDocument);

  int number = 0;
  xmlread(xml, "Number", number);
  EXPECT_EQ(number, 42);

  double mass = 0.0;
  xmlread(xml, "Mass", mass);
  EXPECT_DOUBLE_EQ(mass, 0.125);

  std::string name;
  xmlread(xml, "Name", name);
  EXPECT_EQ(name, "eigvecs");

  std::vector<int> time_slices;  // a list of values, separated by blanks
  xmlread(xml, "TimeSlices", time_slices);
  EXPECT_EQ(time_slices, (std::vector<int>{0, 4, 8}));  // parentheses: the macro would split the braces at the commas
}

// count() counts the elements with a given tag name in the whole document.
TEST(XMLHandler, CountsTags)
{
  XMLHandler xml;
  xml.set_from_string(kDocument);
  EXPECT_EQ(xml.count("Item"), 2);
  EXPECT_EQ(xml.count("Number"), 1);
  EXPECT_EQ(xml.count("Missing"), 0);
}

// xmlread needs exactly one such tag: a missing or a repeated one is an error (std::invalid_argument), which the
// caller turns into a message for the user.
TEST(XMLHandler, ReadingAMissingOrRepeatedTagThrows)
{
  XMLHandler xml;
  xml.set_from_string(kDocument);
  std::string value;
  EXPECT_THROW(xmlread(xml, "Missing", value), std::invalid_argument);
  EXPECT_THROW(xmlread(xml, "Item", value), std::invalid_argument);
}

// Text that is not a value of the requested type is an error (std::runtime_error), not a silent zero.
TEST(XMLHandler, ReadingTextOfTheWrongTypeThrows)
{
  XMLHandler xml;
  xml.set_from_string(kDocument);
  int number = 0;
  EXPECT_THROW(xmlread(xml, "Name", number), std::runtime_error);  // "eigvecs" is not an int
  EXPECT_THROW(xmlread(xml, "Mass", number), std::runtime_error);  // nor is "0.125"
}

// A document that is not valid XML stops the program (errorLaph), with a message that says so.
TEST(XMLHandler, InvalidXMLStopsTheProgram)
{
  quda_laph_test::StdoutCapture out;
  XMLHandler xml;
  EXPECT_THROW(xml.set_from_string("<Task><Open></Task>"), quda_laph_test::Abort);  // <Open> is never closed
  EXPECT_NE(out.str().find("Serious XML document error"), std::string::npos);
}
