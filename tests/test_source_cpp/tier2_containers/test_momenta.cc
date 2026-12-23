// *******************************************************************************************************************
// *                                                                                                                 *
// *   Tests of source/tier2_containers/momenta.{h,cc}: Momentum, an integer three-momentum (in units of 2 pi / L),  *
// *   used for example for the momenta of the current of the generalized perambulators.                             *
// *                                                                                                                 *
// *   Its comparison operators come from multi_compare.h: equality of all three components, and a lexicographic     *
// *   order (first x, then y, then z), which lets a Momentum be a key of std::set and std::map.                     *
// *                                                                                                                 *
// *******************************************************************************************************************

#include <gtest/gtest.h>  // GoogleTest: TEST, EXPECT_EQ, EXPECT_LT, ...

#include <ostream>
#include <set>
#include <vector>

#include "tier2_containers/momenta.h"  // the module under test

namespace LaphEnv {

/** @brief How GoogleTest prints a Momentum in the message of a failed check, e.g. "(1,-2,3)".
 *
 *  Without it, GoogleTest prints the bytes of the object. GoogleTest finds a function PrintTo in the namespace of
 *  the type (here LaphEnv) by itself, through C++'s argument-dependent lookup; the code under test is not changed.
 */
void PrintTo(const Momentum& p, std::ostream* os) { *os << "(" << p.x << "," << p.y << "," << p.z << ")"; }

}  // namespace LaphEnv

using LaphEnv::Momentum;

// The constructor stores the three components, and getMomentumVec() returns them in the order x, y, z.
TEST(Momentum, StoresItsComponents)
{
  const Momentum p(1, -2, 3);
  EXPECT_EQ(p.x, 1);
  EXPECT_EQ(p.y, -2);
  EXPECT_EQ(p.z, 3);
  EXPECT_EQ(p.getMomentumVec(), (std::vector<int>{1, -2, 3}));  // parentheses: the braces hold commas
}

// Two momenta are equal when all three components are. == and != are separate operators, so both are checked, with
// momenta that differ in each component in turn. (EXPECT_EQ(a, b) checks a == b; EXPECT_NE(a, b) checks a != b.)
TEST(Momentum, EqualityComparesAllComponents)
{
  const Momentum p(1, 2, 3);
  EXPECT_EQ(p, Momentum(1, 2, 3));
  EXPECT_FALSE(p != Momentum(1, 2, 3));
  for (const Momentum& q : {Momentum(-1, 2, 3), Momentum(1, -2, 3), Momentum(1, 2, -3)}) {
    EXPECT_NE(p, q);
    EXPECT_FALSE(p == q);
  }
}

// The order compares x first; y only when the x are equal; z only when x and y are.
TEST(Momentum, OrderIsLexicographicInXYZ)
{
  EXPECT_LT(Momentum(0, 5, 5), Momentum(1, 0, 0));  // EXPECT_LT(a, b): a < b
  EXPECT_LT(Momentum(1, 0, 5), Momentum(1, 1, 0));
  EXPECT_LT(Momentum(1, 1, -1), Momentum(1, 1, 0));
  EXPECT_FALSE(Momentum(1, 1, 1) < Momentum(1, 1, 1));  // strict: a momentum is not less than itself
}

// As a key of a std::set, equal momenta count once, and the set is sorted by the order above.
TEST(Momentum, IsAKeyOfOrderedContainers)
{
  const std::set<Momentum> momenta{Momentum(0, 0, 1), Momentum(-1, 0, 0), Momentum(0, 0, 1)};
  EXPECT_EQ(momenta.size(), 2u);
  EXPECT_EQ(*momenta.begin(), Momentum(-1, 0, 0));
}
