#include "perambulator_handler.h"
#include "multi_compare.h"
#include "stop_watch.h"
#include "field_ops.h"

#if defined(USE_GSL_CBLAS)
#include "gsl_cblas.h"
#elif defined(USE_OPENBLAS)
#include "cblas.h"
#endif

using namespace std;

typedef std::complex<double> dcmplx;
typedef std::complex<float>  fcmplx;

namespace LaphEnv {
   
// *************************************************************************

void PerambulatorHandler::RecordKey::output(XMLHandler& xmlw) const 
{
 xmlw.set_root("RecordKey");
 xmlw.put_child("SinkSpin",make_string(getSinkSpin()));
 xmlw.put_child("SinkTime",make_string(getSinkTime()));
 xmlw.put_child("SourceLaphEigvecIndex",make_string(getSourceLaphEigvecIndex()));
}

std::string PerambulatorHandler::RecordKey::output(int indent) const
{
 XMLHandler xmlout;
 output(xmlout);
 return xmlout.output(indent);
}

// *************************************************************************


PerambulatorHandler::FileKey::FileKey(int in_srctime, int in_srcspin)
    : src_time(in_srctime), src_spin(in_srcspin) {}

PerambulatorHandler::FileKey::FileKey(XMLHandler& xmlr)
{
 try{
    XMLHandler xmlf(xmlr,"FileKey");
    xmlread(xmlf,"SourceTime",src_time,"PerambulatorHandler::FileKey");
    xmlread(xmlf,"SourceSpin",src_spin,"PerambulatorHandler::FileKey");}
 catch(...){
    errorLaph("Could not read PerambulatorHandler::FileKey");}
}

PerambulatorHandler::FileKey::FileKey(const FileKey& rhs)
    : src_time(rhs.src_time), src_spin(rhs.src_spin) {}

PerambulatorHandler::FileKey& PerambulatorHandler::FileKey::operator=(const FileKey& rhs)
{
 src_time=rhs.src_time;
 src_spin=rhs.src_spin;
 return *this;
}

void PerambulatorHandler::FileKey::output(XMLHandler& xmlw) const
{
 xmlw.set_root("FileKey");
 xmlw.put_child("SourceTime",make_string(src_time));
 xmlw.put_child("SourceSpin",make_string(src_spin));
}

std::string PerambulatorHandler::FileKey::output(int indent) const
{
 XMLHandler xmlout;
 output(xmlout);
 return xmlout.output(indent);
}

bool PerambulatorHandler::FileKey::operator<(const FileKey& rhs) const
{
 return multiLessThan(src_time,rhs.src_time,src_spin,rhs.src_spin);
}

bool PerambulatorHandler::FileKey::operator==(const FileKey& rhs) const
{
 return multiEqual(src_time,rhs.src_time,src_spin,rhs.src_spin);
}

bool PerambulatorHandler::FileKey::operator!=(const FileKey& rhs) const
{
 return multiNotEqual(src_time,rhs.src_time,src_spin,rhs.src_spin);
}


// *************************************************************************




//initialize the class empty, and in ReadOnly mode
PerambulatorHandler::PerambulatorHandler()
          : uPtr(0), gSmearPtr(0), qSmearPtr(0), qactionPtr(0),
            fPtr(0), invertPtr(0), Nspin(4), mode(ReadOnly),
            preconditioner(0), DHputPtr(0), DHgetPtr(0)  {}


//initialize the class
PerambulatorHandler::PerambulatorHandler(const GaugeConfigurationInfo& gaugeinfo,
                                         const GluonSmearingInfo& gluonsmear,
                                         const QuarkSmearingInfo& quarksmear,
                                         const QuarkActionInfo& quark,
                                         const FileListInfo& flist,
                                         const string& smeared_quark_filestub,
                                         bool upper_spin_components_only,
                                         Mode in_mode, const string& gauge_str)
          : invertPtr(0), preconditioner(0), DHputPtr(0), DHgetPtr(0)
{
 set_info(gaugeinfo,gluonsmear,quarksmear,quark,flist,
          smeared_quark_filestub,upper_spin_components_only,gauge_str,in_mode);
}

//clears the class, then initializes it
void PerambulatorHandler::setInfo(const GaugeConfigurationInfo& gaugeinfo,
                                  const GluonSmearingInfo& gluonsmear,
                                  const QuarkSmearingInfo& quarksmear,
                                  const QuarkActionInfo& quark,
                                  const FileListInfo& flist,
                                  const string& smeared_quark_filestub,
                                  bool upper_spin_components_only,
                                  Mode in_mode, const string& gauge_str)
{
 clear();
 set_info(gaugeinfo,gluonsmear,quarksmear,quark,flist,
          smeared_quark_filestub,upper_spin_components_only,gauge_str,in_mode);
}


//initialize the class; throws an error if there is an allocation problem
void PerambulatorHandler::set_info(const GaugeConfigurationInfo& gaugeinfo,
                                   const GluonSmearingInfo& gluonsmear,
                                   const QuarkSmearingInfo& quarksmear,
                                   const QuarkActionInfo& quark,
                                   const FileListInfo& flist,
                                   const string& smeared_quark_filestub,
                                   bool upper_spin_components_only,
                                   const string& gauge_str, Mode in_mode)
{
 try{
    uPtr = new GaugeConfigurationInfo(gaugeinfo);
    gSmearPtr = new GluonSmearingInfo(gluonsmear);
    qSmearPtr = new QuarkSmearingInfo(quarksmear);
    qactionPtr = new QuarkActionInfo(quark);
    fPtr = new FileListInfo(flist);
    Nspin = (upper_spin_components_only) ? 2 : 4;
    mode = in_mode;
    if ((mode==Compute)||(mode==Merge)){
       DHputPtr=new DataPutHandlerMF<PerambulatorHandler,FileKey,RecordKey,DataType>(
                       *this,*fPtr,"Laph--QuarkPeramb","PerambulatorHandlerDataFile");}
    if ((mode==ReadOnly)||(mode==Check)){
       bool globalmode=(mode==ReadOnly); 
       DHgetPtr=new DataGetHandlerMF<PerambulatorHandler,FileKey,RecordKey,DataType>(
                    *this,*fPtr,"Laph--QuarkPeramb","PerambulatorHandlerDataFile",globalmode);}}
 catch(const std::exception& xp){
    errorLaph(make_strf("allocation problem in PerambulatorHandler: %s",xp.what()));}

 if (mode==Compute){
    connectGaugeConfigurationHandler();
    connectQuarkSmearingHandler(smeared_quark_filestub);}
}


//clears the class
PerambulatorHandler::~PerambulatorHandler()
{
 clear();
}


//clears the class
void PerambulatorHandler::clear()
{
 try{
    delete uPtr;
    delete gSmearPtr;
    delete qSmearPtr;
    delete qactionPtr;
    if (QudaInfo::clover_on_device){
       freeCloverQuda();
       QudaInfo::clover_on_device=false;}  // delete clover in case next task uses different kappa
    delete fPtr;
    delete invertPtr;
    if (preconditioner){
       destroyMultigridQuda(preconditioner);}
    clearComputationSet();}
 catch(const std::exception& xp){
    errorLaph("abort");}
 uPtr=0;
 gSmearPtr=0;
 qSmearPtr=0;
 qactionPtr=0;
 fPtr=0;
 invertPtr=0;
 mode=ReadOnly;
 preconditioner=0;
 disconnectGaugeConfigurationHandler();
 disconnectQuarkSmearingHandler();
 delete DHgetPtr; DHgetPtr=0;
 delete DHputPtr; DHputPtr=0;
}


  // ********************************
  // *
  // *    sub-handler connections  (private)
  // *
  // ********************************

//sets the gauge configuration handler if unset; throws an error if there is an allocation problem
void PerambulatorHandler::connectGaugeConfigurationHandler()
{
 if (gaugeHandler.get()==0){
    try{
       gaugeHandler.reset(new GaugeConfigurationHandler(*uPtr));}
    catch(const std::exception& xp){
       errorLaph("allocation problem in PerambulatorHandler::connectGaugeConfigurationHandler");}}
}

//resets the data in the gauge configuration handler; throws an error if the delete is not successful
void PerambulatorHandler::disconnectGaugeConfigurationHandler()
{
 try{ gaugeHandler.reset();}
 catch(const std::exception& xp){
    errorLaph("delete problem in PerambulatorHandler::disconnectGluonSmearingHandler");}
}



//sets the quark smearing handler if unset; throws an error if there is an allocation problem
void PerambulatorHandler::connectQuarkSmearingHandler(const string& smeared_quark_filestub)
{
 if (qSmearHandler.get()==0){
    try{
       qSmearHandler.reset(new QuarkSmearingHandler(*gSmearPtr,*uPtr,*qSmearPtr,
                                                    smeared_quark_filestub));}
    catch(const std::exception& xp){
       errorLaph("allocation problem in PerambulatorHandler::connectQuarkSmearingHandler");}}
}

//resets the data in the quark smearing handler; throws an error if the delete is not successful
void PerambulatorHandler::disconnectQuarkSmearingHandler()
{
 try{ qSmearHandler.reset();}
 catch(const std::exception& xp){
    errorLaph("delete problem in PerambulatorHandler::disconnectQuarkSmearingHandler");}
}



//stores a pointer to `invinfo` in the class and sets up the QUDA invert parameters;
//throws an error unless in Compute mode, if the class is uninitialized, if there
//is an allocation error, or if the Dirac-Pauli basis is not in use
void PerambulatorHandler::setInverter(const InverterInfo& invinfo)
{
 if (mode!=Compute){
    errorLaph("Cannot setInverter in PerambulatorHandler unless in compute mode");}
 if (!isInfoSet()){
    errorLaph("Cannot setInverter in PerambulatorHandler unless info is set");}
 try{
    delete invertPtr;
    invertPtr = new InverterInfo(invinfo);
    }
 catch(const std::exception& xp){
    errorLaph("allocation error in PerambulatorHandler::setInverter");}

     // set up the inverter params for quda
 invertPtr->setQudaInvertParam(quda_inv_param,*qactionPtr);

     // check that Dirac-Pauli basis is used
 if (quda_inv_param.gamma_basis!=QUDA_DIRAC_PAULI_GAMMA_BASIS){
    errorQuda("The Dirac-Pauli basis must be used");}
}

//return a reference to the `InverterInfo` class instance stored in the class; throws an error if the inverter is not set
const InverterInfo& PerambulatorHandler::getInverterInfo() const 
{
 if (invertPtr!=0){
    errorLaph("error in PerambulatorHandler: must setInverter before calling getInverterInfo");}
 return *invertPtr;
}


//clears the list with the info regarding the individual computations (sink time and eigenvec indices set)
void PerambulatorHandler::clearComputationSet()
{
 perambComps.computations.clear();
}


//initialize the class attribute containing the computation to perform `perambComps`, from `xmlin`
//throws an error if not in compute mode, if the class is uninitialized or if `xmlin` lacks info
void PerambulatorHandler::setComputationSet(const XMLHandler& xmlin)
{
 
 // Initialization and input check //

 if (mode!=Compute){
    errorLaph("Cannot setComputationSet in PerambulatorHandler unless in compute mode");}
 if (!isInfoSet()){
    errorLaph("Cannot setComputationSet in PerambulatorHandler unless info is set");}
 XMLHandler xmlrdr(xmlin);
 if (!perambComps.computations.empty()) perambComps.computations.clear();
 uint Textent = uPtr->getTimeExtent();
 uint nEigs = qSmearPtr->getNumberOfLaplacianEigenvectors();
 if (xml_tag_count(xmlrdr,"ComputationSet")!=1){
    errorLaph("Cannot setComputationSet in PerambulatorHandler since no <ComputationSet> tag");}

 // Reading of info shared across different computations //
 
 XMLHandler xmlrd(xmlrdr,"ComputationSet");
 string multisrc_reply="yes";
 xmlreadif(xmlrd,"UseMultiSrcInverter",multisrc_reply,"LAPH_PERAMBULATORS");
 if ((multisrc_reply=="YES")||(multisrc_reply=="Y")||(multisrc_reply=="Yes")||(multisrc_reply=="y")){
    multisrc_reply="yes";}
 if (multisrc_reply!="yes") multisrc_reply="no";
 uint nSinkLaphBatch,nSinkQudaBatch,nEigQudaBatch;
 xmlread(xmlrd,"NumSinksBeforeProject",nSinkLaphBatch,"LAPH_PERAMBULATORS");
 xmlread(xmlrd,"NumSinksInProjectBatch",nSinkQudaBatch,"LAPH_PERAMBULATORS"); 
 xmlread(xmlrd,"NumEigsInProjectBatch",nEigQudaBatch,"LAPH_PERAMBULATORS");

 if ((nSinkLaphBatch > nEigs*Nspin) || (nSinkLaphBatch == 0)){
    errorLaph(make_strf("Invalid value %d for <NumSinksBeforeProject>: must be between 1 and nEigs*Nspin=%d",
              nSinkLaphBatch,nEigs*Nspin));}
 if ((nEigQudaBatch > nEigs) || (nEigQudaBatch == 0)){
    errorLaph(make_strf("Invalid value %d for <NumEigsInProjectBatch>: must be between 1 and nEigs=%d",
              nEigQudaBatch,nEigs));}
 if ((nSinkQudaBatch > nSinkLaphBatch) || (nSinkQudaBatch == 0)){
    errorLaph(make_strf("Invalid value %d for <NumSinksInProjectBatch>: must be between 1 and %d",
              nSinkQudaBatch,nSinkLaphBatch));}
 perambComps.nSinkLaphBatch=nSinkLaphBatch;
 perambComps.nSinkQudaBatch=nSinkQudaBatch;
 perambComps.nEigQudaBatch=nEigQudaBatch;
 perambComps.useMultiSrcInverter=(multisrc_reply=="yes")?true:false;

 // Reading of the different sink times and eigenvec indices for the different computations //

 list<XMLHandler> xmlcs(xmlrd.find("Computation"));
 for (list<XMLHandler>::iterator it=xmlcs.begin();it!=xmlcs.end();++it){
    int source_time;
    xmlread(*it,"SourceTime",source_time,"LAPH_PERAMBULATORS");
    if ((source_time<0)||(source_time>=int(Textent))){
       errorLaph(make_strf("Invalid source time %d",source_time));}
    set<int> srcev_indices;
    if (xml_tag_count(*it,"SourceLaphEigvecIndices")==1){
       vector<int> srcev_inds;
       xmlread(*it,"SourceLaphEigvecIndices",srcev_inds,"LAPH_PERAMBULATORS");
       for (int k=0;k<int(srcev_inds.size());++k){
          if ((srcev_inds[k]<0)||(srcev_inds[k]>=int(nEigs))){
             errorLaph(make_strf("Invalid src laph eigvec index %d",srcev_inds[k]));}
       srcev_indices.insert(srcev_inds[k]);}}
    else if (  (xml_tag_count(*it,"SourceLaphEigvecIndexMin")==1)
             &&(xml_tag_count(*it,"SourceLaphEigvecIndexMax")==1)){
       int sevmin=-1, sevmax=-1;
       xmlread(*it,"SourceLaphEigvecIndexMin",sevmin,"LAPH_PERAMBULATORS");
       xmlread(*it,"SourceLaphEigvecIndexMax",sevmax,"LAPH_PERAMBULATORS");
       if (sevmin<0) sevmin=0;
       if (sevmax>=int(nEigs)) sevmax=nEigs-1;
       if (sevmax<sevmin) sevmax=sevmin;
       for (int ev=sevmin;ev<=sevmax;++ev){
          srcev_indices.insert(ev);}}
    else{
       for (int ev=0;ev<int(nEigs);++ev){
          srcev_indices.insert(ev);}}
    if (srcev_indices.empty()){
       errorLaph("Empty src laph eigvec indices set");}
    perambComps.computations.push_back(
          PerambComputation(source_time,srcev_indices));}

 // Print computation info to stdout //

 printLaph("\nLAPH_PERAMBULATORS sink computations:\n");
 printLaph(make_strf("  NumSinksBeforeProject = %d",perambComps.nSinkLaphBatch));
 printLaph(make_strf(" NumSinksInProjectBatch = %d",perambComps.nSinkQudaBatch));
 printLaph(make_strf("  NumEigsInProjectBatch = %d\n",perambComps.nEigQudaBatch));
 printLaph(make_strf("    UseMultiSrcInverter = %s\n",multisrc_reply));
 printLaph(make_strf(" Number of computations = %d",perambComps.computations.size()));
 int count=0;
 for (list<PerambComputation>::const_iterator it=perambComps.computations.begin();
      it!=perambComps.computations.end();count++,it++){
    XMLHandler xmlout("Computation");
    xmlout.put_child("SourceTime",make_string(it->src_time));
    string srcevindstr;
    const set<int>& indices(it->src_lapheigvec_indices);
    set<int>::const_iterator vt=indices.begin();
    int rangestart=*vt; int rangestop=*vt+1; ++vt;
    bool keep_going=true;
    while (keep_going){
       if ((vt!=indices.end())&&(rangestop==(*vt))){   // in a started range, increase rangestop
          rangestop++; ++vt;}
       else{                    // end of a range
          if (rangestop==(rangestart+1)){             // only one in range
             srcevindstr+=make_string(rangestart);}
          else{                                       // more than one in range
             srcevindstr+=make_string(rangestart)+"-"+make_string(rangestop-1);}
          if (vt!=indices.end()){
             rangestart=*vt; rangestop=rangestart+1;
             srcevindstr+=" "; ++vt;}
          else{
             keep_going=false;}}}
    xmlout.put_child("SourceLaphEigvecIndices",srcevindstr);
    printLaph(make_strf("\nComputation %d:",count));
    printLaph(make_strf("%s",xmlout.output()));}
 printLaph("\n");
}


//if the class is initialised, writes the FileMap to `xmlout`
void PerambulatorHandler::getFileMap(XMLHandler& xmlout) const
{
 if (isInfoSet()) DHputPtr->getFileMap(xmlout);
}

//returns the suffix map of type <int, FileKey>
map<int,PerambulatorHandler::FileKey> PerambulatorHandler::getSuffixMap() const
{
 check_info_set("getSuffixMap");
 if (mode!=ReadOnly){
    return DHputPtr->getSuffixMap();}
 else{
    return DHgetPtr->getSuffixMap();}
}


//prints the suffix map to stdout
void PerambulatorHandler::outputSuffixMap()
{
 check_info_set("getSuffixMap");
 map<int,PerambulatorHandler::FileKey> suffixmap=getSuffixMap();
 printLaph("\nSuffix map:");
 for (map<int,PerambulatorHandler::FileKey>::const_iterator it=suffixmap.begin();
      it!=suffixmap.end();++it){
    printLaph(make_strf("suffix  %d:  source time = %d  source spin = %d",
               it->first,it->second.src_time,it->second.src_spin));}
 printLaph("\n");
}


//writes the suffix map to `xmlout`
void PerambulatorHandler::outputSuffixMap(XMLHandler& xmlout)
{
 check_info_set("getSuffixMap");
 map<int,PerambulatorHandler::FileKey> suffixmap=getSuffixMap();
 xmlout.set_root("SuffixMap");
 for (map<int,PerambulatorHandler::FileKey>::const_iterator it=suffixmap.begin();
      it!=suffixmap.end();++it){
    XMLHandler xmltmp;
    xmltmp.set_root("Suffix");
    xmltmp.put_child("Index",make_string(it->first));
    xmltmp.put_child("SourceTime",make_string(it->second.src_time));
    xmltmp.put_child("SourceSpin",make_string(it->second.src_spin));
    xmlout.put_child(xmltmp);}
}


//return true if the essential class pointers to data have been set
bool PerambulatorHandler::isInfoSet() const
{
 return ((uPtr!=0)&&(gSmearPtr!=0)&&(qSmearPtr!=0)&&(fPtr!=0)
        &&(qactionPtr!=0));
}


//throws an error if the class is not initialised; `name` flags the position in the code
void PerambulatorHandler::check_info_set(const string& name) const
{
 if (!isInfoSet()){
    errorLaph(make_strf("error in PerambulatorHandler: must setInfo before calling %s",name));}
}


//return a reference to the gauge configuration info object in the class
const GaugeConfigurationInfo& PerambulatorHandler::getGaugeConfigurationInfo() const 
{
 check_info_set("getGaugeConfigurationInfo");
 return *uPtr;
}

//return a reference to the gluon smearing info object in the class
const GluonSmearingInfo& PerambulatorHandler::getGluonSmearingInfo() const
{
 check_info_set("getGluonSmearingInfo");
 return *gSmearPtr;
}

//return a reference to the quark smearing info object in the class
const QuarkSmearingInfo& PerambulatorHandler::getQuarkSmearingInfo() const
{
 check_info_set("getQuarkSmearingInfo");
 return *qSmearPtr;
}

//return a reference to the quark action info object in the class
const QuarkActionInfo& PerambulatorHandler::getQuarkActionInfo() const 
{
 check_info_set("getQuarkActionInfo");
 return *qactionPtr;
}

//return a reference to the `FileListInfo` class instance with the results handled by the class
const FileListInfo& PerambulatorHandler::getFileListInfo() const 
{
 check_info_set("getFileListInfo");
 return *fPtr;
}

//return the number of Laph eigenvectors
uint PerambulatorHandler::getNumberOfLaplacianEigenvectors() const
{
 return qSmearPtr->getNumberOfLaplacianEigenvectors();
}

//return the temporal extent of the lattice
int PerambulatorHandler::getTimeExtent() const 
{
 check_info_set("getTimeExtent");
 return uPtr->getTimeExtent();
}


//fills `xmlout`, with all the parameters relevant for the perambulator, as a canonical data-file header block
void PerambulatorHandler::getHeader(XMLHandler& xmlout) const
{
 check_info_set("getHeader"); 
 xmlout.set_root("PerambulatorHandlerDataFile");
 XMLHandler xmltmp;
 uPtr->output(xmltmp); xmlout.put_child(xmltmp);
 gSmearPtr->output(xmltmp); xmlout.put_child(xmltmp);
 qSmearPtr->output(xmltmp); xmlout.put_child(xmltmp);
 qactionPtr->output(xmltmp); xmlout.put_child(xmltmp);
 xmlout.put_child("NumSpinComponents",make_string(Nspin));
}


//returns true if the perambulator header in `xmlin` matches the class attributes; `suffix` is unused
bool PerambulatorHandler::checkHeader(XMLHandler& xmlin, int suffix)
{
 check_info_set("getHeader"); 
 XMLHandler xml_in(xmlin);
 if (xml_tag_count(xml_in,"PerambulatorHandlerDataFile")!=1) return false;
 XMLHandler xmlr(xml_in,"PerambulatorHandlerDataFile");
 GaugeConfigurationInfo gauge_check(xmlr);
 GluonSmearingInfo gsmear_check(xmlr);
 QuarkSmearingInfo qsmear_check(xmlr);
 uint numspin;
 xmlread(xmlr,"NumSpinComponents", numspin, "PerambulatorHandler");
 QuarkActionInfo qaction_check(xmlr);
 try {
    uPtr->checkEqual(gauge_check);
    gSmearPtr->checkEqual(gsmear_check);
    qSmearPtr->checkEqual(qsmear_check); 
    if (numspin!=Nspin){
       throw(std::invalid_argument("Perambulator checkEqual failed...NumSpinComponents mismatch"));}
    qactionPtr->checkEqual(qaction_check); }
 catch(const exception& xp){ return false;}
 return true;
}

//writes the per-file XML header block to `xmlout`, including all common parameters plus
//the FileKey (src_time, src_spin) from `fkey`; the `suffix` parameter is unused
void PerambulatorHandler::writeHeader(XMLHandler& xmlout, 
                                     const PerambulatorHandler::FileKey& fkey,
                                     int suffix)
{
 check_info_set("writeHeader"); 
 xmlout.set_root("PerambulatorHandlerDataFile");
 XMLHandler xmltmp;
 uPtr->output(xmltmp); xmlout.put_child(xmltmp);
 gSmearPtr->output(xmltmp); xmlout.put_child(xmltmp);
 qSmearPtr->output(xmltmp); xmlout.put_child(xmltmp);
 qactionPtr->output(xmltmp); xmlout.put_child(xmltmp);
 fkey.output(xmltmp); xmlout.put_child(xmltmp);
 xmlout.put_child("NumSpinComponents",make_string(Nspin));
}

 // ************************************************************************************


//initializes the GCR_MULTIGRID solver in QUDA; returns true if successful, false if a different solver was specified;
//throws an error unless in Compute mode, if the class is uninitialized, or if the multigrid parameters are not configured
bool PerambulatorHandler::setUpPreconditioning(QudaInvertParam& invParam)
{
 if (mode!=Compute){
    errorLaph("Cannot setUpPreconditioning in PerambulatorHandler unless in compute mode");}
 if (!isInfoSet()){
    errorLaph("Cannot setUpPreconditioning in PerambulatorHandler unless info is set");}
 if (invertPtr->getName()=="GCR_MULTIGRID"){
    if (invertPtr->QudaMGInfoPtr){
       if (preconditioner){
          destroyMultigridQuda(preconditioner);}
       printLaph("Initializing the fabulous Multigrid preconditioner!");
       preconditioner=newMultigridQuda(&invertPtr->QudaMGInfoPtr->mg_param);
       invParam.preconditioner=preconditioner;
       return true;}
    else{
       throw(std::invalid_argument("setUpPreconditioning failed since invParam not set"));}}
 return false;
}


 // ************************************************************************************

    //  do "perambulator" inversions for all spin indices, one time source and a set of source 
    //  laph eigenvector numbers.  All sink spin indices, sink times, and laph_eigvec indices 
    //  at the sink are computed. 
 

//executes the full perambulator computation for all entries in the computation set;
//verifies solutions if `extra_soln_check`, prints matrix elements to stdout if `print_coeffs`,
//reports QUDA inversion throughput in Gflop/s if `report_gflops`
void PerambulatorHandler::computePerambulators(bool extra_soln_check, bool print_coeffs, bool report_gflops)
{

 //// Check correct initialization ////

 if ((!isInfoSet())||(invertPtr==0)||(mode!=Compute)){
    errorLaph(make_str("cannot computePerambulators in PerambulatorHandler until info ",
              "and inverter set and in compute mode"));}
 StopWatch totaltime; totaltime.start();

     // check temporal boundary conditions in InverterInfo and GaugeConfigurationInfo
     // are the same
 bool tbc1=qactionPtr->isFermionTimeBCAntiPeriodic();
 bool tbc2=uPtr->isFermionTimeBCAntiPeriodic();
 if (tbc1!=tbc2){
    errorLaph("Inconsistent fermion time boundary conditions in QuarkActionInfo and GaugeConfigurationInfo",true);}

 //// General setup and load to host ////

     // load the gauge configuration onto host and device
 StopWatch rolex; rolex.start();
 gaugeHandler->setData();
 XMLHandler gauge_xmlinfo;
 gaugeHandler->getXMLInfo(gauge_xmlinfo);
 printLaph("XML info for the gauge configuration:");
 printLaph(make_strf("%s\n",gauge_xmlinfo.output()));
 gaugeHandler->copyDataToDevice();
 rolex.stop();
 double grtime=rolex.getTimeInSeconds();
 printLaph("...gauge configuration loaded on host and device");
 printLaph(make_str(" time to load gauge configuration was ",grtime," seconds"));

     // load the clover term if needed
 double clovertime=0.0;
 if (quda_inv_param.dslash_type == QUDA_CLOVER_WILSON_DSLASH){
    if (!QudaInfo::clover_on_device){
       rolex.reset(); rolex.start();
       loadCloverQuda(NULL, NULL, &quda_inv_param);  // allocates space for and compute clover field
       printLaph("...clover term set up and loaded on device");
       printLaph("...clover term should be positive-definite, then clover inverse calculated using Cholesky");
       rolex.stop();
       clovertime=rolex.getTimeInSeconds();
       printLaph(make_str(" Time to set up clover term was ",clovertime," seconds"));
       QudaInfo::clover_on_device=true;}}

     // load the LapH eigenvectors onto host, store pointers
 rolex.reset(); rolex.start();
 int nEigs = qSmearPtr->getNumberOfLaplacianEigenvectors();
 if (!qSmearHandler->queryLaphEigenvectors()){
    errorLaph("Could not load the LapH eigenvectors--computation cannot continue");}
 const vector<LattField>& laphevs(qSmearHandler->getLaphEigenvectors());
 vector<void*> evList(nEigs);
 for (int n=0;n<nEigs;n++){
    evList[n] = (void*)(laphevs[n].getDataConstPtr());}
 rolex.stop();
 double evreadtime=rolex.getTimeInSeconds();
 printLaph(make_str("All Laph eigvecs read in ",evreadtime," seconds\n"));

    // set up any preconditioning in the inverter
 double precondtime=0.0;
 rolex.reset(); rolex.start();
 bool precond=setUpPreconditioning(quda_inv_param);
 rolex.stop();
 precondtime=rolex.getTimeInSeconds();
 if (precond){
    printLaph(make_str(" Time to set up inverter preconditioner was ",precondtime," seconds"));}

 double srctime=0.0;
 double invtime=0.0;
 double evprojtime=0.0;
 double writetime=0.0;
 int count=0;
 int ncomp=perambComps.computations.size();

 //// Loop over the different (in sink time and eigenvec indices) perambulator computations //

 for (list<PerambComputation>::const_iterator it=perambComps.computations.begin();
      it!=perambComps.computations.end();count++,it++){
    printLaph("\n\n *************************************************************");
    printLaph(make_strf(" *\n *  Now starting computation %d (with %d as last):",
               count,ncomp-1));
    printLaph(" *");
    printLaph(" *************************************************************");

    // Perambulator computation for fixed src time and laph eigenvec indices // 

    computePerambulators(it->src_time,it->src_lapheigvec_indices,evList,print_coeffs,extra_soln_check,
                         report_gflops,srctime,invtime,evprojtime,writetime,perambComps.useMultiSrcInverter);
    }

 //// Info print to stdout ////

 totaltime.stop();
 printLaph("\n\n");
 printLaph("computePerambulators: ran successfully");
 printLaph(make_str("                       Total time = ",totaltime.getTimeInSeconds()," seconds"));
 printLaph(make_str(" Time to load gauge configuration = ",grtime," seconds"));
 printLaph(make_str("            LapH eigvec read time = ",evreadtime," seconds"));
 if (quda_inv_param.dslash_type == QUDA_CLOVER_WILSON_DSLASH){ 
    printLaph(make_str("       Time to set up clover term = ",clovertime," seconds"));}
 printLaph(make_str("         Total source set up time = ",srctime," seconds"));
 if (precond){
    printLaph(make_str("     Inverter preconditioner time = ",precondtime," seconds"));}
 printLaph(make_str("           Total time in inverter = ",invtime," seconds"));
 printLaph(make_str("Projection onto LapH eigvecs time = ",evprojtime," seconds"));
 printLaph(make_str("          Total file writing time = ",writetime," seconds\n\n"));
}


//dispatches the inversion for one source time and eigenvec index set:
//calls computePerambulatorsMS if `use_multisrc_inverter`, otherwise computePerambulatorsSS;
//accumulates timing results into the caller-supplied accumulators
void PerambulatorHandler::computePerambulators(int src_time, const set<int>& src_evindices,
                                               const std::vector<void*>& evList, bool print_coeffs,
                                               bool extra_soln_check, bool report_gflops, 
                                               double& makesrc_time, double& inv_time,
                                               double& evproj_time, double& write_time,
                                               bool use_multisrc_inverter)
{
 if (use_multisrc_inverter){
    computePerambulatorsMS(src_time,src_evindices,evList,print_coeffs,extra_soln_check,report_gflops, 
                           makesrc_time,inv_time,evproj_time,write_time); }
 else{
    computePerambulatorsSS(src_time,src_evindices,evList,print_coeffs,extra_soln_check,report_gflops, 
                           makesrc_time,inv_time,evproj_time,write_time); }
}


    //  do inversions for one source time, one requested selection
    //  of source laph-eigenvector dilution indices (all source spins) 
    // VERSION which uses multi-src (MS) inverter

//computes perambulators for one source time using the QUDA multi-source inverter;
//batches up to nSinkLaphBatch sources for invertMultiSrcQuda(), then projects
//converged solutions onto the LapH eigenbasis and writes results to disk
void PerambulatorHandler::computePerambulatorsMS(int src_time, const set<int>& src_evindices,
                                                 const std::vector<void*>& evList, bool print_coeffs,
                                                 bool extra_soln_check, bool report_gflops, 
                                                 double& makesrc_time, double& inv_time,
                                                 double& evproj_time, double& write_time)
{

 //// (1) Initialize variables, allocate space, print initial info ////

 StopWatch bulova; bulova.start();
 printLaph("\nQuark perambulator computation for one source time,");
 printLaph(" one set of source eigvec indices beginning");
 printLaph(make_strf(" Source time = %d",src_time));

 int Textent = uPtr->getTimeExtent();
 int nEigs = qSmearPtr->getNumberOfLaplacianEigenvectors();
 int minTime=0;
 int maxTime=Textent-1;
 uint nSinkLaphBatch=perambComps.nSinkLaphBatch;
 uint nSinkQudaBatch=perambComps.nSinkQudaBatch;
 uint nEigQudaBatch=perambComps.nEigQudaBatch;
 double soln_rescale=qactionPtr->getSolutionRescaleFactor();

        // allocate space for batched solutions and sources, and make pointers suitable for quda
 vector<int> sinkBatchInds(nSinkLaphBatch);
 vector<int> sinkBatchDoneInds(nSinkLaphBatch);
 vector<LattField> sinkBatchData(nSinkLaphBatch,FieldSiteType::ColorSpinVector);
 vector<LattField> srcBatchData(nSinkLaphBatch,FieldSiteType::ColorSpinVector);
 vector<void*> sinkList(nSinkLaphBatch);
 vector<void*> srcList(nSinkLaphBatch);
 vector<void*> doneList(nSinkLaphBatch);
 for (int iSink=0; iSink<int(nSinkLaphBatch); iSink++){
    sinkList[iSink] = (void*)(sinkBatchData[iSink].getDataPtr());
    srcList[iSink] = (void*)(srcBatchData[iSink].getDataPtr());}
 void** sinks_ptr=(void**)sinkList.data();
 void** srcs_ptr=(void**)srcList.data();
 void** evs_ptr=(void**)evList.data();
 void** done_sinks_ptr=(void**)doneList.data();

 bulova.stop();
 double srctime=bulova.getTimeInSeconds();
 double invtime=0.0;
 double writetime=0.0;
 double evprojtime=0.0;
 int ninv=src_evindices.size();

 //// (2) Perform the inversions ////

     // loop over source laph eigvec indices and source spin

 // Loop over the source spin //

 for (int srcspin=1;srcspin<=int(Nspin);++srcspin){

     // get the file key and open file for writing
  FileKey fkey(src_time,srcspin);
  DHputPtr->open(fkey);
  int invcount=0;
  int iSinkBatch = 0;
 
  // Loop over the laph eigenvector indices //

  for (set<int>::const_iterator vt=src_evindices.begin();vt!=src_evindices.end();++vt,++invcount){

   // Chek if the given quark sink is saved on file to avoid recomputation //

    int srcev_ind=*vt;
    printLaph(make_strf("\nStarting source number %d (with %d as last) with source spin %d",invcount,ninv-1,srcspin));
    bool doneflag=true;
    for (int sink_time=0;sink_time<Textent;++sink_time){
    for (int sinkspin=1;sinkspin<=int(Nspin);++sinkspin){
       if (!DHputPtr->queryData(RecordKey(sinkspin,sink_time,srcev_ind))){
          doneflag=false; sinkspin=Nspin+1; sink_time=Textent;}}}

    if ((!fPtr->isModeOverwrite())&&(doneflag)){
       printLaph("warning: these quark sinks already computed...");
       printLaph("  skip re-computing since fileMode not overwrite");}
    else{

       // The given quark sink is not on file - makes all the sources needed for the computation //

        //  initialize source (include gamma_4) in Dirac-Pauli basis, allocate sink
       bulova.reset();bulova.start();
       make_source(srcBatchData[iSinkBatch],evList[srcev_ind],src_time,srcspin);
       bulova.stop();
       double addsrctime=bulova.getTimeInSeconds();
       printLaph(make_str(" fermion source set up in Dirac-Pauli basis in ",addsrctime," seconds"));
       srctime+=addsrctime;
       sinkBatchInds[iSinkBatch] = srcev_ind;
       iSinkBatch++; }

    // Sources and sinks are all set - perform the (multi-source) inversion //

       // do the inversions if all sources made
       //   (source and sink should be on host in Dirac-Pauli basis)
    if ((iSinkBatch == int(nSinkLaphBatch))||((invcount==(ninv-1))&&(iSinkBatch>0))) {
       bulova.reset(); bulova.start();
       int nSinks=iSinkBatch;
       iSinkBatch=0;
       quda_inv_param.num_src=nSinks;

       //
       // ! -> where the inversion is actually performed: call to QUDA solver invertMultiSrcQuda
       //
       invertMultiSrcQuda(sinks_ptr, srcs_ptr, &quda_inv_param);

       // Print inversion info to stdout // 
 
       bulova.stop(); 
       double addinvtime=bulova.getTimeInSeconds();
       invtime+=addinvtime;
       printLaph(make_strf("Inversions done:  number of iterations = %d",quda_inv_param.iter));
       printLaph(make_str(" Time for ",nSinks," inversions was ",addinvtime," seconds"));
       if (report_gflops) printLaph(make_strf("Multi-source inversion speed was %g gflops",quda_inv_param.gflops));
       bool somefail=false;

       if (!((quda_inv_param.iter>0)&&(quda_inv_param.iter<int(invertPtr->getMaxIterations())))){
          printLaph("\n\nSome inversions in this batch FAILED to converge before max iteration reached");
          somefail=true;
          printLaph("Some solution NOT WRITTEN to file\n\n");}

       int iSinkDone=0;
       for (int iSink=0;iSink<nSinks;++iSink){
          printLaph(make_strf(" Residual for src %d = %g",iSink,quda_inv_param.true_res[iSink]));
          if ((somefail)&&(quda_inv_param.true_res[iSink]>quda_inv_param.tol)){
             printLaph("    This inversion failed to reach required tolerance");}
          else{

             sinkBatchDoneInds[iSinkDone]=sinkBatchInds[iSink];
             doneList[iSinkDone]=(void*)(sinkBatchData[iSink].getDataPtr());
             iSinkDone++;

             // additional checks of the solution

             if (extra_soln_check){
                printLaph("Performing additional check on solution using quda::MatQuda");
                LattField sol_check(FieldSiteType::ColorSpinVector);
                void *sol_checkptr=sol_check.getDataPtr();
                MatQuda(sol_checkptr,sinkList[iSink],&quda_inv_param);
                LaphEnv::compare_latt_fields(sol_check,srcBatchData[iSink]);}
             }}
       nSinks=iSinkDone;

       //// (3) All inversion performed - Now project on laph eigenvectors ////

       // carry out projections
       if (nSinks>0){

          bulova.reset(); bulova.start();
          int nSinksBatch=std::min(nSinks,int(nSinkQudaBatch));

          Array<dcmplx> qudaRes(Nspin, Textent, nEigs, nSinks);   // quda laph reversing major order
          __complex__ double* qudaResPtr = (__complex__ double*)(&qudaRes(0,0,0,0));

            // do the projections
          printLaph("projecting batch of solutions onto LapH eigenvectors");
          laphSinkProject(qudaResPtr, done_sinks_ptr, nSinks, nSinksBatch, evs_ptr, nEigs, 
                          nEigQudaBatch, &quda_inv_param, LayoutInfo::getRankLattExtents().data());

          // ! -> where the inversion is actually performed: call to QUDA laphSinkProject;
          // qudaResPtr gets filled with the contraction between the set of quark fields sinks_ptr
          // and the array of eigenvectors of the 3d laplacian evs_ptr

          bulova.stop(); 
          double addevprojtime=bulova.getTimeInSeconds();
          printLaph(make_str(" this batch of projections onto Laph evs took ",addevprojtime," seconds"));
          evprojtime+=addevprojtime;

            // rearrange data then output to file
          bulova.reset(); bulova.start();
          for (int iSink=0; iSink<nSinks; ++iSink) {
             for (int t=minTime;t<=maxTime;t++){
                for (int iSpin=0; iSpin<int(Nspin); ++iSpin) {
                   vector<dcmplx> quark_sink(nEigs);
                   for (int iEv=0; iEv<nEigs; ++iEv) {
                      quark_sink[iEv] = soln_rescale*qudaRes(iSpin, t, iEv, iSink);}
                      DHputPtr->putData(RecordKey(iSpin+1,t,sinkBatchDoneInds[iSink]),quark_sink);     // save perambulator to binary file
                      if (print_coeffs){
                         printLaph(make_strf("srcev_index = %d, spin = %d, time = %d",sinkBatchDoneInds[iSink],iSpin+1,t));
                         for (int n=0;n<nEigs;n++){
                            printLaph(make_strf("coef for eigenlevel %d = (%14.8f, %14.8f)",
                                      n,real(quark_sink[n]),imag(quark_sink[n])));}}}}}
          bulova.stop();
          double otime=bulova.getTimeInSeconds();
          printLaph(make_str(" Output of this batch to file took ",otime," seconds"));
          writetime+=otime;}}  // 	batch end

    DHputPtr->flush();}}   // src_ind, src_spin loop end

 // Save total computation times to output variables //

 inv_time+=invtime;
 makesrc_time+=srctime; 
 evproj_time+=evprojtime; 
 write_time+=writetime;
}

    //  do inversions for one source time, one requested selection
    //  of source laph-eigenvector dilution indices (all source spins) 
    //  VERSION which does not use multi-src inverter, but single src (SS)

//computes perambulators for one source time using the QUDA single-source inverter;
//calls invertQuda() once per source, batches solutions up to nSinkLaphBatch, then projects
//onto the LapH eigenbasis via laphSinkProject() and writes results to disk
void PerambulatorHandler::computePerambulatorsSS(int src_time, const set<int>& src_evindices,
                                                 const std::vector<void*>& evList, bool print_coeffs,
                                                 bool extra_soln_check, bool report_gflops, 
                                                 double& makesrc_time, double& inv_time,
                                                 double& evproj_time, double& write_time)
{

 //// (1) Initialize variables, allocate space, print initial info ////

 StopWatch bulova; bulova.start();
 printLaph("\nQuark perambulator computation for one source time,");
 printLaph(" one set of source eigvec indices beginning");
 printLaph(make_strf(" Source time = %d",src_time));

 int Textent = uPtr->getTimeExtent();
 int nEigs = qSmearPtr->getNumberOfLaplacianEigenvectors();
 int minTime=0;
 int maxTime=Textent-1;
 uint nSinkLaphBatch=perambComps.nSinkLaphBatch;
 uint nSinkQudaBatch=perambComps.nSinkQudaBatch;
 uint nEigQudaBatch=perambComps.nEigQudaBatch;
 double soln_rescale=qactionPtr->getSolutionRescaleFactor();

        // allocate space for batched solutions and make pointers suitable for quda
 int iSinkBatch = 0;
 vector<int> sinkBatchInds(nSinkLaphBatch);
 vector<LattField> sinkBatchData(nSinkLaphBatch,FieldSiteType::ColorSpinVector);
 vector<void*> sinkList(nSinkLaphBatch);
 for (int iSink=0; iSink<int(nSinkLaphBatch); iSink++){
    sinkList[iSink] = (void*)(sinkBatchData[iSink].getDataPtr());}
 void** sinks_ptr=(void**)sinkList.data();
 void** evs_ptr=(void**)evList.data();

 bulova.stop();
 double srctime=bulova.getTimeInSeconds();
 double invtime=0.0;
 double writetime=0.0;
 double evprojtime=0.0;
 int ninv=src_evindices.size();

 //// (2) Perform the inversions ////

     // loop over source laph eigvec indices and source spin

 // Loop over the source spin //
 
 for (int srcspin=1;srcspin<=int(Nspin);++srcspin){

     // get the file key and open file for writing
  FileKey fkey(src_time,srcspin);
  DHputPtr->open(fkey);
  int invcount=0;

  // Loop over the laph eigenvector indices //

  for (set<int>::const_iterator vt=src_evindices.begin();vt!=src_evindices.end();++vt,++invcount){

   // Chek if the given quark sink is saved on file to avoid recomputation //

    int srcev_ind=*vt;
    printLaph(make_strf("\nStarting inversion number %d (with %d as last) with source spin %d",invcount,ninv-1,srcspin));
    bool doneflag=true;
    for (int sink_time=0;sink_time<Textent;++sink_time){
    for (int sinkspin=1;sinkspin<=int(Nspin);++sinkspin){
       if (!DHputPtr->queryData(RecordKey(sinkspin,sink_time,srcev_ind))){
          doneflag=false; sinkspin=Nspin+1; sink_time=Textent;}}}

    if ((!fPtr->isModeOverwrite())&&(doneflag)){
       printLaph("warning: these quark sinks already computed...");
       printLaph("  skip re-computing since fileMode not overwrite");}
    else{

    // The given quark sink is not on file - starts the computation //

        //  initialize source (include gamma_4) in Dirac-Pauli basis, allocate sink
    bulova.reset();bulova.start();
    LattField ferm_src;
    make_source(ferm_src,evList[srcev_ind],src_time,srcspin);
    bulova.stop();
    double addsrctime=bulova.getTimeInSeconds();
    printLaph(make_str(" fermion source set up in Dirac-Pauli basis in ",addsrctime," seconds"));
    srctime+=addsrctime;

    // now do the inversion (source and sink should be on host in Dirac-Pauli basis)
    bulova.reset(); bulova.start();
    void *spinor_src = (void*)(ferm_src.getDataPtr());
    void *spinor_snk = (void*)(sinkBatchData[iSinkBatch].getDataPtr());

    //
    // ! -> where the inversion is actually performed: call to QUDA solver invertQuda
    //
    invertQuda(spinor_snk, spinor_src, &quda_inv_param);


    // Print inversion info to stdout // 

    bulova.stop(); 
    double addinvtime=bulova.getTimeInSeconds();
    invtime+=addinvtime;

    printLaph(make_strf("Inversion done:  number of iterations = %d",quda_inv_param.iter));
    printLaph(make_strf(" Residual = %g",quda_inv_param.true_res[0]));
    printLaph(make_str("  Inversion time was ",addinvtime," seconds"));
    if (report_gflops) printLaph(make_strf("Inversion speed was %g gflops",quda_inv_param.gflops));
    //printLaph(make_str("  Inverter used was ",invertPtr->getName()));

    bool success=((quda_inv_param.iter>0)&&(quda_inv_param.iter<int(invertPtr->getMaxIterations())));
    if (quda_inv_param.true_res[0]>quda_inv_param.tol){ 
       printLaph("Inverter failed to reach required tolerance");}

       // additional checks of the solution

    if (extra_soln_check){
       printLaph("Performing additional check on solution using quda::MatQuda");
       LattField sol_check(FieldSiteType::ColorSpinVector);
       void *sol_checkptr=sol_check.getDataPtr();
       MatQuda(sol_checkptr,spinor_snk,&quda_inv_param);
       LaphEnv::compare_latt_fields(sol_check,ferm_src);} 

    // Update sink index if inversion successful //

    if (success){
       sinkBatchInds[iSinkBatch] = srcev_ind;
       iSinkBatch++;}
    else{
       printLaph("\n\nInversion FAILED to converge before max iteration reached");
       printLaph("Solution NOT WRITTEN to file\n\n");}
    }

    //// (3) All inversion performed - Now project on laph eigenvectors ////

       // carry out projections
    if ((iSinkBatch == int(nSinkLaphBatch))||((invcount==(ninv-1))&&(iSinkBatch>0))) {

       bulova.reset(); bulova.start();
       int nSinks=iSinkBatch;
       int nSinksBatch=std::min(nSinks,int(nSinkQudaBatch));

       Array<dcmplx> qudaRes(Nspin, Textent, nEigs, nSinks);   // quda laph reversing major order
       __complex__ double* qudaResPtr = (__complex__ double*)(&qudaRes(0,0,0,0));

         // do the projections
       printLaph("projecting batch of solutions onto LapH eigenvectors");
       laphSinkProject(qudaResPtr, sinks_ptr, nSinks, nSinksBatch, evs_ptr, nEigs, 
                       nEigQudaBatch, &quda_inv_param, LayoutInfo::getRankLattExtents().data());
      
       // ! -> where the inversion is actually performed: call to QUDA laphSinkProject;
       // qudaResPtr gets filled with the contraction between the set of quark fields sinks_ptr
       // and the array of eigenvectors of the 3d laplacian evs_ptr

       bulova.stop(); 
       double addevprojtime=bulova.getTimeInSeconds();
       printLaph(make_str(" this batch of projections onto Laph evs took ",addevprojtime," seconds"));
       evprojtime+=addevprojtime;

         // rearrange data then output to file
       bulova.reset(); bulova.start();
       for (int iSink=0; iSink<nSinks; ++iSink) {
          for (int t=minTime;t<=maxTime;t++){
             for (int iSpin=0; iSpin<int(Nspin); ++iSpin) {
                vector<dcmplx> quark_sink(nEigs);
                for (int iEv=0; iEv<nEigs; ++iEv) {
                   quark_sink[iEv] = soln_rescale*qudaRes(iSpin, t, iEv, iSink);}
                   DHputPtr->putData(RecordKey(iSpin+1,t,sinkBatchInds[iSink]),quark_sink);     // save perambulator to binary file
                   if (print_coeffs){
                      printLaph(make_strf("srcev_index = %d, spin = %d, time = %d",sinkBatchInds[iSink],iSpin+1,t));
                      for (int n=0;n<nEigs;n++){
                         printLaph(make_strf("coef for eigenlevel %d = (%14.8f, %14.8f)",
                                   n,real(quark_sink[n]),imag(quark_sink[n])));}}}}}
       bulova.stop();
       double otime=bulova.getTimeInSeconds();
       printLaph(make_str(" Output of this batch to file took ",otime," seconds"));
       writetime+=otime;

       iSinkBatch = 0;}    // batch end
    DHputPtr->flush();}}   // src_ind, src_spin loop end


 // Save total computation times to output variables //

 inv_time+=invtime;
 makesrc_time+=srctime; 
 evproj_time+=evprojtime; 
 write_time+=writetime;
}


// ***************************************************************************

    // Creates the source (multiplied by gamma_4) in Dirac-Pauli basis
    //   src_spin here is 1,2,3,4

//constructs the distillation source for one time slice and Dirac spin in the Dirac-Pauli basis;
//fills `ferm_src` with the eigenvector colour components at `src_time` in spin slot `src_spin`,
//then multiplies by γ₄ (+1 for spins 1-2, −1 for spins 3-4)
void PerambulatorHandler::make_source(LattField& ferm_src, const void* ev_src_ptr, 
                                      int src_time, int src_spin)
{
 printLaph(" Making source for this inversion...");
 ferm_src.reset(FieldSiteType::ColorSpinVector);
 bool dp=(ferm_src.bytesPerWord()==sizeof(std::complex<double>));
    // initialize source field to zero
 int loc_nsites=LayoutInfo::getRankLatticeNumSites();
 int ncmplx_per_site=ferm_src.elemsPerSite();
 int ncmplx=ncmplx_per_site*loc_nsites;
 int cbytes;
 dcmplx zrhodp;
 fcmplx zrhosp;
 char *zrho;
 if (dp){
    double* z0=reinterpret_cast<double*>(ferm_src.getDataPtr());
    std::fill(z0,z0+2*ncmplx,0.0);
    cbytes=sizeof(std::complex<double>);
    zrho=reinterpret_cast<char*>(&zrhodp);}
 else{
    float* z0=reinterpret_cast<float*>(ferm_src.getDataPtr());
    std::fill(z0,z0+2*ncmplx,0.0);
    cbytes=sizeof(std::complex<float>);
    zrho=reinterpret_cast<char*>(&zrhosp);}

 int loc_npsites=loc_nsites/2;
 int start_parity=LayoutInfo::getMyStartParity();
 int mytmin=LayoutInfo::getMyCommCoords()[3]*LayoutInfo::getRankLattExtents()[3];
 int mytmax=mytmin+LayoutInfo::getRankLattExtents()[3]-1;
 int tstride=LayoutInfo::getRankLattExtents()[0]*LayoutInfo::getRankLattExtents()[1]
            *LayoutInfo::getRankLattExtents()[2];
 int incx=FieldNcolor;
 int incy=FieldNcolor*FieldNspin;

 if ((src_time>=mytmin)&&(src_time<=mytmax)){
    int tloc=src_time-mytmin;
    int parshift=loc_npsites*((start_parity+tloc)%2);
    int start1=((tstride*tloc)/2) + parshift;
    int stop1=((1+tstride*(tloc+1))/2) + parshift;
    int n1=stop1-start1;
    parshift=loc_npsites*((start_parity+1+tloc)%2);
    int start2=((1+tstride*tloc)/2) + parshift;
    int stop2=((tstride*(tloc+1))/2) + parshift;
    int n2=stop2-start2;
    int xstart1=start1*incx*cbytes;
    int xstart2=start2*incx*cbytes;
    char* ystart1=ferm_src.getDataPtr()+start1*incy*cbytes;
    char* ystart2=ferm_src.getDataPtr()+start2*incy*cbytes;
    
    const char* x0=reinterpret_cast<const char*>(ev_src_ptr);
    zrhodp=dcmplx(1.0,0.0);
    if (src_spin>2){ zrhodp=-zrhodp;}  // multiply by gamma_4
    if (!dp){
       zrhosp=complex<float>(real(zrhodp),imag(zrhodp));}
    const char* x1=x0+xstart1;
    const char* x2=x0+xstart2;
    char* y1=ystart1+(src_spin-1)*incx*cbytes;
    char* y2=ystart2+(src_spin-1)*incx*cbytes;
    for (int c=0;c<FieldNcolor;++c){
       if (dp){
          cblas_zaxpy(n1,(dcmplx*)(zrho),(dcmplx*)(x1),incx,(dcmplx*)(y1),incy);
          cblas_zaxpy(n2,(dcmplx*)(zrho),(dcmplx*)(x2),incx,(dcmplx*)(y2),incy);}
       else{
          cblas_caxpy(n1,(fcmplx*)(zrho),(fcmplx*)(x1),incx,(fcmplx*)(y1),incy);
          cblas_caxpy(n2,(fcmplx*)(zrho),(fcmplx*)(x2),incx,(fcmplx*)(y2),incy);}
       x1+=cbytes; y1+=cbytes; x2+=cbytes; y2+=cbytes;}}
 printLaph("Source for this inversion created");
}


//returns a vector of nev complex doubles τ_{n, src_eigvec_index}(snk_time, src_time, snk_spin, src_spin)
//for all sink eigenvector indices n = 0..nev-1;
//throws an error if in Compute mode, if the class is uninitialized, or if any index is out of range
const PerambulatorHandler::DataType& PerambulatorHandler::getData(
                             int snk_time, int snk_spin, int src_time, int src_spin,
                             int src_eigvec_index) const
{
 if (!isInfoSet()){
    errorLaph("Cannot getData in PerambulatorHandler unless info is set");}
 if (mode==Compute){
    errorLaph("Cannot getData in PerambulatorHandler unless not in compute mode");}
 int Textent = uPtr->getTimeExtent();
 int nEigs=getNumberOfLaplacianEigenvectors();
 if ((src_time<0)||(src_time>=Textent)||(snk_time<0)||(snk_time>=Textent)
    ||(src_spin<1)||(src_spin>int(Nspin))||(snk_spin<1)||(snk_spin>int(Nspin))
    ||(src_eigvec_index<0)||(src_eigvec_index>=nEigs)){
    errorLaph("Invalid parameters passed to getData in PerambulatorHandler");}
 FileKey fkey(src_time,src_spin);
 RecordKey rkey(snk_spin,snk_time,src_eigvec_index);
 return DHgetPtr->getData(fkey,rkey);
}


//returns the nEigsUse×nEigsUse matrix result(n, k) = τ_{n,k}(snk_time, src_time, snk_spin, src_spin);
//each record is evicted from the in-memory cache after reading (calls removeData internally);
//throws an error if in Compute mode, if the class is uninitialized, or if any index is out of range
Array<std::complex<double>> PerambulatorHandler::getFullData(
                 int snk_time, int snk_spin, int src_time, int src_spin, int nEigsUse) const
{
 if (!isInfoSet()){
    errorLaph("Cannot getData in PerambulatorHandler unless info is set");}
 if (mode==Compute){
    errorLaph("Cannot getData in PerambulatorHandler unless not in compute mode");}
 int Textent = uPtr->getTimeExtent();
 int nEigs=getNumberOfLaplacianEigenvectors();
 if ((src_time<0)||(src_time>=Textent)||(snk_time<0)||(snk_time>=Textent)
    ||(src_spin<1)||(src_spin>int(Nspin))||(snk_spin<1)||(snk_spin>int(Nspin))
    ||(nEigsUse<1)||(nEigsUse>nEigs)){
    errorLaph("Invalid parameters passed to getFullData in PerambulatorHandler");}
 FileKey fkey(src_time,src_spin);
 Array<std::complex<double>> result(nEigsUse,nEigsUse);
 for (int srcev_ind=0;srcev_ind<nEigsUse;srcev_ind++){
    RecordKey rkey(snk_spin,snk_time,srcev_ind);
    const PerambulatorHandler::DataType& buff=DHgetPtr->getData(fkey,rkey);
    for (int n=0;n<nEigsUse;n++){
       result(n,srcev_ind)=buff[n];}
    DHgetPtr->removeData(fkey,rkey);}
 return result;
}


//returns true if the record for (snk_time, snk_spin, src_time, src_spin, src_eigvec_index)
//exists on disk; returns false if the class is uninitialized or in Compute mode
bool PerambulatorHandler::queryData(int snk_time, int snk_spin, int src_time, int src_spin,
                                    int src_eigvec_index) const
{
 if (!isInfoSet()) return false;
 if (mode==Compute) return false;
 int Textent = uPtr->getTimeExtent();
 int nEigs=getNumberOfLaplacianEigenvectors();
 if ((src_time<0)||(src_time>=Textent)||(snk_time<0)||(snk_time>=Textent)
    ||(src_spin<1)||(src_spin>int(Nspin))||(snk_spin<1)||(snk_spin>int(Nspin))
    ||(src_eigvec_index<0)||(src_eigvec_index>=nEigs)){
    return false;}
 FileKey fkey(src_time,src_spin);
 RecordKey rkey(snk_spin,snk_time,src_eigvec_index);
 return DHgetPtr->queryData(fkey,rkey);
}


//returns true if records for all source eigenvector indices 0..nEigsUse-1 exist on disk
//for the specified (snk_time, snk_spin, src_time, src_spin); returns false otherwise
bool PerambulatorHandler::queryFullData(int snk_time, int snk_spin, 
                                        int src_time, int src_spin, int nEigsUse) const
{
 if (!isInfoSet()) return false;
 if (mode==Compute) return false;
 int Textent = uPtr->getTimeExtent();
 int nEigs=getNumberOfLaplacianEigenvectors();
 if ((src_time<0)||(src_time>=Textent)||(snk_time<0)||(snk_time>=Textent)
    ||(src_spin<1)||(src_spin>int(Nspin))||(snk_spin<1)||(snk_spin>int(Nspin))
    ||(nEigsUse<1)||(nEigsUse>nEigs)){
    return false;}
 FileKey fkey(src_time,src_spin);
 Array<std::complex<double>> result(nEigsUse,nEigsUse);
 for (int srcev_ind=0;srcev_ind<nEigsUse;srcev_ind++){
    RecordKey rkey(snk_spin,snk_time,srcev_ind);
    if (!DHgetPtr->queryData(fkey,rkey)) return false;}
 return true;
}

        // merge data

//merge the perambulator files in `input_files` into a single file, pointed by `DHputPtr`;
//throws an error if called with the class uninitialized or not in merge mode
void PerambulatorHandler::mergeData(const FileListInfo& input_files)
{
 if (!isInfoSet()){
    errorLaph("Cannot mergeData in PerambulatorHandler unless info is set");}
 if (mode!=Merge){
    errorLaph("Cannot mergeData in PerambulatorHandler unless in merge mode");}
 DataGetHandlerMF<PerambulatorHandler,FileKey,RecordKey,DataType> DHget(
           *this,input_files,"Laph--QuarkPeramb","PerambulatorHandlerDataFile");
 set<FileKey> fkeys(DHget.getFileKeys());
 for (set<FileKey>::iterator it=fkeys.begin();it!=fkeys.end();++it){
    DHputPtr->open(*it);
    set<RecordKey> rkeys(DHget.getKeys(*it));
    for (set<RecordKey>::iterator rt=rkeys.begin();rt!=rkeys.end();++rt){
        const DataType& buff=DHget.getData(*it,*rt);
        DHputPtr->putData(*rt,buff);
        DHget.removeData(*it,*rt);}}
}


        // check data
   
//parses `xmlin` to populate the list of perambulator computations to be validated by doChecks();
//throws an error unless in Check mode, if the class is uninitialized, or if `xmlin` lacks a <CheckSet> tag
void PerambulatorHandler::setChecks(const XMLHandler& xmlin)
{
 if (!isInfoSet()){
    errorLaph("Cannot setChecks in PerambulatorHandler unless info is set");}
 if (mode!=Check){
    errorLaph("Cannot setChecks in PerambulatorHandler unless in check mode");}
 XMLHandler xmlrdr(xmlin);
 if (!perambComps.computations.empty()) perambComps.computations.clear();
 uint Textent = uPtr->getTimeExtent();
 uint nEigs = qSmearPtr->getNumberOfLaplacianEigenvectors();
 if (xml_tag_count(xmlrdr,"CheckSet")!=1){
    errorLaph("Cannot setCheckSet in PerambulatorChecker since no <CheckSet> tag");}
 XMLHandler xmlrd(xmlrdr,"CheckSet");
 list<XMLHandler> xmlcs(xmlrd.find("Check"));
 for (list<XMLHandler>::iterator it=xmlcs.begin();it!=xmlcs.end();++it){
    int source_time;
    xmlread(*it,"SourceTime",source_time,"LAPH_CHECK_PERAMBULATORS");
    if ((source_time<0)||(source_time>=int(Textent))){
       errorLaph(make_strf("Invalid source time %d",source_time));}
    set<int> srcev_indices;
    if (xml_tag_count(*it,"SourceLaphEigvecIndices")==1){
       vector<int> srcev_inds;
       xmlread(*it,"SourceLaphEigvecIndices",srcev_inds,"LAPH_CHECK_PERAMBULATORS");
       for (int k=0;k<int(srcev_inds.size());++k){
          if ((srcev_inds[k]<0)||(srcev_inds[k]>=int(nEigs))){
             errorLaph(make_strf("Invalid src laph eigvec index %d",srcev_inds[k]));}
       srcev_indices.insert(srcev_inds[k]);}}
    else if (  (xml_tag_count(*it,"SourceLaphEigvecIndexMin")==1)
             &&(xml_tag_count(*it,"SourceLaphEigvecIndexMax")==1)){
       int sevmin=-1, sevmax=-1;
       xmlread(*it,"SourceLaphEigvecIndexMin",sevmin,"LAPH_CHECK_PERAMBULATORS");
       xmlread(*it,"SourceLaphEigvecIndexMax",sevmax,"LAPH_CHECK_PERAMBULATORS");
       if (sevmin<0) sevmin=0;
       if (sevmax>=int(nEigs)) sevmax=nEigs-1;
       if (sevmax<sevmin) sevmax=sevmin;
       for (int ev=sevmin;ev<=sevmax;++ev){
          srcev_indices.insert(ev);}}
    else{
       for (int ev=0;ev<int(nEigs);++ev){
          srcev_indices.insert(ev);}}
    if (srcev_indices.empty()){
       errorLaph("Empty src laph eigvec indices set");}
    perambComps.computations.push_back(PerambComputation(source_time,srcev_indices));}
}

   

//validates all perambulator computations registered via setChecks() for all source spins;
//writes per-(computation, spin) check reports to files named `logfilestub`_i.checklog;
//if `verbose_output`, details of failed individual record checks are included in the log files
void PerambulatorHandler::doChecks(const std::string& logfilestub, bool verbose_output)
{
 printLaph("Performing quark perambulator checks");
 int myrank=LayoutInfo::getMyRank();
 int numranks=LayoutInfo::getNumRanks();
 int count=0;
 for (list<PerambComputation>::const_iterator it=perambComps.computations.begin();
      it!=perambComps.computations.end();++it){
    for (uint src_spin=1;src_spin<=Nspin;++src_spin,++count){
       string logfile(logfilestub);
       logfile+=string("_")+make_string(count)+string(".checklog");
       printLaph(make_str("Check results will be sent to ",logfile));
       if (count%numranks==myrank){
          doACheck(*it,src_spin,logfile,verbose_output);}}}
#ifdef ARCH_PARALLEL
 comm_barrier();
#endif
}


   //  DHGetPtr should be in local mode

//check the computation of the perambulator `pcomp` for source spin `src_spin`,
//and writes the result to `logfile`; if `verbose_output` details of the failed
//intermediate checks are also written to file
void PerambulatorHandler::doACheck(const PerambComputation& pcomp, int src_spin,
                                   const std::string& logfile, bool verbose_output)
{
 XMLHandler xmlout("PerambulatorDataCheck");
 xmlout.put_child("SourceTime",make_string(pcomp.src_time));
 xmlout.put_child("SourceSpin",make_string(src_spin));
 string srcevindstr;
 const set<int>& indices(pcomp.src_lapheigvec_indices);
 set<int>::const_iterator vt=indices.begin();
 int rangestart=*vt; int rangestop=*vt+1; ++vt;
 bool keep_going=true;
 while (keep_going){
    if ((vt!=indices.end())&&(rangestop==(*vt))){   // in a started range, increase rangestop
       rangestop++; ++vt;}
    else{                    // end of a range
       if (rangestop==(rangestart+1)){             // only one in range
          srcevindstr+=make_string(rangestart);}
       else{                                       // more than one in range
          srcevindstr+=make_string(rangestart)+"-"+make_string(rangestop-1);}
       if (vt!=indices.end()){
          rangestart=*vt; rangestop=rangestart+1;
          srcevindstr+=" "; ++vt;}
       else{
          keep_going=false;}}}
 xmlout.put_child("SourceLaphEigvecIndices",srcevindstr);

 ofstream fout(logfile);
 fout << "Perambulator check: "<<endl;
 fout << xmlout.output() <<endl;
 uint Textent = uPtr->getTimeExtent();
 uint nEigs = qSmearPtr->getNumberOfLaplacianEigenvectors();
 uint src_time=pcomp.src_time;
 bool flag=true;
 FileKey fkey(src_time,src_spin);
 if (!DHgetPtr->queryFile(fkey)){
    if (verbose_output) fout << " Could not find data for src spin "<<src_spin<<endl;
    flag=false;}
 else{
    for (uint sink_time=0;sink_time<Textent;++sink_time){
    for (uint sinkspin=1;sinkspin<=Nspin;++sinkspin){
    for (set<int>::iterator st=pcomp.src_lapheigvec_indices.begin();
         st!=pcomp.src_lapheigvec_indices.end();++st){
       uint srcev_ind=*st;
       RecordKey rkey(sinkspin,sink_time,srcev_ind);
       if (!DHgetPtr->queryData(fkey,rkey)){
          if (verbose_output) fout << "Could not find record for "<<rkey.output()<<endl;
          flag=false;}
       else{
          const DataType& data=DHgetPtr->getData(fkey,rkey);
          if (data.size()!=nEigs){
             if (verbose_output) fout << "Incorrect data size for record key "<<rkey.output()<<endl;
             flag=false;}
          else{
             bool nanflag=false;
             for (uint k=0;k<data.size();k++){
                if ((std::isnan(data[k].real()))||(std::isnan(data[k].imag()))){
                   nanflag=true; break;}}
             if (nanflag){
                if (verbose_output) fout << "Data contains NaNs for record key "<<rkey.output()<<endl;
                flag=false;}}}}}}}

 if (flag){
    fout << "     Checks OK"<<endl;}
 else{
    fout << "     Some checks FAILED"<<endl;}
 fout.close();
}


// ***************************************************************

  //  static pointers (set to null in default constructor)

unique_ptr<QuarkSmearingHandler> PerambulatorHandler::qSmearHandler;
unique_ptr<GaugeConfigurationHandler> PerambulatorHandler::gaugeHandler;

// ***************************************************************
}
 
