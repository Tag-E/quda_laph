#ifndef LAPH_EIGEN_INFO_H
#define LAPH_EIGEN_INFO_H

//include local headers
#include "tier1_infrastructure/xml_handler.h"
#include "tier4_info/field_smearing_info.h"
#include "tier1_infrastructure/verbosity_info.h"

//general namespace for Laph library
namespace LaphEnv {


// *******************************************************************
// *                                                                 *
// *   Objects of class "LaphEigenSolverInfo" store identifying info *
// *   related to solving for the Laplacian eigenvectors using the   *
// *   restarted Lanczos method.  The XML input must have the format *
// *                                                                 *
// *   <LaphEigenSolverInfo>                                         *
// *      <ResidualTolerance> 1e-8 </ResidualTolerance>              *
// *      <MaxIterations> 200 </MaxIterations>                       *
// *      <KrylovDimension> 90 </KrylovDimension>                    *
// *      <ChebyshevOrder> 8 </ChebyshevOrder> (can be omitted)      *
// *      <MaxEigenvalue> 15.0 </MaxEigenvalue> (can be omitted)     *
// *      <CutoffEigenvalue> 3.4 </CutoffEigenvalue> (optional)      *
// *      <StartingVectorType>equal_components</StartingVectorType>  *
// *      <CheckSolution/>  (optional)                               *
// *   </LaphEigenSolverInfo>                                        *
// *                                                                 *
// *   Note that the number of eigenvectors to solve for is not      *
// *   given in this class; it is specified in QuarkSmearingInfo.    *
// *                                                                 *
// *   The matrix whose eigenvectors are sought is denoted by "A".   *
// *   "A" is minus one times the smeared covariant Laplacian:       *
// *             A = -Delta                                          *
// *   The eigenvalues of "A" lie between 0 and some maximum value   *
// *   denoted by "largest_eigenvalue" or "L" for short.  All of     *
// *   the eigenvalues of "A" are real and positive.  We wish to     *
// *   determine the eigenvectors corresponding to the lowest-lying  *
// *   eigenvalues lying between 0 and "cutoff_eigenvalue" or "C"    *
// *   for short.  So we have                                        *
// *                                                                 *
// *     desired part of spectrum:   0 ... "C"                       *
// *    unwanted part of spectrum:  "C" .. "L"                       *
// *                                                                 *
// *   The rate of convergence to solution depends on the spacing    *
// *   between the levels.  Convergence is much faster for widely    *
// *   spaced levels.  So convergence can be accelerated by          *
// *   transforming the spectrum so that the desired part of the     *
// *   spectrum is more widely spaced.  The following                *
// *   transformation is applied first:                              *
// *                                                                 *
// *          1 - 2*(A-C)/(L-C)                                      *
// *                                                                 *
// *   The above transformation maps the unwanted spectrum to the    *
// *   range -1 .. 1, and the desired part lies above 1.             *
// *   Then Chebyshev polynomials can be applied.  Eigenvalues       * 
// *   lying between -1 and 1 are suppressed (stay between -1..1),   *
// *   and the desired eigenvalues above 1 get spaced out to         *
// *   large values above 1 to speed up convergence.                 *
// *   The lowest-lying eigenvalue becomes the highest-lying         *
// *   transformed eigenvalue.  (Transforming the desired levels     *
// *   to the region above 1 is more convenient since it allows      *
// *   the use of Chebyshev polynomials of any order, both even      *
// *   and odd.)                                                     *
// *                                                                 *
// *   To apply the Chebyshev acceleration, a fairly reasonable      * 
// *   estimate of the large eigenvalue of -Delta is needed.         *
// *                                                                 *
// *   Setting "ChebyshevOrder" to a value of 1 or less means that   *
// *   Chebyshev polynomial acceleration is not applied. In this     *
// *   case, "MaxEigenvalue" and "CutoffEigenvalue" are ignored.     *
// *                                                                 *
// *   If ChebyshevOrder is used, you MUST specify the               *
// *   "MaxEigenvalue" and "CutoffEigenvalue".  "MaxEigenvalue"      *
// *   should be greater than the maximum eigenvalue of -Delta       *
// *   (which is usually around 12.0) and  "CutoffEigenvalue" should *
// *   be just above the highest eigenvalue of -Delta that you wish  *
// *   to compute the corresponding eigenvectors.                    *
// *                                                                 *
// *   "StartingVectorType" is optional: its default value is        *
// *   "equal_components", although "random" is another valid value. *
// *                                                                 *
// *                                                                 *
// *******************************************************************


/**
 * @brief Configuration for the restarted Lanczos solver that computes the low
 *        eigenmodes of A = −Δ_cov on smeared links.
 *
 * Constructed from a `<LaphEigenSolverInfo>` XML block. The number of eigenvectors
 * to solve for is not stored here; it lives in `QuarkSmearingInfo`.
 *
 * When `ChebyshevOrder > 1`, polynomial spectral filtering maps the unwanted
 * spectrum [C, L] to [−1, 1] and amplifies the wanted part; `MaxEigenvalue` (L)
 * and `CutoffEigenvalue` (C) must then be supplied explicitly.
 *
 * `setQudaParam()` populates `QudaInvertParam` and `QudaEigParam` for QUDA's
 * `QUDA_EIG_TR_LANCZOS_3D` solver.  QUDA's Laplace operator, as set up there, is
 * @f$-\Delta/6@f$, so the bounds of the Chebyshev filter are passed divided by 6
 * (`a_min` = CutoffEigenvalue/6, `a_max` = MaxEigenvalue/6).
 */
class LaphEigenSolverInfo
{

  int maxIterations;        //max number of restarts of the Lanczos solver (QudaEigParam::max_restarts)
  int dimKrylov;            //dimension of Krylov space
  double tolerance;         //tolerance
  int chebyshevOrder;       //Chebyshev order (can be omitted)
  double maxEigenvalue;     //max eigenvalue (can be omitted)
  double cutoffEigenvalue;  //cutoff eigenvalue (optional)
  std::string startVector;  //either "equal_components" or "random"
  bool check_solution;      //whether to check the eigenvectors on the host after solving (<CheckSolution/>)


 //public methods and attributes
 public:  

  // Constructors, destructors, operator overloads //

  LaphEigenSolverInfo(const XMLHandler& xml_in);

  LaphEigenSolverInfo(const LaphEigenSolverInfo& in);

  LaphEigenSolverInfo& operator=(const LaphEigenSolverInfo& in);

  ~LaphEigenSolverInfo(){}



    // output functions

  //return the max number of restarts of the Lanczos solver (<MaxIterations>)
  int getMaximumIterations() const { return maxIterations; }

  //return dimension of Krylov space
  int getKrylovDimension() const {return dimKrylov;}
  
  //return tolerance
  double getResidualTolerance() const { return tolerance; }

  //return Chebyshev order
  int getChebyshevOrder() const { return chebyshevOrder; }

  //return the upper bound L on the spectrum of A = -Delta
  double getMaximumEigenvalue() const { return maxEigenvalue; }

  //return cutoff eigenvalue
  double getCutoffEigenvalue() const { return cutoffEigenvalue; }

  //return starting vector type, either "equal_components" or "random"
  std::string getStartingVectorType() const { return startVector; }

  //true if the eigenvectors are to be checked on the host after solving: -Delta is applied to them and the
  //largest off-diagonal element and the eigenvalues (with their order) are printed for each time slice
  bool doCheckSolution() const { return check_solution;}

  //returns a string with the details of the laph eigensolver
  std::string output(int indent = 0) const;

  //function to output the detail of the laph eigensolver to xml
  void output(XMLHandler& xmlout) const;

  //function to set all the quda parameters related to the eigenvector inverter
  void setQudaParam(QudaInvertParam& invParam, QudaEigParam& eigParam,
                    const QuarkSmearingInfo& qsmear) const;

 //private methods and attributes
 private:

  //initialize the class attributes from input xml file
  void extract_info_from_reader(XMLHandler& xmlr);


};



// **************************************************
}
#endif
