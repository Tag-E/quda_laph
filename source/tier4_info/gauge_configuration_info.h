#ifndef LAPH_GAUGE_CONFIGURATION_INFO_H
#define LAPH_GAUGE_CONFIGURATION_INFO_H

//include local and external headers
#include "tier1_infrastructure/xml_handler.h"   //local library
#include "quda.h"          //quda
#include "tier2_containers/layout_info.h"   //local library

//general namespace for Laph library
namespace LaphEnv {

// ********************************************************************
// *                                                                  *
// *  Class "GaugeConfigurationInfo" holds information about a        *
// *  4-dimensional gauge configuration.  The constructor requires    *
// *  an XMLHandler.  The XML input must have the following form:     *
// *                                                                  *
// *      <GaugeConfigurationInfo>                                    *
// *         <EnsembleName>...</EnsembleName>                         *
// *         <FileFormat> .... </FileFormat>                          *
// *         <ConfigType> .... </ConfigType> (optional)               *
// *         <FileName> .... </FileName>                              *
// *         <ConfigNumber> .... </ConfigNumber>                      *
// *         <MarkovChainNumber>...</MarkovChainNumber> (optional)    *
// *         <GluonAnisotropy> ... </GluonAnisotropy> (optional)      *
// *         <FermionTimeBC> ... </FermionTimeBC> (optional)          *
// *      </GaugeConfigurationInfo>                                   *
// *                                                                  *
// *  Information about the individual tags now follows:              *
// *                                                                  *
// *    <EnsembleName>                                                *
// *       - simple descriptive name, such as CLS_E250                *
// *       - subsequent tasks will have to use the same name          *
// *    <FileFormat>                                                  *
// *       - supported options:                                       *
// *          -  CERN  or  CLS                                        *
// *          -  SZIN_SP or USQCD_SP  (DP for double precision)       *
// *    <ConfigType>                                                  *
// *       - supported options currently:                             *
// *          -  Wilson                                               *
// *          -  WilsonImproved (default)                             *
// *    <FileName>                                                    *
// *       - name of file containing the configuration data           *
// *    <ConfigNumber>                                                *
// *       - integer number of the config in the ensemble             *
// *    <MarkovChainNumber>                                           *
// *       - integer number of the Markov chain (0 default)           *
// *    <GluonAnisotropy>                                             *
// *       - real number: spatial spacing/ temporal spacing           *
// *       - default 1.0                                              *
// *    <FermionTimeBC>                                               *
// *       - temporal boundary conditions for the fermion fields      *
// *       - supported options:                                       *
// *          - antiperiodic (default), periodic                      *
// *                                                                  *
// *                                                                  *
// ********************************************************************


/**
 * @brief Stores all metadata needed to identify and load a single gauge configuration.
 *
 * Constructed from an `<GaugeConfigurationInfo>` XML block, this class records:
 * - the ensemble name and Markov-chain / trajectory numbers that uniquely label
 *   the configuration within a Monte Carlo stream;
 * - the on-disk file name and format (CERN, CLS, SCIDAC, SZINQIO, or USQCD);
 * - the gauge action of the ensemble (Wilson or WilsonImproved): a label, written
 *   into the file headers and compared, but not used in any computation;
 * - physical parameters required by QUDA: the gluon anisotropy @f$\xi = a_s/a_t@f$
 *   and the fermion temporal boundary condition (antiperiodic or periodic).
 *
 * Equality (`operator==`) compares ensemble name, config type, config number,
 * Markov-chain number, anisotropy (within 1e-12), and fermion BC; it ignores the
 * file name and the file format, so the same configuration read from another
 * file or in another format compares equal.
 *
 * The method `setQudaGaugeParam()` populates a `QudaGaugeParam` struct with all
 * fields that depend on this metadata, serving as the bridge to the QUDA library.
 */
class GaugeConfigurationInfo
{

  std::string ensemble_name; //simple descriptive name
  std::string file_format;   //CERN, CLS, SCIDAC, SZINQIO, or USQCD
  std::string config_type;   //Wilson or WilsonImproved
  std::string file_name;     //name of file containing the configuration data
  int config_num;            //integer number of the config in the ensemble
  int mc_chain_num;          //integer number of the Markov chain (0 default)
  double gluon_anisotropy;   //real number: spatial spacing/ temporal spacing (default 1.0)
  char fermion_time_bc;      //temporal boundary conditions for the fermion fields


 //public methods and attributes
 public:

  // Constructors, destructors, operator overloads //

  GaugeConfigurationInfo(const XMLHandler& xml_rdr);

  GaugeConfigurationInfo(const GaugeConfigurationInfo& rhs);
                 
  GaugeConfigurationInfo& operator=(const GaugeConfigurationInfo& rhs);

  ~GaugeConfigurationInfo(){}
  
  //throws an error if the two configurations don't have the same attributes
  void checkEqual(const GaugeConfigurationInfo& rhs) const;

  bool operator==(const GaugeConfigurationInfo& rhs) const;

  // Getters //

  //return simple descriptive name for the ensemble
  std::string getEnsembleName() const { return ensemble_name; }

  //return either Wilson or WilsonImproved
  std::string getConfigType() const { return config_type; }

  //return the name of the file containing the configuration data
  std::string getFileName() const { return file_name; }

  //return the integer number labeling the configuration
  int getConfigNumber() const { return config_num; }

  //return the integer number of the Markov chain
  int getMarkovChainNumber() const { return mc_chain_num; }
  
  //return the temporal extent of the lattice
  int getTimeExtent() const { return LayoutInfo::getLattExtents()[3]; }
  
  //true if the BC are antiperiodic, false otherwise
  bool isFermionTimeBCAntiPeriodic() const {return (fermion_time_bc=='A');}

  // other methods //

  //returns a string with the details of the gauge configurations
  std::string output(int indent = 0) const;

  //function to output the detail of the gauge configuration to xml
  void output(XMLHandler& xmlout) const;

  //function to set all the quda parameters related to the gauge configuration
  void setQudaGaugeParam(QudaGaugeParam &gauge_param) const;


 //private methods and attributes
 private:

  //initialize the class attributes from input xml file
  void set_info(XMLHandler& xmlg);

  //checks that sdata has values in allowed, throws an error if that is not the case
  void check_valid(const std::string& sdata, const std::string& tag, 
                   const std::vector<std::string>& allowed);
  
  //checks that the file name convention matches the other class attributes
  void check_CLS();

  friend class GaugeConfigReader;

};


// **********************************************************
}
#endif
