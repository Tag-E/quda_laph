#ifndef LAPH_GAUGE_CONFIG_HANDLER_H
#define LAPH_GAUGE_CONFIG_HANDLER_H

//include local headers
#include "tier4_info/gauge_configuration_info.h"
#include "tier2_containers/latt_field.h"
#include "tier4_info/quda_info.h"

//general namespace for Laph library
namespace LaphEnv {


// *******************************************************************
// *                                                                 *
// *  Class "GaugeConfigurationHandler" manages information about    *
// *  and access to the gauge configuration in the Laph environment. *
// *  It contains a "GaugeConfigurationInfo" that holds the gauge    *
// *  header, as well as a reference to the actual cfg.              *
// *                                                                 *
// *    Basic usage:                                                 *
// *                                                                 *
// *      (a) declare a GaugeConfigurationHandler                    *
// *      (b) set the info  -- via constructor or setInfo(..)        *
// *      (c) set the data  -- via setData(..)                       *
// *      (d) use getData(..) for access to gauge configuration      *
// *                                                                 *
// *     -- getInfo(..) provides access to configuration info        *
// *     -- can be cleared and info/data reset                       *
// *                                                                 *
// *    Example:                                                     *
// *       GaugeConfigurationInfo Gin;                               *
// *       GaugeConfigurationHandler uHandler;                       *
// *       uHandler.setInfo(Gin);                                    *
// *       uHandler.setData();                                       *
// *       const multi1d<LatticeColorMatrix>& U=uHandler.getData();  *
// *    --> access to config through U                               *
// *                                                                 *
// *******************************************************************


/**
 * @brief Manages access to a 4D SU(3) gauge configuration within the LapH
 *        environment: handles reading, host storage, and GPU device transfer.
 *
 * @details The handler owns a @c GaugeConfigurationInfo instance (dynamically
 *          allocated) that describes the configuration metadata, and holds a
 *          non-owning pointer into the @c HostGlobal singleton where the actual
 *          gauge data (@c std::vector<LattField>) lives.
 *
 *          Typical usage sequence:
 *          -# Construct and call setInfo() to register the
 *             @c GaugeConfigurationInfo.
 *          -# Call setData() to trigger a file read (if the configuration is
 *             not already in @c HostGlobal) and bind the internal data pointer.
 *          -# Call getData() to access the gauge links.
 *          -# (setData() already multiplies the temporal links on the last time
 *             slice by −1 when the fermion time b.c. is antiperiodic, through
 *             applyFermionTemporalAntiPeriodic(); do not call it again: each
 *             call flips the sign.)
 *          -# Optionally call copyDataToDevice() to load the gauge field onto
 *             the GPU via QUDA.
 *
 *          The destructor and clear() free the owned @c GaugeConfigurationInfo
 *          but deliberately leave the gauge data in @c HostGlobal (and on the
 *          GPU device if present); use eraseDataOnHost() and eraseDataOnDevice()
 *          to explicitly remove data from those locations.
 *
 *          Copying is disabled (copy constructor and assignment are private and not defined).
 */
class GaugeConfigurationHandler
{

      // pointer to the info about the gauge config (internally
      // managed by this handler)
      
    const GaugeConfigurationInfo* m_gauge_info; // pointer to the info about the gauge config

      // pointer to the gauge field (external: in HostGlobal)
 
    const std::vector<LattField>* m_cfg; // pointer to the gauge field

      // prevent copying
    GaugeConfigurationHandler(const GaugeConfigurationHandler& gch);
    GaugeConfigurationHandler& operator=(const GaugeConfigurationHandler& gch);


  //public methods and attributes
  public:

    // Constructors //

    GaugeConfigurationHandler();
    
    GaugeConfigurationHandler(const GaugeConfigurationInfo& gaugeinfo);

    //clear this handler, then allocate GaugeConfigurationInfo class instance
    void setInfo(const GaugeConfigurationInfo& gaugeinfo);

    ~GaugeConfigurationHandler();   // destructor, but leaves config in HostGlobal
                                    // if one device, leaves it on the device too
    void clear();   // clears this handler, but leaves config in HostGlobal
                    // if one device, leaves it on the device too
    void eraseDataOnHost();   // removes config from HostGlobal on host
  
    //initialize the gauge configuration if uninitialized
    void setData();
    
    
      // access to the gauge configuration and its info

    //get a reference to the gauge field
    const std::vector<LattField>& getData();

    //get a reference to the class with info about the gauge config
    const GaugeConfigurationInfo& getGaugeConfigurationInfo() const;

    //true if the GaugeConfigurationInfo attribute of the class has been set
    bool isInfoSet() const { return (m_gauge_info!=0);}

    //true if the gauge field data in the class has been set
    bool isDataSet() const { return (m_cfg!=0);}

    //output the detail of the gauge configuration to xml
    void getXMLInfo(XMLHandler& gauge_xmlinfo) const;

    //multiplies host temporal links on time Nt-1 by -1
    void applyFermionTemporalAntiPeriodic();  // multiplies host temporal links on time Nt-1
                                              // by -1 as expected by Quda to handle fermion 
                                              // antiperiodic temporal boundary condition

       //  putting to and erasing from the GPU device

    //load the configuration onto the gpu device
    void copyDataToDevice(bool removeFromHost=false);
    
    //remove the gauge config from the device memory
    void eraseDataOnDevice();
    
    //true if the gauge config is on memory on the device
    bool isDataOnDevice() const {return QudaInfo::gauge_config_on_device;}


  //private methods and attributes
  private:

    //allocate GaugeConfigurationInfo class instance
    void set_info(const GaugeConfigurationInfo& gaugeinfo);
  
    //throws an error if the GaugeConfigurationInfo attribute of the class has NOT been set
    void check_info_set(const std::string& name) const;

    //initialize gauge configuration
    void initialize_config();
 
};

// *************************************************************************
}
#endif
