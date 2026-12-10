#ifndef QUDA_PARAMS_H
#define QUDA_PARAMS_H

//local and external library include
#include "tier1_infrastructure/xml_handler.h"
#include "quda.h"

//general namespace for Laph env
namespace LaphEnv {

// ***********************************************************************
// *                                                                     *
// *   Class "QudaInfo" is a singleton which stores and makes            *
// *   available global information needed by Quda. Various              *
// *   quantities, such as the gauge field, quark sinks, will need       *
// *   complicated parameter set ups.  The data members in this          *
// *   class will be necessary to initialize such structures.            *
// *   Some of the information is set by default and cannot be changed.  *
// *   The class also tries to keep track of whether various quantities  *
// *   are currently on the device or not.  At the end of program        *
// *   execution, this class clears the device.                          *
// *                                                                     *
// *   The input XML should have the following form (all are             *
// *   optional since double precision is default):                      *
// *                                                                     *
// *   <QudaInfo>                                                        *
// *      <CPUPrecision>double</CPUPrecision> (or single)                *
// *      <CUDAPrecision>double</CUDAPrecision> (or single)              *
// *      <CUDASloppyPrecision>double</CUDASloppyPrecision> (or single)  *
// *   </QudaInfo>                                                       *
// *                                                                     *
// ***********************************************************************


/**
 * @brief Singleton class that stores global QUDA configuration parameters
 *        shared across all physics computations.
 *
 * @details All data members and methods are static, and the constructor is
 *          private: no object of the class is ever created.  The main program
 *          calls QudaInfo::init() once at startup, and only if the input has a
 *          <QudaInfo> block, to read the precisions from XML (otherwise the
 *          defaults below stay); all physics handlers then access the
 *          parameters through the static accessors.
 *
 *          Three floating-point precision levels are managed: CPU storage
 *          precision (@c cpu_prec), CUDA working precision (@c cuda_prec),
 *          and CUDA sloppy precision (@c cuda_prec_sloppy) used in the inner
 *          solver of mixed-precision fermion matrix inversions.  Link
 *          reconstruction is fixed to @c QUDA_RECONSTRUCT_NO (all 18 real
 *          components of each SU(3) link stored explicitly).
 *
 *          The class also tracks which GPU objects are currently resident on
 *          the device (gauge field, smeared gauge field, clover field) and
 *          provides individual @c clearDevice*() methods to free them.  The
 *          destructor would call clearDevice(), but since no object exists it
 *          never runs: the main program calls QudaInfo::clearDevice() itself
 *          at the end of the run.
 *
 *          XML input block (all fields optional; default is double precision):
 *          @code{.xml}
 *          <QudaInfo>
 *             <CPUPrecision>double</CPUPrecision>
 *             <CUDAPrecision>double</CUDAPrecision>
 *             <CUDASloppyPrecision>double</CUDASloppyPrecision>
 *          </QudaInfo>
 *          @endcode
 *
 *          Copy construction and assignment are deleted to enforce singleton
 *          semantics.
 */
class QudaInfo
{

  // Constructor, destructor //

   QudaInfo() {}

   ~QudaInfo()
    {clearDevice();}

   static bool gauge_config_on_device; //true if the gauge config is on memory on the device

   static bool smeared_gauge_on_device; //true if the smeared gauge is on memory on the device

   static bool clover_on_device; //true if the clover field is on memory on the device
   
   static int device_ordinal; //-1 if parallel, 0 if sequential

     // data members

   static QudaPrecision cpu_prec; //cpu precision
   
   static int cpu_prec_bytes;  // bytes in a complex number with precision cpu_prec

   static QudaPrecision cuda_prec; //cuda precision

   static QudaPrecision cuda_prec_sloppy; //cuda sloppy precision

   static QudaReconstructType link_recon; // = QUDA_RECONSTRUCT_NO

   static QudaReconstructType link_recon_sloppy; // = QUDA_RECONSTRUCT_NO


 //public methods and attributes
 public:

   // Constructors, operator overloads //

   QudaInfo(const QudaInfo &in) = delete;           // no copy constructor

   QudaInfo(QudaInfo &in) = delete;                 // no copy constructor

   QudaInfo& operator=(const QudaInfo &in) = delete; // not assignable

   QudaInfo& operator=(QudaInfo &in) = delete;       // not assignable
    
   //initialize the class from xml input file; if echo is true, info is printed to stdout
   static void init(const XMLHandler& xml_in, bool echo=true);
   
   //get the device ordinal (-1 if parallel, 0 if sequential)
   static int getDeviceOrdinal() {return device_ordinal;}
 
   //remove all quantities from memory on the device
   static void clearDevice();
   
   //remove gauge configuration from memory on the device
   static void clearDeviceGaugeConfiguration();
   
   //remove smeared gauge configuration from memory on the device
   static void clearDeviceSmearedGaugeConfiguration();

   //remove clover field from memory on the device
   static void clearDeviceCloverField();

   //return cpu precision
   static QudaPrecision get_cpu_prec() {return cpu_prec;}
   
   //return cpu precision in bytes
   static int get_cpu_prec_bytes() {return cpu_prec_bytes;} 

   //return cuda precision
   static QudaPrecision get_cuda_prec() {return cuda_prec;}

   //return cuda sloppy precision
   static QudaPrecision get_cuda_prec_sloppy() {return cuda_prec_sloppy;}

   //return link_recon
   static QudaReconstructType get_link_recon() {return link_recon;}

   //return link_recon_sloppy
   static QudaReconstructType get_link_recon_sloppy() {return link_recon_sloppy;}


   friend class GaugeConfigurationInfo;
   friend class GaugeConfigurationHandler;
   friend class GluonSmearingHandler;
   friend class QuarkSmearingHandler;
   friend class QuarkHandler;
   friend class PerambulatorHandler;
   friend class GenPerambulatorHandler;

};


// *************************************************************
}
#endif
