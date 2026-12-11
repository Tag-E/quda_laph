#ifndef LAPH_NOISE_H
#define LAPH_NOISE_H
#include "tier2_containers/array.h"
#include <cstdint>

typedef std::complex<double>  cmplx;

//general namespace for Laph library
namespace LaphEnv {


  // ****************************************************************
  // *                                                              *
  // *   Random number generator:  the 32-bit Mersenne Twister      *
  // *   Using objects of class "UniformDeviate32":                 *
  // *                                                              *
  // *   UniformDeviate32 Q;        => defines Q (time-based seed)  *
  // *   UniformDeviate32 Q(seed);  => or use explicit seed         *
  // *   Q.Reseed(seed);  => explicit reseeding                     *
  // *   Q.Generate();    => returns random 32-bit unsigned int     *
  // *                                                              *
  // ****************************************************************

// The celebrated Mersenne Twister.
// Mersenne Twister random number generator.
// Based on code by Makoto Matsumoto, Takuji Nishimura, and Shawn Cokus
// Richard J. Wagner  v0.8  24 March 2002  rjwagner@writeme.com

// The Mersenne Twister is an algorithm for generating random numbers.
// It was designed with consideration of the flaws in various other
// generators. The period, 2^19937-1, and the order of equidistribution,
// 623 dimensions, are far greater.  The generator is also fast; it
// avoids multiplication and division, and it benefits from caches and
// pipelines. 

// Reference
// M. Matsumoto and T. Nishimura, "Mersenne Twister: A 623-Dimensionally
// Equidistributed Uniform Pseudo-Random Number Generator", ACM Transactions on
// Modeling and Computer Simulation, Vol. 8, No. 1, January 1998, pp 3-30.



/**
 * @brief 32-bit Mersenne Twister pseudo-random number generator.
 *
 * Produces uniform pseudo-random 32-bit unsigned integers with a period of
 * 2^19937-1 and 623-dimensional equidistribution.  Used internally by
 * LaphZnNoise to drive Z(N) noise generation.
 *
 * C++ version v0.8 (2002) by R. J. Wagner, based on code by M. Matsumoto, T. Nishimura and Shawn Cokus.
 * Reference: M. Matsumoto and T. Nishimura, "Mersenne Twister: A
 * 623-Dimensionally Equidistributed Uniform Pseudo-Random Number Generator",
 * ACM Trans. on Modeling and Computer Simulation, Vol. 8, No. 1, Jan. 1998.
 */
class UniformDeviate32
{

 private:

    static const int N = 624;      // length of state vector
    static const int M = 397;      // period parameter
    static const uint32_t MATRIX_A = 0x9908b0dfUL;  // constant vector a
    static const uint32_t UMASK = 0x80000000UL;     // most significant w-r bits
    static const uint32_t LMASK = 0x7fffffffUL;     // least significant r bits
                      // hexadecimal constants start with 0x, UL=unsigned long

    uint32_t state[N];  // internal state
    uint32_t *next;     // next value to get from state
    int left;           // number of values left before next_state needed

 public:
          
    UniformDeviate32();               // Default constructor, seeded by time.
    UniformDeviate32(uint32_t seed);  // Constructor with explicit seed (0 <= seed < 2^32).
    ~UniformDeviate32(){}             // Destructor.
    void Reseed(uint32_t seed);       // Explicitly re-seeds the generator (0 <= seed < 2^32   or  seed < 0 to seed by time).  
   
    uint32_t generate();              // generates random 32 bit unsigned int

 private:

    uint32_t twist( const uint32_t& m, const uint32_t& s0, const uint32_t& s1 ) const
      { return m ^ (((s0 & UMASK) | (s1 & LMASK)) >> 1) ^ (-(s1 & 1UL) & MATRIX_A); }

};

inline uint32_t UniformDeviate32::generate()
{
 if (left==0){
    int i;
    uint32_t *p=state;
    left=N;
    next=state;
    for (i=N-M+1;--i;p++)
       *p=twist(p[M],p[0],p[1]);
    for (i=M;--i;p++)
       *p=twist(p[M-N],p[0],p[1]);
    *p=twist(p[M-N],p[0],state[0]);
    }
 left--;
 uint32_t s1 = *next++;
 s1 ^= (s1 >> 11);
 s1 ^= (s1 <<  7) & 0x9d2c5680UL;
 s1 ^= (s1 << 15) & 0xefc60000UL;
 s1 ^= (s1 >> 18);
 return s1;
}

 // *****************************************************
 // *                                                   *
 // *   Generates the Z_N noise in the Laph subspace.   *
 // *   Only Z[4], Z[8], and Z[32] are supported.       *
 // *   Usage:                                          *
 // *                                                   *
 // *       uint32_t seed = 1293962291; ->  0 .. 2^32-1 *
 // *       int zngroup = 4;          -> 4, 8, or 32    *
 // *       LaphZnNoise rho(zngroup,seed);              *
 // *       rho.generate();  -> returns complex Z[N]    *
 // *                                                   *
 // *   Using N=1 is allowed and produces noise that    *
 // *   is always unity (for debugging purposes only).  *
 // *                                                   *
 // *****************************************************

/**
 * @brief Generates Z(N) noise vectors in the LapH distillation subspace.
 *
 * Each call to generate() returns one random element of the cyclic group Z(N),
 * i.e. one of the N-th roots of unity e^{2*pi*i*k/N} for k = 0, ..., N-1.
 * Supported groups are Z(4), Z(8), and Z(32).  Z(1) is also accepted and
 * always returns 1+0i (for debugging only).
 *
 * Internally, each N-element root of unity is stored in a precomputed lookup
 * table (values).  Random samples are produced by extracting log2(N)-bit
 * chunks from successive 32-bit words drawn from a Mersenne Twister (rng),
 * packing multiple samples into each word to minimise RNG calls.
 *
 * The two main entry points for physics use are:
 *  - generateLapHQuarkSourceForSink(): fills a (Textent x Nspin x nEigs) noise
 *    array over all timeslices, needed when computing quark sinks.
 *  - generateLapHQuarkSource(): fills a (timeValue+1 x Nspin x nEigs) noise
 *    array up to and including a target timeslice, needed for quark sources.
 *
 * Both methods consume the RNG sequentially from t=0 so that each
 * (t, spin, eigenvector) triple always receives the same noise value for a
 * given seed, regardless of which timeslice is requested, for a newly constructed object
 * (both methods continue the object's RNG stream).
 *
 * Copying is explicitly disabled to prevent accidental RNG state duplication.
 */
class LaphZnNoise
{
   int znGroup;                     //order N of the Z(N) group used for noise generation (N=4,8 or 32)
   UniformDeviate32 rng;            //Mersenne Twister random number generator.
   std::vector<cmplx> values;       //precomputed lookup table with the N roots of unity
   uint32_t current;                //32 bit word (drawn from rng) packing together noise samples
   int count;                       //number of samples drawn from current (max(count)=16,10,6 for N=4,8,32)
   cmplx (LaphZnNoise::*genptr)();  //pointer to the Z(N) generator

 //public methods and attributes
 public:

   //constructor: initialize the random number generator with seed and precomputes the zn roots of unity
   LaphZnNoise(int zn, const uint32_t& seed);

   //calls the Z(N) generator according to the chosen N
   cmplx generate() {return (this->*genptr)();}

   //fills and returns a noise vector with dimension `Textent` x `Nspin` x `nEigs`
   Array<cmplx> generateLapHQuarkSourceForSink(int Textent, int Nspin, int nEigs); 

   //fills and returns a noise vector with dimension `timeValue`+1 x `Nspin` x `nEigs`
   Array<cmplx> generateLapHQuarkSource(int timeValue, int Textent, 
                                        int Nspin, int nEigs);

   //return the order N of the Z(N) group used for noise generation (N=4,8 or 32)
   int getZnGroup() const {return znGroup;}


 //private methods and attributes
 private:

     // prevent copying
   LaphZnNoise(const LaphZnNoise&);
   LaphZnNoise& operator=(const LaphZnNoise&);

   cmplx z1_generate();  // for debugging purposes
   cmplx z4_generate();  //Z(4) random number generator
   cmplx z8_generate();  //Z(8) random number generator
   cmplx z32_generate(); //Z(32) random number generator

};


//Z(1) random number generator - for debugging purposes
inline cmplx LaphZnNoise::z1_generate()
{    
 return values[0];
}
 

//Z(4) random number generator
inline cmplx LaphZnNoise::z4_generate()
{
 if (count==16){             //in the 32-bit current there are 16 2-bit indices
    current=rng.generate();
    count=1;}
 else{
    current >>= 2; //each 2 bits of current stores an index of value
    count++;}
 return values[current & 0x3UL]; //values is indexed by the low 2 bits of current
}


//Z(8) random number generator
inline cmplx LaphZnNoise::z8_generate()
{
 if (count==10){             //in the 32-bit current there are 10 3-bit indices
    current=rng.generate();
    count=1;}
 else{
    current >>= 3; //each 3 bits of current stores an index of value
    count++;}
 return values[current & 0x7UL]; //values is indexed by the low 3 bits of current
}


//Z(32) random number generator
inline cmplx LaphZnNoise::z32_generate()
{
 if (count==6){             //in the 32-bit current there are 6 5-bit indices
    current=rng.generate();
    count=1;}
 else{
    current >>= 5; //each 5 bits of current stores an index of value
    count++;}
 return values[current & 0x1FUL]; //values is indexed by the low 5 bits of current
}

// ******************************************************************
}
#endif
