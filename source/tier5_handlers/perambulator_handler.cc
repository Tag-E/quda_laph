#include "tier5_handlers/perambulator_handler.h"
#include "tier2_containers/multi_compare.h"
#include "tier1_infrastructure/stop_watch.h"
#include "tier1_infrastructure/laph_stdio.h"   // printLaph, errorLaph, make_str, make_strf
#include "tier1_infrastructure/utils.h"        // fileExists, comm_barrier
#include "tier5_handlers/field_ops.h"
#include <algorithm>  // std::find, std::sort, std::binary_search (GenPerambulatorHandler)
#include <cmath>      // std::isnan (records missing in the files)
#include <fstream>    // std::ofstream (the logs of the checks)

     // (the MPI sum of GenPerambulatorHandler::contractAndWrite is done by allreduceSumInPlace,
     //  gen_perambulator_kernels.cc; the header is kept for the rest of this file)
#ifdef ARCH_PARALLEL
#include <mpi.h>
#endif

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


//initialize the class empty, and in ReadOnly mode
PerambulatorHandler::PerambulatorHandler()
          : uPtr(0), gSmearPtr(0), qSmearPtr(0), qactionPtr(0),
            fPtr(0), invertPtr(0), Nspin(4), mode(ReadOnly),
            preconditioner(0), maxOpenFiles(1)  {}


//initialize the class
PerambulatorHandler::PerambulatorHandler(const GaugeConfigurationInfo& gaugeinfo,
                                         const GluonSmearingInfo& gluonsmear,
                                         const QuarkSmearingInfo& quarksmear,
                                         const QuarkActionInfo& quark,
                                         const FileListInfo& flist,
                                         const string& smeared_quark_filestub,
                                         bool upper_spin_components_only,
                                         Mode in_mode, const string& gauge_str)
          : invertPtr(0), preconditioner(0), maxOpenFiles(1)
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
    maxOpenFiles = 1;}
 catch(const std::exception& xp){
    errorLaph(make_strf("allocation problem in PerambulatorHandler: %s",xp.what()));}

     // the files: one HDF5 file per source time, named after the stub (LaphH5Layout::fileName).  The stub is
     // checked now (only the placeholder {tsrc} is allowed in it), so that a bad stub stops the run before any
     // computation; the suffix range of the earlier binary files is no longer used
 LaphH5Layout::checkStub(fPtr->getFileStub(),false,"PerambulatorHandler <FileListInfo>");
 if (fPtr->isSuffixRangeGiven()){
    printLaph("Notice: <MinFileNumber> and <MaxFileNumber> are ignored for the perambulator files (one HDF5 file "
              "per source time, see wiki/Output-files.md)");}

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
     // the files still held in memory are written first (collective: clear() and the destructor are called
     // by all ranks at the same point); they need the infos, deleted below
 if (isInfoSet()) closeAllFiles();
 checkedFiles.clear();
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
 maxOpenFiles=1;
 disconnectGaugeConfigurationHandler();
 disconnectQuarkSmearingHandler();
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

//destroys the gauge configuration handler (the gauge field stays in HostGlobal and on the device); throws an error if the delete is not successful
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

//destroys the quark smearing handler (the eigenvectors stay in HostGlobal); throws an error if the delete is not successful
void PerambulatorHandler::disconnectQuarkSmearingHandler()
{
 try{ qSmearHandler.reset();}
 catch(const std::exception& xp){
    errorLaph("delete problem in PerambulatorHandler::disconnectQuarkSmearingHandler");}
}



//stores a copy of `invinfo` in the class and sets up the QUDA invert parameters;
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
     // (errorLaph, as everywhere in quda_laph: it prints the message on every
     //  rank, then laph_abort() releases the GPU resources before aborting)
 if (quda_inv_param.gamma_basis!=QUDA_DIRAC_PAULI_GAMMA_BASIS){
    errorLaph("The Dirac-Pauli basis must be used");}
}

//return a reference to the `InverterInfo` class instance stored in the class; meant to throw if the
//inverter is not set, but the test is inverted: it throws when the inverter IS set
const InverterInfo& PerambulatorHandler::getInverterInfo() const 
{
 if (invertPtr!=0){
    errorLaph("error in PerambulatorHandler: must setInverter before calling getInverterInfo");}
 return *invertPtr;
}


//clears the list with the info regarding the individual computations (source time and source eigvec index set)
void PerambulatorHandler::clearComputationSet()
{
 perambComps.computations.clear();
}


/**
 * @brief Validates the source LapH eigenvector index range given by the
 *        @c \<SourceLaphEigvecIndexMin\> and @c \<SourceLaphEigvecIndexMax\> tags of a
 *        computation (or check) block, adjusting it into [0, nEigs-1] where possible.
 *
 * Shared by LAPH_QUARK_PERAMBULATORS (its messages say "LAPH_PERAMBULATORS"), LAPH_CHECK_PERAMBULATORS
 * and LAPH_GENER_PERAMBULATORS.
 * The adjustments are the same ones these tasks always made, but each is now
 * reported with a warning (printed on the primary rank) instead of happening silently:
 *   - Min < 0       : Min is set to 0;
 *   - Max >= nEigs  : Max is set to nEigs-1;
 *   - Max < Min     : Max is set to Min, so the single index Min is used.
 * Min >= nEigs is an error: no valid index is left in the range.  (Before, that index
 * was used anyway and pointed past the end of the eigenvector list `evList`.)  This
 * matches the explicit @c \<SourceLaphEigvecIndices\> list, where an index outside
 * [0, nEigs-1] is also an error.
 *
 * @param[in,out] sevmin   lower end of the range (inclusive), as read from the input
 * @param[in,out] sevmax   upper end of the range (inclusive), as read from the input
 * @param[in]     nEigs    number of LapH eigenvectors (valid indices are 0..nEigs-1)
 * @param[in]     taskname name of the calling task, used in the messages
 */
static void check_srcev_index_range(int& sevmin, int& sevmax, int nEigs, const string& taskname)
{
    // keep the values as given in the input, so that the messages quote them
 const int inmin=sevmin, inmax=sevmax;
 if (sevmin>=nEigs){
    errorLaph(make_strf("%s: SourceLaphEigvecIndexMin = %d is not a valid index (there are %d LapH eigenvectors, indices 0..%d)",
                        taskname,inmin,nEigs,nEigs-1));}
 if (sevmin<0){
    printLaph(make_strf("WARNING (%s): SourceLaphEigvecIndexMin = %d is negative; using 0",
                        taskname,inmin));
    sevmin=0;}
 if (sevmax>=nEigs){
    printLaph(make_strf("WARNING (%s): SourceLaphEigvecIndexMax = %d is beyond the last LapH eigenvector index %d; using %d",
                        taskname,inmax,nEigs-1,nEigs-1));
    sevmax=nEigs-1;}
 if (sevmax<sevmin){
    printLaph(make_strf("WARNING (%s): SourceLaphEigvecIndexMax = %d is below SourceLaphEigvecIndexMin = %d; using only index %d",
                        taskname,inmax,inmin,sevmin));
    sevmax=sevmin;}
}


/**
 * @brief Enforces the "full set unless testing mode" input policy of the perambulator tasks.
 *
 * LAPH_QUARK_PERAMBULATORS and LAPH_GENER_PERAMBULATORS compute the FULL set by default:
 *   - all source LapH eigenvectors 0..nev-1 (both tasks; the sink side always has all nev),
 *   - for the generalized perambulators also all insertion times between source and sink
 *     and all 16 inserted Dirac matrices gamma1^i gamma2^j gamma3^k gamma4^l.
 * The input tags that select a subset (<SourceLaphEigvecIndices>, <SourceLaphEigvecIndexMin/Max>,
 * <InsertionTimes>, <InsertionTimeMin/Max>, <InsertionGammas>) are honoured only when the
 * <Task> contains <TestingMode>true</TestingMode>.
 *
 * Without testing mode the tags are still ACCEPTED when they select exactly the full default
 * set: older production inputs (e.g. upstream's aux/input_perambulators_E250.xml, which writes
 * SourceLaphEigvecIndexMin=0 and SourceLaphEigvecIndexMax=nev-1) keep working unchanged.
 * A real subset is an ERROR: computing less than the full set without asking for it would
 * silently produce incomplete output files.
 *
 * The selection itself (parsing the tags, range checks) is done by the caller; this function
 * only takes the decision.  errorLaph prints the message on every MPI rank and aborts; all
 * ranks read the same input, so they all take the same decision.
 *
 * @param is_full       true if the selection read from the input equals the full default set
 * @param testing_mode  true if <TestingMode> is on for this task
 * @param what          what was selected, e.g. "source LapH eigenvectors" (used in the message)
 * @param details       short description of the selection, e.g. "5 of 32 selected, source time 8"
 * @param taskname      name of the calling task (used in the message)
 */
static void require_full_selection(bool is_full, bool testing_mode, const string& what,
                                   const string& details, const string& taskname)
{
     // nothing to enforce: either the full set is computed, or subsets are explicitly allowed
 if ((is_full)||(testing_mode)) return;
     // make_str (stream based) instead of make_strf: make_strf uses a fixed 1024-byte buffer
 errorLaph(make_str(taskname,": the input selects a subset of the ",what," (",details,
                    ").  Selecting a subset is only allowed in testing mode: add ",
                    "<TestingMode>true</TestingMode> to the <Task>, or remove the selection ",
                    "tags to compute the full set (the default)."));
}


/**
 * @brief Rejects malformed selection tags in one @c \<Computation\> block.
 *
 * A selection is given either by a list tag (e.g. @c \<SourceLaphEigvecIndices\>) or by a
 * Min/Max pair (e.g. @c \<SourceLaphEigvecIndexMin\> and @c \<SourceLaphEigvecIndexMax\>).
 * The parsers only look at a tag when it appears exactly once, and fall back to the full
 * default set otherwise.  A repeated tag, or only one end of a range, is therefore an input
 * mistake that would SILENTLY start the full (expensive) computation, e.g. in testing mode
 * when a subset was intended.  Both are errors here.  (If both a list and a range are given,
 * the list is used, as it always was.)
 *
 * @param xmlc      the @c \<Computation\> element (xml_tag_count looks at it and its direct children)
 * @param listtag   name of the list tag
 * @param mintag    name of the lower-end tag of the range
 * @param maxtag    name of the upper-end tag of the range
 * @param taskname  name of the calling task (used in the messages)
 */
static void check_selection_tags(XMLHandler& xmlc, const string& listtag, const string& mintag,
                                 const string& maxtag, const string& taskname)
{
 int nlist=xml_tag_count(xmlc,listtag);
 int nmin=xml_tag_count(xmlc,mintag);
 int nmax=xml_tag_count(xmlc,maxtag);
 if ((nlist>1)||(nmin>1)||(nmax>1)){
    errorLaph(make_str(taskname,": each of <",listtag,">, <",mintag,"> and <",maxtag,
                       "> may appear at most once in a <Computation>"));}
 if (nmin!=nmax){
    errorLaph(make_str(taskname,": <",mintag,"> and <",maxtag,"> must be given together"));}
}


//initialize the class attribute containing the computation to perform `perambComps`, from `xmlin`;
//by default all source LapH eigvecs are used; a subset is allowed only if `testing_mode` is true;
//throws an error if not in compute mode, if the class is uninitialized or if `xmlin` lacks info
void PerambulatorHandler::setComputationSet(const XMLHandler& xmlin, bool testing_mode)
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
 perambComps.useMultiSrcInverter=(multisrc_reply=="yes");   // the comparison is already a bool

 // Reading of the different source times and eigenvec indices for the different computations //

     // Source LapH eigenvector indices of each computation:
     //   - DEFAULT (no selection tag): all nev eigenvectors 0..nev-1, so that the
     //     perambulator of each source time is complete: T x nev x nev x Nspin x Nspin
     //     numbers (the sink side always has all nev eigenvectors: one record = nev values);
     //   - <SourceLaphEigvecIndices> (list) or <SourceLaphEigvecIndexMin>/<...Max> (range):
     //     a subset, honoured only in testing mode (<TestingMode>true</TestingMode> in the
     //     <Task>); without it, these tags must select the full set (see require_full_selection).
 list<XMLHandler> xmlcs(xmlrd.find("Computation"));
 for (list<XMLHandler>::iterator it=xmlcs.begin();it!=xmlcs.end();++it){
    int source_time;
    xmlread(*it,"SourceTime",source_time,"LAPH_PERAMBULATORS");
    if ((source_time<0)||(source_time>=int(Textent))){
       errorLaph(make_strf("Invalid source time %d",source_time));}
       // a repeated tag or a lone Min/Max would silently give the full set: abort instead
    check_selection_tags(*it,"SourceLaphEigvecIndices","SourceLaphEigvecIndexMin",
                         "SourceLaphEigvecIndexMax","LAPH_QUARK_PERAMBULATORS");
       // std::set keeps the indices sorted and without repetitions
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
          // bring the range into [0, nEigs-1] with a warning for each change; error if Min >= nEigs
       check_srcev_index_range(sevmin,sevmax,int(nEigs),"LAPH_PERAMBULATORS");
       for (int ev=sevmin;ev<=sevmax;++ev){
          srcev_indices.insert(ev);}}
    else{
          // default: all the source LapH eigenvectors (no selection tag at all:
          // a lone Min or Max tag was rejected by check_selection_tags above)
       for (int ev=0;ev<int(nEigs);++ev){
          srcev_indices.insert(ev);}}
    if (srcev_indices.empty()){
       errorLaph("Empty src laph eigvec indices set");}
       // all indices are in [0,nEigs-1] and unique (checked above), so the set is the
       // full set if and only if it has nEigs elements; a subset needs testing mode
    require_full_selection(srcev_indices.size()==size_t(nEigs),testing_mode,
                           "source LapH eigenvectors",
                           make_strf("%d of %d selected, source time %d",
                                     int(srcev_indices.size()),int(nEigs),source_time),
                           "LAPH_QUARK_PERAMBULATORS");
    perambComps.computations.push_back(
          PerambComputation(source_time,srcev_indices));}

 // Print computation info to stdout //

 printLaph("\nLAPH_PERAMBULATORS sink computations:\n");
 printLaph(make_strf("  NumSinksBeforeProject = %d",perambComps.nSinkLaphBatch));
 printLaph(make_strf(" NumSinksInProjectBatch = %d",perambComps.nSinkQudaBatch));
 printLaph(make_strf("  NumEigsInProjectBatch = %d\n",perambComps.nEigQudaBatch));
 printLaph(make_strf("    UseMultiSrcInverter = %s\n",multisrc_reply));
 printLaph(make_strf("            TestingMode = %s",testing_mode?"yes (subsets of source eigvecs allowed)":"no"));
 printLaph(make_strf("  Default per source time: all %d source eigvecs -> T x nev x nev x Nspin x Nspin = %d x %d x %d x %d x %d numbers\n",
           int(nEigs),int(Textent),int(nEigs),int(nEigs),int(Nspin),int(Nspin)));
 printLaph(make_strf(" Number of computations = %d",int(perambComps.computations.size())));   // int: %d needs an int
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


//the name of the HDF5 file of the source time `src_time`
string PerambulatorHandler::getFileName(int src_time) const
{
 check_info_set("getFileName");
 return LaphH5Layout::fileName(fPtr->getFileStub(),src_time);
}


//prints the files that exist, one per source time, with their number of missing records
void PerambulatorHandler::outputFileList()
{
 check_info_set("outputFileList");
 const int Textent=uPtr->getTimeExtent();
 printLaph(make_str("\nPerambulator files of the stub ",fPtr->getFileStub(),":"));
 int nfiles=0;
 for (int t=0;t<Textent;++t){
    const string name(getFileName(t));
    if (!fileExists(name)) continue;             // the primary rank looks, all ranks get the answer
    string state;
    if (!HDF5Handler::isHDF5File(name)){
       state="not an HDF5 file";}
    else{
          // the completeness attributes, written with every checkpoint (read on the primary rank, broadcast)
       HDF5Handler h5(name,HDF5Handler::Mode::ReadOnly,HDF5Handler::Sharing::Primary);
       if (h5.hasAttribute("/","n_missing_records")&&h5.hasAttribute("/","n_expected_records")){
          const long missing=long(h5.getIntAttribute("/","n_missing_records"));
          const long expected=long(h5.getIntAttribute("/","n_expected_records"));
          state=(missing==0)?string("complete"):make_strf("%ld of %ld records missing",missing,expected);}
       else{
          state="no attribute n_missing_records";}}
    printLaph(make_strf("  source time %d: %s (%s)",t,name,state));
    ++nfiles;}
 if (nfiles==0) printLaph("  (none)");
 printLaph("");
}


//return true if the pointers to the info objects have been set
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


//returns true if the perambulator header in `xmlin` matches the class attributes (the FileKey is not compared)
bool PerambulatorHandler::checkHeader(XMLHandler& xmlin) const
{
 check_info_set("checkHeader"); 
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

//writes the XML header of the file of source time `src_time` to `xmlout`: all common parameters plus
//<FileKey><SourceTime>src_time</SourceTime></FileKey> (one file holds all source spins, so the FileKey
//of the earlier binary files has lost its <SourceSpin>)
void PerambulatorHandler::writeHeader(XMLHandler& xmlout, int src_time) const
{
 check_info_set("writeHeader"); 
 xmlout.set_root("PerambulatorHandlerDataFile");
 XMLHandler xmltmp;
 uPtr->output(xmltmp); xmlout.put_child(xmltmp);
 gSmearPtr->output(xmltmp); xmlout.put_child(xmltmp);
 qSmearPtr->output(xmltmp); xmlout.put_child(xmltmp);
 qactionPtr->output(xmltmp); xmlout.put_child(xmltmp);
 XMLHandler xmlkey("FileKey");
 xmlkey.put_child("SourceTime",make_string(src_time));
 xmlout.put_child(xmlkey);
 xmlout.put_child("NumSpinComponents",make_string(Nspin));
}


 // ************************************************************************************
 // *                                                                                  *
 // *   The HDF5 files.  In Compute and Merge mode, a file is held in memory while it   *
 // *   is computed or merged (PerambulatorH5File: its rows split over the MPI ranks), *
 // *   at most maxOpenFiles at a time, and written at checkpoints.  In ReadOnly and    *
 // *   Check mode the files are read directly.                                        *
 // *                                                                                  *
 // ************************************************************************************

//the layout of a perambulator file: peram[t, n, k, a, b], rows (t, n) split over the ranks, columns (k, a, b);
//a record holds the nev numbers n of one (t; k, a, b)
PerambulatorH5File::Layout PerambulatorHandler::fileLayout() const
{
 const uint64_t T=uint64_t(uPtr->getTimeExtent());
 const uint64_t nev=uint64_t(getNumberOfLaplacianEigenvectors());
 const uint64_t ns=uint64_t(Nspin);
 PerambulatorH5File::Layout layout;
 layout.kind=LaphH5Kind::Perambulators;
 layout.rowDims={T,nev};
 layout.colDims={nev,ns,ns};
 layout.recordAxes={1};
 return layout;
}


//the attributes of the file of source time `src_time`, with the names and texts of distillation_workspace's
//converter (wiki/Output-files.md); the completeness attributes are added by PerambulatorH5File::write()
void PerambulatorHandler::writeFileAttributes(HDF5Handler& h5, int src_time) const
{
 XMLHandler header;
 writeHeader(header,src_time);
 LaphH5Layout::writeCommonAttributes(h5,LaphH5Kind::Perambulators,uPtr->getEnsembleName(),
                                     uPtr->getConfigNumber(),int(getNumberOfLaplacianEigenvectors()),
                                     header.str());
 h5.setIntAttribute("/","src_time",src_time);
 h5.setIntAttribute("/","nspin",int64_t(Nspin));
 h5.setBoolAttribute("/","gamma4_removed",true);
 h5.setStringAttribute("/","gamma_basis",LaphH5Layout::gammaBasisText());
 h5.setStringAttribute("/","spin_indexing",LaphH5Layout::spinIndexingText());
 h5.setStringAttribute("/","missing_value",LaphH5Layout::missingValueText());
 h5.setStringAttribute("/","stored_quantity",LaphH5Layout::storedQuantity(LaphH5Kind::Perambulators));
}


//checks an existing file of source time `src_time`; returns what does not match (empty if it matches).
//The reads are broadcast in the Primary mode, so all ranks take the same branches.
string PerambulatorHandler::checkFile(HDF5Handler& h5, int src_time) const
{
 if (!h5.hasAttribute("/","header_xml")){
    return "it has no attribute header_xml (it is not a quda_laph perambulator file)";}
 XMLHandler header;
 header.set_from_string(h5.getStringAttribute("/","header_xml"));
 if (!checkHeader(header)){
    return make_str("its header (attribute header_xml) does not match this computation:\n",header.output());}
 if ((!h5.hasAttribute("/","src_time"))||(h5.getIntAttribute("/","src_time")!=src_time)){
    return make_str("its attribute src_time is not ",src_time);}
     // the files hold tau itself; a file with the gamma_4 of the computation would mix two conventions
 if ((!h5.hasAttribute("/","gamma4_removed"))||(!h5.getBoolAttribute("/","gamma4_removed"))){
    return "it does not hold tau without gamma_4 (attribute gamma4_removed is not true)";}
 return "";
}


//the file of source time `src_time`, held in memory (read from disk if it exists)
PerambulatorH5File& PerambulatorHandler::openFile(int src_time)
{
 std::map<int,std::unique_ptr<PerambulatorH5File>>::iterator it=openFiles.find(src_time);
 if (it!=openFiles.end()){
       // held already: it becomes the most recently used one
    openFilesUse.remove(src_time);
    openFilesUse.push_back(src_time);
    return *(it->second);}

     // make room: the least recently used files are written (if modified) and released
 while ((!openFilesUse.empty())&&(openFilesUse.size()>=size_t(maxOpenFiles))){
    closeFile(openFilesUse.front());}

     // a new PerambulatorH5File (all NaN), then the file on disk, if any, is checked and read.  The lambdas
     // (small functions that keep `this` and the source time) are the callbacks of PerambulatorH5File: it calls
     // the first at every write, the second before reading an existing file
 const string name(getFileName(src_time));
 std::unique_ptr<PerambulatorH5File> file(new PerambulatorH5File(name,fileLayout(),
            [this,src_time](HDF5Handler& h5){writeFileAttributes(h5,src_time);}));
 bool found=file->load([this,src_time,&name](HDF5Handler& h5){
            string problem=checkFile(h5,src_time);
            if (!problem.empty()){
               errorLaph(make_str("the existing perambulator file ",name," cannot be used: ",problem,
                                  "\nMove it away, or choose another <FileNameStub>"));}});
 if (found){
    printLaph(make_strf("perambulator file %s read: %lu of %lu records missing",name,
              (unsigned long)file->numMissingRecords(),(unsigned long)file->numRecords()));}
 else{
    printLaph(make_strf("perambulator file %s is new (written at the first checkpoint)",name));}
 PerambulatorH5File& result=*file;
 openFiles[src_time]=std::move(file);
 openFilesUse.push_back(src_time);
 return result;
}


//writes the file of `src_time` if it is held in memory and was modified (a checkpoint)
double PerambulatorHandler::writeFile(int src_time)
{
 std::map<int,std::unique_ptr<PerambulatorH5File>>::iterator it=openFiles.find(src_time);
 if ((it==openFiles.end())||(!it->second->isModified())) return 0.0;
 StopWatch timer; timer.start();
 it->second->write();
 timer.stop();
 const double seconds=timer.getTimeInSeconds();
 printLaph(make_strf("perambulator file %s written in %g seconds (%lu of %lu records missing)",
           it->second->getFileName(),seconds,(unsigned long)it->second->numMissingRecords(),
           (unsigned long)it->second->numRecords()));
 return seconds;
}


//writes (if modified) and releases the file of `src_time`
double PerambulatorHandler::closeFile(int src_time)
{
 const double seconds=writeFile(src_time);
 openFiles.erase(src_time);
 openFilesUse.remove(src_time);
 return seconds;
}


//writes (if modified) and releases all files held in memory
double PerambulatorHandler::closeAllFiles()
{
 double seconds=0.0;
 while (!openFilesUse.empty()) seconds+=closeFile(openFilesUse.front());
 openFiles.clear();
 return seconds;
}


//the column (k, a, b) of a record, spins 1-based
uint64_t PerambulatorHandler::recordColumn(int snk_spin, int srcev, int src_spin) const
{
 return (uint64_t(srcev)*Nspin+uint64_t(snk_spin-1))*Nspin+uint64_t(src_spin-1);
}


//stores a computed record [tau gamma_4] as tau: the gamma_4 of the source spin is removed by its sign
void PerambulatorHandler::putRecord(int src_time, int snk_time, int snk_spin, int srcev, int src_spin,
                                    const DataType& data)
{
 if (data.size()!=size_t(getNumberOfLaplacianEigenvectors())){
    errorLaph("PerambulatorHandler::putRecord: a record must hold nev numbers");}
 openFile(src_time).putRecord(uint64_t(snk_time),recordColumn(snk_spin,srcev,src_spin),data.data(),
                              LaphH5Layout::gamma4Sign(src_spin-1));
}


//true if the record is in the file of `src_time` (not missing)
bool PerambulatorHandler::isRecordOnFile(int src_time, int snk_time, int snk_spin, int srcev, int src_spin)
{
 return !openFile(src_time).isRecordMissing(uint64_t(snk_time),recordColumn(snk_spin,srcev,src_spin));
}


//true if all records (all sink times, all sink spins) of the source (src_time, src_spin, srcev) are in the file
bool PerambulatorHandler::isSourceComplete(int src_time, int src_spin, int srcev)
{
 PerambulatorH5File& file=openFile(src_time);
 const int Textent=uPtr->getTimeExtent();
 for (int t=0;t<Textent;++t){
    for (int snk_spin=1;snk_spin<=int(Nspin);++snk_spin){
       if (file.isRecordMissing(uint64_t(t),recordColumn(snk_spin,srcev,src_spin))) return false;}}
 return true;
}


//reads a block of the file of `src_time` (ReadOnly mode) on the primary rank, broadcast
vector<complex<double>> PerambulatorHandler::readFileBlock(int src_time, const vector<uint64_t>& offset,
                                                           const vector<uint64_t>& count) const
{
 const string name(getFileName(src_time));
 if (!fileExists(name)){
    errorLaph(make_str("perambulator file ",name," not found"));}
 const string dset(LaphH5Layout::datasetName(LaphH5Kind::Perambulators));
 HDF5Handler h5(name,HDF5Handler::Mode::ReadOnly,HDF5Handler::Sharing::Primary);
 if (checkedFiles.count(src_time)==0){
       // once per file: it must match this handler, and peram have the shape of its layout
    string problem=checkFile(h5,src_time);
    if (problem.empty()){
       PerambulatorH5File::Layout layout(fileLayout());
       vector<uint64_t> dims(layout.rowDims);
       dims.insert(dims.end(),layout.colDims.begin(),layout.colDims.end());
       if ((!h5.hasObject(dset))||(h5.getDims(dset)!=dims)){
          problem="its dataset peram does not have the shape of this computation";}}
    if (!problem.empty()){
       errorLaph(make_str("the perambulator file ",name," cannot be used: ",problem));}
    checkedFiles.insert(src_time);}
 H5Block block;
 block.offset=offset;
 block.count=count;
 vector<complex<double>> numbers(block.numElements());
 h5.readBlock(dset,H5Number::Complex128,block,numbers.data());
 return numbers;
}


 // ************************************************************************************


//creates QUDA's multigrid preconditioner (newMultigridQuda) for the GCR_MULTIGRID solver; returns true if successful, false if a different solver was specified;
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
//prints the largest |M x - source| of each solution if `extra_soln_check`, the matrix elements if
//`print_coeffs`, and QUDA's `gflops` value (a GFLOP count, not a rate) if `report_gflops`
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

 //// Loop over the different (in source time and eigenvec indices) perambulator computations //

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

     // the files are complete up to their last checkpoint; release them (any one modified since is written)
 writetime+=closeAllFiles();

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

     // the HDF5 file of this source time, held in memory: read back if it exists (its records are not
     // recomputed unless the file mode is overwrite), all NaN otherwise
 bulova.reset(); bulova.start();
 openFile(src_time);
 bulova.stop();
 writetime+=bulova.getTimeInSeconds();

     // loop over source laph eigvec indices and source spin

 // Loop over the source spin //

 for (int srcspin=1;srcspin<=int(Nspin);++srcspin){

  int invcount=0;
  int iSinkBatch = 0;
 
  // Loop over the laph eigenvector indices //

  for (set<int>::const_iterator vt=src_evindices.begin();vt!=src_evindices.end();++vt,++invcount){

   // Chek if the given quark sink is saved on file to avoid recomputation //

    int srcev_ind=*vt;
    printLaph(make_strf("\nStarting source number %d (with %d as last) with source spin %d",invcount,ninv-1,srcspin));
       // all records (sink times, sink spins) of this source in the file? (a lookup in the table of missing
       // records, the same on all ranks: no file access, no communication)
    bool doneflag=isSourceComplete(src_time,srcspin,srcev_ind);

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

          // call to QUDA laphSinkProject: projects the converged solutions done_sinks_ptr onto the
          // LapH eigenvectors evs_ptr, time slice by time slice; qudaResPtr receives the inner products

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
                      putRecord(src_time,t,iSpin+1,sinkBatchDoneInds[iSink],srcspin,quark_sink);     // into the file held in memory (without gamma_4)
                      if (print_coeffs){
                         printLaph(make_strf("srcev_index = %d, spin = %d, time = %d",sinkBatchDoneInds[iSink],iSpin+1,t));
                         for (int n=0;n<nEigs;n++){
                            printLaph(make_strf("coef for eigenlevel %d = (%14.8f, %14.8f)",
                                      n,real(quark_sink[n]),imag(quark_sink[n])));}}}}}
          bulova.stop();
          double otime=bulova.getTimeInSeconds();
          printLaph(make_str(" Storing this batch in memory took ",otime," seconds"));
          writetime+=otime;}}  // 	batch end

    }   // src_ind loop end

     // checkpoint: the whole file is written (atomically), so that a job that stops later loses at most the
     // source spin in progress
  writetime+=writeFile(src_time);
  }     // src_spin loop end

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

     // the HDF5 file of this source time, held in memory: read back if it exists (its records are not
     // recomputed unless the file mode is overwrite), all NaN otherwise
 bulova.reset(); bulova.start();
 openFile(src_time);
 bulova.stop();
 writetime+=bulova.getTimeInSeconds();

     // loop over source laph eigvec indices and source spin

 // Loop over the source spin //
 
 for (int srcspin=1;srcspin<=int(Nspin);++srcspin){

  int invcount=0;

  // Loop over the laph eigenvector indices //

  for (set<int>::const_iterator vt=src_evindices.begin();vt!=src_evindices.end();++vt,++invcount){

   // Chek if the given quark sink is saved on file to avoid recomputation //

    int srcev_ind=*vt;
    printLaph(make_strf("\nStarting inversion number %d (with %d as last) with source spin %d",invcount,ninv-1,srcspin));
       // all records (sink times, sink spins) of this source in the file? (a lookup in the table of missing
       // records, the same on all ranks: no file access, no communication)
    bool doneflag=isSourceComplete(src_time,srcspin,srcev_ind);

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
      
       // call to QUDA laphSinkProject: projects the solutions sinks_ptr onto the LapH eigenvectors
       // evs_ptr, time slice by time slice; qudaResPtr receives the inner products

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
                   putRecord(src_time,t,iSpin+1,sinkBatchInds[iSink],srcspin,quark_sink);     // into the file held in memory (without gamma_4)
                   if (print_coeffs){
                      printLaph(make_strf("srcev_index = %d, spin = %d, time = %d",sinkBatchInds[iSink],iSpin+1,t));
                      for (int n=0;n<nEigs;n++){
                         printLaph(make_strf("coef for eigenlevel %d = (%14.8f, %14.8f)",
                                   n,real(quark_sink[n]),imag(quark_sink[n])));}}}}}
       bulova.stop();
       double otime=bulova.getTimeInSeconds();
       printLaph(make_str(" Storing this batch in memory took ",otime," seconds"));
       writetime+=otime;

       iSinkBatch = 0;}    // batch end
    }   // src_ind loop end

     // checkpoint: the whole file is written (atomically), so that a job that stops later loses at most the
     // source spin in progress
  writetime+=writeFile(src_time);
  }     // src_spin loop end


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


//returns a vector of nev complex doubles [τ(snk_time,src_time) γ4]_{snk_spin,src_spin}^{n,src_eigvec_index}
//for all sink eigenvector indices n = 0..nev-1, read from the file (the entries peram[snk_time, :, k, a, b])
//with the γ4 put back; throws an error if in Compute or Merge mode, if the class is uninitialized, if any
//index is out of range, or if the file is missing or does not match
PerambulatorHandler::DataType PerambulatorHandler::getData(
                             int snk_time, int snk_spin, int src_time, int src_spin,
                             int src_eigvec_index) const
{
 if (!isInfoSet()){
    errorLaph("Cannot getData in PerambulatorHandler unless info is set");}
 if ((mode==Compute)||(mode==Merge)){
    errorLaph("Cannot getData in PerambulatorHandler in compute or merge mode");}
 int Textent = uPtr->getTimeExtent();
 int nEigs=getNumberOfLaplacianEigenvectors();
 if ((src_time<0)||(src_time>=Textent)||(snk_time<0)||(snk_time>=Textent)
    ||(src_spin<1)||(src_spin>int(Nspin))||(snk_spin<1)||(snk_spin>int(Nspin))
    ||(src_eigvec_index<0)||(src_eigvec_index>=nEigs)){
    errorLaph("Invalid parameters passed to getData in PerambulatorHandler");}
 DataType result(readFileBlock(src_time,{uint64_t(snk_time),0,uint64_t(src_eigvec_index),uint64_t(snk_spin-1),
                                         uint64_t(src_spin-1)},{1,uint64_t(nEigs),1,1,1}));
 const double sign=LaphH5Layout::gamma4Sign(src_spin-1);    // its own inverse: puts the γ4 back
 for (dcmplx& z : result) z*=sign;
 return result;
}


//returns the nEigsUse×nEigsUse matrix result(n, k) = [τ(snk_time,src_time) γ4]_{snk_spin,src_spin}^{n,k},
//read in one block peram[snk_time, 0:nEigsUse, 0:nEigsUse, a, b]; throws an error as getData
Array<std::complex<double>> PerambulatorHandler::getFullData(
                 int snk_time, int snk_spin, int src_time, int src_spin, int nEigsUse) const
{
 if (!isInfoSet()){
    errorLaph("Cannot getData in PerambulatorHandler unless info is set");}
 if ((mode==Compute)||(mode==Merge)){
    errorLaph("Cannot getData in PerambulatorHandler in compute or merge mode");}
 int Textent = uPtr->getTimeExtent();
 int nEigs=getNumberOfLaplacianEigenvectors();
 if ((src_time<0)||(src_time>=Textent)||(snk_time<0)||(snk_time>=Textent)
    ||(src_spin<1)||(src_spin>int(Nspin))||(snk_spin<1)||(snk_spin>int(Nspin))
    ||(nEigsUse<1)||(nEigsUse>nEigs)){
    errorLaph("Invalid parameters passed to getFullData in PerambulatorHandler");}
 vector<dcmplx> block(readFileBlock(src_time,{uint64_t(snk_time),0,0,uint64_t(snk_spin-1),uint64_t(src_spin-1)},
                                    {1,uint64_t(nEigsUse),uint64_t(nEigsUse),1,1}));
 const double sign=LaphH5Layout::gamma4Sign(src_spin-1);
 Array<std::complex<double>> result(nEigsUse,nEigsUse);
 for (int n=0;n<nEigsUse;n++){
    for (int k=0;k<nEigsUse;k++){
       result(n,k)=sign*block[size_t(n)*nEigsUse+k];}}      // the block is in C order: (n, k)
 return result;
}


//returns true if the record for (snk_time, snk_spin, src_time, src_spin, src_eigvec_index)
//is on disk (none of its numbers is NaN); returns false if the class is uninitialized, in Compute or Merge
//mode, if an index is out of range, or if the file does not exist
bool PerambulatorHandler::queryData(int snk_time, int snk_spin, int src_time, int src_spin,
                                    int src_eigvec_index) const
{
 if (!isInfoSet()) return false;
 if ((mode==Compute)||(mode==Merge)) return false;
 int Textent = uPtr->getTimeExtent();
 int nEigs=getNumberOfLaplacianEigenvectors();
 if ((src_time<0)||(src_time>=Textent)||(snk_time<0)||(snk_time>=Textent)
    ||(src_spin<1)||(src_spin>int(Nspin))||(snk_spin<1)||(snk_spin>int(Nspin))
    ||(src_eigvec_index<0)||(src_eigvec_index>=nEigs)){
    return false;}
 if (!fileExists(getFileName(src_time))) return false;
 vector<dcmplx> record(readFileBlock(src_time,{uint64_t(snk_time),0,uint64_t(src_eigvec_index),
                                               uint64_t(snk_spin-1),uint64_t(src_spin-1)},{1,uint64_t(nEigs),1,1,1}));
 for (const dcmplx& z : record){
    if (std::isnan(z.real())||std::isnan(z.imag())) return false;}
 return true;
}


//returns true if records for all source eigenvector indices 0..nEigsUse-1 are on disk
//for the specified (snk_time, snk_spin, src_time, src_spin); returns false otherwise
bool PerambulatorHandler::queryFullData(int snk_time, int snk_spin, 
                                        int src_time, int src_spin, int nEigsUse) const
{
 if (!isInfoSet()) return false;
 if ((mode==Compute)||(mode==Merge)) return false;
 int Textent = uPtr->getTimeExtent();
 int nEigs=getNumberOfLaplacianEigenvectors();
 if ((src_time<0)||(src_time>=Textent)||(snk_time<0)||(snk_time>=Textent)
    ||(src_spin<1)||(src_spin>int(Nspin))||(snk_spin<1)||(snk_spin>int(Nspin))
    ||(nEigsUse<1)||(nEigsUse>nEigs)){
    return false;}
 if (!fileExists(getFileName(src_time))) return false;
 vector<dcmplx> block(readFileBlock(src_time,{uint64_t(snk_time),0,0,uint64_t(snk_spin-1),uint64_t(src_spin-1)},
                                    {1,uint64_t(nEigs),uint64_t(nEigsUse),1,1}));
 for (const dcmplx& z : block){
    if (std::isnan(z.real())||std::isnan(z.imag())) return false;}
 return true;
}

        // merge data

//merges the files of `input_files` into the output files of this handler, source time by source time;
//throws an error if called with the class uninitialized or not in merge mode
void PerambulatorHandler::mergeData(const FileListInfo& input_files)
{
 if (!isInfoSet()){
    errorLaph("Cannot mergeData in PerambulatorHandler unless info is set");}
 if (mode!=Merge){
    errorLaph("Cannot mergeData in PerambulatorHandler unless in merge mode");}
 LaphH5Layout::checkStub(input_files.getFileStub(),false,"LAPH_MERGE_PERAMBULATORS <InputFileListInfos>");
 const bool overwrite=fPtr->isModeOverwrite();
 const int Textent=uPtr->getTimeExtent();
 int nmerged=0;
 for (int t=0;t<Textent;++t){
    const string in_name(LaphH5Layout::fileName(input_files.getFileStub(),t));
    if (!fileExists(in_name)) continue;           // no input for this source time
    if (in_name==getFileName(t)){
       printLaph(make_str("merge: ",in_name," is the output file itself: skipped"));
       continue;}

       // the input file, read as the output files are (same layout and checks), then its entries are taken
    StopWatch timer; timer.start();
    PerambulatorH5File input(in_name,fileLayout(),[](HDF5Handler&){
                                errorLaph("PerambulatorHandler::mergeData: an input file is never written");});
    input.load([this,t,&in_name](HDF5Handler& h5){
                  string problem=checkFile(h5,t);
                  if (!problem.empty()){
                     errorLaph(make_str("the perambulator file ",in_name," cannot be merged: ",problem));}});
    PerambulatorH5File& output=openFile(t);
    PerambulatorH5File::MergeCounts counts=output.mergeFrom(input,overwrite);
    if ((counts.conflicts>0)&&(!overwrite)){
       errorLaph(make_strf("merge: %lu entries of %s differ from those of %s already there; use <FileMode>overwrite"
                 "</FileMode> in the output <FileListInfo> to replace them",(unsigned long)counts.conflicts,
                 in_name,output.getFileName()));}
    closeFile(t);                  // the merged file is written (atomically) and released
    timer.stop();
    printLaph(make_strf("merged %s into %s: %lu entries added, %lu identical, %lu replaced (%g seconds)",
              in_name,getFileName(t),(unsigned long)counts.added,(unsigned long)counts.identical,
              (unsigned long)counts.replaced,timer.getTimeInSeconds()));
    ++nmerged;}
 if (nmerged==0){
    printLaph(make_str("merge: no perambulator file of the stub ",input_files.getFileStub()," found"));}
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
          // bring the range into [0, nEigs-1] with a warning for each change; error if Min >= nEigs
       check_srcev_index_range(sevmin,sevmax,int(nEigs),"LAPH_CHECK_PERAMBULATORS");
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
 int count=0;      // number of the check (computation)
 for (list<PerambComputation>::const_iterator it=perambComps.computations.begin();
      it!=perambComps.computations.end();++it,++count){
       // the log files of this check: one per source spin, numbered as before (one per (check, spin))
    for (uint src_spin=1;src_spin<=Nspin;++src_spin){
       printLaph(make_str("Check results will be sent to ",logfilestub,"_",count*int(Nspin)+int(src_spin)-1,
                          ".checklog"));}
       // each check is done by one rank, which reads the file alone (all source spins in one pass)
    if (count%numranks==myrank){
       doACheck(*it,count*int(Nspin),logfilestub,verbose_output);}}
#ifdef ARCH_PARALLEL
 comm_barrier();
#endif
}


//checks the file of the computation `pcomp` for all source spins, on this rank alone, and writes the results
//to the log files `logfilestub`_i.checklog, i = first_log + src_spin - 1; if `verbose_output` details of the
//failed checks are also written
void PerambulatorHandler::doACheck(const PerambComputation& pcomp, int first_log, const std::string& logfilestub,
                                   bool verbose_output)
{
     // the source eigvec indices as ranges, e.g. "0-5 9 12-31"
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

     // one log file per source spin, each with its header
 const uint Textent = uPtr->getTimeExtent();
 const uint nEigs = qSmearPtr->getNumberOfLaplacianEigenvectors();
 const int src_time=pcomp.src_time;
 vector<std::unique_ptr<ofstream>> fout(Nspin);
 vector<bool> flag(Nspin,true);
 for (uint b=0;b<Nspin;++b){
    XMLHandler xmlout("PerambulatorDataCheck");
    xmlout.put_child("SourceTime",make_string(src_time));
    xmlout.put_child("SourceSpin",make_string(b+1));
    xmlout.put_child("SourceLaphEigvecIndices",srcevindstr);
    fout[b].reset(new ofstream(logfilestub+"_"+make_string(first_log+int(b))+".checklog"));
    *fout[b] << "Perambulator check: "<<endl;
    *fout[b] << xmlout.output() <<endl;}

     // the file: it must exist, be an HDF5 file, match this handler and have the shape of peram; read by this
     // rank alone (HDF5 Local mode: no communication)
 const string name(getFileName(src_time));
 const string dset(LaphH5Layout::datasetName(LaphH5Kind::Perambulators));
 string problem;
 if (!fileExists(name,false)){
    problem="Could not find the file "+name;}
 else{
    try{
       HDF5Handler h5(name,HDF5Handler::Mode::ReadOnly,HDF5Handler::Sharing::Local);
       problem=checkFile(h5,src_time);
       PerambulatorH5File::Layout layout(fileLayout());
       vector<uint64_t> dims(layout.rowDims);
       dims.insert(dims.end(),layout.colDims.begin(),layout.colDims.end());
       if (problem.empty()&&((!h5.hasObject(dset))||(h5.getDims(dset)!=dims))){
          problem="its dataset peram does not have the shape of this computation";}
       if (!problem.empty()){
          problem="The file "+name+" does not match: "+problem;}
       else{
             // one sink time at a time: the block peram[t] (nev x nev x Nspin x Nspin numbers), in which the
             // record (t; k, a, b) is the nev numbers n at (n, k, a, b)
          vector<dcmplx> slab(size_t(nEigs)*nEigs*Nspin*Nspin);
          for (uint t=0;t<Textent;++t){
             H5Block block;
             block.offset={uint64_t(t),0,0,0,0};
             block.count={1,uint64_t(nEigs),uint64_t(nEigs),uint64_t(Nspin),uint64_t(Nspin)};
             h5.readBlock(dset,H5Number::Complex128,block,slab.data());
             for (uint b=0;b<Nspin;++b){
             for (uint a=0;a<Nspin;++a){
             for (set<int>::const_iterator st=indices.begin();st!=indices.end();++st){
                const uint k=*st;
                bool missing=false;
                for (uint n=0;(n<nEigs)&&(!missing);++n){
                   const dcmplx& z=slab[((size_t(n)*nEigs+k)*Nspin+a)*Nspin+b];
                   missing=(std::isnan(z.real())||std::isnan(z.imag()));}
                if (missing){
                   if (verbose_output){
                      *fout[b] << "Record missing (NaN) for "<<RecordKey(a+1,t,k).output()<<endl;}
                   flag[b]=false;}}}}}}}
    catch(const std::exception& xp){
       problem=make_str("Could not read the file ",name,": ",xp.what());}}

 for (uint b=0;b<Nspin;++b){
    if (!problem.empty()){
       if (verbose_output) *fout[b] << " "<<problem<<endl;
       flag[b]=false;}
    if (flag[b]){
       *fout[b] << "     Checks OK"<<endl;}
    else{
       *fout[b] << "     Some checks FAILED"<<endl;}
    fout[b]->close();}
}


// ***************************************************************

  //  static pointers (set to null in default constructor)

unique_ptr<QuarkSmearingHandler> PerambulatorHandler::qSmearHandler;
unique_ptr<GaugeConfigurationHandler> PerambulatorHandler::gaugeHandler;

// ***************************************************************



// ****************************************************************************************
// ****************************************************************************************
// *                                                                                      *
// *      GenPerambulatorHandler: generalized perambulators J_G(t_f,t,t_i;q), projected   *
// *      to the momenta q of the current (q^2 <= <InsertionMomentumSquaredMax>)          *
// *                                                                                      *
// *   Most of the members below are duplicated from PerambulatorHandler (see above) so   *
// *   that the perambulator code is left untouched.  See perambulator_handler.h for the  *
// *   physics conventions and the file format, gen_perambulator_kernels.h for the        *
// *   contraction, and wiki/perambulator_handler.md#the-method for the derivation.       *
// *                                                                                      *
// ****************************************************************************************
// ****************************************************************************************


   // ***************************************************************
   // *                                                             *
   // *   File-local helpers: Dirac matrices and time-slice access  *
   // *                                                             *
   // ***************************************************************

    //  Basic Dirac matrices in the Dirac-Pauli basis (row-major, 16 entries).
    //  These coincide with T gamma_DGR T^dag, where gamma_DGR are the DeGrand-Rossi
    //  matrices of field_ops.cc (= chroma/QUDA) and T is the GR_to_DP transform used
    //  both in field_ops.cc and in QUDA (DegrandRossiToDiracPaulBasis):
    //     gamma_k = [[0, -i sigma_k], [i sigma_k, 0]],  gamma_4 = diag(1,1,-1,-1),
    //     gamma_5 = gamma_4 gamma_1 gamma_2 gamma_3 = [[0,1],[1,0]]
    //  "index" is 0 (identity), 1,2,3,4 (gamma_mu) or 5 (gamma_5)

//returns the basic Dirac-Pauli matrix number `index` (0 = identity, 1-4 = gamma_mu, 5 = gamma_5)
static GenPerambulatorHandler::SpinMatrix basic_dp_gamma(int index)
{
 const dcmplx I(0.0,1.0);
 const dcmplx one(1.0,0.0);
 GenPerambulatorHandler::SpinMatrix g(16,dcmplx(0.0,0.0));
 auto el=[&g](int row, int col) -> dcmplx& {return g[4*row+col];};
 if (index==0){
    el(0,0)=one; el(1,1)=one; el(2,2)=one; el(3,3)=one;}
 else if (index==1){
    el(0,3)=-I; el(1,2)=-I; el(2,1)=I; el(3,0)=I;}
 else if (index==2){
    el(0,3)=-one; el(1,2)=one; el(2,1)=one; el(3,0)=-one;}
 else if (index==3){
    el(0,2)=-I; el(1,3)=I; el(2,0)=I; el(3,1)=-I;}
 else if (index==4){
    el(0,0)=one; el(1,1)=one; el(2,2)=-one; el(3,3)=-one;}
 else if (index==5){
    el(0,2)=one; el(1,3)=one; el(2,0)=one; el(3,1)=one;}
 else{
    errorLaph("invalid index in basic_dp_gamma");}
 return g;
}

//returns the product of two 4x4 row-major spin matrices a*b
static GenPerambulatorHandler::SpinMatrix spin_matrix_product(const GenPerambulatorHandler::SpinMatrix& a,
                                                              const GenPerambulatorHandler::SpinMatrix& b)
{
 GenPerambulatorHandler::SpinMatrix c(16,dcmplx(0.0,0.0));
 for (int i=0;i<4;++i)
 for (int j=0;j<4;++j)
 for (int k=0;k<4;++k){
    c[4*i+j]+=a[4*i+k]*b[4*k+j];}
 return c;
}

//maps one factor of a Dirac-matrix name to its basic index (0 = identity, 1-5 = gamma_mu/gamma_5);
//returns -1 if the factor is not recognized
static int gamma_factor_index(const string& factor)
{
 if ((factor=="1")||(factor=="identity")) return 0;
 if ((factor=="gamma1")||(factor=="gammax")) return 1;
 if ((factor=="gamma2")||(factor=="gammay")) return 2;
 if ((factor=="gamma3")||(factor=="gammaz")) return 3;
 if ((factor=="gamma4")||(factor=="gammat")||(factor=="gamma0")) return 4;
 if (factor=="gamma5") return 5;
 return -1;
}

    //  Time-slice access (the site ranges of a slice, the spin-split extraction of a
    //  slice) and the contraction itself are in gen_perambulator_kernels.{h,cc}:
    //  timeSliceSiteRanges (formerly time_slice_site_ranges here), extractTimeSliceSpinSplit
    //  (replaces extract_time_slice: same sites, same order, but spin-split), the momentum
    //  phases (InsertionMomentumPhases) and contractTimeSliceAllMomenta.  They need no
    //  QUDA, so they can be tested on a machine without GPUs.

//returns a compact string representation of a set of integers, e.g. "0-5 8 10-12"
static string int_set_range_string(const set<int>& indices)
{
 string result;
 if (indices.empty()) return result;
 set<int>::const_iterator vt=indices.begin();
 int rangestart=*vt; int rangestop=*vt+1; ++vt;
 bool keep_going=true;
 while (keep_going){
    if ((vt!=indices.end())&&(rangestop==(*vt))){   // in a started range, increase rangestop
       rangestop++; ++vt;}
    else{                    // end of a range
       if (rangestop==(rangestart+1)){             // only one in range
          result+=make_string(rangestart);}
       else{                                       // more than one in range
          result+=make_string(rangestart)+"-"+make_string(rangestop-1);}
       if (vt!=indices.end()){
          rangestart=*vt; rangestop=rangestart+1;
          result+=" "; ++vt;}
       else{
          keep_going=false;}}}
 return result;
}


// *************************************************************************

// *************************************************************************

   // Dirac matrices //

//returns the canonical form of a Dirac-matrix name (factors separated by single
//spaces, aliases resolved, identity factors dropped unless the matrix is the identity)
std::string GenPerambulatorHandler::canonicalGammaName(const std::string& name)
{
 istringstream iss(name);
 string factor, result;
 int nfactors=0;
 while (iss >> factor){
    nfactors++;
    int index=gamma_factor_index(factor);
    if (index<0){
       errorLaph(make_strf("Invalid Dirac matrix factor '%s' in <Gamma>%s</Gamma>; allowed factors are "
                 "1, gamma1, gamma2, gamma3, gamma4, gamma5, gammax, gammay, gammaz, gammat, gamma0",
                 factor,name));}
    if (index==0) continue;          // drop identity factors
    if (!result.empty()) result+=" ";
    result+="gamma"+make_string(index);}
 if (nfactors==0){
    errorLaph("Empty <Gamma> tag in <InsertionGammas>");}
 if (result.empty()) result="1";
 return result;
}

//returns the 4x4 Dirac-Pauli matrix (row-major) of the product of the factors in `name`, left to right
GenPerambulatorHandler::SpinMatrix GenPerambulatorHandler::gammaMatrixFromName(const std::string& name)
{
 istringstream iss(canonicalGammaName(name));
 string factor;
 SpinMatrix result(basic_dp_gamma(0));
 while (iss >> factor){
    if (factor=="1") continue;
    result=spin_matrix_product(result,basic_dp_gamma(gamma_factor_index(factor)));}
 return result;
}

//reads and validates the <InsertionGammas> list in `xmlin`, returning canonical names
std::vector<std::string> GenPerambulatorHandler::parseInsertionGammas(XMLHandler& xmlin)
{
 if (xml_tag_count(xmlin,"InsertionGammas")!=1){
    errorLaph("Must have one <InsertionGammas> tag (in the <ComputationSet>)");}
 XMLHandler xmlg(xmlin,"InsertionGammas");
 list<XMLHandler> xmlgs(xmlg.find("Gamma"));
 vector<string> names;
 for (list<XMLHandler>::iterator it=xmlgs.begin();it!=xmlgs.end();++it){
    string name;
    xmlread(*it,"Gamma",name,"GenPerambulatorHandler::parseInsertionGammas");
    string cname=canonicalGammaName(name);
    if (std::find(names.begin(),names.end(),cname)!=names.end()){
       errorLaph(make_strf("Repeated Dirac matrix '%s' in <InsertionGammas>",cname));}
    names.push_back(cname);}
 if (names.empty()){
    errorLaph("No <Gamma> given in <InsertionGammas>");}
 return names;
}


//returns the canonical names of the 16 DEFAULT inserted Dirac matrices
//   Gamma_g = gamma1^i gamma2^j gamma3^k gamma4^l,   i,j,k,l = 0,1,   g = i + 2j + 4k + 8l
//(bit mu-1 of g tells whether gamma_mu is a factor; factors multiplied left to right)
std::vector<std::string> GenPerambulatorHandler::defaultInsertionGammas()
{
     // These 16 products form a basis of the 4x4 complex matrices (they are the
     // Clifford-algebra basis, orthogonal w.r.t. Tr(A^dag B) = 4 delta), so every local
     // Dirac structure (gamma_5, gamma_mu gamma_5, sigma_munu, ...) is +-1 or +-i times
     // exactly one of them: computing all 16 gives the generalized perambulator for ANY
     // Gamma, at no extra inversion cost.
     // The names are built directly in canonical form (factors in increasing mu order,
     // separated by single spaces, "1" for the identity), so canonicalGammaName() returns
     // them unchanged and checkHeader() compares them correctly with the file headers.
 vector<string> names;
 names.reserve(16);
 for (int g=0;g<16;++g){
    string name;
    for (int mu=1;mu<=4;++mu){
       if ((g>>(mu-1))&1){                  // bit (mu-1) of g set -> factor gamma_mu present
          if (!name.empty()) name+=" ";
          name+="gamma"+make_string(mu);}}
    if (name.empty()) name="1";             // g = 0: no factor, the identity matrix
    names.push_back(name);}
 return names;
}


//returns the DEFAULT insertion times of a computation with source time `src_time` and sink time
//`snk_time`: all times between them, min..max (both ends included, no wrap-around through the
//time boundary), i.e. |snk_time - src_time| + 1 values, in increasing order
std::vector<int> GenPerambulatorHandler::defaultInsertionTimes(int src_time, int snk_time)
{
     // std::min/std::max (from <algorithm>) also cover the case snk_time < src_time
     // (backward propagation): the insertion times are then snk_time..src_time
 int tmin=std::min(src_time,snk_time);
 int tmax=std::max(src_time,snk_time);
 vector<int> times;
 times.reserve(tmax-tmin+1);
 for (int t=tmin;t<=tmax;++t){
    times.push_back(t);}
 return times;
}


//returns the list of inserted Dirac matrices for a <ComputationSet>: the 16 defaults if no
//<InsertionGammas> is given; otherwise the given list, which (unless `testing_mode`) must be
//exactly the default list in the default order
std::vector<std::string> GenPerambulatorHandler::selectInsertionGammas(XMLHandler& xmlcmp, bool testing_mode)
{
 vector<string> defaults(defaultInsertionGammas());
     // xml_tag_count looks at the root of xmlcmp and its direct children
 if (xml_tag_count(xmlcmp,"InsertionGammas")==0){
    return defaults;}
     // validates the names, rejects repetitions, returns canonical names
 vector<string> names(parseInsertionGammas(xmlcmp));
     // vector== compares size and every element in order: the order matters because the
     // position in the list is the gamma index g stored in the record keys
 require_full_selection(names==defaults,testing_mode,"inserted Dirac matrices",
                        make_strf("%d matrices given in <InsertionGammas>, which is not the list of the 16 "
                                  "default ones in the default order",int(names.size())),
                        "LAPH_GENER_PERAMBULATORS");
 return names;
}


//returns q^2max for a <ComputationSet>: the value of the optional <InsertionMomentumSquaredMax>
//tag, or 0 (zero momentum only, the behaviour before momenta were introduced) if it is absent
int GenPerambulatorHandler::selectInsertionMomentumSqMax(XMLHandler& xmlcmp)
{
     // xml_tag_count looks at the root of xmlcmp and its direct children
 int ntags=xml_tag_count(xmlcmp,"InsertionMomentumSquaredMax");
 if (ntags==0) return 0;
 if (ntags>1){
    errorLaph("More than one <InsertionMomentumSquaredMax> tag in <ComputationSet>");}
 int momsq_max=-1;
 xmlread(xmlcmp,"InsertionMomentumSquaredMax",momsq_max,"LAPH_GENER_PERAMBULATORS");
 if (momsq_max<0){
    errorLaph(make_strf("Invalid <InsertionMomentumSquaredMax> %d: it must be an integer >= 0 "
              "(in units of (2 pi/L)^2)",momsq_max));}
 return momsq_max;
}


// *************************************************************************


//initialize the class empty, and in ReadOnly mode
GenPerambulatorHandler::GenPerambulatorHandler()
          : uPtr(0), gSmearPtr(0), qSmearPtr(0), qactionPtr(0),
            fPtr(0), invertPtr(0), mode(ReadOnly), preconditioner(0), momsqMax(0),
            cachedSinkTime(-1), genFileSrcTime(-1), genFileSnkTime(-1), perambPtr(0)  {}


//initialize the class
GenPerambulatorHandler::GenPerambulatorHandler(const GaugeConfigurationInfo& gaugeinfo,
                                               const GluonSmearingInfo& gluonsmear,
                                               const QuarkSmearingInfo& quarksmear,
                                               const QuarkActionInfo& quark,
                                               const FileListInfo& flist,
                                               const string& smeared_quark_filestub,
                                               const vector<string>& insertion_gammas,
                                               int insertion_momsq_max,
                                               Mode in_mode, const string& gauge_str)
          : invertPtr(0), preconditioner(0), momsqMax(0), cachedSinkTime(-1), genFileSrcTime(-1),
            genFileSnkTime(-1),
            perambPtr(0)   // the ordinary perambulator writer is created by setPerambulatorFileList()
{
 set_info(gaugeinfo,gluonsmear,quarksmear,quark,flist,
          smeared_quark_filestub,insertion_gammas,insertion_momsq_max,gauge_str,in_mode);
}

//clears the class, then initializes it
void GenPerambulatorHandler::setInfo(const GaugeConfigurationInfo& gaugeinfo,
                                     const GluonSmearingInfo& gluonsmear,
                                     const QuarkSmearingInfo& quarksmear,
                                     const QuarkActionInfo& quark,
                                     const FileListInfo& flist,
                                     const string& smeared_quark_filestub,
                                     const vector<string>& insertion_gammas,
                                     int insertion_momsq_max,
                                     Mode in_mode, const string& gauge_str)
{
 clear();
 set_info(gaugeinfo,gluonsmear,quarksmear,quark,flist,
          smeared_quark_filestub,insertion_gammas,insertion_momsq_max,gauge_str,in_mode);
}


//initialize the class; throws an error if there is an allocation problem
void GenPerambulatorHandler::set_info(const GaugeConfigurationInfo& gaugeinfo,
                                      const GluonSmearingInfo& gluonsmear,
                                      const QuarkSmearingInfo& quarksmear,
                                      const QuarkActionInfo& quark,
                                      const FileListInfo& flist,
                                      const string& smeared_quark_filestub,
                                      const vector<string>& insertion_gammas,
                                      int insertion_momsq_max,
                                      const string& gauge_str, Mode in_mode)
{
     // the Dirac matrices and the momenta are part of the file headers, which are checked
     // when an existing file is opened
 if (insertion_gammas.empty()){
    errorLaph("GenPerambulatorHandler requires at least one inserted Dirac matrix");}
 gammaNames.clear(); gammaMats.clear();
 for (uint g=0;g<insertion_gammas.size();++g){
    gammaNames.push_back(canonicalGammaName(insertion_gammas[g]));
    gammaMats.push_back(gammaMatrixFromName(insertion_gammas[g]));}
     // the same holds for the momenta of the current (also part of the headers):
     // insertionMomentumList validates q^2max (>= 0, no aliasing on this lattice) and
     // returns the momenta in their canonical order, which defines the momentum index iq
 insMomenta=insertionMomentumList(insertion_momsq_max);
 momsqMax=insertion_momsq_max;
 momPhases.reset();          // built only during computeGenPerambulators
 cachedSinkTime=-1;
 cachedInsTimes.clear();
 sinkSlices.clear();

 try{
    uPtr = new GaugeConfigurationInfo(gaugeinfo);
    gSmearPtr = new GluonSmearingInfo(gluonsmear);
    qSmearPtr = new QuarkSmearingInfo(quarksmear);
    qactionPtr = new QuarkActionInfo(quark);
    fPtr = new FileListInfo(flist);
    mode = in_mode;}
 catch(const std::exception& xp){
    errorLaph(make_strf("allocation problem in GenPerambulatorHandler: %s",xp.what()));}

     // the files: one HDF5 file per pair (t_i, t_f), named after the stub (LaphH5Layout::fileName).  The stub is
     // checked now (only the placeholders {tsrc} and {tsnk} are allowed in it), so that a bad stub stops the run
     // before any computation; the suffix range of the earlier binary files is no longer used
 LaphH5Layout::checkStub(fPtr->getFileStub(),true,"GenPerambulatorHandler <FileListInfo>");
 if (fPtr->isSuffixRangeGiven()){
    printLaph("Notice: <MinFileNumber> and <MaxFileNumber> are ignored for the generalized perambulator files (one "
              "HDF5 file per pair of source and sink time, see wiki/Output-files.md)");}

 if (mode==Compute){
    connectGaugeConfigurationHandler();
    connectQuarkSmearingHandler(smeared_quark_filestub);}
}


//clears the class
GenPerambulatorHandler::~GenPerambulatorHandler()
{
 clear();
}


//clears the class
void GenPerambulatorHandler::clear()
{
     // the file still held in memory is written first (collective: clear() and the destructor are called by
     // all ranks at the same point); it needs the infos, deleted below
 if (isInfoSet()) closeGenFile();
 checkedFiles.clear();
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
       // delete the writer of the ordinary perambulators: its destructor writes the
       // files it still holds in memory (if modified) and releases them; deleting a
       // null pointer is a no-op in C++
    delete perambPtr;
    clearComputationSet();}
 catch(const std::exception& xp){
    errorLaph("abort");}
 uPtr=0;
 gSmearPtr=0;
 qSmearPtr=0;
 qactionPtr=0;
 fPtr=0;
 invertPtr=0;
 perambPtr=0;
 perambWritten.clear();
 mode=ReadOnly;
 preconditioner=0;
 gammaNames.clear();
 gammaMats.clear();
 momsqMax=0;
 insMomenta.clear();
 momPhases.reset();    // std::unique_ptr::reset() deletes the phase tables (no-op if none)
 cachedSinkTime=-1;
 cachedInsTimes.clear();
 sinkSlices.clear();
 disconnectGaugeConfigurationHandler();
 disconnectQuarkSmearingHandler();
}


  // ********************************
  // *
  // *    sub-handler connections  (private)
  // *
  // ********************************

//sets the gauge configuration handler if unset; throws an error if there is an allocation problem
void GenPerambulatorHandler::connectGaugeConfigurationHandler()
{
 if (gaugeHandler.get()==0){
    try{
       gaugeHandler.reset(new GaugeConfigurationHandler(*uPtr));}
    catch(const std::exception& xp){
       errorLaph("allocation problem in GenPerambulatorHandler::connectGaugeConfigurationHandler");}}
}

//destroys the gauge configuration handler (the gauge field stays in HostGlobal and on the device); throws an error if the delete is not successful
void GenPerambulatorHandler::disconnectGaugeConfigurationHandler()
{
 try{ gaugeHandler.reset();}
 catch(const std::exception& xp){
    errorLaph("delete problem in GenPerambulatorHandler::disconnectGaugeConfigurationHandler");}
}

//sets the quark smearing handler if unset; throws an error if there is an allocation problem
void GenPerambulatorHandler::connectQuarkSmearingHandler(const string& smeared_quark_filestub)
{
 if (qSmearHandler.get()==0){
    try{
       qSmearHandler.reset(new QuarkSmearingHandler(*gSmearPtr,*uPtr,*qSmearPtr,
                                                    smeared_quark_filestub));}
    catch(const std::exception& xp){
       errorLaph("allocation problem in GenPerambulatorHandler::connectQuarkSmearingHandler");}}
}

//destroys the quark smearing handler (the eigenvectors stay in HostGlobal); throws an error if the delete is not successful
void GenPerambulatorHandler::disconnectQuarkSmearingHandler()
{
 try{ qSmearHandler.reset();}
 catch(const std::exception& xp){
    errorLaph("delete problem in GenPerambulatorHandler::disconnectQuarkSmearingHandler");}
}


//stores a copy of `invinfo` in the class and sets up the QUDA invert parameters;
//throws an error unless in Compute mode, if the class is uninitialized, if there
//is an allocation error, or if the Dirac-Pauli basis is not in use
void GenPerambulatorHandler::setInverter(const InverterInfo& invinfo)
{
 if (mode!=Compute){
    errorLaph("Cannot setInverter in GenPerambulatorHandler unless in compute mode");}
 if (!isInfoSet()){
    errorLaph("Cannot setInverter in GenPerambulatorHandler unless info is set");}
 try{
    delete invertPtr;
    invertPtr = new InverterInfo(invinfo);
    }
 catch(const std::exception& xp){
    errorLaph("allocation error in GenPerambulatorHandler::setInverter");}

     // set up the inverter params for quda
 invertPtr->setQudaInvertParam(quda_inv_param,*qactionPtr);

     // check that Dirac-Pauli basis is used (the gamma_5 trick and the
     // Dirac matrices of the insertion assume it)
     // (errorLaph, as everywhere in quda_laph: it prints the message on every
     //  rank, then laph_abort() releases the GPU resources before aborting)
 if (quda_inv_param.gamma_basis!=QUDA_DIRAC_PAULI_GAMMA_BASIS){
    errorLaph("The Dirac-Pauli basis must be used");}
}

//return a reference to the `InverterInfo` class instance stored in the class; throws an error if the inverter is not set
const InverterInfo& GenPerambulatorHandler::getInverterInfo() const
{
 if (invertPtr==0){
    errorLaph("error in GenPerambulatorHandler: must setInverter before calling getInverterInfo");}
 return *invertPtr;
}


  // ********************************
  // *
  // *    output files of the ordinary perambulators computed alongside
  // *
  // ********************************

//creates the writer of the ordinary perambulators, a PerambulatorHandler in Merge mode for the
//file list `peramb_flist`; throws an error unless in Compute mode, if the info is not set, or if
//the file stub coincides with the one of the generalized perambulator files
void GenPerambulatorHandler::setPerambulatorFileList(const FileListInfo& peramb_flist)
{
 if (mode!=Compute){
    errorLaph("Cannot setPerambulatorFileList in GenPerambulatorHandler unless in compute mode");}
 if (!isInfoSet()){
    errorLaph("Cannot setPerambulatorFileList in GenPerambulatorHandler unless info is set");}

     // the two kinds of files have different formats: they must not be confused, so their
     // stubs must differ (with the same stub they could even get the same file names)
 if (peramb_flist.getFileStub()==fPtr->getFileStub()){
    errorLaph(make_strf("The ordinary perambulator files must have a FileNameStub different from the one "
              "of the generalized perambulator files (both are '%s')",fPtr->getFileStub()));}

     // replace any previous writer (normally there is none); its destructor writes the
     // files it holds; note that, as for any PerambulatorHandler, it also frees the
     // clover term on the device if present (it is then simply reloaded by
     // computeGenPerambulators)
 delete perambPtr; perambPtr=0;
 perambWritten.clear();

 try{
       // Merge mode: the PerambulatorHandler only writes files (one HDF5 file per source
       // time, held in memory while it is computed, read back first if it exists, with
       // its header checked: gauge config, smearings, quark action, 4 spins); it does
       // NOT load the gauge field, the eigenvectors or the clover term (that happens
       // only in its Compute mode).  Arguments: same infos as this handler; empty
       // smeared-quark file stub (not used in Merge mode);
       // upper_spin_components_only=false, i.e. Nspin=4 as required here.
    perambPtr = new PerambulatorHandler(*uPtr,*gSmearPtr,*qSmearPtr,*qactionPtr,peramb_flist,
                                        "",false,PerambulatorHandler::Merge);}
 catch(const std::exception& xp){
    errorLaph(make_strf("allocation problem in GenPerambulatorHandler::setPerambulatorFileList: %s",xp.what()));}
     // two files at a time: the source leg writes into the file of t_i, the sink leg into that of t_f
 perambPtr->maxOpenFiles=2;
}

//return the file list of the ordinary perambulators; throws an error if setPerambulatorFileList was not called
const FileListInfo& GenPerambulatorHandler::getPerambulatorFileListInfo() const
{
 if (perambPtr==0){
    errorLaph("error in GenPerambulatorHandler: must setPerambulatorFileList before calling getPerambulatorFileListInfo");}
 return perambPtr->getFileListInfo();
}

//prints the ordinary perambulator files that exist; throws an error if setPerambulatorFileList was not called
void GenPerambulatorHandler::outputPerambulatorFileList()
{
 if (perambPtr==0){
    errorLaph("error in GenPerambulatorHandler: must setPerambulatorFileList before calling outputPerambulatorFileList");}
 printLaph("\nOrdinary perambulator files (computed alongside the generalized ones):");
 perambPtr->outputFileList();
}


//clears the list with the info regarding the individual computations
//(and the sink-leg insertion times derived from it)
void GenPerambulatorHandler::clearComputationSet()
{
 genComps.computations.clear();
 sinkLegInsTimes.clear();
}


//initialize the class attribute containing the computations to perform `genComps`, from `xmlin`;
//by default all source eigvecs, all insertion times between source and sink and all 16 Dirac
//matrices are used; subsets are allowed only if `testing_mode` is true;
//throws an error if not in compute mode, if the class is uninitialized or if `xmlin` lacks info
void GenPerambulatorHandler::setComputationSet(const XMLHandler& xmlin, bool testing_mode)
{

 // Initialization and input check //

 if (mode!=Compute){
    errorLaph("Cannot setComputationSet in GenPerambulatorHandler unless in compute mode");}
 if (!isInfoSet()){
    errorLaph("Cannot setComputationSet in GenPerambulatorHandler unless info is set");}
 XMLHandler xmlrdr(xmlin);
 if (!genComps.computations.empty()) genComps.computations.clear();
 uint Textent = uPtr->getTimeExtent();
 uint nEigs = qSmearPtr->getNumberOfLaplacianEigenvectors();
 const uint Nspin = 4;
 if (xml_tag_count(xmlrdr,"ComputationSet")!=1){
    errorLaph("Cannot setComputationSet in GenPerambulatorHandler since no <ComputationSet> tag");}

 // Reading of info shared across different computations //

 XMLHandler xmlrd(xmlrdr,"ComputationSet");
 string multisrc_reply="yes";
 xmlreadif(xmlrd,"UseMultiSrcInverter",multisrc_reply,"LAPH_GENER_PERAMBULATORS");
 if ((multisrc_reply=="YES")||(multisrc_reply=="Y")||(multisrc_reply=="Yes")||(multisrc_reply=="y")){
    multisrc_reply="yes";}
 if (multisrc_reply!="yes") multisrc_reply="no";
 uint nSinkLaphBatch,nSinkQudaBatch,nEigQudaBatch;
 xmlread(xmlrd,"NumSinksBeforeProject",nSinkLaphBatch,"LAPH_GENER_PERAMBULATORS");
     // the next two tags control the projection of the solutions onto the LapH
     // eigenvectors (QUDA laphSinkProject) for the ORDINARY perambulators that are
     // computed alongside: number of solutions and of eigenvectors handled at a
     // time on the GPU.  Same meaning and limits as in LAPH_QUARK_PERAMBULATORS.
 xmlread(xmlrd,"NumSinksInProjectBatch",nSinkQudaBatch,"LAPH_GENER_PERAMBULATORS");
 xmlread(xmlrd,"NumEigsInProjectBatch",nEigQudaBatch,"LAPH_GENER_PERAMBULATORS");
 if ((nSinkLaphBatch > nEigs*Nspin) || (nSinkLaphBatch == 0)){
    errorLaph(make_strf("Invalid value %d for <NumSinksBeforeProject>: must be between 1 and nEigs*Nspin=%d",
              nSinkLaphBatch,nEigs*Nspin));}
 if ((nEigQudaBatch > nEigs) || (nEigQudaBatch == 0)){
    errorLaph(make_strf("Invalid value %d for <NumEigsInProjectBatch>: must be between 1 and nEigs=%d",
              nEigQudaBatch,nEigs));}
 if ((nSinkQudaBatch > nSinkLaphBatch) || (nSinkQudaBatch == 0)){
    errorLaph(make_strf("Invalid value %d for <NumSinksInProjectBatch>: must be between 1 and %d",
              nSinkQudaBatch,nSinkLaphBatch));}
 genComps.nSinkLaphBatch=nSinkLaphBatch;
 genComps.nSinkQudaBatch=nSinkQudaBatch;
 genComps.nEigQudaBatch=nEigQudaBatch;
 genComps.useMultiSrcInverter=(multisrc_reply=="yes");   // the comparison is already a bool

     // if the Dirac matrices are also given here, they must agree with those of the handler
 if (xml_tag_count(xmlrd,"InsertionGammas")==1){
    vector<string> gnames(parseInsertionGammas(xmlrd));
    if (gnames!=gammaNames){
       errorLaph("<InsertionGammas> in <ComputationSet> differ from those given to the GenPerambulatorHandler");}}

     // likewise for the momenta of the current (q^2max); absent tag = 0, so this only
     // complains if the <ComputationSet> asks for momenta the handler was not built with
 if (selectInsertionMomentumSqMax(xmlrd)!=momsqMax){
    errorLaph(make_strf("<InsertionMomentumSquaredMax> in <ComputationSet> (%d, 0 if absent) differs from the "
              "value %d given to the GenPerambulatorHandler",selectInsertionMomentumSqMax(xmlrd),momsqMax));}

     // The list of Dirac matrices is fixed when the handler is created (it is part of the
     // file headers).  Unless in testing mode it must be the default list of all 16
     // gamma1^i gamma2^j gamma3^k gamma4^l (doLaphGenerPerambulators builds it with
     // selectInsertionGammas, which already enforces this; the check here also covers
     // other code that creates the handler directly with its own list).
 require_full_selection(gammaNames==defaultInsertionGammas(),testing_mode,"inserted Dirac matrices",
                        make_strf("the handler has %d matrices, not the list of the 16 default ones in the default order",
                                  int(gammaNames.size())),
                        "LAPH_GENER_PERAMBULATORS");

 // Reading of the times and eigenvec indices for the different computations //

 list<XMLHandler> xmlcs(xmlrd.find("Computation"));
 for (list<XMLHandler>::iterator it=xmlcs.begin();it!=xmlcs.end();++it){

       // source and sink times
    int source_time, sink_time;
    xmlread(*it,"SourceTime",source_time,"LAPH_GENER_PERAMBULATORS");
    if ((source_time<0)||(source_time>=int(Textent))){
       errorLaph(make_strf("Invalid source time %d",source_time));}
    xmlread(*it,"SinkTime",sink_time,"LAPH_GENER_PERAMBULATORS");
    if ((sink_time<0)||(sink_time>=int(Textent))){
       errorLaph(make_strf("Invalid sink time %d",sink_time));}

       // insertion times:
       //   - DEFAULT (no tag): all the times between source and sink, min(t_i,t_f)..max(t_i,t_f),
       //     both included and without wrap-around, i.e. |t_f - t_i| + 1 values;
       //   - <InsertionTimes> (explicit list) or <InsertionTimeMin>/<InsertionTimeMax>
       //     (inclusive range): any times in 0..T-1, honoured only in testing mode; without
       //     it they must give exactly the default times (see require_full_selection)
    const vector<int> default_times(defaultInsertionTimes(source_time,sink_time));
       // a repeated tag or a lone Min/Max would silently give the default set: abort instead
       // (checked here for both selections of this <Computation>)
    check_selection_tags(*it,"InsertionTimes","InsertionTimeMin","InsertionTimeMax",
                         "LAPH_GENER_PERAMBULATORS");
    check_selection_tags(*it,"SourceLaphEigvecIndices","SourceLaphEigvecIndexMin",
                         "SourceLaphEigvecIndexMax","LAPH_GENER_PERAMBULATORS");
    set<int> instimes;
    if (xml_tag_count(*it,"InsertionTimes")==1){
       vector<int> tins;
       xmlread(*it,"InsertionTimes",tins,"LAPH_GENER_PERAMBULATORS");
       for (int k=0;k<int(tins.size());++k){
          if ((tins[k]<0)||(tins[k]>=int(Textent))){
             errorLaph(make_strf("Invalid insertion time %d",tins[k]));}
          instimes.insert(tins[k]);}}
    else if (  (xml_tag_count(*it,"InsertionTimeMin")==1)
             &&(xml_tag_count(*it,"InsertionTimeMax")==1)){
       int tmin=-1, tmax=-1;
       xmlread(*it,"InsertionTimeMin",tmin,"LAPH_GENER_PERAMBULATORS");
       xmlread(*it,"InsertionTimeMax",tmax,"LAPH_GENER_PERAMBULATORS");
       if ((tmin<0)||(tmax>=int(Textent))||(tmax<tmin)){
          errorLaph(make_strf("Invalid insertion time range %d-%d",tmin,tmax));}
       for (int t=tmin;t<=tmax;++t){
          instimes.insert(t);}}
    else{
          // default: all the times between source and sink (no selection tag at all:
          // a lone Min or Max tag was rejected by check_selection_tags above)
       instimes.insert(default_times.begin(),default_times.end());}
    if (instimes.empty()){
       errorLaph("Empty insertion times set");}
       // a subset (or other times) needs testing mode; instimes is a sorted std::set, so
       // comparing it, as a vector, with the (sorted) default list checks equality of the sets
    require_full_selection(vector<int>(instimes.begin(),instimes.end())==default_times,testing_mode,
                           "insertion times",
                           make_strf("%d times selected, the default is %d..%d (%d times) for source time %d, sink time %d",
                                     int(instimes.size()),default_times.front(),default_times.back(),
                                     int(default_times.size()),source_time,sink_time),
                           "LAPH_GENER_PERAMBULATORS");

       // source laph eigvec indices (same as for the ordinary perambulators):
       // DEFAULT all nev; a subset only in testing mode
    set<int> srcev_indices;
    if (xml_tag_count(*it,"SourceLaphEigvecIndices")==1){
       vector<int> srcev_inds;
       xmlread(*it,"SourceLaphEigvecIndices",srcev_inds,"LAPH_GENER_PERAMBULATORS");
       for (int k=0;k<int(srcev_inds.size());++k){
          if ((srcev_inds[k]<0)||(srcev_inds[k]>=int(nEigs))){
             errorLaph(make_strf("Invalid src laph eigvec index %d",srcev_inds[k]));}
       srcev_indices.insert(srcev_inds[k]);}}
    else if (  (xml_tag_count(*it,"SourceLaphEigvecIndexMin")==1)
             &&(xml_tag_count(*it,"SourceLaphEigvecIndexMax")==1)){
       int sevmin=-1, sevmax=-1;
       xmlread(*it,"SourceLaphEigvecIndexMin",sevmin,"LAPH_GENER_PERAMBULATORS");
       xmlread(*it,"SourceLaphEigvecIndexMax",sevmax,"LAPH_GENER_PERAMBULATORS");
          // bring the range into [0, nEigs-1] with a warning for each change; error if Min >= nEigs
       check_srcev_index_range(sevmin,sevmax,int(nEigs),"LAPH_GENER_PERAMBULATORS");
       for (int ev=sevmin;ev<=sevmax;++ev){
          srcev_indices.insert(ev);}}
    else{
          // default: all the source LapH eigenvectors (no selection tag at all, see
          // check_selection_tags above)
       for (int ev=0;ev<int(nEigs);++ev){
          srcev_indices.insert(ev);}}
    if (srcev_indices.empty()){
       errorLaph("Empty src laph eigvec indices set");}
       // indices are unique and in [0,nEigs-1]: full set <=> nEigs elements
    require_full_selection(srcev_indices.size()==size_t(nEigs),testing_mode,
                           "source LapH eigenvectors",
                           make_strf("%d of %d selected, source time %d, sink time %d",
                                     int(srcev_indices.size()),int(nEigs),source_time,sink_time),
                           "LAPH_GENER_PERAMBULATORS");
    genComps.computations.push_back(
          GenPerambComputation(source_time,sink_time,vector<int>(instimes.begin(),instimes.end()),
                               srcev_indices));}

 // Group the computations by sink time, and collect the sink-leg insertion times //

     // The sink leg (4*nev inversions from t_f) is cached for ONE sink time at a time, and a
     // computation reuses it if the cache holds all its insertion times (sinkLegCached).
     // With the default insertion times (all times between t_i and t_f), computations with
     // the same t_f but different t_i have different time ranges, so two things are done:
     //  (1) the list is sorted by sink time.  std::list::sort is a STABLE sort (computations
     //      with equal sink time keep their input order), and takes a "less than" function,
     //      here a lambda (an unnamed inline function).  Computations with the same t_f thus
     //      become consecutive; the results do not depend on the order of the computations.
     //  (2) for every sink time, the union of the insertion times of all its computations is
     //      stored in sinkLegInsTimes; computeSinkLeg keeps exactly these slices, so the
     //      sink leg is inverted once for all the computations with that sink time.  For the
     //      default ranges with t_i <= t_f all ranges end at t_f, so the union is simply the
     //      widest range (no extra memory compared with the widest computation alone).
     //      Memory caveats (the amount is printed below for every sink time): if some
     //      computations have t_i < t_f and others t_i > t_f with the same t_f, the union
     //      spans both sides; the union also includes computations already complete on
     //      file.  Computations put in separate <Task>s do not share the sink leg (each
     //      task has its own handler), which is the way to trade inversions for memory.
 genComps.computations.sort([](const GenPerambComputation& a, const GenPerambComputation& b)
                            {return a.snk_time<b.snk_time;});
 sinkLegInsTimes.clear();
 {map<int,set<int>> unions;   // sink time -> set of insertion times (std::set: sorted, unique)
 for (list<GenPerambComputation>::const_iterator it=genComps.computations.begin();
      it!=genComps.computations.end();++it){
    unions[it->snk_time].insert(it->ins_times.begin(),it->ins_times.end());}
 for (map<int,set<int>>::const_iterator ut=unions.begin();ut!=unions.end();++ut){
    sinkLegInsTimes[ut->first]=vector<int>(ut->second.begin(),ut->second.end());}}

 // Print computation info to stdout //

 double vol3=double(LayoutInfo::getLattExtents()[0])*double(LayoutInfo::getLattExtents()[1])
            *double(LayoutInfo::getLattExtents()[2]);
 int nGammas=gammaNames.size();
 int nMoms=insMomenta.size();
 printLaph("\nLAPH_GENER_PERAMBULATORS computations:\n");
 printLaph(make_strf("  NumSinksBeforeProject = %d",genComps.nSinkLaphBatch));
 printLaph(make_strf(" NumSinksInProjectBatch = %d",genComps.nSinkQudaBatch));
 printLaph(make_strf("  NumEigsInProjectBatch = %d",genComps.nEigQudaBatch));
 printLaph(make_strf("    UseMultiSrcInverter = %s",multisrc_reply));
 printLaph(make_strf("            TestingMode = %s\n",
           testing_mode?"yes (subsets of source eigvecs, insertion times and Dirac matrices allowed)":"no"));
 printLaph(" Ordinary perambulators are computed alongside: source time = <SourceTime> with the");
 printLaph(" computed source eigvecs (source leg; all of them unless in testing mode), and source");
 printLaph(" time = <SinkTime> with all eigvecs (sink leg, whenever it is inverted).\n");
 printLaph(" Inserted Dirac matrices (gamma index: name):");
 for (uint g=0;g<gammaNames.size();++g){
    printLaph(make_strf("   %d: %s",int(g),gammaNames[g]));}

     // momenta of the current, one line per value of n^2 (the list is sorted by n^2)
 printLaph(make_strf("\n Momenta of the current: InsertionMomentumSquaredMax = %d -> %d momenta",momsqMax,nMoms));
 printLaph("   q = 2 pi (nx/Lx, ny/Ly, nz/Lz), phase exp(-i q.x) at the insertion site x;");
 printLaph("   record entry iq*nev + n = momentum index iq (counted along these lines), sink eigvec n");
 {int iq=0;
 while (iq<nMoms){
    const Momentum& p0=insMomenta[iq];
    int n2=p0.x*p0.x+p0.y*p0.y+p0.z*p0.z;
    string line=make_str("   n^2 = ",n2," (iq = ",iq,"...):");
    while ((iq<nMoms)&&(insMomenta[iq].x*insMomenta[iq].x+insMomenta[iq].y*insMomenta[iq].y
                        +insMomenta[iq].z*insMomenta[iq].z==n2)){
       line+=make_str(" (",insMomenta[iq].x,",",insMomenta[iq].y,",",insMomenta[iq].z,")");
       ++iq;}
    printLaph(line);}}   // printed directly: make_strf has a 1024-character limit
 if (momsqMax==0){
    printLaph("   (only zero momentum: set <InsertionMomentumSquaredMax> in <ComputationSet> for more)");}

 printLaph(make_strf("\n Number of computations = %d (sorted by sink time)",int(genComps.computations.size())));
 int count=0;
 for (list<GenPerambComputation>::const_iterator it=genComps.computations.begin();
      it!=genComps.computations.end();count++,it++){
    XMLHandler xmlout("Computation");
    xmlout.put_child("SourceTime",make_string(it->src_time));
    xmlout.put_child("SinkTime",make_string(it->snk_time));
    set<int> tins(it->ins_times.begin(),it->ins_times.end());
    xmlout.put_child("InsertionTimes",int_set_range_string(tins));
    xmlout.put_child("SourceLaphEigvecIndices",int_set_range_string(it->src_lapheigvec_indices));
    printLaph(make_strf("\nComputation %d:",count));
    printLaph(xmlout.output());   // printed directly: make_strf has a 1024-character limit
       // size of the generalized perambulator of this computation: Dirac matrices x momenta x
       // insertion times x sink eigvecs x source eigvecs x sink spins x source spins complex
       // numbers (double: the count can exceed the int range for large nev)
    double nnumbers=double(nGammas)*double(nMoms)*double(it->ins_times.size())*double(nEigs)
                   *double(it->src_lapheigvec_indices.size())*double(Nspin)*double(Nspin);
    printLaph(make_strf(" Generalized perambulator: %d gammas x %d momenta x %d ins. times x %d x %d eigvecs x 4 x 4 spins",
              nGammas,nMoms,int(it->ins_times.size()),int(nEigs),int(it->src_lapheigvec_indices.size())));
    printLaph(make_strf("                           = %.0f complex numbers (%g GB)",nnumbers,16.0*nnumbers/1.0e9));
       // host memory of the contraction buffer of one column chunk (per rank, see contractAndWrite)
    int nbc=contractionColumnChunk(int(it->ins_times.size()),int(genComps.nSinkLaphBatch));
    double bufmem=16.0*double(it->ins_times.size())*double(nGammas)*double(nMoms)*double(Nspin*nEigs)
                 *double(nbc)/1.0e9;
    printLaph(make_strf(" Contraction: chunks of %d of the %d solutions of a batch, buffer = %g GB per rank",
              nbc,int(genComps.nSinkLaphBatch),bufmem));
#ifdef USE_CUBLAS_CONTRACTION
       // GPU work buffers of one chunk (per rank), for the momentum grouping that fits the budget
    int Vloc=LayoutInfo::getRankLattExtents()[0]*LayoutInfo::getRankLattExtents()[1]
            *LayoutInfo::getRankLattExtents()[2];
    int nqc=GpuGenPerambContraction::momentumChunk(Vloc,Nspin*nEigs,nbc,nMoms,maxDeviceContractionBytes);
    printLaph(make_strf(" GPU contraction (cuBLAS): %d of the %d momenta per zgemm, GPU work buffers = %g GB per rank",
              nqc,nMoms,GpuGenPerambContraction::workBytes(Vloc,Nspin*nEigs,nbc,nqc)/1.0e9));
#endif
    }

     // host memory of the sink-leg cache: one L x (4 nev) complex<double> matrix per kept
     // time slice, L = 12 * spatial volume (summed over all ranks; each rank stores only the
     // slices it owns)
 printLaph("\n Sink-leg time slices kept in memory, per sink time (union of the insertion times of its computations):");
 for (map<int,vector<int>>::const_iterator st=sinkLegInsTimes.begin();st!=sinkLegInsTimes.end();++st){
    double sinkmem=16.0*12.0*vol3*double(st->second.size())*double(Nspin*nEigs)/1.0e9;
    set<int> tset(st->second.begin(),st->second.end());
    printLaph(make_str("   sink time ",st->first,": ",int(st->second.size())," slices (",
                       int_set_range_string(tset),"), memory summed over all ranks = ",sinkmem," GB"));
#ifdef USE_CUBLAS_CONTRACTION
       // the GPU path keeps the same slices on the GPU, plus one colour-expanded phase table
       // (3 * spatial volume x N_q complex numbers) per slice; both are freed when the next
       // sink leg is computed, so the GPU holds this much for one sink time at a time
    double phasemem=16.0*3.0*vol3*double(st->second.size())*double(nMoms)/1.0e9;
    printLaph(make_str("     also on the GPUs: these slices + phase tables (",phasemem," GB) = ",
                       sinkmem+phasemem," GB summed over all ranks"));
#endif
    }
 printLaph("\n");
}


//the name of the HDF5 file of the pair (src_time, snk_time)
string GenPerambulatorHandler::getFileName(int src_time, int snk_time) const
{
 check_info_set("getFileName");
 return LaphH5Layout::fileName(fPtr->getFileStub(),src_time,snk_time);
}


//prints the files of the pairs of the computation set, with their missing records
void GenPerambulatorHandler::outputFileList()
{
 check_info_set("outputFileList");
 printLaph(make_str("\nGeneralized perambulator files of the stub ",fPtr->getFileStub()," (pairs of the computation set):"));
 set<pair<int,int>> pairs;       // each pair once (two computations may share one)
 for (list<GenPerambComputation>::const_iterator it=genComps.computations.begin();
      it!=genComps.computations.end();++it){
    pairs.insert(make_pair(it->src_time,it->snk_time));}
 for (set<pair<int,int>>::const_iterator it=pairs.begin();it!=pairs.end();++it){
    const string name(getFileName(it->first,it->second));
    string state;
    if (!fileExists(name)){              // the primary rank looks, all ranks get the answer
       state="not on disk";}
    else if (!HDF5Handler::isHDF5File(name)){
       state="not an HDF5 file";}
    else{
          // the completeness attributes, written with every checkpoint (read on the primary rank, broadcast)
       HDF5Handler h5(name,HDF5Handler::Mode::ReadOnly,HDF5Handler::Sharing::Primary);
       if (h5.hasAttribute("/","n_missing_records")&&h5.hasAttribute("/","n_expected_records")){
          const long missing=long(h5.getIntAttribute("/","n_missing_records"));
          const long expected=long(h5.getIntAttribute("/","n_expected_records"));
          state=(missing==0)?string("complete"):make_strf("%ld of %ld records missing",missing,expected);}
       else{
          state="no attribute n_missing_records";}}
    printLaph(make_strf("  source time %d, sink time %d: %s (%s)",it->first,it->second,name,state));}
 if (pairs.empty()) printLaph("  (no computation set)");
 printLaph("");
}


//return true if the pointers to the info objects have been set
bool GenPerambulatorHandler::isInfoSet() const
{
 return ((uPtr!=0)&&(gSmearPtr!=0)&&(qSmearPtr!=0)&&(fPtr!=0)
        &&(qactionPtr!=0)&&(!gammaNames.empty())&&(!insMomenta.empty()));
}


//throws an error if the class is not initialised; `name` flags the position in the code
void GenPerambulatorHandler::check_info_set(const string& name) const
{
 if (!isInfoSet()){
    errorLaph(make_strf("error in GenPerambulatorHandler: must setInfo before calling %s",name));}
}


//return a reference to the gauge configuration info object in the class
const GaugeConfigurationInfo& GenPerambulatorHandler::getGaugeConfigurationInfo() const
{
 check_info_set("getGaugeConfigurationInfo");
 return *uPtr;
}

//return a reference to the gluon smearing info object in the class
const GluonSmearingInfo& GenPerambulatorHandler::getGluonSmearingInfo() const
{
 check_info_set("getGluonSmearingInfo");
 return *gSmearPtr;
}

//return a reference to the quark smearing info object in the class
const QuarkSmearingInfo& GenPerambulatorHandler::getQuarkSmearingInfo() const
{
 check_info_set("getQuarkSmearingInfo");
 return *qSmearPtr;
}

//return a reference to the quark action info object in the class
const QuarkActionInfo& GenPerambulatorHandler::getQuarkActionInfo() const
{
 check_info_set("getQuarkActionInfo");
 return *qactionPtr;
}

//return a reference to the `FileListInfo` class instance with the results handled by the class
const FileListInfo& GenPerambulatorHandler::getFileListInfo() const
{
 check_info_set("getFileListInfo");
 return *fPtr;
}

//return the (canonical) names of the inserted Dirac matrices, in gamma-index order
const std::vector<std::string>& GenPerambulatorHandler::getInsertionGammaNames() const
{
 check_info_set("getInsertionGammaNames");
 return gammaNames;
}

//return q^2max, the maximum squared momentum (units of (2 pi/L)^2) of the current
int GenPerambulatorHandler::getMaxInsertionMomentumSquared() const
{
 check_info_set("getMaxInsertionMomentumSquared");
 return momsqMax;
}

//return the momenta of the current, in momentum-index order
const std::vector<Momentum>& GenPerambulatorHandler::getInsertionMomenta() const
{
 check_info_set("getInsertionMomenta");
 return insMomenta;
}

//return the momentum index of `mom`, or -1 if it is not one of the momenta of the handler
int GenPerambulatorHandler::getMomentumIndex(const Momentum& mom) const
{
 check_info_set("getMomentumIndex");
     // std::find returns an iterator to the first element equal to `mom` (Momentum::operator==),
     // or end() if there is none; the distance from begin() is then the index
 vector<Momentum>::const_iterator it=std::find(insMomenta.begin(),insMomenta.end(),mom);
 if (it==insMomenta.end()) return -1;
 return int(it-insMomenta.begin());
}

//returns the number of source-leg solutions contracted together in contractAndWrite (see header)
int GenPerambulatorHandler::contractionColumnChunk(int ninstimes, int nbatch) const
{
     // bytes of the result buffer per solution: (#ins. times) x (#G) x N_q x (4 nev) complex<double>
 int nEigs=qSmearPtr->getNumberOfLaplacianEigenvectors();
 double percolumn=16.0*double(ninstimes)*double(gammaNames.size())*double(insMomenta.size())
                 *double(4*nEigs);
 double nfit=std::floor(double(maxContractionBufferBytes)/percolumn);
 if (nfit<1.0) return 1;                     // at least one solution per chunk
 if (nfit>=double(nbatch)) return nbatch;    // the whole batch fits
 return int(nfit);
}

//return the number of Laph eigenvectors
uint GenPerambulatorHandler::getNumberOfLaplacianEigenvectors() const
{
 return qSmearPtr->getNumberOfLaplacianEigenvectors();
}

//return the temporal extent of the lattice
int GenPerambulatorHandler::getTimeExtent() const
{
 check_info_set("getTimeExtent");
 return uPtr->getTimeExtent();
}


//writes the <InsertionGammas> block to `xmlout`: for each Dirac matrix its index, canonical
//name and 4x4 DP matrix (row-major, "re im" pairs; row = sink-side spin, column = source-side spin)
void GenPerambulatorHandler::outputInsertionGammas(XMLHandler& xmlout) const
{
 xmlout.set_root("InsertionGammas");
 xmlout.put_child("NumGammas",make_string(int(gammaNames.size())));
 for (uint g=0;g<gammaNames.size();++g){
    XMLHandler xmlg;
    xmlg.set_root("Gamma");
    xmlg.put_child("Index",make_string(int(g)));
    xmlg.put_child("Name",gammaNames[g]);
    string mat;
    for (int k=0;k<16;++k){
       if (k>0) mat+=" ";
       mat+=make_strf("%g %g",real(gammaMats[g][k]),imag(gammaMats[g][k]));}
    xmlg.put_child("Matrix",mat);
    xmlout.put_child(xmlg);}
}


//writes the <InsertionMomenta> block to `xmlout`: q^2max, the number of momenta, the phase
//convention, the record layout, and for each momentum its index iq and its components nx ny nz
void GenPerambulatorHandler::outputInsertionMomenta(XMLHandler& xmlout) const
{
 xmlout.set_root("InsertionMomenta");
 xmlout.put_child("MaxMomentumSquared",make_string(momsqMax));
 xmlout.put_child("NumMomenta",make_string(int(insMomenta.size())));
     // two descriptive strings, so that a file explains itself (not compared by checkHeader)
 xmlout.put_child("PhaseConvention",
                  "sum over the sites x of the insertion time slice of exp(-2 pi i (nx X/Lx + ny Y/Ly + nz Z/Lz)), "
                  "(X,Y,Z) = global site coordinates");
 xmlout.put_child("RecordLayout","record entry iq*nev + n: momentum index iq (Index below), sink LapH eigvec n");
 for (uint iq=0;iq<insMomenta.size();++iq){
    XMLHandler xmlq;
    xmlq.set_root("Momentum");
    xmlq.put_child("Index",make_string(int(iq)));
    xmlq.put_child("Components",make_string(insMomenta[iq].x)+" "+make_string(insMomenta[iq].y)
                                +" "+make_string(insMomenta[iq].z));
    xmlout.put_child(xmlq);}
}


//fills `xmlout`, with all the parameters relevant for the generalized perambulator, as a canonical data-file header block
void GenPerambulatorHandler::getHeader(XMLHandler& xmlout) const
{
 check_info_set("getHeader");
 xmlout.set_root("GenPerambulatorHandlerDataFile");
 XMLHandler xmltmp;
 uPtr->output(xmltmp); xmlout.put_child(xmltmp);
 gSmearPtr->output(xmltmp); xmlout.put_child(xmltmp);
 qSmearPtr->output(xmltmp); xmlout.put_child(xmltmp);
 qactionPtr->output(xmltmp); xmlout.put_child(xmltmp);
 xmlout.put_child("NumSpinComponents",make_string(4));
 outputInsertionGammas(xmltmp); xmlout.put_child(xmltmp);
 outputInsertionMomenta(xmltmp); xmlout.put_child(xmltmp);
}


//returns true if the header in `xmlin` matches the class attributes (including the list of
//inserted Dirac matrices and the momenta of the current); the FileKey is not compared
bool GenPerambulatorHandler::checkHeader(XMLHandler& xmlin) const
{
 check_info_set("checkHeader");
 XMLHandler xml_in(xmlin);
 if (xml_tag_count(xml_in,"GenPerambulatorHandlerDataFile")!=1) return false;
 XMLHandler xmlr(xml_in,"GenPerambulatorHandlerDataFile");
 try {
    GaugeConfigurationInfo gauge_check(xmlr);
    GluonSmearingInfo gsmear_check(xmlr);
    QuarkSmearingInfo qsmear_check(xmlr);
    uint numspin;
    xmlread(xmlr,"NumSpinComponents", numspin, "GenPerambulatorHandler");
    QuarkActionInfo qaction_check(xmlr);
    uPtr->checkEqual(gauge_check);
    gSmearPtr->checkEqual(gsmear_check);
    qSmearPtr->checkEqual(qsmear_check);
    if (numspin!=4){
       throw(std::invalid_argument("GenPerambulator checkEqual failed...NumSpinComponents mismatch"));}
    qactionPtr->checkEqual(qaction_check);
       // the gamma index stored in the record keys refers to this list
    XMLHandler xmlg(xmlr,"InsertionGammas");
    list<XMLHandler> xmlgs(xmlg.find("Gamma"));
    vector<string> names;
    for (list<XMLHandler>::iterator it=xmlgs.begin();it!=xmlgs.end();++it){
       string name;
       xmlread(*it,"Name",name,"GenPerambulatorHandler");
       names.push_back(canonicalGammaName(name));}
    if (names!=gammaNames){
       throw(std::invalid_argument("GenPerambulator checkEqual failed...InsertionGammas mismatch"));}
       // the momentum index iq of the record entries refers to this list.  Files written
       // before the momenta were introduced have no <InsertionMomenta> block: they hold
       // zero momentum only, with records of nev numbers, i.e. exactly what is written
       // today with q^2max = 0, so they are read as such (backward compatibility)
    int file_momsq_max=0;
    vector<Momentum> file_moms(1,Momentum(0,0,0));
    if (xml_tag_count(xmlr,"InsertionMomenta")==1){
       XMLHandler xmlm(xmlr,"InsertionMomenta");
       xmlread(xmlm,"MaxMomentumSquared",file_momsq_max,"GenPerambulatorHandler");
       list<XMLHandler> xmlms(xmlm.find("Momentum"));
       file_moms.clear();
       for (list<XMLHandler>::iterator it=xmlms.begin();it!=xmlms.end();++it){
          vector<int> comps;
          xmlread(*it,"Components",comps,"GenPerambulatorHandler");
          if (comps.size()!=3){
             throw(std::invalid_argument("GenPerambulator checkEqual failed...bad momentum in InsertionMomenta"));}
          file_moms.push_back(Momentum(comps[0],comps[1],comps[2]));}}
    else if (xml_tag_count(xmlr,"InsertionMomenta")>1){
       throw(std::invalid_argument("GenPerambulator checkEqual failed...several InsertionMomenta blocks"));}
       // same q^2max and the same momenta in the same order (vector== compares element-wise)
    if ((file_momsq_max!=momsqMax)||(file_moms!=insMomenta)){
       throw(std::invalid_argument("GenPerambulator checkEqual failed...InsertionMomenta mismatch"));}}
 catch(const exception& xp){ return false;}
 return true;
}

//writes the XML header of the file of the pair (src_time, snk_time) to `xmlout`: all common parameters plus
//<FileKey><SourceTime/><SinkTime/></FileKey> (one file holds all source spins, so the FileKey of the earlier
//binary files has lost its <SourceSpin>), the Dirac matrices and the momenta
void GenPerambulatorHandler::writeHeader(XMLHandler& xmlout, int src_time, int snk_time) const
{
 check_info_set("writeHeader");
 xmlout.set_root("GenPerambulatorHandlerDataFile");
 XMLHandler xmltmp;
 uPtr->output(xmltmp); xmlout.put_child(xmltmp);
 gSmearPtr->output(xmltmp); xmlout.put_child(xmltmp);
 qSmearPtr->output(xmltmp); xmlout.put_child(xmltmp);
 qactionPtr->output(xmltmp); xmlout.put_child(xmltmp);
 XMLHandler xmlkey("FileKey");
 xmlkey.put_child("SourceTime",make_string(src_time));
 xmlkey.put_child("SinkTime",make_string(snk_time));
 xmlout.put_child(xmlkey);
 xmlout.put_child("NumSpinComponents",make_string(4));
 outputInsertionGammas(xmltmp); xmlout.put_child(xmltmp);
 outputInsertionMomenta(xmltmp); xmlout.put_child(xmltmp);
}


 // ************************************************************************************
 // *                                                                                  *
 // *   The HDF5 files.  In Compute mode, the file of the pair being computed is held   *
 // *   in memory (PerambulatorH5File: its rows split over the MPI ranks) and written   *
 // *   at checkpoints.  In ReadOnly mode the files are read directly.                 *
 // *                                                                                  *
 // ************************************************************************************

//the layout of a file with `nins` insertion times: genperamb[g, iq, jt, n, k, a, b], rows (g, iq, jt, n) split
//over the ranks, columns (k, a, b); a record holds the N_q*nev numbers (iq, n) of one (g, jt; k, a, b)
PerambulatorH5File::Layout GenPerambulatorHandler::fileLayout(int nins) const
{
 const uint64_t nev=uint64_t(getNumberOfLaplacianEigenvectors());
 PerambulatorH5File::Layout layout;
 layout.kind=LaphH5Kind::GenPerambulators;
 layout.rowDims={uint64_t(gammaNames.size()),uint64_t(insMomenta.size()),uint64_t(nins),nev};
 layout.colDims={nev,4,4};
 layout.recordAxes={1,3};
 return layout;
}


//the attributes and small datasets of the file of the pair (src_time, snk_time), with the names and texts of
//distillation_workspace's converter (wiki/Output-files.md); the completeness attributes are added by
//PerambulatorH5File::write()
void GenPerambulatorHandler::writeFileAttributes(HDF5Handler& h5, int src_time, int snk_time,
                                                 const vector<int>& ins_times) const
{
 XMLHandler header;
 writeHeader(header,src_time,snk_time);
 LaphH5Layout::writeCommonAttributes(h5,LaphH5Kind::GenPerambulators,uPtr->getEnsembleName(),
                                     uPtr->getConfigNumber(),int(getNumberOfLaplacianEigenvectors()),
                                     header.str());
 h5.setIntAttribute("/","src_time",src_time);
 h5.setIntAttribute("/","snk_time",snk_time);
 h5.setIntAttribute("/","nspin",4);
 h5.setBoolAttribute("/","gamma4_removed",true);
 h5.setStringAttribute("/","gamma_basis",LaphH5Layout::gammaBasisText());
 h5.setStringAttribute("/","spin_indexing",LaphH5Layout::spinIndexingText());
 h5.setStringAttribute("/","missing_value",LaphH5Layout::missingValueText());
 h5.setStringAttribute("/","stored_quantity",LaphH5Layout::storedQuantity(LaphH5Kind::GenPerambulators));
 h5.setIntAttribute("/","n_gamma",int64_t(gammaNames.size()));
 h5.setIntAttribute("/","n_momenta",int64_t(insMomenta.size()));
 h5.setIntAttribute("/","max_momentum_squared",momsqMax);
 h5.setStringAttribute("/","momentum_phase_convention",LaphH5Layout::momentumPhaseConventionText());
     // whether the insertion times and the Dirac matrices are the defaults (all times between the source and
     // the sink time, both included; the 16 matrices), as the converter says it
 h5.setBoolAttribute("/","default_ins_times",ins_times==defaultInsertionTimes(src_time,snk_time));
 h5.setBoolAttribute("/","default_gammas",gammaNames==defaultInsertionGammas());
     // the small datasets that the axes of genperamb refer to
 vector<int64_t> times(ins_times.begin(),ins_times.end());
 h5.writeSmallDataset("ins_times",H5Number::Int64,{uint64_t(times.size())},times.data());
 h5.writeStringDataset("gamma_names",gammaNames);
 vector<dcmplx> mats;
 for (uint g=0;g<gammaMats.size();++g) mats.insert(mats.end(),gammaMats[g].begin(),gammaMats[g].end());
 h5.writeSmallDataset("gamma_matrices",H5Number::Complex128,{uint64_t(gammaMats.size()),4,4},mats.data());
 vector<int64_t> moms;
 for (uint iq=0;iq<insMomenta.size();++iq){
    moms.push_back(insMomenta[iq].x); moms.push_back(insMomenta[iq].y); moms.push_back(insMomenta[iq].z);}
 h5.writeSmallDataset("momenta",H5Number::Int64,{uint64_t(insMomenta.size()),3},moms.data());
}


//checks an existing file of the pair (src_time, snk_time); returns what does not match (empty if it matches),
//and its insertion times.  The reads are broadcast in the Primary mode, so all ranks take the same branches.
string GenPerambulatorHandler::checkFile(HDF5Handler& h5, int src_time, int snk_time, vector<int>& ins_times) const
{
 ins_times.clear();
 if (!h5.hasAttribute("/","header_xml")){
    return "it has no attribute header_xml (it is not a quda_laph generalized perambulator file)";}
 XMLHandler header;
 header.set_from_string(h5.getStringAttribute("/","header_xml"));
 if (!checkHeader(header)){
    return make_str("its header (attribute header_xml) does not match this computation (configuration, smearing, "
                    "quark action, Dirac matrices or momenta):\n",header.output());}
 if ((!h5.hasAttribute("/","src_time"))||(h5.getIntAttribute("/","src_time")!=src_time)
    ||(!h5.hasAttribute("/","snk_time"))||(h5.getIntAttribute("/","snk_time")!=snk_time)){
    return make_str("its attributes src_time and snk_time are not ",src_time," and ",snk_time);}
     // the files hold J itself; a file with the gamma_4 of the computation would mix two conventions
 if ((!h5.hasAttribute("/","gamma4_removed"))||(!h5.getBoolAttribute("/","gamma4_removed"))){
    return "it does not hold J without gamma_4 (attribute gamma4_removed is not true)";}
 if (!h5.hasObject("ins_times")){
    return "it has no dataset ins_times";}
 vector<uint64_t> dims(h5.getDims("ins_times"));
 if (dims.size()!=1){
    return "its dataset ins_times is not a list";}
 vector<int64_t> times(dims[0]);
 h5.readSmallDataset("ins_times",H5Number::Int64,times.data());
 ins_times.assign(times.begin(),times.end());
 return "";
}


//opens the file of the computation `comp`, held in memory
void GenPerambulatorHandler::openGenFile(const GenPerambComputation& comp)
{
 if (genFile&&(genFileSrcTime==comp.src_time)&&(genFileSnkTime==comp.snk_time)&&(genFileInsTimes==comp.ins_times)){
    return;}                           // already open
 closeGenFile();                      // another pair: written (if modified) and released first
 const string name(getFileName(comp.src_time,comp.snk_time));
 const int ti=comp.src_time, tf=comp.snk_time;
 const vector<int> times(comp.ins_times);
     // a new PerambulatorH5File (all NaN), then the file on disk, if any, is checked and read.  The lambdas are
     // its callbacks: the first writes the attributes at every write, the second checks an existing file
 genFile.reset(new PerambulatorH5File(name,fileLayout(int(times.size())),
               [this,ti,tf,times](HDF5Handler& h5){writeFileAttributes(h5,ti,tf,times);}));
 bool found=genFile->load([this,ti,tf,&times,&name](HDF5Handler& h5){
               vector<int> filetimes;
               string problem=checkFile(h5,ti,tf,filetimes);
               if (problem.empty()&&(filetimes!=times)){
                  problem="its insertion times (dataset ins_times) are not those of this computation";}
               if (!problem.empty()){
                  errorLaph(make_str("the existing generalized perambulator file ",name," cannot be used: ",
                                     problem,"\nMove it away, or choose another <FileNameStub>"));}});
 genFileSrcTime=ti;
 genFileSnkTime=tf;
 genFileInsTimes=times;
 if (found){
    printLaph(make_strf("generalized perambulator file %s read: %lu of %lu records missing",name,
              (unsigned long)genFile->numMissingRecords(),(unsigned long)genFile->numRecords()));}
 else{
    printLaph(make_strf("generalized perambulator file %s is new (written at the first checkpoint)",name));}
}


//writes the open file if it was modified (a checkpoint)
double GenPerambulatorHandler::writeGenFile()
{
 if ((!genFile)||(!genFile->isModified())) return 0.0;
 StopWatch timer; timer.start();
 genFile->write();
 timer.stop();
 const double seconds=timer.getTimeInSeconds();
 printLaph(make_strf("generalized perambulator file %s written in %g seconds (%lu of %lu records missing)",
           genFile->getFileName(),seconds,(unsigned long)genFile->numMissingRecords(),
           (unsigned long)genFile->numRecords()));
 return seconds;
}


//writes the open file (if modified) and releases it
double GenPerambulatorHandler::closeGenFile()
{
 const double seconds=writeGenFile();
 genFile.reset();
 genFileSrcTime=-1;
 genFileSnkTime=-1;
 genFileInsTimes.clear();
 return seconds;
}


//the group (g, jt) of a record of the open file: its indices on the row axes that a record does not span
uint64_t GenPerambulatorHandler::genGroup(int gamma_index, int jt) const
{
 return uint64_t(gamma_index)*uint64_t(genFileInsTimes.size())+uint64_t(jt);
}


//the column (k, a, b) of a record, spins 1-based
uint64_t GenPerambulatorHandler::genColumn(int snk_spin, int srcev, int src_spin) const
{
 return (uint64_t(srcev)*4+uint64_t(snk_spin-1))*4+uint64_t(src_spin-1);
}


//the position of `ins_time` among the insertion times of the file of the pair (ReadOnly mode); the file is
//checked once
int GenPerambulatorHandler::insertionTimeIndex(int src_time, int snk_time, int ins_time) const
{
 const pair<int,int> key(src_time,snk_time);
 map<pair<int,int>,vector<int>>::const_iterator it=checkedFiles.find(key);
 if (it==checkedFiles.end()){
    const string name(getFileName(src_time,snk_time));
    if (!fileExists(name)){
       errorLaph(make_str("generalized perambulator file ",name," not found"));}
    HDF5Handler h5(name,HDF5Handler::Mode::ReadOnly,HDF5Handler::Sharing::Primary);
    vector<int> times;
    string problem=checkFile(h5,src_time,snk_time,times);
    const string dset(LaphH5Layout::datasetName(LaphH5Kind::GenPerambulators));
    if (problem.empty()){
       PerambulatorH5File::Layout layout(fileLayout(int(times.size())));
       vector<uint64_t> dims(layout.rowDims);
       dims.insert(dims.end(),layout.colDims.begin(),layout.colDims.end());
       if ((!h5.hasObject(dset))||(h5.getDims(dset)!=dims)){
          problem="its dataset genperamb does not have the shape of this handler";}}
    if (!problem.empty()){
       errorLaph(make_str("the generalized perambulator file ",name," cannot be used: ",problem));}
    it=checkedFiles.insert(make_pair(key,times)).first;}
 const vector<int>& times(it->second);
 vector<int>::const_iterator pos=std::find(times.begin(),times.end(),ins_time);
 return (pos==times.end())?-1:int(pos-times.begin());
}


//reads a block of genperamb of the file of the pair (ReadOnly mode) on the primary rank, broadcast
vector<complex<double>> GenPerambulatorHandler::readFileBlock(int src_time, int snk_time,
                                                              const vector<uint64_t>& offset,
                                                              const vector<uint64_t>& count) const
{
 HDF5Handler h5(getFileName(src_time,snk_time),HDF5Handler::Mode::ReadOnly,HDF5Handler::Sharing::Primary);
 H5Block block;
 block.offset=offset;
 block.count=count;
 vector<complex<double>> numbers(block.numElements());
 h5.readBlock(LaphH5Layout::datasetName(LaphH5Kind::GenPerambulators),H5Number::Complex128,block,numbers.data());
 return numbers;
}


 // ************************************************************************************


//creates QUDA's multigrid preconditioner (newMultigridQuda) for the GCR_MULTIGRID solver; returns true if successful, false if a different solver was specified;
//throws an error unless in Compute mode, if the class is uninitialized, or if the multigrid parameters are not configured
bool GenPerambulatorHandler::setUpPreconditioning(QudaInvertParam& invParam)
{
 if (mode!=Compute){
    errorLaph("Cannot setUpPreconditioning in GenPerambulatorHandler unless in compute mode");}
 if (!isInfoSet()){
    errorLaph("Cannot setUpPreconditioning in GenPerambulatorHandler unless info is set");}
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

    //  Generalized perambulator computation: for each computation (t_i, t_f,
    //  insertion times, source eigvec set) do the sink-leg inversions from t_f
    //  (if needed), the source-leg inversions from t_i, and the contractions
    //  on the insertion time slices for all the Dirac matrices (all 16 by default)
    //  and all the momenta of the current (phase exp(-i q.x) at the insertion site).


//executes the full generalized perambulator computation for all entries in the computation set;
//prints the largest |M x - source| of each solution if `extra_soln_check`, the matrix elements if
//`print_coeffs`, and QUDA's `gflops` value (a GFLOP count, not a rate) if `report_gflops`
void GenPerambulatorHandler::computeGenPerambulators(bool extra_soln_check, bool print_coeffs,
                                                     bool report_gflops)
{

 //// Check correct initialization ////

 if ((!isInfoSet())||(invertPtr==0)||(mode!=Compute)){
    errorLaph(make_str("cannot computeGenPerambulators in GenPerambulatorHandler until info ",
              "and inverter set and in compute mode"));}
     // the ordinary perambulators are always computed together with the generalized
     // ones, so their output files must have been given
 if (perambPtr==0){
    errorLaph(make_str("cannot computeGenPerambulators in GenPerambulatorHandler until the ordinary ",
              "perambulator files are set with setPerambulatorFileList"));}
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

    // momentum phase tables exp(-i q.x) for the sites of this rank (they depend only on the
    // lattice layout and the momenta, so they are built once for all computations);
    // std::unique_ptr::reset(p) takes ownership of the new object (and would delete an old one)
 rolex.reset(); rolex.start();
 momPhases.reset(new InsertionMomentumPhases(insMomenta));
 rolex.stop();
 printLaph(make_strf("Momentum phase tables for %d momenta of the current set up in %g seconds",
           int(insMomenta.size()),rolex.getTimeInSeconds()));

#ifdef USE_CUBLAS_CONTRACTION
    // GPU contraction: binds to QUDA's GPU of this rank and creates the cuBLAS handle; the
    // sink-leg slices and the phase tables are copied to the GPU later, when they exist
 gpuContract.reset(new GpuGenPerambContraction());
 printLaph(make_strf("Generalized perambulator contraction on the GPU with cuBLAS (rank 0: device %d, %s)",
           gpuContract->getDevice(),gpuContract->getDeviceName()));
#else
 printLaph("Generalized perambulator contraction on the host CPU (host CBLAS zgemm)");
#endif
 printLaph(make_strf("Host threading: %s",hostThreadingInfo()));

 GenTimers timers;
 int count=0;
 int ncomp=genComps.computations.size();
 cachedSinkTime=-1; cachedInsTimes.clear(); sinkSlices.clear();
 perambWritten.clear();   // no ordinary perambulator written yet in this run

 //// Loop over the different generalized perambulator computations ////

 for (list<GenPerambComputation>::const_iterator it=genComps.computations.begin();
      it!=genComps.computations.end();count++,it++){
    printLaph("\n\n *************************************************************");
    printLaph(make_strf(" *\n *  Now starting computation %d (with %d as last):",
               count,ncomp-1));
    printLaph(" *");
    printLaph(" *************************************************************");

    computeGenPerambulators(*it,evList,print_coeffs,extra_soln_check,report_gflops,timers);
    }

    // the files are complete up to their last checkpoint: release them (any one modified since is written)
 timers.write+=closeGenFile();
 timers.perambwrite+=perambPtr->closeAllFiles();

    // release the sink-leg cache, the phase tables and the bookkeeping of this run
 cachedSinkTime=-1; cachedInsTimes.clear(); sinkSlices.clear();
 momPhases.reset();
 perambWritten.clear();
#ifdef USE_CUBLAS_CONTRACTION
 gpuContract.reset();    // frees all GPU memory of the contraction (QUDA can use it again)
#endif

    // spread of the contraction work over the MPI ranks: the times printed below are those
    // of rank 0, but the insertion slices live only on the ranks that own them.  A large
    // difference between min and max means unequal work (e.g. a decomposition in the time
    // direction); the idle ranks then wait in the MPI sum.  Collective: all ranks call it.
 double contractmin,contractmax,zgemmmin,zgemmmax,reducemin,reducemax;
 minMaxOverRanks(timers.contract,contractmin,contractmax);
 minMaxOverRanks(timers.parts.zgemm,zgemmmin,zgemmmax);
 minMaxOverRanks(timers.reduce,reducemin,reducemax);

 //// Info print to stdout ////

 totaltime.stop();
 printLaph("\n\n");
 printLaph("computeGenPerambulators: ran successfully");
 printLaph(make_str("                       Total time = ",totaltime.getTimeInSeconds()," seconds"));
 printLaph(make_str(" Time to load gauge configuration = ",grtime," seconds"));
 printLaph(make_str("            LapH eigvec read time = ",evreadtime," seconds"));
 if (quda_inv_param.dslash_type == QUDA_CLOVER_WILSON_DSLASH){
    printLaph(make_str("       Time to set up clover term = ",clovertime," seconds"));}
 printLaph(make_str("         Total source set up time = ",timers.makesrc," seconds"));
 if (precond){
    printLaph(make_str("     Inverter preconditioner time = ",precondtime," seconds"));}
 printLaph(make_str("           Total time in inverter = ",timers.inv," seconds"));
 printLaph(make_str("  Time slice extraction time      = ",timers.extract," seconds"));
 printLaph(make_str("  Contraction time (phases, zgemm, projection on the G's) = ",timers.contract," seconds"));
 printLaph(make_str("      phase multiplication        = ",timers.parts.phase," seconds"));
     // achieved speed of the matrix products: flops / seconds, in units of 10^9 flop/s
 double zgemmrate=(timers.parts.zgemm>0.0)?(timers.parts.zgemm_flops/timers.parts.zgemm/1.0e9):0.0;
 printLaph(make_strf("      zgemm                       = %g seconds (%g Tflop, %g Gflop/s)",
           timers.parts.zgemm,timers.parts.zgemm_flops/1.0e12,zgemmrate));
 printLaph(make_str("      projection on the G's       = ",timers.parts.project," seconds"));
#ifdef USE_CUBLAS_CONTRACTION
 printLaph(make_str("      host <-> GPU copies         = ",timers.parts.transfer," seconds"));
#endif
 printLaph(make_strf("      over the ranks: contraction min %g / max %g s, zgemm min %g / max %g s,"
           " MPI sum min %g / max %g s",contractmin,contractmax,zgemmmin,zgemmmax,reducemin,reducemax));
 printLaph(make_str("  Sum over the MPI ranks time     = ",timers.reduce," seconds"));
 printLaph(make_str("          Total file writing time = ",timers.write," seconds"));
 printLaph(" Ordinary perambulators (computed alongside, same inversions):");
 printLaph(make_str("Projection onto LapH eigvecs time = ",timers.evproj," seconds"));
 printLaph(make_str("          Total file writing time = ",timers.perambwrite," seconds\n\n"));
}


//inverts the first `nSinks` sources of `srcBatchData` into `sinkBatchData`, with the
//multi-source (invertMultiSrcQuda) or single-source (invertQuda) inverter;
//converged[i] is set to true for the solutions that can be used
void GenPerambulatorHandler::solveBatch(vector<LattField>& srcBatchData, vector<LattField>& sinkBatchData,
                                        int nSinks, bool extra_soln_check, bool report_gflops,
                                        vector<bool>& converged, GenTimers& timers)
{
 converged.assign(nSinks,false);
 if (nSinks<=0) return;
 StopWatch bulova;

 if (genComps.useMultiSrcInverter){

    // Multi-source inversion (duplicated from PerambulatorHandler::computePerambulatorsMS) //

    vector<void*> sinkList(nSinks);
    vector<void*> srcList(nSinks);
    for (int iSink=0;iSink<nSinks;++iSink){
       sinkList[iSink] = (void*)(sinkBatchData[iSink].getDataPtr());
       srcList[iSink] = (void*)(srcBatchData[iSink].getDataPtr());}
    bulova.start();
    quda_inv_param.num_src=nSinks;

    //
    // ! -> where the inversion is actually performed: call to QUDA solver invertMultiSrcQuda
    //
    invertMultiSrcQuda(sinkList.data(), srcList.data(), &quda_inv_param);

    bulova.stop();
    double addinvtime=bulova.getTimeInSeconds();
    timers.inv+=addinvtime;
    printLaph(make_strf("Inversions done:  number of iterations = %d",quda_inv_param.iter));
    printLaph(make_str(" Time for ",nSinks," inversions was ",addinvtime," seconds"));
    if (report_gflops) printLaph(make_strf("Multi-source inversion speed was %g gflops",quda_inv_param.gflops));
    bool somefail=false;
    if (!((quda_inv_param.iter>0)&&(quda_inv_param.iter<int(invertPtr->getMaxIterations())))){
       printLaph("\n\nSome inversions in this batch FAILED to converge before max iteration reached");
       somefail=true;}
    for (int iSink=0;iSink<nSinks;++iSink){
       printLaph(make_strf(" Residual for src %d = %g",iSink,quda_inv_param.true_res[iSink]));
       if ((somefail)&&(quda_inv_param.true_res[iSink]>quda_inv_param.tol)){
          printLaph("    This inversion failed to reach required tolerance");}
       else{
          converged[iSink]=true;}}}

 else{

    // Single-source inversions (duplicated from PerambulatorHandler::computePerambulatorsSS) //

    quda_inv_param.num_src=1;
    for (int iSink=0;iSink<nSinks;++iSink){
       void *spinor_src = (void*)(srcBatchData[iSink].getDataPtr());
       void *spinor_snk = (void*)(sinkBatchData[iSink].getDataPtr());
       bulova.reset(); bulova.start();

       //
       // ! -> where the inversion is actually performed: call to QUDA solver invertQuda
       //
       invertQuda(spinor_snk, spinor_src, &quda_inv_param);

       bulova.stop();
       double addinvtime=bulova.getTimeInSeconds();
       timers.inv+=addinvtime;
       printLaph(make_strf("Inversion done:  number of iterations = %d",quda_inv_param.iter));
       printLaph(make_strf(" Residual = %g",quda_inv_param.true_res[0]));
       printLaph(make_str("  Inversion time was ",addinvtime," seconds"));
       if (report_gflops) printLaph(make_strf("Inversion speed was %g gflops",quda_inv_param.gflops));
       bool success=((quda_inv_param.iter>0)&&(quda_inv_param.iter<int(invertPtr->getMaxIterations())));
       if (quda_inv_param.true_res[0]>quda_inv_param.tol){
          printLaph("Inverter failed to reach required tolerance");}
       if (success){
          converged[iSink]=true;}
       else{
          printLaph("\n\nInversion FAILED to converge before max iteration reached");}}}

    // additional checks of the solutions

 if (extra_soln_check){
    for (int iSink=0;iSink<nSinks;++iSink){
       if (!converged[iSink]) continue;
       printLaph("Performing additional check on solution using quda::MatQuda");
       LattField sol_check(FieldSiteType::ColorSpinVector);
       void *sol_checkptr=sol_check.getDataPtr();
       MatQuda(sol_checkptr,(void*)(sinkBatchData[iSink].getDataPtr()),&quda_inv_param);
       LaphEnv::compare_latt_fields(sol_check,srcBatchData[iSink]);}}
}


//returns true if the sink-leg cache holds sink time `snk_time` and all times in `ins_times`
bool GenPerambulatorHandler::sinkLegCached(int snk_time, const vector<int>& ins_times) const
{
 if (snk_time!=cachedSinkTime) return false;
 for (uint k=0;k<ins_times.size();++k){
    if (!std::binary_search(cachedInsTimes.begin(),cachedInsTimes.end(),ins_times[k])) return false;}
 return true;
}


//computes the sink leg for sink time `snk_time`: all 4*nev inversions from t_f, keeping
//only the insertion time slices `ins_times` owned by this rank (in `sinkSlices`); the same
//solutions are also written as ordinary perambulators with source time t_f (if still needed)
void GenPerambulatorHandler::computeSinkLeg(int snk_time, const vector<int>& ins_times,
                                            const vector<void*>& evList, bool extra_soln_check,
                                            bool report_gflops, bool print_coeffs, GenTimers& timers)
{
 printLaph("\n Computing the sink leg (4*nev inversions from the sink time)");
 printLaph(make_strf(" Sink time = %d",snk_time));

     // discard any previous cache (and its GPU copies: sink-leg slices and phase tables)
 cachedSinkTime=-1; cachedInsTimes.clear(); sinkSlices.clear();
#ifdef USE_CUBLAS_CONTRACTION
 if (gpuContract) gpuContract->clearSinkLeg();
#endif

 const int Nspin=4;
 int nEigs = qSmearPtr->getNumberOfLaplacianEigenvectors();
 int Na = Nspin*nEigs;
 int tstride=LayoutInfo::getRankLattExtents()[0]*LayoutInfo::getRankLattExtents()[1]
            *LayoutInfo::getRankLattExtents()[2];
 size_t L = size_t(FieldNspin*FieldNcolor)*size_t(tstride);
 int mytmin=LayoutInfo::getMyCommCoords()[3]*LayoutInfo::getRankLattExtents()[3];
 int mytmax=mytmin+LayoutInfo::getRankLattExtents()[3]-1;

     // allocate the slices owned by this rank
 try{
    for (uint k=0;k<ins_times.size();++k){
       int tg=ins_times[k];
       if ((tg>=mytmin)&&(tg<=mytmax)){
          sinkSlices[tg].assign(L*size_t(Na),dcmplx(0.0,0.0));}}}
 catch(const std::exception& xp){
    errorLaph(make_strf("allocation problem for the sink-leg slices in GenPerambulatorHandler: %s",xp.what()));}
 double locmem=16.0*double(L)*double(Na)*double(sinkSlices.size())/1.0e9;
 printLaph(make_strf(" Sink-leg slice memory on this rank = %g GB",locmem));

     // batched inversions of the sources gamma_4 (v_n(t_f) (x) e_s)
 uint nBatch=genComps.nSinkLaphBatch;
 vector<LattField> srcBatchData(nBatch,FieldSiteType::ColorSpinVector);
 vector<LattField> sinkBatchData(nBatch,FieldSiteType::ColorSpinVector);
 vector<int> batchInds(nBatch);
 vector<bool> converged;
 StopWatch bulova;
 int iBatch=0;
 for (int a=0;a<Na;++a){            // column index a = (spin-1)*nEigs + n
    int spin=a/nEigs+1;
    int n=a%nEigs;
    bulova.reset(); bulova.start();
    make_source(srcBatchData[iBatch],evList[n],snk_time,spin);
    bulova.stop();
    timers.makesrc+=bulova.getTimeInSeconds();
    batchInds[iBatch]=a;
    iBatch++;
    if ((iBatch==int(nBatch))||(a==(Na-1))){
       printLaph(make_strf("\nSink-leg batch ending with source number %d (with %d as last)",a,Na-1));
       solveBatch(srcBatchData,sinkBatchData,iBatch,extra_soln_check,report_gflops,converged,timers);
       bulova.reset(); bulova.start();
       for (int i=0;i<iBatch;++i){
          if (!converged[i]){
             errorLaph(make_strf("Sink-leg inversion (sink time %d, spin %d, eigvec %d) failed to converge:"
                       " generalized perambulators cannot be computed",
                       snk_time,batchInds[i]/nEigs+1,batchInds[i]%nEigs));}
             // keep the slice of every kept insertion time, spin-split: solution a occupies
             // the L = 12V numbers starting at a*L, ordered [spin][site][color], i.e. the
             // columns 4a .. 4a+3 of the (3V) x (4*Na) matrix used by the contraction
          for (map<int,vector<dcmplx>>::iterator st=sinkSlices.begin();st!=sinkSlices.end();++st){
             extractTimeSliceSpinSplit(st->second.data()+size_t(batchInds[i])*L,sinkBatchData[i],
                                       st->first-mytmin);}}
       bulova.stop();
       timers.extract+=bulova.getTimeInSeconds();

          // By-product: the sink-leg source gamma_4 (v_n(t_f) (x) e_spin) is exactly the
          // source PerambulatorHandler uses for source time t_f, eigvec n, spin `spin`, so
          // each (full, 4D) solution also gives the ordinary perambulator tau(t',t_f) for
          // all t'.  Collect the solutions whose records are still needed (all of them
          // converged, see the check above) and project/write them; no extra inversion.
       vector<const LattField*> psols;   // pointers to the solutions to project
       vector<int> pspins, pevs;         // their source spin and source eigvec index
       for (int i=0;i<iBatch;++i){
          int pspin=batchInds[i]/nEigs+1;   // column a = (spin-1)*nEigs + n
          int pev=batchInds[i]%nEigs;
          if (perambulatorNeeded(snk_time,pspin,pev)){
             psols.push_back(&sinkBatchData[i]);
             pspins.push_back(pspin);
             pevs.push_back(pev);}}
       if (!psols.empty()){
          projectAndWritePerambulators(snk_time,psols,pspins,pevs,evList,print_coeffs,timers);}
       iBatch=0;}}

#ifdef USE_CUBLAS_CONTRACTION
     // copy the complete sink-leg slices of this rank to the GPU, where they stay for all
     // the contractions with this sink leg (the host copies are kept as well)
 if (gpuContract){
    bulova.reset(); bulova.start();
    for (map<int,vector<dcmplx>>::const_iterator st=sinkSlices.begin();st!=sinkSlices.end();++st){
       gpuContract->uploadSinkSlice(st->first,st->second.data(),st->second.size());}
    bulova.stop();
       // a cost of the GPU contraction: counted in its total and in its copy time
    timers.contract+=bulova.getTimeInSeconds();
    timers.parts.transfer+=bulova.getTimeInSeconds();
       // (the phase tables were freed with the previous sink leg, so residentBytes() is the
       // sink leg alone here; the tables are added at the first contraction of each slice)
    printLaph(make_strf(" Sink-leg slices copied to the GPU in %g seconds (%g GB on the GPU of rank 0;"
              " the phase tables follow at the first contraction)",bulova.getTimeInSeconds(),
              gpuContract->residentBytes()/1.0e9));}
#endif

 cachedSinkTime=snk_time;
 cachedInsTimes=ins_times;
 std::sort(cachedInsTimes.begin(),cachedInsTimes.end());

     // checkpoint of the ordinary perambulators of source time t_f written by the sink leg
 timers.perambwrite+=perambPtr->writeFile(snk_time);
 printLaph(" Sink leg done and cached");
}


    //  do the source-leg inversions for one computation (all source spins,
    //  source eigvec indices, all by default), contract with the sink leg and write
    //  the generalized perambulators; project the same solutions onto the LapH
    //  eigenvectors and write the ordinary perambulators (source time t_i)

//computes and writes the generalized and the ordinary perambulators for one computation `comp`;
//records already on file are skipped unless the file mode is overwrite
void GenPerambulatorHandler::computeGenPerambulators(const GenPerambComputation& comp,
                                                     const vector<void*>& evList, bool print_coeffs,
                                                     bool extra_soln_check, bool report_gflops,
                                                     GenTimers& timers)
{

 //// (1) Initialize variables, allocate space, print initial info ////

 printLaph("\nGeneralized (and ordinary) perambulator computation for one source time, one sink time,");
 printLaph(" one set of source eigvec indices beginning");
 printLaph(make_strf(" Source time = %d   Sink time = %d",comp.src_time,comp.snk_time));

 const int Nspin=4;
 int nGammas=gammaNames.size();
 uint nBatch=genComps.nSinkLaphBatch;
 vector<LattField> srcBatchData(nBatch,FieldSiteType::ColorSpinVector);
 vector<LattField> sinkBatchData(nBatch,FieldSiteType::ColorSpinVector);
 vector<int> batchInds(nBatch);
     // what each source of the current batch still needs (at least one of the two is
     // true, otherwise the source is not put in the batch):
     //   batchGenNeeded[i]    -> generalized perambulator records (contractAndWrite)
     //   batchPerambNeeded[i] -> ordinary perambulator records (projectAndWritePerambulators)
 vector<bool> batchGenNeeded(nBatch,false);
 vector<bool> batchPerambNeeded(nBatch,false);
 vector<bool> converged;
 StopWatch bulova;
 int ninv=comp.src_lapheigvec_indices.size();

 //// (2) The file of this pair, then the loop over the source spin ////

     // the HDF5 file of the pair (t_i, t_f), held in memory: read back if it exists (its records are not
     // recomputed unless the file mode is overwrite), all NaN otherwise.  The ordinary perambulators go into
     // the file of t_i, addressed by its source time in perambulatorNeeded/projectAndWritePerambulators
 bulova.reset(); bulova.start();
 openGenFile(comp);
 bulova.stop();
 timers.write+=bulova.getTimeInSeconds();

 for (int srcspin=1;srcspin<=Nspin;++srcspin){

  int invcount=0;
  int iBatch=0;

  // Loop over the laph eigenvector indices //

  for (set<int>::const_iterator vt=comp.src_lapheigvec_indices.begin();
       vt!=comp.src_lapheigvec_indices.end();++vt,++invcount){

   // Check which records of this source are already on file to avoid recomputation //

    int srcev_ind=*vt;
    printLaph(make_strf("\nStarting source number %d (with %d as last) with source spin %d",
              invcount,ninv-1,srcspin));

       // (a) generalized perambulators: are all records (snk spin, ins time, gamma) there?  (a lookup in the
       //     table of missing records of the file held in memory, the same on all ranks: no communication)
    bool gendone=true;
    for (uint jt=0;(jt<comp.ins_times.size())&&gendone;++jt)
    for (int snkspin=1;(snkspin<=Nspin)&&gendone;++snkspin)
    for (int g=0;(g<nGammas)&&gendone;++g){
       if (genFile->isRecordMissing(genGroup(g,int(jt)),genColumn(snkspin,srcev_ind,srcspin))){
          gendone=false;}}
    bool genNeeded=(fPtr->isModeOverwrite())||(!gendone);

       // the sink leg is computed only when (and if) generalized records are needed;
       // it is done BEFORE the check (b) below because, if t_i == t_f, the sink leg
       // itself writes the ordinary perambulators of this source (source time t_f).
       // It keeps the time slices of ALL computations with this sink time (union set up
       // in setComputationSet), so that the following computations with the same sink
       // time find it in the cache; if that union is missing (it should not be), only the
       // times of this computation are kept.
    if ((genNeeded)&&(!sinkLegCached(comp.snk_time,comp.ins_times))){
       map<int,vector<int>>::const_iterator su=sinkLegInsTimes.find(comp.snk_time);
       const vector<int>& legtimes=(su!=sinkLegInsTimes.end())?(su->second):(comp.ins_times);
       computeSinkLeg(comp.snk_time,legtimes,evList,extra_soln_check,report_gflops,
                      print_coeffs,timers);}

       // (b) ordinary perambulators of the same source (t_i, srcspin, srcev_ind)
    bool perambNeeded=perambulatorNeeded(comp.src_time,srcspin,srcev_ind);

    if ((!genNeeded)&&(!perambNeeded)){
       printLaph("warning: these generalized and ordinary perambulators already computed...");
       printLaph("  skip re-computing (on file and fileMode not overwrite, or already done in this run)");}
    else{

          // tell what this inversion is for, when only one kind of output is needed
       if (!genNeeded){
          printLaph(" generalized perambulators of this source already on file: inverting for the ordinary perambulators only");}
       if (!perambNeeded){
          printLaph(" ordinary perambulators of this source already done: inverting for the generalized perambulators only");}

          //  initialize source (include gamma_4) in Dirac-Pauli basis: this is the same
          //  source as in PerambulatorHandler, so the solution serves both purposes
       bulova.reset(); bulova.start();
       make_source(srcBatchData[iBatch],evList[srcev_ind],comp.src_time,srcspin);
       bulova.stop();
       double addsrctime=bulova.getTimeInSeconds();
       printLaph(make_str(" fermion source set up in Dirac-Pauli basis in ",addsrctime," seconds"));
       timers.makesrc+=addsrctime;
       batchInds[iBatch]=srcev_ind;
       batchGenNeeded[iBatch]=genNeeded;
       batchPerambNeeded[iBatch]=perambNeeded;
       iBatch++;}

    //// (3) Invert the batch, then use the solutions twice ////

    if ((iBatch==int(nBatch))||((invcount==(ninv-1))&&(iBatch>0))){
       solveBatch(srcBatchData,sinkBatchData,iBatch,extra_soln_check,report_gflops,converged,timers);

          // split the converged solutions according to what they are needed for
          // (a solution can be in both lists: the pointers refer to the same field).
          // For the ordinary perambulators the need is checked again: if t_i == t_f, a
          // sink leg computed after this source entered the batch may have written them.
       vector<const LattField*> genSolutions, perambSolutions;
       vector<int> genInds, perambInds;
       for (int i=0;i<iBatch;++i){
          if (!converged[i]){
             printLaph(make_strf("Source-leg solution for eigvec %d NOT WRITTEN to file",batchInds[i]));
             continue;}
          if (batchGenNeeded[i]){
             genSolutions.push_back(&sinkBatchData[i]);
             genInds.push_back(batchInds[i]);}
          if ((batchPerambNeeded[i])&&(perambulatorNeeded(comp.src_time,srcspin,batchInds[i]))){
             perambSolutions.push_back(&sinkBatchData[i]);
             perambInds.push_back(batchInds[i]);}}

          // (3a) generalized perambulators: contract with the sink leg on the insertion slices,
          //      for all Dirac matrices and all momenta of the current
       if (!genSolutions.empty()){
          contractAndWrite(comp,srcspin,genSolutions,genInds,print_coeffs,timers);}

          // (3b) ordinary perambulators: project the same solutions on the LapH eigenvectors
          //      of all time slices (all solutions of this batch have source spin srcspin)
       if (!perambSolutions.empty()){
          vector<int> perambSpins(perambSolutions.size(),srcspin);
          projectAndWritePerambulators(comp.src_time,perambSolutions,perambSpins,perambInds,
                                       evList,print_coeffs,timers);}
       iBatch=0;}   // batch end
    }   // src_ind loop end

     // checkpoint: the generalized and the ordinary perambulator files of this computation are
     // written (atomically, if modified), so that a job that stops later loses at most this
     // source spin
  timers.write+=writeGenFile();
  timers.perambwrite+=perambPtr->writeFile(comp.src_time);
  }     // src_spin loop end

     // the generalized file of this pair is complete (up to what this run computes): released, so that
     // the memory is free for the next computation
 timers.write+=closeGenFile();
}


//contracts the source-leg `solutions` (source spin `srcspin`, eigvec indices `srcev_inds`) with
//the cached sink leg on all insertion times of `comp`, for all Dirac matrices and all momenta of
//the current, sums over the MPI ranks, and writes the records [J_G(t_f,t,t_i;q) gamma_4]_{a b}^{n k}
//(one record per (a, t, k, G) holding all momenta, entry iq*nev + n) to the currently open file
void GenPerambulatorHandler::contractAndWrite(const GenPerambComputation& comp, int srcspin,
                                              const vector<const LattField*>& solutions,
                                              const vector<int>& srcev_inds, bool print_coeffs,
                                              GenTimers& timers)
{
 if (!momPhases){     // a std::unique_ptr converts to false when it owns nothing
    errorLaph("GenPerambulatorHandler::contractAndWrite: the momentum phase tables are not set up");}
 if (!genFile){       // opened by computeGenPerambulators(comp,...)
    errorLaph("GenPerambulatorHandler::contractAndWrite: no generalized perambulator file is open");}
#ifdef USE_CUBLAS_CONTRACTION
 if (!gpuContract){   // created in computeGenPerambulators(), like momPhases
    errorLaph("GenPerambulatorHandler::contractAndWrite: the GPU contraction is not set up");}
#endif

 //// (1) Sizes, factors and buffers ////

 const int Nspin=4;
 const int nsc=FieldNspin*FieldNcolor;     // 12 complex numbers per site, ordered [spin][color]
 int nEigs = qSmearPtr->getNumberOfLaplacianEigenvectors();
 int Na = Nspin*nEigs;                     // sink-leg solutions a = (spin-1)*nEigs + n
 int nb = solutions.size();                // source-leg solutions b of this batch
 int nGammas = gammaNames.size();
 int nMoms = insMomenta.size();
 int nT = comp.ins_times.size();
 int V=LayoutInfo::getRankLattExtents()[0]*LayoutInfo::getRankLattExtents()[1]
      *LayoutInfo::getRankLattExtents()[2];   // sites of one local time slice
 size_t L = size_t(nsc)*size_t(V);         // complex numbers of one solution on one slice
 int mytmin=LayoutInfo::getMyCommCoords()[3]*LayoutInfo::getRankLattExtents()[3];
 int mytmax=mytmin+LayoutInfo::getRankLattExtents()[3]-1;
 double soln_rescale=qactionPtr->getSolutionRescaleFactor();
 double scale=soln_rescale*soln_rescale;   // one factor r for each of the two solves

     // P*Gamma_g, where P = gamma_5 (DP) swaps spin rows 0<->2 and 1<->3, kept as its
     // non-zero entries (4 for each of the 16 default matrices) for the projection of the
     // spin-resolved sums onto the G's
 vector<SpinMatrixEntries> PG;
 PG.reserve(nGammas);
 for (int g=0;g<nGammas;++g){
    SpinMatrix m(16);
    for (int r=0;r<4;++r)
    for (int c=0;c<4;++c){
       m[4*r+c]=gammaMats[g][4*(r^2)+c];}
    PG.push_back(SpinMatrixEntries(m));}

     // for every insertion slice of this rank: the spatial index of the site at each
     // position of the extraction order (needed for the phases; same for all chunks)
 map<int,vector<int>> sliceSites;
 for (int jt=0;jt<nT;++jt){
    int tg=comp.ins_times[jt];
    if ((tg>=mytmin)&&(tg<=mytmax)){
       sliceSites[tg]=momPhases->sliceSpatialIndices(tg-mytmin);}}

     // The batch is contracted in column chunks of nbc solutions, so that the result buffer
     //    res[ jt*tblk + (g*nMoms + iq)*blk + b*Na + a ],   blk = Na*nbk,  tblk = nGammas*nMoms*blk,
     // i.e. one column-major Na x nbk block per (insertion time, G, momentum), stays below
     // maxContractionBufferBytes.  The chunks run over the SOLUTIONS (not over the times), so
     // that all ranks work on their own slices at the same time, and every chunk gives
     // complete records (all times, G's and momenta of its solutions).
 int nbc=contractionColumnChunk(nT,nb);
 vector<dcmplx> res(size_t(nT)*size_t(nGammas)*size_t(nMoms)*size_t(Na)*size_t(nbc));
 vector<dcmplx> Fslice(L*size_t(nbc));     // spin-split source-leg slices of one chunk
 vector<dcmplx> workF, workD, workPh;      // workspaces of contractTimeSliceAllMomenta (host path)
 vector<dcmplx> rec;                       // one record: nMoms*nEigs numbers
 double extracttime=0.0, contracttime=0.0, reducetime=0.0, otime=0.0;
 const bool overwrite=fPtr->isModeOverwrite();   // records already on file are replaced only in overwrite mode
 int nstored=0, nkept=0;                         // records stored, records on file kept
 ContractionTimers parttimes;              // phase / zgemm / projection (/ copies) of this batch
 StopWatch bulova;
#ifdef USE_CUBLAS_CONTRACTION
     // GPU path: momenta per cuBLAS zgemm, such that the GPU work buffers stay below
     // maxDeviceContractionBytes (computed for the largest chunk, nbc solutions)
 int nQc=GpuGenPerambContraction::momentumChunk(V,Na,nbc,nMoms,maxDeviceContractionBytes);
#endif

 for (int b0=0;b0<nb;b0+=nbc){
    int nbk=std::min(nbc,nb-b0);            // solutions b0 .. b0+nbk-1 in this chunk
    size_t blk=size_t(Na)*size_t(nbk);
    size_t tblk=size_t(nGammas)*size_t(nMoms)*blk;
    size_t nres=size_t(nT)*tblk;
       // slices not on this rank contribute zero to the MPI sum
    std::fill(res.begin(),res.begin()+nres,dcmplx(0.0,0.0));

    //// (2) Contraction on the insertion slices of this rank ////

    for (int jt=0;jt<nT;++jt){
       int tg=comp.ins_times[jt];
       if ((tg<mytmin)||(tg>mytmax)) continue;          // slice not on this rank
       const vector<dcmplx>& Bslice(sinkSlices.at(tg));

          // source-leg slices, spin-split: solution b occupies columns 4b..4b+3
       bulova.reset(); bulova.start();
       for (int b=0;b<nbk;++b){
          extractTimeSliceSpinSplit(Fslice.data()+size_t(b)*L,*solutions[b0+b],tg-mytmin);}
       bulova.stop();
       extracttime+=bulova.getTimeInSeconds();

          // for every momentum: phase, spin-resolved zgemm, projection onto the G's
       bulova.reset(); bulova.start();
#ifdef USE_CUBLAS_CONTRACTION
          // GPU path: the sink leg of slice tg is already on the GPU (computeSinkLeg); its
          // phase table is copied there the first time the slice is contracted with this
          // sink leg (computeSinkLeg -> clearSinkLeg frees the tables of the previous one)
       if (!gpuContract->hasSlicePhases(tg)){
          gpuContract->setSlicePhases(tg,*momPhases,sliceSites.at(tg));}
       gpuContract->contract(tg,Na,Fslice.data(),nbk,V,nMoms,nQc,PG,
                             res.data()+size_t(jt)*tblk,&parttimes);
       (void)Bslice;   // the host copy of the sink leg is not used on this path
#else
          // host path: host CBLAS zgemm, one per momentum
       contractTimeSliceAllMomenta(Bslice.data(),Na,Fslice.data(),nbk,V,*momPhases,
                                   sliceSites.at(tg),PG,res.data()+size_t(jt)*tblk,
                                   workF,workD,workPh,&parttimes);
#endif
       bulova.stop();
       contracttime+=bulova.getTimeInSeconds();}

    //// (3) Sum over the spatial sites on all ranks (collective: every rank calls it) ////

    bulova.reset(); bulova.start();
    allreduceSumInPlace(res.data(),nres);
    bulova.stop();
    reducetime+=bulova.getTimeInSeconds();

    //// (4) Rearrange and store: one record per (sink spin, ins. time, source eigvec, G) ////
    //      rec[iq*nev + n] = r^2 eps_{a'} C_{G,q_iq}[(a'-1)*nev + n, b]   (a' = gamma_5 partner of a)
    //      = [J gamma_4]; stored in the file held in memory without the gamma_4 (sign of the source
    //      spin).  In protect mode a record already on file is kept (the same decision on all ranks:
    //      the table of missing records is the same everywhere)

    bulova.reset(); bulova.start();
    for (int b=0;b<nbk;++b){
       for (int jt=0;jt<nT;++jt){
          for (int g=0;g<nGammas;++g){
             const dcmplx* Cg=res.data()+size_t(jt)*tblk+size_t(g)*size_t(nMoms)*blk;   // block (jt, g, iq=0)
             for (int snkspin=1;snkspin<=Nspin;++snkspin){
                const uint64_t group=genGroup(g,jt), column=genColumn(snkspin,srcev_inds[b0+b],srcspin);
                if ((!overwrite)&&(!genFile->isRecordMissing(group,column))){
                   ++nkept; continue;}
                assembleGenPerambRecord(Cg,blk,nMoms,nEigs,b,snkspin,scale,rec);
                genFile->putRecord(group,column,rec.data(),LaphH5Layout::gamma4Sign(srcspin-1));
                ++nstored;
                if (print_coeffs){
                   printLaph(make_strf("srcev_index = %d, src spin = %d, snk spin = %d, ins time = %d, gamma = %s",
                             srcev_inds[b0+b],srcspin,snkspin,comp.ins_times[jt],gammaNames[g]));
                   for (int iq=0;iq<nMoms;++iq){
                      printLaph(make_strf(" momentum (%d,%d,%d):",insMomenta[iq].x,insMomenta[iq].y,insMomenta[iq].z));
                      for (int n=0;n<nEigs;n++){
                         const dcmplx z=rec[size_t(iq)*nEigs+n];
                         printLaph(make_strf("coef for eigenlevel %d = (%14.8f, %14.8f)",n,real(z),imag(z)));}}}}}}}
    bulova.stop();
    otime+=bulova.getTimeInSeconds();}

 timers.extract+=extracttime;
 timers.contract+=contracttime;
 timers.parts.add(parttimes);
 timers.reduce+=reducetime;
 timers.write+=otime;

 //// (5) Timing report of this batch ////
 //      the times of this batch alone, one part per line (the run totals accumulated in
 //      `timers` are printed at the end of computeGenPerambulators)

 printLaph(make_strf("  extraction of this batch (%d solutions, %d momenta, chunks of %d) took %g seconds",
           nb,nMoms,nbc,extracttime));
 printLaph(make_strf("  contraction of this batch (%d solutions, %d momenta, chunks of %d) took %g seconds",
           nb,nMoms,nbc,contracttime));
     // the parts of the contraction; zgemm speed = flops / seconds in units of 10^9 flop/s
     // (0 if no zgemm was timed, e.g. on a rank that owns none of the insertion slices)
 double batchrate=(parttimes.zgemm>0.0)?(parttimes.zgemm_flops/parttimes.zgemm/1.0e9):0.0;
 string partline=make_strf("    phases %g s, zgemm %g s (%g Gflop/s), projection on the G's %g s",
                           parttimes.phase,parttimes.zgemm,batchrate,parttimes.project);
#ifdef USE_CUBLAS_CONTRACTION
 partline+=make_strf(", host <-> GPU copies %g s",parttimes.transfer);
#endif
 printLaph(partline);
 printLaph(make_strf("  MPI sum of this batch (%d solutions, %d momenta, chunks of %d) took %g seconds",
           nb,nMoms,nbc,reducetime));
 printLaph(make_strf("  storing this batch in memory took %g seconds (%d records stored, %d already on file kept)",
           otime,nstored,nkept));
}


// ***************************************************************************

    //  Ordinary perambulators computed alongside the generalized ones.
    //
    //  The files are those of the internal PerambulatorHandler *perambPtr (Merge
    //  mode): one HDF5 file per source time, held in memory while it is computed
    //  (at most two: t_i of the source leg and t_f of the sink leg), accessed through
    //  its private functions putRecord, isSourceComplete, writeFile and closeAllFiles
    //  (allowed by the "friend class GenPerambulatorHandler" declaration in
    //  PerambulatorHandler).  Records and layout are exactly those of
    //  LAPH_QUARK_PERAMBULATORS: a record is (source time, source spin, source eigvec;
    //  sink spin, sink time), nev complex<double>, entry n = sink eigvec index, stored
    //  without the gamma_4 of the source.  Every access names the source time, so no
    //  "current file" has to be kept consistent between the two legs.


//returns true if the ordinary perambulator records of source (src_time, srcspin, srcev_ind)
//still have to be (re)written: false if already written in this run, true in overwrite mode,
//otherwise true if and only if at least one of its 4*T records is missing
bool GenPerambulatorHandler::perambulatorNeeded(int src_time, int srcspin, int srcev_ind)
{
     // already (re)written during this computeGenPerambulators() call: all its records
     // are on file and up to date (count() returns how many equal elements the set has)
 if (perambWritten.count(std::make_tuple(src_time,srcspin,srcev_ind))>0) return false;

     // overwrite mode (FileMode = overwrite in the perambulator FileListInfo):
     // recompute even if the records exist (but only once per run, see above)
 if (perambPtr->getFileListInfo().isModeOverwrite()) return true;

     // protect mode: needed if any record (sink spin, sink time) of this source is missing
     // in the file of src_time (read first if not yet held in memory; a new file has all
     // records missing)
 return !perambPtr->isSourceComplete(src_time,srcspin,srcev_ind);
}


//projects the solutions onto the LapH eigenvectors with QUDA laphSinkProject and writes the
//ordinary perambulator records [tau(t',src_time) gamma_4] of every solution (source spin
//srcspins[i], source eigvec srcev_inds[i]) for all sink times t' and sink spins; records already
//on file are kept unless the perambulator file list is in overwrite mode
void GenPerambulatorHandler::projectAndWritePerambulators(int src_time,
                                     const vector<const LattField*>& solutions,
                                     const vector<int>& srcspins,
                                     const vector<int>& srcev_inds,
                                     const vector<void*>& evList,
                                     bool print_coeffs, GenTimers& timers)
{
 int nSol=solutions.size();
 if (nSol==0) return;
 if ((int(srcspins.size())!=nSol)||(int(srcev_inds.size())!=nSol)){
    errorLaph("inconsistent argument sizes in GenPerambulatorHandler::projectAndWritePerambulators");}

 //// (1) Projection onto the LapH eigenvectors (same call as in PerambulatorHandler) ////

 StopWatch bulova; bulova.start();
 const int Nspin=4;
 int Textent=uPtr->getTimeExtent();
 int nEigs=qSmearPtr->getNumberOfLaplacianEigenvectors();
 double soln_rescale=qactionPtr->getSolutionRescaleFactor();   // same QUDA normalization factor r

     // QUDA wants an array of untyped host pointers (void**) to the quark fields.
     // laphSinkProject only reads them, so dropping the "const" here is safe.
 vector<void*> solList(nSol);
 for (int i=0;i<nSol;++i){
    solList[i]=(void*)(solutions[i]->getDataConstPtr());}
 void** sols_ptr=solList.data();
 void** evs_ptr=(void**)evList.data();

     // Result array.  Array is column-major (the FIRST index runs fastest), so
     // qudaRes(spin,t,n,i) is stored at offset ((i*nEigs+n)*Textent+t)*4+spin: this is
     // exactly the [quark i][eigvec n][time t][spin] ordering in which laphSinkProject
     // writes its output (it always uses 4 spin components).
 Array<dcmplx> qudaRes(Nspin,Textent,nEigs,nSol);
 __complex__ double* qudaResPtr=(__complex__ double*)(&qudaRes(0,0,0,0));
 int nSinksBatch=std::min(nSol,int(genComps.nSinkQudaBatch));   // solutions per GPU tile

 printLaph(make_strf(" projecting %d solutions onto LapH eigenvectors (ordinary perambulators, source time %d)",
           nSol,src_time));

 //
 // ! -> call to QUDA laphSinkProject: for every solution i, eigenvector n, time t (global)
 //      and spin a it computes  sum_{x in slice t} sum_color conj(v_n(x)) solution_i(x)_a
 //      (summed over all MPI ranks).  Collective: called identically on all ranks.
 //
 laphSinkProject(qudaResPtr,sols_ptr,nSol,nSinksBatch,evs_ptr,nEigs,
                 genComps.nEigQudaBatch,&quda_inv_param,LayoutInfo::getRankLattExtents().data());

 bulova.stop();
 double addevprojtime=bulova.getTimeInSeconds();
 printLaph(make_str(" this batch of projections onto Laph evs took ",addevprojtime," seconds"));
 timers.evproj+=addevprojtime;

 //// (2) Rearrange the data and write the records ////

 bulova.reset(); bulova.start();
 bool overwrite=perambPtr->getFileListInfo().isModeOverwrite();
 int nwritten=0, nkept=0;
 for (int i=0;i<nSol;++i){
    for (int t=0;t<Textent;++t){
       for (int iSpin=0;iSpin<Nspin;++iSpin){
             // in protect mode a record on file is kept (the same decision on all ranks:
             // the table of missing records is the same everywhere)
          if ((!overwrite)&&(perambPtr->isRecordOnFile(src_time,t,iSpin+1,srcev_inds[i],srcspins[i]))){
             nkept++; continue;}
             // rec[n] = r * <v_n(t) | solution_i(t)>_{spin a}  =  [tau(t,src_time) gamma_4]_{a b}^{n k}
          vector<dcmplx> quark_sink(nEigs);
          for (int iEv=0;iEv<nEigs;++iEv){
             quark_sink[iEv]=soln_rescale*qudaRes(iSpin,t,iEv,i);}
             // into the file of src_time held in memory, without the gamma_4 of the source
          perambPtr->putRecord(src_time,t,iSpin+1,srcev_inds[i],srcspins[i],quark_sink);
          nwritten++;
          if (print_coeffs){
             printLaph(make_strf("perambulator: src time = %d, src spin = %d, srcev_index = %d, snk spin = %d, snk time = %d",
                       src_time,srcspins[i],srcev_inds[i],iSpin+1,t));
             for (int n=0;n<nEigs;n++){
                printLaph(make_strf("coef for eigenlevel %d = (%14.8f, %14.8f)",
                          n,real(quark_sink[n]),imag(quark_sink[n])));}}}}
       // remember that this source is done in this run (see perambulatorNeeded)
    perambWritten.insert(std::make_tuple(src_time,srcspins[i],srcev_inds[i]));}

     // (the file is written at the checkpoints of the callers: after each source spin of the
     //  source leg, and at the end of the sink leg)
 bulova.stop();
 double otime=bulova.getTimeInSeconds();
 printLaph(make_strf(" ordinary perambulators: %d records stored, %d already on file kept",nwritten,nkept));
 printLaph(make_str(" Storing this batch of perambulators in memory took ",otime," seconds"));
 timers.perambwrite+=otime;
}


// ***************************************************************************

    // Creates the source (multiplied by gamma_4) in Dirac-Pauli basis
    //   src_spin here is 1,2,3,4   (duplicated from PerambulatorHandler::make_source)

//constructs the distillation source for one time slice and Dirac spin in the Dirac-Pauli basis;
//fills `ferm_src` with the eigenvector colour components at `src_time` in spin slot `src_spin`,
//then multiplies by γ₄ (+1 for spins 1-2, −1 for spins 3-4)
void GenPerambulatorHandler::make_source(LattField& ferm_src, const void* ev_src_ptr,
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


//returns the whole record rec[iq*nev + n] (all momenta) for the given indices, read from the file (the entries
//genperamb[g, :, jt, :, k, a, b]) with the gamma_4 put back; throws an error if in Compute mode, if the class is
//uninitialized, if any index is out of range, if the file does not hold the insertion time, or if the file is
//missing or does not match
GenPerambulatorHandler::DataType GenPerambulatorHandler::getData(
                             int src_time, int snk_time, int src_spin, int snk_spin,
                             int ins_time, int src_eigvec_index, int gamma_index) const
{
 if (!isInfoSet()){
    errorLaph("Cannot getData in GenPerambulatorHandler unless info is set");}
 if (mode==Compute){
    errorLaph("Cannot getData in GenPerambulatorHandler unless not in compute mode");}
 int Textent = uPtr->getTimeExtent();
 int nEigs=getNumberOfLaplacianEigenvectors();
 if ((src_time<0)||(src_time>=Textent)||(snk_time<0)||(snk_time>=Textent)
    ||(ins_time<0)||(ins_time>=Textent)
    ||(src_spin<1)||(src_spin>4)||(snk_spin<1)||(snk_spin>4)
    ||(src_eigvec_index<0)||(src_eigvec_index>=nEigs)
    ||(gamma_index<0)||(gamma_index>=int(gammaNames.size()))){
    errorLaph("Invalid parameters passed to getData in GenPerambulatorHandler");}
 int jt=insertionTimeIndex(src_time,snk_time,ins_time);
 if (jt<0){
    errorLaph(make_strf("getData in GenPerambulatorHandler: the file of source time %d and sink time %d has no "
              "insertion time %d",src_time,snk_time,ins_time));}
 const uint64_t nq=insMomenta.size(), nev=uint64_t(nEigs);
     // the block genperamb[g, 0:N_q, jt, 0:nev, k, a, b]: C order (iq, n), i.e. rec[iq*nev + n]
 DataType rec(readFileBlock(src_time,snk_time,{uint64_t(gamma_index),0,uint64_t(jt),0,uint64_t(src_eigvec_index),
                                               uint64_t(snk_spin-1),uint64_t(src_spin-1)},{1,nq,1,nev,1,1,1}));
 const double sign=LaphH5Layout::gamma4Sign(src_spin-1);    // its own inverse: puts the gamma_4 back
 for (dcmplx& z : rec) z*=sign;
 return rec;
}


//returns the nev numbers of momentum `mom` of the record for the given indices (a copy of
//rec[iq*nev + n], n = 0..nev-1, iq = getMomentumIndex(mom)); throws an error as getData above,
//if `mom` is not one of the momenta of the handler, or if the record has an unexpected length
GenPerambulatorHandler::DataType GenPerambulatorHandler::getData(
                             int src_time, int snk_time, int src_spin, int snk_spin,
                             int ins_time, int src_eigvec_index, int gamma_index,
                             const Momentum& mom) const
{
 int iq=getMomentumIndex(mom);
 if (iq<0){
    errorLaph(make_strf("getData in GenPerambulatorHandler: momentum (%d,%d,%d) is not among the "
              "momenta of the handler (q^2max = %d)",mom.x,mom.y,mom.z,momsqMax));}
 const DataType rec(getData(src_time,snk_time,src_spin,snk_spin,ins_time,src_eigvec_index,gamma_index));
 size_t nEigs=getNumberOfLaplacianEigenvectors();
 if (rec.size()!=insMomenta.size()*nEigs){
    errorLaph("getData in GenPerambulatorHandler: record length differs from N_q * nev");}
     // copy the iq-th group of nev numbers: the vector constructor from two iterators
     // copies the range [first, last)
 return DataType(rec.begin()+iq*nEigs,rec.begin()+(iq+1)*nEigs);
}


//returns true if the record for the given indices is on disk (the file exists, holds the insertion time, and
//the record has no NaN); returns false if the class is uninitialized, in Compute mode, or an index is out of range
bool GenPerambulatorHandler::queryData(int src_time, int snk_time, int src_spin, int snk_spin,
                                       int ins_time, int src_eigvec_index, int gamma_index) const
{
 if (!isInfoSet()) return false;
 if (mode==Compute) return false;
 int Textent = uPtr->getTimeExtent();
 int nEigs=getNumberOfLaplacianEigenvectors();
 if ((src_time<0)||(src_time>=Textent)||(snk_time<0)||(snk_time>=Textent)
    ||(ins_time<0)||(ins_time>=Textent)
    ||(src_spin<1)||(src_spin>4)||(snk_spin<1)||(snk_spin>4)
    ||(src_eigvec_index<0)||(src_eigvec_index>=nEigs)
    ||(gamma_index<0)||(gamma_index>=int(gammaNames.size()))){
    return false;}
 if (!fileExists(getFileName(src_time,snk_time))) return false;
 int jt=insertionTimeIndex(src_time,snk_time,ins_time);
 if (jt<0) return false;
 const uint64_t nq=insMomenta.size(), nev=uint64_t(nEigs);
 vector<dcmplx> rec(readFileBlock(src_time,snk_time,{uint64_t(gamma_index),0,uint64_t(jt),0,uint64_t(src_eigvec_index),
                                                     uint64_t(snk_spin-1),uint64_t(src_spin-1)},{1,nq,1,nev,1,1,1}));
 for (const dcmplx& z : rec){
    if (std::isnan(z.real())||std::isnan(z.imag())) return false;}
 return true;
}


// ***************************************************************

  //  static pointers (set to null in default constructor)

unique_ptr<QuarkSmearingHandler> GenPerambulatorHandler::qSmearHandler;
unique_ptr<GaugeConfigurationHandler> GenPerambulatorHandler::gaugeHandler;

// ***************************************************************
}
 
