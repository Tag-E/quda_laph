#ifndef MOMENTA_H
#define MOMENTA_H

//local and std library include
#include "tier2_containers/multi_compare.h"
#include <vector>


//general namespace for LaphEnv
namespace LaphEnv {


// *******************************************************************
// *                                                                 *
// *   Defines a class "Momentum" which is just a convenient struct  *
// *   for storing a three-momentum defined as three integers (since *
// *   momentum is quantized on a toroid).                           *
// *                                                                 *
// *******************************************************************


/** @brief Three-momentum on a toroidal lattice, represented as three integers (px, py, pz).
 *
 *  On a periodic (toroidal) lattice, spatial momenta are quantized in units of
 *  2π/L, so each component is an integer.  This struct stores those integers and
 *  provides comparison operators (via multi_compare.h) so that Momentum objects
 *  can be used as keys in ordered containers.
 */
struct Momentum
{
 int x,y,z; //components of the momentum, in units of 2 pi/L_x, 2 pi/L_y, 2 pi/L_z

 // Constructors and operator overloads//

 Momentum(){}
 Momentum(int px, int py, int pz) : x(px), y(py), z(pz) {}
 Momentum(const Momentum& rhs) : x(rhs.x), y(rhs.y), z(rhs.z) {}
 Momentum& operator=(const Momentum& rhs)
  {x=rhs.x; y=rhs.y; z=rhs.z; return *this;}
 bool operator<(const Momentum& rhs) const
  {return multiLessThan(x,rhs.x,  y,rhs.y,  z,rhs.z);}
 bool operator==(const Momentum& rhs) const
  {return multiEqual(x,rhs.x,  y,rhs.y,  z,rhs.z);}
 bool operator!=(const Momentum& rhs) const
  {return multiNotEqual(x,rhs.x,  y,rhs.y,  z,rhs.z);}

 //getter for the momentum vector
 std::vector<int> getMomentumVec() const;
};


   //   Returns true if (px,py,pz) is an allowed momentum ray
   //   and returns the momentum ray string in "ray".  To determine
   //   the ray, the momentum is rescaled so that (2,2,2) becomes (1,1,1).
   //   In other words, the momentum is divided by the GCD of the
   //   three components.  An allowed ray is one in which the
   //   sum of the squares is less than or equal to maxmomsq.

//bool getMomentumRay(int px, int py, int pz, std::string& ray, uint maxmomsq=6);

// **********************************************************
}
#endif  
