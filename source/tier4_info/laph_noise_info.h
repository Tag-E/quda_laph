#ifndef LAPH_NOISE_INFO_H
#define LAPH_NOISE_INFO_H

//include headers
#include "tier4_info/gauge_configuration_info.h"
#include <cstdint>

//general namespace for Laph library
namespace LaphEnv {


// *******************************************************************
// *                                                                 *
// *   An object of class "LaphNoiseInfo" stores identifying info    *
// *   about a quark source noise in the Laph subspace.  The         *
// *   notion of a noise identity extends to an entire ensemble.     *
// *   The XML input must have the format                            *
// *                                                                 *
// *         <LaphNoiseInfo>                                         *
// *            <ZNGroup> 4 </ZNGroup>                               *
// *            <Seed> 315 </Seed>                                   *
// *         </LaphNoiseInfo>                                        *
// *                                                                 *
// *   The group Z(N) is used, so the value of "N" must be specified *
// *   in the tag named "ZNGroup".  Only the values 4,8,32 are       *
// *   currently supported (1 is allowed for debugging purposes).    *
// *                                                                 *
// *   "Seed" must be an integer with value in the range 0 to 65535  *
// *   (which is 2^16-1).                                            *
// *                                                                 *
// *   A 32-bit Mersenne Twister is used to generate the Laph noise. *
// *   It was found that the linear congruential generator in        *
// *   chroma/qdp++ is not adequate for generating the noise and     *
// *   leads to seriously incorrect results in some instances.       *
// *   This class assumes that the HMC trajectory number lies        *
// *   between 0 and 2^16-1 = 65535 (otherwise an error occurs).     *
//                                                                   *
// *   The 32-bit Mersenne Twister needs an unsigned 32-bit integer  *
// *   as a seed.  For a given HMC trajectory number "k", this       *
// *   class constructs an MT seed as follows:                       *
// *                                                                 *
// *    (8 least sig bits of "Seed") (8 most sig bits of "k")        *
// *       (8 most sig bits of "Seed") (8 least sig bits "k")        *
// *                                                                 *
// *                                                                 *
// *   Example usage:                                                *
// *                                                                 *
// *     XMLHandler xml_in(...);                                      *
// *     LaphNoiseInfo rho(xml_in);                                  *
// *                                                                 *
// *     LaphNoiseInfo rho2(....);                                   *
// *     rho.checkEqual(rho2);   // throws exception if rho2 != rho  *
// *     if (rho==rho2) ...      // returns boolean                  *
// *                                                                 *
// *     GaugeConfigurationInfo G(....)                              *
// *     Seed s = rho.getSeed(G);                                    *
// *                                                                 *
// *     string str = rho.output();   // xml string                  *
// *                                                                 *
// *******************************************************************

   // internal representation: right 6 bits are ZN group, other bits
   // are the seed

/**
 * @brief Identifies a Z(N) quark-source noise vector in the LapH subspace.
 *
 * Two values are packed into a single `uint32_t`: the Z(N) group order N
 * (4, 8, or 32; 1 is allowed for debugging) in the 6 LSBs, and a user-chosen
 * seed (0–65535) in the remaining bits.
 *
 * The full 32-bit MT seed is trajectory-dependent: `getSeed(G)` interleaves the
 * bytes of the stored seed with those of the configuration number of `G` (see
 * the block comment above for the layout), so different configuration numbers
 * get different seeds.  The Markov-chain number is not used: equal
 * configuration numbers in two chains get the same seed.
 *
 * No code of the current version uses this class (the noise generator
 * LaphZnNoise in laph_noise.h takes the group and the seed directly).
 *
 * Provides `operator<` so noise objects can serve as keys in ordered containers.
 */
class LaphNoiseInfo
{

  uint32_t store; //right 6 bits are ZN group, other bits are the seed

 //public methods and attributes
 public:  

  // Constructors, destructors, operator overloads //

  LaphNoiseInfo(); 

  LaphNoiseInfo(const XMLHandler& xml_in);

  LaphNoiseInfo(int znGroup, int seed);

  LaphNoiseInfo(const LaphNoiseInfo& in);

  LaphNoiseInfo& operator=(const LaphNoiseInfo& in);

  ~LaphNoiseInfo(){}

  void checkEqual(const LaphNoiseInfo& in) const;

  bool operator==(const LaphNoiseInfo& in) const;

  bool operator!=(const LaphNoiseInfo& in) const;

  bool operator<(const LaphNoiseInfo& in) const;


    // output functions

  //get the seed of the noise generation from gauge configuration
  uint32_t getSeed(const GaugeConfigurationInfo& G) const;

  //get N, where Z(N) is the group used (N=4, 8 or 32; 1 for debugging)
  unsigned int getZNGroup() const 
   { const unsigned int GP=0x3Fu; return (store & GP); }

  //get the seed of the noise generation
  uint32_t getSeed() const { return (store>>6); }

  //returns a string with the details of the quark source noise
  std::string output(int indent = 0) const;

  //returns a string with the details of the quark source noise
  std::string str() const;

  //function to output the detail of the quark source noise to xml
  void output(XMLHandler& xmlout) const;

  //returns the one-line XML of str(), the form a data-file header would store
  std::string getHeader() const { return str();}

  //same as output(xmlout)
  void getHeader(XMLHandler& xmlout) const { output(xmlout);}

 //private methods and attributes
 private:

  //initialize the class attributes from input xml file
  void extract_info_from_reader(XMLHandler& xml_in);

  //encode group and seed into the class attribute store
  void encode(int znGroup, int seed);

  //checks that N=4, 8 or 32 (or 1, for debugging) and that 0<=seed<=65535
  void check_assignment(int znGroup, int seed);

  friend class MesonHandler;
  friend class CurrentHandler;
  friend class BaryonHandler;
  friend class MesonInternalLoopHandler;
  friend class TetraquarkHandler;
  friend class TetraquarkOneInternalLoopHandler;
  friend class TetraquarkTwoInternalLoopHandler;

};



// **************************************************
}
#endif
