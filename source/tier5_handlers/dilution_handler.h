#ifndef DILUTION_HANDLER_H
#define DILUTION_HANDLER_H

//local library include
#include "tier4_info/field_smearing_info.h"
#include "tier4_info/dilution_scheme_info.h"

//general namespace for Laph library
namespace LaphEnv {


// *******************************************************************
// *                                                                 *
// *  ZN noise "rho" is introduced depending on time, spin, and      *
// *  Laplacian eigenvector index:                                   *
// *                                                                 *
// *           rho[ time_index, spin_index, laph_index ]             *
// *                                                                 *
// *  Dilution projectors are matrices in this space, but we choose  *
// *  matrices that are outer products of time dilutions, spin       *
// *  dilutions, and Laph eigenvector index dilutions:               *
// *                                                                 *
// *   P[ t',s',l' ; t,s,l ] = P_t[ t'; t] P_s[ s'; s ] P_l[ l'; l ] *
// *                                                                 *
// *  Each projector can have one of the following forms (N is the   *
// *  number of values that the indices i,j can take, and A denotes  *
// *  the different projectors in each scheme):                      *
// *                                                                 *
// *            No dilution:      A = 0                              *
// *                                                                 *
// *                P(A)[i,j] = delta(i,j)                           *
// *                                                                 *
// *          Full dilution:      A = 0,1,...,N-1                    *
// *                                                                 *
// *                P(A)[i,j] = delta(i,j) delta(A,i)                *
// *                                                                 *
// *       Block-K dilution:      A = 0,1,...,K-1                    *
// *                                                                 *
// *                P(A)[i,j] = delta(i,j) delta(A, floor(K*i/N))    *
// *                                                                 *
// *   Interlace-K dilution:      A = 0,1,...,K-1                    *
// *                                                                 *
// *                P(A)[i,j] = delta(i,j) delta(A, i mod K)         *
// *                                                                 *
// *   Note that all off-diagonal elements are always zero in the    *
// *   above projectors, and in each case, some of the diagonal      *
// *   elements are unity while the rest are zero.  Given this       *
// *   special form, a projector of index A can be fully described   *
// *   by a list of the diagonal entries that are "on" or set to     *
// *   unity.  This is the representation that is used below.        *
// *                                                                 *
// *                                                                 *
// *   NOTE: Dirac spin indices are zero-based here:  spin=0,1,2,3   *
// *   Elsewhere in the chroma_laph code, spin is unit-based.        *
// *                                                                 *
// *                                                                 *
// *******************************************************************


/** @brief Builds and exposes dilution projectors for the noise source rho[t, s, l].
 *
 *  Dilution is applied independently in time (t), Dirac spin (s), and LapH eigenvector (l)
 *  index, using one of four schemes: no dilution, full dilution, block-K, or interlace-K
 *  (see the block comment above for the projector definitions).
 *
 *  Spin and eigenvector sub-projectors are combined into a flat @em spineigvec_index
 *  (0 to nSpinProjectors * nEigvecProjectors - 1, with spin as the fast index).
 *  Time projectors are indexed separately (0 to nTimeProjectors - 1).
 *  Each sub-projector is represented by the list of basis indices whose diagonal entry is
 *  unity ("on" indices).
 *
 *  @see DilutionSchemeInfo, QuarkSmearingInfo
 */
class DilutionHandler
{

   DilutionSchemeInfo *dilPtr;        //pointer to the related `DilutionSchemeInfo` class instance
   int Textent; //, minTime, maxTime;
   int nEigvecs;                      //number of eigenvectors
   int nSpinProjectors;               //number of spin dilution projectors
   int nEigvecProjectors;             //number of eigvec dilution projectors
   int nTimeProjectors;               //number of time dilution projectors
   uint Nspin;                        //number of spin components

   std::vector<std::list<int> > spinProjs;     // holds the spin dilution projectors
   std::vector<std::list<int> > eigvecProjs;   // holds the eigvec dilution projectors
   std::vector<std::list<int> > timeProjs;     // holds the time dilution projectors

   std::vector<int> spin_proj_indices;         // spin sub-projector index for each combined spineigvec_index; size = nSpinProjectors * nEigvecProjectors
   std::vector<int> eigvec_proj_indices;       // eigvec sub-projector index for each combined spineigvec_index; size = nSpinProjectors * nEigvecProjectors

   std::vector<int> which_time_proj;           // which_time_proj[t]  = time sub-projector index that time slice t belongs to; size = Textent
   std::vector<int> which_spin_proj;           // which_spin_proj[s]  = spin sub-projector index that spin component s belongs to; size = Nspin
   std::vector<int> which_eigvec_proj;         // which_eigvec_proj[l] = eigvec sub-projector index that eigenvector l belongs to; size = nEigvecs

      // prevent copying

   DilutionHandler(const DilutionHandler& in);
   DilutionHandler& operator=(const DilutionHandler& in);


 //public methods and attributes
 public:  

  // Constructors, destructors //

   DilutionHandler();

   DilutionHandler(const DilutionSchemeInfo& dilScheme,
                   const QuarkSmearingInfo& qSmear,
                   bool UpperSpinComponentsOnly=false);

   //clears the class, then initializes it
   void setInfo(const DilutionSchemeInfo& dilScheme,
                const QuarkSmearingInfo& qSmear,
                bool UpperSpinComponentsOnly=false);

   ~DilutionHandler();

   //clears everything in the handler
   void clear();


           // access to the info

   //returns true if the three class attributes are correctly set
   bool isInfoSet() const;

   //returns a reference to the DilutionSchemeInfo used to initialize this handler; throws if not initialized
   const DilutionSchemeInfo& getDilutionSchemeInfo() const;

   //returns the number of spin projector times the number of eigenvector projectors; throws an error if the class is not initialized 
   int getNumberOfSpinEigvecProjectors() const;

   //returns the number of time projectors; throws an error if the class is not initialized 
   int getNumberOfTimeProjectors() const;

   //returns the number of spin projectors; throws an error if the class is not initialized 
   int getNumberOfSpinProjectors() const;

   //returns the number of eigenvectors projectors; throws an error if the class is not initialized 
   int getNumberOfEigvecProjectors() const;


   //return the spin projector index given the spin-eigenvector index;
   //throws an error if the class is not initialized or if `spineigvec_index` is not a valid index
   int getSpinProjectorIndex(int spineigvec_index) const;

   //return the eigenvector projector index given the spin-eigenvector index;
   //throws an error if the class is not initialized or if `spineigvec_index` is not a valid index
   int getEigvecProjectorIndex(int spineigvec_index) const;

   //return the time projector index given the time value `time_val`;
   //throws an error if the class is not initialized or if `time_val` is not a valid index
   int getTimeProjectorIndex(int time_val) const;


   //returns the list of spin indices that are "on" in the spin sub-projector addressed by spineigvec_index
   const std::list<int>& getOnSpinIndices(int spineigvec_index) const;

   //returns the list of eigvec indices that are "on" in the eigvec sub-projector addressed by spineigvec_index
   const std::list<int>& getOnEigvecIndices(int spineigvec_index) const;

   //returns the list of eigvec indices that are "on" in eigvec sub-projector eigvec_index (a direct projector index, not a combined spineigvec_index)
   const std::list<int>& getSourceOnEigvecIndices(int eigvec_index) const;

   //returns the list of time slices that are "on" in time projector time_proj_index
   const std::list<int>& getOnTimes(int time_proj_index) const;

 
   //returns true if spin component spin_val is included in the spin sub-projector addressed by spineigvec_index; throws if either index is out of range
   bool isOnSpin(int spineigvec_index, int spin_val) const;

   //returns true if eigenvector eigvec_index is included in the eigvec sub-projector addressed by spineigvec_index; throws if either index is out of range
   bool isOnEigvec(int spineigvec_index, int eigvec_index) const;

   //returns true if time slice time_val is included in time projector time_proj_index; throws if either index is out of range
   bool isOnTime(int time_proj_index, int time_val) const;


   //returns true if 'timeproj_index' is an allowed time projector index
   bool isValidTimeProjectorIndex(int time_proj_index) const;

   //returns true if 'spineigvec_index' is an allowed spin eigenvector projector index
   bool isValidSpinEigvecProjectorIndex(int spineigvec_index) const;

   //return true if the time dilution type is "full"
   bool isFullTimeDilution() const;



 //private methods and attributes
 private:

   //initialize the class
   void set_info(const DilutionSchemeInfo& dilScheme,
                 const QuarkSmearingInfo& qSmear,
                 bool UpperSpinComponentsOnly);


   //initialize the projectors of the class
   void setProjectorMasks(std::vector<std::list<int> >& projs, int dil_type, 
                          int nBasis, std::vector<int>& projind, int& nproj);

   //throws an error if the class attributes are not correctly set (`name` flags the error position)
   void check_info_set(const std::string& name) const;

   //throws an error if `spineigvec_index` is not a valid index given the specified dimensions
   void check_valid_spineig(int spineigvec_index) const;

   //throws an error if `timeproj_index` is not a valid time projector index given the specified dimensions
   void check_valid_timeproj(int timeprojindex) const;

 
};



// **************************************************
}
#endif
