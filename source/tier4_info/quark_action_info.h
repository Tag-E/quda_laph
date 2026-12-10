#ifndef LAPH_QUARK_ACTION_INFO_H
#define LAPH_QUARK_ACTION_INFO_H

//library includes
#include "tier1_infrastructure/xml_handler.h"
#include "quda.h"

//general namespace for LaphEnv
namespace LaphEnv {

// ********************************************************************
// *                                                                  *
// *  Class "QuarkActionInfo" holds information about the valence     *
// *  quark action.  String, integer, and real data values are stored *
// *  in "svalues", "ivalues", and "rvalues", respectively.  These    *
// *  are each a std::vector of string, integer, and doubles.         *
// *  The identifying name of the action is stored in svalues[0].     *
// *  There should be an object of this class for the light "ud"      *
// *  quarks, and one for the strange "s" quarks. Supported actions   *
// *  and their required XML input are shown below.                   *
// *                                                                  *
// *    <QuarkActionInfo>                                             *
// *       <Name> WILSON_CLOVER </Name>  (mandatory)                  *
// *       <Flavor> ud </Flavor>  (or "s", or "c")                    *
// *       <Mass> 0.321 </Mass> (or <Kappa>..</Kappa>)                *
// *       <Anisotropy> 3.5 </Anisotropy> (default 1)                 *
// *       <clovCoeffSS>2.0668577</clovCoeffSS>                       *
// *       <clovCoeffST>2.0668577</clovCoeffST>                       *
// *         or just <clovCoeff>..</clovCoeff> is isotropic           *
// *       <Tadpole>0.556</Tadpole> (default 1)                       *
// *       <TimeBC> antiperiodic </TimeBC> (or periodic)              *
// *       <ExponentialClover/> (optional; use exponentiated SW term) *
// *         or <ExponentialClover>true</ExponentialClover> (same);   *
// *         <ExponentialClover>false</ExponentialClover> or no tag   *
// *         gives the usual linear SW term (default)                 *
// *    </QuarkActionInfo>                                            *
// *                                                                  *
// ********************************************************************                           



/**
 * @brief Parameters describing a valence quark action, parsed from XML.
 *
 * Reads a @c \<QuarkActionInfo\> XML block and stores all action parameters
 * in three typed arrays: @c svalues (strings), @c ivalues (integers), and
 * @c rvalues (doubles).  The array layout is action-specific; for the only
 * currently supported action @c WILSON_CLOVER it encodes the flavor, temporal
 * boundary condition, mass/kappa, anisotropy, clover coefficients, tadpole
 * factor, and whether the clover term is exponentiated.
 *
 * One object is typically created per quark flavor (light @c ud and strange
 * @c s).  The primary downstream use is @c setQudaInvertParam, which
 * translates the stored parameters into a @c QudaInvertParam struct before
 * invoking the QUDA inverter.
 */
class QuarkActionInfo
{

    std::vector<std::string> svalues; //string data values of the class
    
    std::vector<int> ivalues;         //integer data values of the class
    
    std::vector<double> rvalues;      //double data values of the class
    

  //public methods and attributes
  public:

    // Constructors, destructors, operator overloads //
  
    QuarkActionInfo(const XMLHandler& xmlin);

    QuarkActionInfo(const QuarkActionInfo& rhs);

    QuarkActionInfo& operator=(const QuarkActionInfo& rhs);

    ~QuarkActionInfo() {}
    
    // Getters and other methods //
    
    //returns the action name (e.g., "WILSON_CLOVER")
    std::string getName() const {return svalues[0];}
    
    //true if the BC are antiperiodic
    bool isFermionTimeBCAntiPeriodic() const {return ivalues[1]==0;}
    
    //get solution rescale factor
    double getSolutionRescaleFactor() const {return rvalues[0];}

    //throws an error if the two classes do not match
    void checkEqual(const QuarkActionInfo& rhs) const;

    bool operator==(const QuarkActionInfo& rhs) const;

    //returns a string with the details of the quark action
    std::string output(int indent = 0) const;

    //function to output the detail of the quark action to xml
    void output(XMLHandler& xmlout) const;

    //set the QUDA inverter params
    void setQudaInvertParam(QudaInvertParam& invParam) const;
    
    //return the double values stored in the class
    const std::vector<double>& getRValues() const {return rvalues;}


  //private methods and attributes
  private:

    //initialize the class attributes from the xml input, in the WILSON_CLOVER case
    void set_info_wilson_clover(XMLHandler& xmlr);

    //output the class attributes to xml file, in the WILSON_CLOVER case
    void output_wilson_clover(XMLHandler& xmlout) const;
 
    //set the QUDA inverter params in the WILSON_CLOVER case
    void setQudaInvertParam_wilson_clover(QudaInvertParam& invParam) const;

};


// ****************************************************************
}
#endif
