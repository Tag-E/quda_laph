#include "tier5_handlers/gluon_smearing_handler.h"
#include "tier5_handlers/host_global.h"
#include "tier3_io/hdf5_handler.h"       // HDF5Handler: the file of the smeared gauge field
#include "tier3_io/laph_h5_layout.h"     // LaphH5Layout: its layout, attributes and file name
#include "tier1_infrastructure/stop_watch.h"
#include "tier1_infrastructure/laph_stdio.h"   // printLaph, errorLaph, make_str, make_strf
#include "tier1_infrastructure/utils.h"        // fileExists, tidyNameOfFile, isPrimaryRank

using namespace std;
using namespace quda;

namespace LaphEnv {


 // **************************************************************
 // *                                                            *
 // *                                                            *
 // *           GluonSmearingHandler implementation              *
 // *                                                            *
 // *                                                            *
 // **************************************************************

   // constructors

GluonSmearingHandler::GluonSmearingHandler() 
     : smearPtr(0), uPtr(0), m_read_mode(true) {}



GluonSmearingHandler::GluonSmearingHandler(const GluonSmearingInfo& gluon_smearing,
                                           const GaugeConfigurationInfo& gauge,
                                           const string& smearedFieldFileName,
                                           bool readmode)
{
 set_info(gluon_smearing,gauge,smearedFieldFileName,readmode);
}


//clears the class, then initializes it
void GluonSmearingHandler::setInfo(const GluonSmearingInfo& gluon_smearing,
                                   const GaugeConfigurationInfo& gauge,
                                   const string& smearedFieldFileName,
                                   bool readmode)
{
 clear();
 set_info(gluon_smearing,gauge,smearedFieldFileName,readmode);
}


//initialize the class
void GluonSmearingHandler::set_info(const GluonSmearingInfo& gluon_smearing,
                                    const GaugeConfigurationInfo& gauge,
                                    const string& smearedFieldFileName,
                                    bool readmode)
{
 m_read_mode=readmode;
 h_filename=tidyNameOfFile(smearedFieldFileName);
 try{
    uPtr=new GaugeConfigurationInfo(gauge);
    smearPtr=new GluonSmearingInfo(gluon_smearing);}
 catch(const std::exception& xp){
    printLaph("problem in setInfo in GluonSmearingHandler");
    throw(std::runtime_error("No smeared gauge file found"));}
}

    // destructor

GluonSmearingHandler::~GluonSmearingHandler()
{
 clear();
}


//clears everything in the handler
void GluonSmearingHandler::clear()
{
 try{
    delete smearPtr;
    delete uPtr;} 
 catch(const std::exception& xp){
    errorLaph("abort");}
 h_filename.clear();
 smearPtr=0;
 uPtr=0;
}



 // **********************************************************

//return true if both class attributes are set
bool GluonSmearingHandler::isInfoSet() const
{
 return ((smearPtr!=0)&&(uPtr!=0));
}

//throws an error if the class is not initialised
void GluonSmearingHandler::check_info_set(const string& name) const
{
 if (!isInfoSet()){
    string mesg("error in GluonSmearingHandler:");
    mesg+="  must setInfo before calling "+name;
    errorLaph(mesg);}
}

//return a reference to the gluon smearing info object in the class
const GluonSmearingInfo& GluonSmearingHandler::getGluonSmearingInfo() const
{
 check_info_set("getGluonSmearingInfo");
 return *smearPtr;
}

//return a reference to the gauge config. info object in the class
const GaugeConfigurationInfo& GluonSmearingHandler::getGaugeConfigurationInfo() const
{
 check_info_set("getGaugeConfigurationInfo");
 return *uPtr;
}

//clear the class and raise an error
void GluonSmearingHandler::filefail(const string& message)
{
 clear();
 errorLaph(message);
}


 // **********************************************************

           // Compute the smeared gauge field into HostGlobal and put into
           // the file whose name is stored in "h_filename" unless the
           // file name is empty; if "remove_unsmeared", remove the unsmeared
           // gauge configuration from the device and HostGlobal afterwards

//compute the smeared gauge field, stores in host global and "h_filename"
void GluonSmearingHandler::computeSmearedGaugeField(bool remove_unsmeared)
{
 check_info_set("computeSmearedGaugeField");
 if (m_read_mode)
    throw(std::runtime_error("Cannot computeSmearedGaugeField in read mode"));

 if (GB::theSmearedGaugeConfigIsSet(*smearPtr,*uPtr)){
    return;}
 
    // check if output file exists; if so, we do not want to overwrite
    // so return (the HDF5 file of h_filename: ".h5" appended if missing)

 if ((!h_filename.empty())&&(fileExists(LaphH5Layout::fileName(h_filename)))){
    printLaph(make_strf("file %s already exists",LaphH5Layout::fileName(h_filename)));
    printLaph(" will not overwrite; no output written\n");
    return;}

 printLaph("Computation of smeared gauge field commencing in GluonSmearingHandler");
 printLaph(smearPtr->output());

    // get the gauge configuration and put onto the device (config will remain
    // in HostGlobal and on the device after this handler is destroyed)
 GaugeConfigurationHandler GH(*uPtr);
 GH.setData();
 XMLHandler gauge_xmlinfo;
 GH.getXMLInfo(gauge_xmlinfo);
 printLaph("XML info for the gauge configuration:");
 printLaph(make_strf("%s\n",gauge_xmlinfo.output()));
 GH.copyDataToDevice();

 QudaGaugeSmearParam gauge_smear_param = newQudaGaugeSmearParam();
 smearPtr->setQudaGaugeSmearParam(gauge_smear_param);

 int calcobs=gauge_smear_param.n_steps/gauge_smear_param.meas_interval+1;
 vector<QudaGaugeObservableParam> gauge_obs_param(calcobs);
 for (int i=0;i<calcobs;++i){
    gauge_obs_param[i] = newQudaGaugeObservableParam();
    gauge_obs_param[i].compute_plaquette = QUDA_BOOLEAN_TRUE;
       // no topological charge (upstream 4d28eab): QUDA would build the field-strength tensor (6 color-matrix
       // fields) on the device for it, which does not fit next to the gauge fields on large lattices
    gauge_obs_param[i].compute_qcharge = QUDA_BOOLEAN_FALSE;
       // no SU(3) projection (upstream 44aa7be): the links on the device carry the antiperiodic fermion sign
       // (-U_t on the last time slice t=Nt-1, determinant -1, see GaugeConfigurationHandler), and QUDA's projection
       // (polarSu3: times exp(-i arg(det)/3), with arg(det) = +pi or -pi by rounding) would turn them into a random
       // Z(3) multiple of U_t in the smeared field; stout smearing keeps the links in SU(3) anyway
    gauge_obs_param[i].su_project = QUDA_BOOLEAN_FALSE;
    gauge_obs_param[i].struct_size = sizeof(gauge_obs_param[i]);}

 StopWatch bulova; bulova.start();
 performGaugeSmearQuda(&gauge_smear_param, gauge_obs_param.data());

 bulova.stop();
 printLaph(make_strf("Smearing computation done: time was %g seconds",bulova.getTimeInSeconds()));
 QudaInfo::smeared_gauge_on_device=true;

    // Free the unsmeared links on the device (QUDA's precise, sloppy and extended copies) while the smeared
    // field is copied back to the host (upstream 4d28eab): saveGaugeQuda needs room for an unextended copy of
    // the smeared field plus a reordering buffer, which does not fit next to them on large lattices.
    // freeUniqueGaugeQuda(QUDA_WILSON_LINKS) frees the Wilson links only; the smeared links stay on the device.
    // The host copy of the unsmeared configuration (HostGlobal) is kept, so the links are put back on the
    // device after the copy (upstream 53c9845): later tasks need them even when they work with the smeared
    // links (QUDA's eigensolveQuda checks that the gauge field is loaded). With "remove_unsmeared" (upstream
    // cd1b5e7) they are not put back, and their host copy is removed below as well.
 bool reload_gauge=(QudaInfo::gauge_config_on_device)&&(!remove_unsmeared);
 if (QudaInfo::gauge_config_on_device){
    freeUniqueGaugeQuda(QUDA_WILSON_LINKS);
    QudaInfo::gauge_config_on_device=false;}   // so that copyDataToDevice below loads them again

    // Now save smeared gauge to host
 bulova.reset(); bulova.start();
 QudaGaugeParam smeared_gauge_info = newQudaGaugeParam();
 uPtr->setQudaGaugeParam(smeared_gauge_info);
 smeared_gauge_info.type = QUDA_SMEARED_LINKS;

 vector<LattField>& the_smeared_config(GB::setSmearedGaugeConfig(*smearPtr,*uPtr));
 the_smeared_config.resize(LayoutInfo::Ndim,FieldSiteType::ColorMatrix);
 std::vector<char*> gaugeptrs(LayoutInfo::Ndim);
 for (int k=0;k<LayoutInfo::Ndim;++k) gaugeptrs[k]=the_smeared_config[k].getDataPtr();
 saveGaugeQuda(gaugeptrs.data(), &smeared_gauge_info);
    // The temporal links of the smeared field still carry the antiperiodic fermion sign on t=Nt-1: the stout
    // smearing is three-dimensional and copies the temporal links unchanged.  Remove it (upstream 44aa7be), so that
    // the smeared field holds pure gauge links, as chroma_laph's does (only its spatial links enter the LapH
    // Laplacian, so the eigenvectors do not depend on this; the file of the smeared field does).
 if (uPtr->isFermionTimeBCAntiPeriodic()){
    the_smeared_config[LayoutInfo::Ndim-1].applyFermionTemporalAntiPeriodic();}
 if (reload_gauge) GH.copyDataToDevice();   // the unsmeared links back on the device, from HostGlobal
 if (remove_unsmeared){
       // the data only: the GaugeConfigurationInfo in HostGlobal also identifies the smeared field (and the
       // LapH eigenvectors), so it must stay; GaugeConfigurationHandler::setData reads the data again if needed
    GB::clearGaugeConfigData();
    printLaph("Unsmeared gauge configuration removed from the device and host");}

     //  Now output to file if requested
 if (!h_filename.empty()){
    writeSmearedGaugeFile(the_smeared_config);
    printLaph("Write to file complete");}

 bulova.stop();
 printLaph(make_strf("Time to write to host and then to file was %g seconds",bulova.getTimeInSeconds()));
 printLaph("\n\nSmeared gauge field computation done");
 if (!h_filename.empty()){
    printLaph(make_strf("Output file: %s\n",LaphH5Layout::fileName(h_filename)));}
 QudaInfo::clearDeviceSmearedGaugeConfiguration();   // remove from device
}


//returns a ref to the smeared gauge field
const vector<LattField>& GluonSmearingHandler::getSmearedGaugeField()
{
 if (!GB::theSmearedGaugeConfigIsSet(*smearPtr,*uPtr)){
    if (!loadSmearedGaugeField()){
       errorLaph("Was unable to get the smeared gauge field");}}
 return GB::getSmearedGaugeConfig(*smearPtr,*uPtr);
}

//loads the smeared gauge field from file into HostGlobal, returns true if successful
bool GluonSmearingHandler::querySmearedGaugeField()
{
 if (!GB::theSmearedGaugeConfigIsSet(*smearPtr,*uPtr)){
    return loadSmearedGaugeField();}
 return true;
}

   // load from file into HostGlobal

//loads the smeared gauge field from file into HostGlobal, returns true if successful
bool GluonSmearingHandler::loadSmearedGaugeField()
{
 check_info_set("loadSmearedGaugeField");
 if (!m_read_mode) return false;
 if (GB::theSmearedGaugeConfigIsSet(*smearPtr,*uPtr)) return true;
 if (h_filename.empty()) return false;

    // check that the file exists and contains the appropriate data: its header (attribute header_xml, read by
    // the primary rank, broadcast) must match the smearing and the configuration, its dataset gauge the lattice
 const string file(LaphH5Layout::fileName(h_filename));
 const string dset(LaphH5Layout::datasetName(LaphH5Kind::SmearedGaugeField));
 printLaph(make_strf("Checking file: %s",file));
 if (!fileExists(file)) return false;
 {HDF5Handler h5(file,HDF5Handler::Mode::ReadOnly,HDF5Handler::Sharing::Primary);
  if (!h5.hasAttribute("/","header_xml")){
     printLaph(make_strf("file %s is not a smeared gauge field file (no header_xml)",file));
     return false;}
  XMLHandler header;
  header.set_from_string(h5.getStringAttribute("/","header_xml"));
  bool matches=false;
  try{ matches=checkHeader(header);}         // the info constructors throw if the header lacks them
  catch(const std::exception& xp){ matches=false;}
  if (!matches){
     printLaph(make_str("the header of the smeared gauge field file ",file," does not match:\n",header.output()));
     return false;}
  vector<uint64_t> dims=(h5.hasObject(dset))?h5.getDims(dset):vector<uint64_t>();
  if ((dims.size()!=7)||(dims[0]!=uint64_t(LayoutInfo::Ndim))){
     printLaph(make_strf("file %s holds no smeared gauge field",file));
     return false;}}
 printLaph(make_strf("File %s successfully opened and header matches\n",file));

    // every rank reads its sublattice of the four directions, collectively, in the precision of the file
    // (converted to the precision of the run if they differ)
 vector<LattField>& the_smeared_config(GB::setSmearedGaugeConfig(*smearPtr,*uPtr));
 the_smeared_config.resize(LayoutInfo::Ndim);
 {HDF5Handler h5(file,HDF5Handler::Mode::ReadOnly,HDF5Handler::Sharing::Collective);
  for (int mu=0;mu<LayoutInfo::Ndim;++mu){
     h5.readLattField(dset,{mu,HDF5Handler::AxisT,HDF5Handler::AxisZ,HDF5Handler::AxisY,HDF5Handler::AxisX},
                      the_smeared_config[mu],FieldSiteType::ColorMatrix);}}
 return true;
}


//writes the smeared gauge field to its HDF5 file
void GluonSmearingHandler::writeSmearedGaugeFile(const vector<LattField>& smeared_config)
{
 const string file(LaphH5Layout::fileName(h_filename));
 const string tmp_file(HDF5Handler::temporaryName(file));
 const string dset(LaphH5Layout::datasetName(LaphH5Kind::SmearedGaugeField));
 const vector<int>& ext=LayoutInfo::getLattExtents();
 if (int(smeared_config.size())!=LayoutInfo::Ndim){
    errorLaph("writeSmearedGaugeFile: the smeared gauge field must have one field per direction");}
    // written in the precision of the fields (the host precision of the run)
 const bool dp=(smeared_config[0].bytesPerSite()==smeared_config[0].elemsPerSite()*sizeof(complex<double>));
 HDF5Handler::makeParentFolders(file);

    // (1) the primary rank creates the file under its temporary name: the attributes and the dataset
    //     gauge (4, T, Lz, Ly, Lx, 3, 3), allocated but not yet written
 {HDF5Handler h5(tmp_file,HDF5Handler::Mode::Create,HDF5Handler::Sharing::Primary);
  XMLHandler header;
  writeHeader(header);
  LaphH5Layout::writeCommonAttributes(h5,LaphH5Kind::SmearedGaugeField,uPtr->getEnsembleName(),
                                      uPtr->getConfigNumber(),0,header.str());
  LaphH5Layout::writePrecisionAndExtents(h5,(dp)?"double":"single");
  h5.setStringAttribute("/","stored_quantity",LaphH5Layout::storedQuantity(LaphH5Kind::SmearedGaugeField));
  h5.createDataset(dset,(dp)?H5Number::Complex128:H5Number::Complex64,
                   {uint64_t(LayoutInfo::Ndim),uint64_t(ext[3]),uint64_t(ext[2]),uint64_t(ext[1]),uint64_t(ext[0]),
                    uint64_t(FieldNcolor),uint64_t(FieldNcolor)});}

    // (2) all ranks write their sublattice of each direction, collectively, into gauge[mu]
 {HDF5Handler h5(tmp_file,HDF5Handler::Mode::ReadWrite,HDF5Handler::Sharing::Collective);
  for (int mu=0;mu<LayoutInfo::Ndim;++mu){
     h5.writeLattField(dset,{mu,HDF5Handler::AxisT,HDF5Handler::AxisZ,HDF5Handler::AxisY,HDF5Handler::AxisX},
                       smeared_config[mu]);}}

    // (3) complete: the bookkeeping attributes, then the file gets its name
 {HDF5Handler h5(tmp_file,HDF5Handler::Mode::ReadWrite,HDF5Handler::Sharing::Primary);
  LaphH5Layout::writeCompleteness(h5,uint64_t(LayoutInfo::Ndim),0);}
 HDF5Handler::commitTemporary(tmp_file,file);
}


// clear the smeared config from HostGlobal
void GluonSmearingHandler::clearData()
{
 GB::clearSmearedGaugeConfigData();
}


//writes the class info to xml output
void GluonSmearingHandler::writeHeader(XMLHandler& xmlout)
{
 xmlout.set_root("SmearedGaugeField");
 XMLHandler xmlh;
 smearPtr->output(xmlh);
 xmlout.put_child(xmlh);
 uPtr->output(xmlh);
 xmlout.put_child(xmlh);
}

//returns true if the stored info matches the file header, false otherwise
bool GluonSmearingHandler::checkHeader(XMLHandler& xmlr)
{
 GaugeConfigurationInfo gauge_check(xmlr);
 GluonSmearingInfo gsmear_check(xmlr);
 try { uPtr->checkEqual(gauge_check); 
       smearPtr->checkEqual(gsmear_check);}
 catch(const std::exception& xp){ 
    return false;}
 return true;
}

//loads the gauge field, creates the cuda parameters, and copies data to GPU device
void GluonSmearingHandler::copyDataToDevice()
{
 check_info_set("copyDataToDevice");
 if (QudaInfo::smeared_gauge_on_device){ return;}

      // Create the array of pointers, and call the load function
 const vector<LattField>& stoutlinks=getSmearedGaugeField();
 vector<const char*> gauge_ptrs(LayoutInfo::Ndim);
 for (int dir=0;dir<LayoutInfo::Ndim;++dir){
    gauge_ptrs[dir]=stoutlinks[dir].getDataConstPtr();}

      // create the quda gauge params
 QudaGaugeParam smeared_gauge_info = newQudaGaugeParam();
 uPtr->setQudaGaugeParam(smeared_gauge_info);
 smeared_gauge_info.type = QUDA_SMEARED_LINKS;

      // copy to the gpu device ( gaugeSmeared is pointer to it)
 loadGaugeQuda((void *)gauge_ptrs.data(), &smeared_gauge_info);
 QudaInfo::smeared_gauge_on_device=true;
}


//remove smeared gauge configuration from memory on the device
void GluonSmearingHandler::eraseDataOnDevice()
{
 QudaInfo::clearDeviceSmearedGaugeConfiguration();   // remove from device
}

// ******************************************************************
}
