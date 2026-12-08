#ifndef FIELD_SMEARING_H
#define FIELD_SMEARING_H

//include local and external headers
#include "tier1_infrastructure/xml_handler.h"
#include "quda.h"

//general namespace for Laph library
namespace LaphEnv {


// *******************************************************************
// *                                                                 *
// *   Objects of class "GluonSmearingInfo" and "QuarkSmearingInfo"  *
// *   store identifying info about both the link and quark field    *
// *   smearing used.  Stout link smearing and quark Laph smearing   *
// *   are enforced.  The XML input must have the format             *
// *                                                                 *
// *       <GluonStoutSmearingInfo>                                  *
// *           <LinkIterations> 4 </LinkIterations>                  *
// *           <LinkStapleWeight>  0.25 </LinkStapleWeight>          *
// *       </GluonStoutSmearingInfo>                                 *
// *                                                                 *
// *       <QuarkLaphSmearingInfo>                                   *
// *           <LaphSigmaCutoff> 0.76 </LaphSigmaCutoff>             *
// *           <NumberLaphEigvecs> 32 </NumberLaphEigvecs>           *
// *       </QuarkLaphSmearingInfo>                                  *
// *                                                                 *
// *   Remember that the Laplacian Heaviside smearing (Laph) is      *
// *   defined by                                                    *
// *              theta( sigma_s^2 + Delta )                         *
// *                                                                 *
// *   where Delta = covariant Laplacian and sigma_s is specified    *
// *   in the <LaphSigmaCutoff> tag.                                 *
// *                                                                 *
// *   Example usage:                                                *
// *                                                                 *
// *     XmlReader xml_in(...);                                      *
// *     GluonSmearingInfo Gsmear(xml_in);                           *
// *     QuarkSmearingInfo Qsmear(xml_in);                           *
// *                                                                 *
// *     GluonSmearingInfo smear2(....);                             *
// *     Gsmear.checkEqual(smear2); // throws string exception       *
// *                                //   if smear2 != smear          *
// *     if (smear==smear2) ...     // returns boolean               *
// *                                                                 *
// *     int ival = Gsmear.getNumberOfLinkIterations();              *
// *     double dval = Gsmear.getLinkStapleWeight();                 *
// *     int jval = Qsmear.getNumberOfLaplacianEigenvectors();       *
// *     double dval = Qsmear.getLaphSigmaCutoff();                  *
// *     string sval = Gsmear.getSmearingType();                     *
// *     string ssval = Qsmear.getSmearingType();                    *
// *                                                                 *
// *     string out = smear.output();    // xml output               *
// *     string out = smear.output(2);   // indented xml output      *
// *                                                                 *
// *******************************************************************


/**
 * @brief Stores the stout-smearing parameters applied to the gauge links.
 *
 * Constructed from a `<GluonStoutSmearingInfo>` XML block:
 * @code{.xml}
 * <GluonStoutSmearingInfo>
 *   <LinkIterations>4</LinkIterations>
 *   <LinkStapleWeight>0.25</LinkStapleWeight>
 * </GluonStoutSmearingInfo>
 * @endcode
 *
 * The method `setQudaGaugeSmearParam()` populates a `QudaGaugeSmearParam` struct
 * so that QUDA can perform the smearing on the GPU.
 *
 * `getHeader()` / `getHeader(XMLHandler&)` produce the same XML as `output()` but
 * are called by the I/O infrastructure to embed smearing metadata in data-file
 * headers and to validate consistency when files are read back.
 */
class GluonSmearingInfo
{

  int linkIterations;       //number of iterations for the gluon stout smearing

  double linkStapleWeight;  //link staple weight

 //public methods and attributes
 public:  

  // Constructors, destructors and operator overloads //

  GluonSmearingInfo(const XMLHandler& xml_in);

  GluonSmearingInfo(const GluonSmearingInfo& in);

  GluonSmearingInfo& operator=(const GluonSmearingInfo& in);

  ~GluonSmearingInfo(){}

  //throws an error if the two classes don't have the same attributes
  void checkEqual(const GluonSmearingInfo& in) const;

  bool operator==(const GluonSmearingInfo& in) const;


    // output functions

  //return the number of iterations for the gluon stout smearing
  int getNumberOfLinkIterations() const { return linkIterations; }

  //return the link staple weight
  double getLinkStapleWeight() const { return linkStapleWeight; }

  //return "STOUT"
  std::string getSmearingType() const { return "STOUT"; }

  //returns a string with the details of the gluon smearing
  std::string output(int indent = 0) const;

  //function to output the detail of the gluon smearing to xml
  void output(XMLHandler& xmlout) const;

  //returns the XML string identifying this smearing, used as a data-file header
  std::string getHeader() const { return output(0); }

  //fills xmlout with the smearing parameters as a canonical data-file header block
  void getHeader(XMLHandler& xmlout) const { return output(xmlout); }

  //function to set all the quda parameters related to the gauge smearing
  void setQudaGaugeSmearParam(QudaGaugeSmearParam &gauge_smear_param) const;


 //private methods and attributes
 private:

  ////initialize the class attributes from input xml file
  void extract_info_from_reader(XMLHandler& xml_in);

};



/**
 * @brief Stores the LapH smearing parameters that define the distillation subspace.
 *
 * Constructed from a `<QuarkLaphSmearingInfo>` XML block:
 * @code{.xml}
 * <QuarkLaphSmearingInfo>
 *   <LaphSigmaCutoff>0.76</LaphSigmaCutoff>
 *   <NumberLaphEigvecs>32</NumberLaphEigvecs>
 * </QuarkLaphSmearingInfo>
 * @endcode
 *
 * `increaseUpdate()` conditionally replaces this object's values with those of
 * another instance that has a larger @f$N_v@f$; this is used by handlers that
 * discover more eigenvectors available on disk than originally requested.
 *
 * `checkOK()` is a relaxed form of `checkEqual()`: it only requires that the
 * other instance has at least as many eigenvectors as this one.
 */
class QuarkSmearingInfo
{

  int laphNumEigvecs; //number of laph eigenvectors

  double laphSigma;   //value of sigma in the laph smearing operator

 //public methods and attributes
 public:  

  // Constructors, destructors and operator overloads //

  QuarkSmearingInfo(const XMLHandler& xml_in);

  QuarkSmearingInfo(const QuarkSmearingInfo& in);

  QuarkSmearingInfo& operator=(const QuarkSmearingInfo& in);

  //updates this object with in's values only if in has more eigenvectors
  void increaseUpdate(const QuarkSmearingInfo& in);

  ~QuarkSmearingInfo(){}

  //throws an error if the two classes don't have the same attributes
  void checkEqual(const QuarkSmearingInfo& in) const;

  bool operator==(const QuarkSmearingInfo& in) const;

    // same as checkEqual, but in.laphNumEigvecs >= laphNumEigvecs 
    // is needed only

  //throws an error if the input class has a smaller number of eigenvectors
  void checkOK(const QuarkSmearingInfo& in) const;


    // output functions

  //return the number of laph eigenvectors
  int getNumberOfLaplacianEigenvectors() const {return laphNumEigvecs;}
  
  //return the value of sigma in the laph smearing operator
  double getLaphSigmaCutoff() const { return laphSigma; }

  //return "LAPH"
  std::string getSmearingType() const { return "LAPH"; }

  //returns a string with the details of the quark smearing
  std::string output(int indent = 0) const;

  //function to output the detail of the quark smearing to xml
  void output(XMLHandler& xmlout) const;

  //returns the XML string identifying this smearing, used as a data-file header
  std::string getHeader() const { return output(0); }

  //fills xmlout with the smearing parameters as a canonical data-file header block
  void getHeader(XMLHandler& xmlout) const { return output(xmlout); }

 //private methods and attributes
 private:

  //initialize the class attributes from input xml file
  void extract_info_from_reader(XMLHandler& xml_in);

};


// **************************************************
}
#endif
