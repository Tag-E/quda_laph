#ifndef GLUON_SMEARING_HANDLER_H
#define GLUON_SMEARING_HANDLER_H

//include local libraries
#include "tier5_handlers/gauge_configuration_handler.h"
#include "tier4_info/field_smearing_info.h"

//general namespace for Laph library
namespace LaphEnv {


// *****************************************************************
// *                                                               *
// *  "GluonSmearingHandler" handles access to the smeared gauge   *
// *  field.  See declarations below for available member          *
// *  functions.                                                   *
// *                                                               *
// *  GluonSmearingHandler:                                        *
// *                                                               *
// *     -- computes smeared gauge field and places in the         *
// *        HostGlobal, and optionally writes to a file            *
// *                                                               *
// *                                                               *
// *****************************************************************



/**
 * @brief Manages the stout-smeared gauge field used in the LapH distillation workflow.
 *
 * Wraps the QUDA stout-smearing routine (`performGaugeSmearQuda`) and the LaphEnv
 * file I/O framework to provide a single interface for producing, storing, and
 * retrieving the smeared gauge field \f$U^{\mathrm{sm}}_\mu(x)\f$.
 *
 * In **compute mode** (@p readmode = @c false) the handler:
 *   - reads the thin links via `GaugeConfigurationHandler` and uploads them to the GPU,
 *   - calls QUDA to perform multi-step stout smearing according to `GluonSmearingInfo`,
 *   - downloads the result to CPU memory (stored in HostGlobal, keyed by the
 *     (`GluonSmearingInfo`, `GaugeConfigurationInfo`) pair),
 *   - optionally writes the field to the HDF5 file named by `h_filename` (".h5" appended if missing):
 *     the dataset `gauge` (4, Lt, Lz, Ly, Lx, 3, 3), the four directions x, y, z, t one after the other,
 *     written by all MPI ranks at once (wiki/Output-files.md).
 *
 * In **read mode** (@p readmode = @c true, the default) the handler:
 *   - loads a pre-computed smeared field from disk into HostGlobal on demand,
 *   - can transfer it to the GPU via `copyDataToDevice()` for the LapH
 *     eigensolve (the inversions use the unsmeared gauge field).
 *
 * The class is non-copyable because it may proxy a large 4D color-matrix field.
 */
class GluonSmearingHandler
{

       // pointers to internal infos (managed by this handler
       // with new and delete)

   const GluonSmearingInfo *smearPtr;  //pointer to the gluon smearing info class
   const GaugeConfigurationInfo *uPtr; //pointer to the gauge config. info class
   std::string h_filename;             //name of the file where the smeared gauge field is stored
   bool m_read_mode;                   //if true, no writing or computation can be done

       // prevent copying ... handler might contain large
       // amounts of data

   GluonSmearingHandler(const GluonSmearingHandler&) = delete;
   GluonSmearingHandler& operator=(const GluonSmearingHandler&) = delete;


 //public methods and attributes
 public:

   // Constructors, destructors //

   GluonSmearingHandler();

   GluonSmearingHandler(const GluonSmearingInfo& gluon_smearing,
                        const GaugeConfigurationInfo& gauge,
                        const std::string& smearedFieldFileName,
                        bool readmode=true); 

   //clears the class, then initializes it
   void setInfo(const GluonSmearingInfo& gluon_smearing,
                const GaugeConfigurationInfo& gauge,
                const std::string& smearedFieldFileName,
                bool readmode=true);

   ~GluonSmearingHandler();

   void clear();  // clears everything in the handler


           // access to the info

   //return true if both class attributes are set
   bool isInfoSet() const;

   //return a reference to the gluon smearing info object in the class
   const GluonSmearingInfo& getGluonSmearingInfo() const;

   //return a reference to the gauge config. info object in the class
   const GaugeConfigurationInfo& getGaugeConfigurationInfo() const;

   //return the name of the file where the smeared gauge field is stored
   std::string getFileName() const {return h_filename;}

           // Computes the smeared gauge field into HostGlobal and 
           // optionally puts it into the file whose name is stored in 
           // "h_filename".  If "remove_unsmeared", the unsmeared gauge
           // configuration is afterwards removed from the device and
           // from HostGlobal (later tasks that need it read it again).

  ///compute the smeared gauge field, stores in host global and "h_filename"
  /// @note Returns without computing (with a notice if the file exists) if the smeared field is already in HostGlobal,
  ///       or if @c h_filename is non-empty and the output file already exists.
  ///       Throws if called in read mode.
  /// @note On the device, the unsmeared links are freed while the smeared field is copied back to the host, and
  ///       loaded again from HostGlobal afterwards: the copy needs the memory on large lattices
  ///       (wiki/gluon_smearing_handler.md#computing-the-smeared-field).
  /// @param remove_unsmeared  true (task tag @c \<RemoveUnsmearedGaugeField/\>): the unsmeared links are not loaded
  ///       again, and their data is removed from HostGlobal too (their GaugeConfigurationInfo stays, since it also
  ///       identifies the smeared field and the eigenvectors). A later task that needs the configuration reads it
  ///       again from its file. Nothing is removed if the function returns early (see above).
   void computeSmearedGaugeField(bool remove_unsmeared=false);

           // Returns a reference to the smeared gauge field.
           // Checks first if in HostGlobal; if not, reads from
           // file and stores it in HostGlobal

   //returns a ref to the smeared gauge field
   const std::vector<LattField>& getSmearedGaugeField();

   //loads the smeared gauge field from file into HostGlobal, returns true if successful
   bool querySmearedGaugeField();
   
           // clear the smeared config from HostGlobal
   void clearData();

   //loads the gauge field, creates the cuda parameters, and copies data to GPU device
   void copyDataToDevice();
    
   //remove smeared gauge configuration from memory on the device
   void eraseDataOnDevice();
    
   //true if the smeared gauge is on memory on device
   bool isDataOnDevice() const {return QudaInfo::smeared_gauge_on_device;}


 //private methods and attributes
 private:

   //initialize the class
   void set_info(const GluonSmearingInfo& gluon_smearing,
                 const GaugeConfigurationInfo& gauge,
                 const std::string& smearedFieldFileName,
                 bool readmode);
   
   //loads the smeared gauge field from file into HostGlobal, returns true if successful
   bool loadSmearedGaugeField();  // load from file, put into HostGlobal

   //clear the class and raise an error
   void filefail(const std::string& message);

   //throws an error if the class is not initialised
   void check_info_set(const std::string& name) const;
 
   //returns true if the stored info matches the file header, false otherwise
   bool checkHeader(XMLHandler& xmlr);

   //writes the class info to xml output
   void writeHeader(XMLHandler& xmlw);

   /** @brief Writes the smeared field @p smeared_config (four ColorMatrix fields, the directions x, y, z, t) to
    *         the HDF5 file of `h_filename`: created under a temporary name by the primary rank (attributes, the
    *         empty dataset gauge), written collectively by all ranks (each its sublattice), then renamed.
    *         Collective. */
   void writeSmearedGaugeFile(const std::vector<LattField>& smeared_config);

};



// *******************************************************************
}
#endif  
