#ifndef HOST_GLOBAL_H
#define HOST_GLOBAL_H

//include local and external headers
#include <memory>
#include "tier2_containers/latt_field.h"
#include "tier4_info/gauge_configuration_info.h"
#include "tier4_info/field_smearing_info.h"


//general namespace for Laph library
namespace LaphEnv {

// *********************************************************************************
// *                                                                               *
// *   Class "HostGlobal" is a singleton which stores important data which needs   *
// *   to be persistent across several tasks. In particular, the gauge             *
// *   configuration, the smeared gauge config, the LapH eigenvectors are stored.  *
// *                                                                               *
// *   Global data (persistent across tasks) (declared in quda_laph.cc)            *
// *                                                                               *
// *     std::vector<LattField> HostGlobal::theGaugeConfig;                        *
// *     std::vector<LattField> HostGlobal::theSmearedGaugeConfig;                 *
// *     std::vector<LattField> HostGlobal::theLaphEigvecs;                        *
// *     std::unique_ptr<GaugeConfigurationInfo> theGaugeConfigInfoPtr;            *
// *     std::unique_ptr<GluonSmearingInfo> theGluonSmearingInfoPtr;               *
// *     std::unique_ptr<QuarkSmearingInfo> theQuarkSmearingInfoPtr;               *
// *                                                                               *
// *   The "set" routines return a reference to the data for the user to then      *
// *   use for assignment purposes; if the info matches, nothing is done to any    *
// *   data already in the HostGlobal; if the info does not match, the data is     *
// *   first cleared. Setting the smeared gauge configuration requires             *
// *   agreement with the info of the current gauge configuration; setting         *
// *   the Laph eigenvectors requires info agreement with the gauge config and     *
// *   smeared gauge config.  If you set the gauge config and the info does not    *
// *   match the current info, the smeared gauge and the Laph eigenvectors are     *
// *   cleared.  If you set the smeared config, then the Laph eigenvectors are     *
// *   also cleared.                                                               *
// *                                                                               *
// *     vector<LattField>& ref(GB::setGaugeConfig(gaugeinfo));                    *
// *     vector<LattField>& ref(GB::setSmearedGaugeConfig(gluonsmearinfo,          *
// *                                                      gaugeinfo));             *
// *     vector<LattField>& ref(GB::setLaphEigvecs(quarksmearinfo,gluonsmearinfo,  *
// *                                               gaugeinfo));                    *
// *                                                                               *
// *   The "get" routines return a const reference to the data and the             *
// *   info must match or an exception is thrown.                                  *
// *                                                                               *
// *     const vector<LattField>& ref(GB::getGaugeConfig(gaugeinfo));              *
// *     const vector<LattField>& ref(GB::getSmearedGaugeConfig(gluonsmearinfo));  *
// *     const vector<LattField>& ref(GB::getLaphEigvecs(quarksmearinfo));         *
// *                                                                               *
// *   Data and info can be erased from HostGlobal using the "clear" members:      *
// *                                                                               *
// *     GB::clear();                                                              *
// *     GB::clearGaugeConfig();                                                   *
// *     GB::clearSmearedGaugeConfig();                                            *
// *     GB::clearLaphEigvecs();                                                   *
// *                                                                               *
// *   Data existence can be queried with the following members:                   *
// *                                                                               *
// *     bool flag=GB::theGaugeConfigIsSet(gaugeinfo);                             *
// *     bool flag=GB::theSmearedGaugeConfigIsSet(gluonsmearinfo,gaugeinfo);       *
// *     bool flag=GB::theLaphEigvecsAreSet(quarksmearinfo,gluonsmearinfo,         *
// *                                        gaugeinfo);                            *
// *                                                                               *
// *   Data but NOT info can be erased from HostGlobal using the "clearData"       *
// *   members:                                                                    *
// *                                                                               *
// *     GB::clearData();                                                          *
// *     GB::clearGaugeConfigData();                                               *
// *     GB::clearSmearedGaugeConfigData();                                        *
// *     GB::clearLaphEigvecsData();                                               *
// *                                                                               *
// *********************************************************************************


/** @brief Singleton holding the gauge configuration, smeared gauge configuration, and Laph
 *  eigenvectors that must persist across tasks, each tagged with the info object it was
 *  built from.
 *
 *  Each of the three data members has a companion info pointer (GaugeConfigurationInfo,
 *  GluonSmearingInfo, QuarkSmearingInfo) recording the parameters used to produce it. The
 *  data members form a dependency chain: the smeared gauge configuration depends on the
 *  gauge configuration, and the Laph eigenvectors depend on both. setGaugeConfig() clears
 *  all data when the configuration changes; setSmearedGaugeConfig() and setLaphEigvecs() throw
 *  if a given upstream info differs from the stored one, and clear their own data (and the
 *  eigenvectors) when their own info changes; the `get` routines instead
 *  throw if the requested info does not match what is currently stored. See the block
 *  comment above for the full member-function usage summary.
 *
 *  @see GaugeConfigurationInfo, GluonSmearingInfo, QuarkSmearingInfo
 */
class HostGlobal
{

   // Constructor, destructor //

   HostGlobal() {}

   ~HostGlobal() {}

   // Static data members //

   static std::vector<LattField> theGaugeConfig;                         //gauge configuration data
   
   static std::unique_ptr<GaugeConfigurationInfo> theGaugeConfigInfoPtr; //unique pointer to `GaugeConfigurationInfo` class instance

   static std::vector<LattField> theSmearedGaugeConfig;                  //smeared gauge configuration data
   
   static std::unique_ptr<GluonSmearingInfo> theGluonSmearingInfoPtr;    //unique pointer to `GluonSmearingInfo` class instance

   static std::vector<LattField> theLaphEigvecs;                         //Laph eigenvector data
   
   static std::unique_ptr<QuarkSmearingInfo> theQuarkSmearingInfoPtr;    //unique pointer to `QuarkSmearingInfo` class instance

   // Copy and assignment deleted //

   HostGlobal(const HostGlobal &in) = delete;           // no copy constructor

   HostGlobal(HostGlobal &in) = delete;                 // no copy constructor

   HostGlobal& operator=(const HostGlobal &in) = delete; // not assignable

   HostGlobal& operator=(HostGlobal &in) = delete;       // not assignable

   // Info matching methods //

   //returns true if `gaugeinfo` matches the current gauge configuration info in the class;
   //returns false otherwise or if the class gauge configuration info is not set
   static bool gauge_config_info_matches(const GaugeConfigurationInfo& gaugeinfo)
   {
    return theGaugeConfigInfoPtr && (*theGaugeConfigInfoPtr==gaugeinfo);
   }

   //returns true if `gluonsmearinfo` matches the current gluon smearing info in the class;
   //returns false otherwise or if the class gluon smearing info is not set
   static bool gluon_smearing_info_matches(const GluonSmearingInfo& gluonsmearinfo)
   {
    return theGluonSmearingInfoPtr && (*theGluonSmearingInfoPtr==gluonsmearinfo);
   }

   //returns true if `quarksmearinfo` matches the current quark smearing info in the class;
   //returns false otherwise or if the class quark smearing info is not set
   static bool quark_smearing_info_matches(const QuarkSmearingInfo& quarksmearinfo)
   {
    return theQuarkSmearingInfoPtr && (*theQuarkSmearingInfoPtr==quarksmearinfo);
   }


 //public methods and attributes
 public:

   // Set and get methods for the gauge configuration //

   //if `gaugeinfo` does not match the current info, the class is cleared completely and the new info is set;
   //returns a reference to the gauge configuration data
   static std::vector<LattField>& setGaugeConfig(const GaugeConfigurationInfo& gaugeinfo)
   {
    if (!gauge_config_info_matches(gaugeinfo)){
       clear();   // clear gauge, smeared gauge, Laph eigenvecs if putting in new configuration
       theGaugeConfigInfoPtr=std::make_unique<GaugeConfigurationInfo>(gaugeinfo);}
    return theGaugeConfig;
   }
   
   //returns a reference to the gauge configuration data;
   //if `gaugeinfo` does not match the current info, throws an error
   static const std::vector<LattField>& getGaugeConfig(const GaugeConfigurationInfo& gaugeinfo)
   {
    if (!gauge_config_info_matches(gaugeinfo)){
       throw(std::invalid_argument("Incorrect GaugeConfigurationInfo in getGaugeConfig from HostGlobal"));}
    return theGaugeConfig;
   }

   // Set and get methods for the smeared gauge configuration //

   //returns a reference to the smeared gauge configuration data;
   //if `gaugeinfo` is not yet set in the class, it is set to the given value; if it is already set but does not match, throws an error;
   //if `gluonsmearinfo` does not match the current info, clears the smeared gauge configuration data and the Laph eigenvectors, then sets the new info
   static std::vector<LattField>& setSmearedGaugeConfig(const GluonSmearingInfo& gluonsmearinfo, 
                                                        const GaugeConfigurationInfo& gaugeinfo)
   {
    if (!theGaugeConfigInfoPtr){
       theGaugeConfigInfoPtr=std::make_unique<GaugeConfigurationInfo>(gaugeinfo);}
    else if (!gauge_config_info_matches(gaugeinfo)){
       throw(std::invalid_argument("Incorrect GaugeConfigurationInfo in setSmearedGaugeConfig from HostGlobal"));}
    if (!gluon_smearing_info_matches(gluonsmearinfo)){
       clearSmearedGaugeConfig(); clearLaphEigvecs();
       theGluonSmearingInfoPtr=std::make_unique<GluonSmearingInfo>(gluonsmearinfo);}
    return theSmearedGaugeConfig;
   }
   
   //returns a reference to the smeared gauge configuration data;
   //if `gaugeinfo` or `gluonsmearinfo` do not match the current info throws an error
   static const std::vector<LattField>& getSmearedGaugeConfig(const GluonSmearingInfo& gluonsmearinfo,
                                                              const GaugeConfigurationInfo& gaugeinfo)
   {
    if (!gauge_config_info_matches(gaugeinfo)){
       throw(std::invalid_argument("Incorrect GaugeConfigurationInfo in getSmearedGaugeConfig from HostGlobal"));}
    if (!gluon_smearing_info_matches(gluonsmearinfo)){
       throw(std::invalid_argument("Incorrect GluonSmearingInfo in getSmearedGaugeConfig from HostGlobal"));}
    return theSmearedGaugeConfig;
   }

   // Set and get methods for the Laph eigenvectors //

   //returns a reference to the Laph eigenvectors;
   //if `gaugeinfo` or `gluonsmearinfo` are not yet set in the class, they are set to the given values; if already set but do not match, throws an error;
   //if `quarksmearinfo` does not match the current info, clears the Laph eigenvectors, then sets the new info
   static std::vector<LattField>& setLaphEigvecs(const QuarkSmearingInfo& quarksmearinfo,
                                                 const GluonSmearingInfo& gluonsmearinfo, 
                                                 const GaugeConfigurationInfo& gaugeinfo)
   {
    if (!theGaugeConfigInfoPtr){
       theGaugeConfigInfoPtr=std::make_unique<GaugeConfigurationInfo>(gaugeinfo);}
    else if (!gauge_config_info_matches(gaugeinfo)){
       throw(std::invalid_argument("Incorrect GaugeConfigurationInfo in setLaphEigvecs from HostGlobal"));}
    if (!theGluonSmearingInfoPtr){
       theGluonSmearingInfoPtr=std::make_unique<GluonSmearingInfo>(gluonsmearinfo);}
    else if (!gluon_smearing_info_matches(gluonsmearinfo)){
       throw(std::invalid_argument("Incorrect GluonSmearingInfo in setLaphEigvecs from HostGlobal"));}
    if (!quark_smearing_info_matches(quarksmearinfo)){
       clearLaphEigvecs();
       theQuarkSmearingInfoPtr=std::make_unique<QuarkSmearingInfo>(quarksmearinfo);}
    return theLaphEigvecs;
   }
   
   //returns a reference to the Laph eigenvectors;
   //if `gaugeinfo`, `gluonsmearinfo` or `quarksmearinfo` do not match the current info throws an error
   static const std::vector<LattField>& getLaphEigvecs(const QuarkSmearingInfo& quarksmearinfo,
                                                       const GluonSmearingInfo& gluonsmearinfo, 
                                                       const GaugeConfigurationInfo& gaugeinfo)
   {
    if (!gauge_config_info_matches(gaugeinfo)){
       throw(std::invalid_argument("Incorrect GaugeConfigurationInfo in getLaphEigvecs from HostGlobal"));}
    if (!gluon_smearing_info_matches(gluonsmearinfo)){
       throw(std::invalid_argument("Incorrect GluonSmearingInfo in getLaphEigvecs from HostGlobal"));}
    if (!quark_smearing_info_matches(quarksmearinfo)){
       throw(std::invalid_argument("Incorrect QuarkSmearingInfo in getLaphEigvecs from HostGlobal"));}
    return theLaphEigvecs;
   }


   //clears data and info classes for the gauge configuration, smeared gauge configuration, and Laph eigenvectors
   static void clear()
   {
    theGaugeConfig.clear(); 
    theGaugeConfigInfoPtr.reset();
    theSmearedGaugeConfig.clear(); 
    theGluonSmearingInfoPtr.reset();
    theLaphEigvecs.clear(); 
    theQuarkSmearingInfoPtr.reset();
   }

   //clears data and info classes for the gauge configuration
   static void clearGaugeConfig()
   {
    theGaugeConfig.clear();
    theGaugeConfigInfoPtr.reset();
   }

   //clears data and info classes for the smeared gauge configuration
   static void clearSmearedGaugeConfig()
   {
    theSmearedGaugeConfig.clear();
    theGluonSmearingInfoPtr.reset();
   }

   //clears data and info classes for the Laph eigenvectors
   static void clearLaphEigvecs()
   {
    theLaphEigvecs.clear(); 
    theQuarkSmearingInfoPtr.reset();
   }


   //clears data classes (but not info classes) for the gauge configuration, smeared gauge configuration, and Laph eigenvectors
   static void clearData()   // does not clear infos
   {
    theGaugeConfig.clear(); 
    theSmearedGaugeConfig.clear(); 
    theLaphEigvecs.clear(); 
   }

   //clears the data class for the gauge configuration
   static void clearGaugeConfigData()
   {
    theGaugeConfig.clear();
   }

   //clears the data class for the smeared gauge configuration
   static void clearSmearedGaugeConfigData()
   {
    theSmearedGaugeConfig.clear();
   }

   //clears the data class for the Laph eigenvectors
   static void clearLaphEigvecsData()
   {
    theLaphEigvecs.clear(); 
   }


   //returns true if `gaugeinfo` matches the current gauge configuration info in the class and the gauge configuration data is set;
   static bool theGaugeConfigIsSet(const GaugeConfigurationInfo& gaugeinfo)
   { return gauge_config_info_matches(gaugeinfo) && (!theGaugeConfig.empty());}

   //returns true if `gaugeinfo` and `gluonsmearinfo` match the current info in the class and the smeared gauge configuration data is set;
   static bool theSmearedGaugeConfigIsSet(const GluonSmearingInfo& gluonsmearinfo,
                                          const GaugeConfigurationInfo& gaugeinfo)
   { return gauge_config_info_matches(gaugeinfo) && gluon_smearing_info_matches(gluonsmearinfo) 
            && (!theSmearedGaugeConfig.empty());}

   //returns true if `quarksmearinfo`, `gluonsmearinfo`, and `gaugeinfo` match the current info in the class and the Laph eigenvectors data is set;
   //(currently `gluonsmearinfo` is not actually checked - likely a copy-paste typo in the implementation)
   static bool theLaphEigvecsAreSet(const QuarkSmearingInfo& quarksmearinfo,
                                    const GluonSmearingInfo& gluonsmearinfo,
                                    const GaugeConfigurationInfo& gaugeinfo)
   { return gauge_config_info_matches(gaugeinfo) && gauge_config_info_matches(gaugeinfo)  // <-- Probably a cut and paste typo here !
            && quark_smearing_info_matches(quarksmearinfo) && (!theLaphEigvecs.empty());}


};

typedef HostGlobal  GB;


// *************************************************************
}
#endif
