#include "tier5_handlers/quark_smearing_handler.h"
#include "tier5_handlers/gluon_smearing_handler.h"
#include "tier5_handlers/field_ops.h"
#include "tier5_handlers/host_global.h"
#include "tier1_infrastructure/stop_watch.h"

#if defined(USE_GSL_CBLAS)
#include "gsl_cblas.h"
#elif defined(USE_OPENBLAS)
#include "cblas.h"
#endif

#include <sys/stat.h>   // stat(), S_ISDIR: file type of a path (used for the eigenvalue output checks)
#include <unistd.h>     // access(): write permission of a directory
#include <fstream>      // std::ifstream: non-aborting look at the record-map position of a file


using namespace std;

namespace LaphEnv {


 // **************************************************************
 // *                                                            *
 // *   File-local helpers for the optional eigenvalue file      *
 // *                                                            *
 // **************************************************************

    // An anonymous namespace makes these names visible in this file only.
namespace {

    // File ID written at the start of the eigenvalue file (at most 32 characters, see
    // IOFMHandler::ID_string_length).  A reader refuses a file whose ID differs.
const std::string laph_eigvals_file_id("Laph--SmearedQuarkEigenvalues");

    // QUDA's Laplace operator, as set up in LaphEigenSolverInfo::setQudaParam (QUDA_LAPLACE_DSLASH,
    // mass 0, kappa = 1/6, mass normalization), is  M = 1 - (1/6) H = (-Delta)/6,  where H is the sum
    // of the six spatial hopping terms and -Delta = 6 - H.  The eigenvalues of -Delta are therefore
    // 6 times those returned by eigensolveQuda.  (Same factor as in the <PrintEigenvalues/> output
    // and in a_min = CutoffEigenvalue/6, a_max = MaxEigenvalue/6 of the Chebyshev acceleration.)
const double quda_laplace_scale=6.0;

    // frame line around the eigenvalue-file warnings, to make them stand out in the log
const std::string warning_frame("\n*************************************************************\n");

    // State of a path that is meant to become a NEW output file (see check_output_path).
enum class OutputPathStatus : int {
   NewFile=0,            // nothing exists at the path, and its directory exists and is writable
   ExistingFile=1,       // something that is not a directory already exists at the path
   EndsWithSlash=2,      // the path ends in '/', so it names a directory, not a file
   IsDirectory=3,        // the path is an existing directory
   ParentMissing=4,      // the directory part of the path does not exist
   ParentNotDirectory=5, // the directory part of the path exists but is not a directory
   ParentNotWritable=6   // the directory exists, but this process may not create files in it
};

    // Returns the directory part of "filename": everything before the last '/'; "/" if that
    // slash is the first character (e.g. "/name"); "." if there is no slash (current directory).
std::string parent_directory(const std::string& filename)
{
 std::string::size_type pos=filename.find_last_of('/');
 if (pos==std::string::npos) return ".";
 if (pos==0) return "/";
 return filename.substr(0,pos);
}

    // Determines whether "filename" can be used for a new output file.  The file system is
    // queried on the primary rank only, and the answer is broadcast: every rank then takes the
    // same decision, which is essential before collective (all-rank) file operations.
OutputPathStatus check_output_path(const std::string& filename)
{
 int status=static_cast<int>(OutputPathStatus::NewFile);
 if (isPrimaryRank()){
    struct stat sb;      // stat() fills this with the type and permissions of a path
    if (filename.empty()||(filename.back()=='/')){
       status=static_cast<int>(OutputPathStatus::EndsWithSlash);}
    else if (stat(filename.c_str(),&sb)==0){       // stat() returns 0 if the path exists
       status=static_cast<int>(S_ISDIR(sb.st_mode) ? OutputPathStatus::IsDirectory
                                                    : OutputPathStatus::ExistingFile);}
    else{
       std::string dir(parent_directory(filename));
       if (stat(dir.c_str(),&sb)!=0){
          status=static_cast<int>(OutputPathStatus::ParentMissing);}
       else if (!S_ISDIR(sb.st_mode)){
          status=static_cast<int>(OutputPathStatus::ParentNotDirectory);}
          // access() returns 0 if this process may write (W_OK) and enter (X_OK) the directory,
          // which are the two permissions needed to create a file in it
       else if (access(dir.c_str(),W_OK|X_OK)!=0){
          status=static_cast<int>(OutputPathStatus::ParentNotWritable);}}}
#ifdef ARCH_PARALLEL
 comm_broadcast(&status,sizeof(int),0);   // send the primary rank's answer to all ranks
#endif
 return static_cast<OutputPathStatus>(status);
}

    // Returns true if the IOMap file "filename" was closed properly, i.e. its record map was
    // written.  An IOMap file starts with 1 endian character and a 32-character file ID
    // (IOFMHandler::data_start_pos = 33, a private constant); the next 8 bytes hold the position
    // of the record map.  IOMap::put sets them to zero while records are being added, and
    // IOMap::close/flush write the real position (io_map.h).  A file left behind by a run that
    // stopped while writing therefore has zeros there.  Opening such a file with IOMap would
    // abort the run; this check never aborts.  Read on the primary rank and broadcast.
bool iomap_file_is_complete(const std::string& filename)
{
 bool complete=false;
 if (isPrimaryRank()){
    std::ifstream in(filename.c_str(),std::ios::binary);
    char mapstart[8];
    if (in.seekg(33)&&in.read(mapstart,8)){          // false if the file is shorter
       for (int i=0;i<8;++i){
          if (mapstart[i]!=0) complete=true;}}}      // zero in either byte order means "no map"
#ifdef ARCH_PARALLEL
 comm_broadcast(&complete,sizeof(bool),0);
#endif
 return complete;
}

}  // end of anonymous namespace

 // **************************************************************
 // *                                                            *
 // *                                                            *
 // *           QuarkSmearingHandler implementation              *
 // *                                                            *
 // *                                                            *
 // **************************************************************


   // constructors

QuarkSmearingHandler::QuarkSmearingHandler()
     : uPtr(0), gSmearPtr(0), qSmearPtr(0),
       m_read_mode(true)
{
}

QuarkSmearingHandler::QuarkSmearingHandler(const GluonSmearingInfo& gluon_smearing,
                                           const GaugeConfigurationInfo& gauge,
                                           const QuarkSmearingInfo& quark_smearing,
                                           const string& smeared_quark_file_stub,
                                           bool read_mode)
{
 set_info(gluon_smearing,gauge,quark_smearing,smeared_quark_file_stub,read_mode);
}

//clears the class, then initializes it
void QuarkSmearingHandler::setInfo(const GluonSmearingInfo& gluon_smearing,
                                   const GaugeConfigurationInfo& gauge,
                                   const QuarkSmearingInfo& quark_smearing,
                                   const string& smeared_quark_file_stub,
                                   bool read_mode)
{
 clear();
 set_info(gluon_smearing,gauge,quark_smearing,smeared_quark_file_stub,read_mode);
}



//initialize the class
void QuarkSmearingHandler::set_info(const GluonSmearingInfo& gluon_smearing,
                                    const GaugeConfigurationInfo& gauge,
                                    const QuarkSmearingInfo& quark_smearing,
                                    const string& smeared_quark_file_stub,
                                    bool read_mode)
{
 smearedQuarkFileStub=tidyNameOfFile(smeared_quark_file_stub);
 try{
    uPtr=new GaugeConfigurationInfo(gauge);
    gSmearPtr=new GluonSmearingInfo(gluon_smearing);
    qSmearPtr=new QuarkSmearingInfo(quark_smearing);}
 catch(const std::exception& xp){
    errorLaph("problem in setInfo in QuarkSmearingHandler");}

 m_read_mode=read_mode;
/*
 if (m_read_mode){
    uint mintime=uPtr->getMinTime();
    uint maxtime=uPtr->getMaxTime();
    FileListInfo files(smearedQuarkFileStub+"_time",
                       mintime,maxtime,false);
    try{ dh_ptr=new DataGetHandlerMFO<QuarkSmearingHandler,TimeKey,LevelKey,
                    LattField>(*this,files,"Laph--SmearedQuarkTimeFile",
                    "LaphEigenvectors");
       bool flag=false;
       for (uint tval=mintime;tval<=maxtime;tval++){
          if (dh_ptr->queryFile(TimeKey(tval))){ flag=true; break;}}
       if (flag)
          QDPIO::cout << "QuarkSmearingHandler file stub appears to be okay"<<endl;
       else{
          QDPIO::cout << "problem with QuarkSmearingHandler file stub: "<<smeared_quark_file_stub<<endl;
          QDP_abort(1);}}
  

         // read from file
    FileListInfo files(smearedQuarkFileStub+"_level",
                       0,qSmearPtr->getNumberOfLaplacianEigenvectors()-1,false);
   // if (!fileExists(files.getFileName(0))){
   //    files=nomfiles;}
    try{ 
       DataGetHandlerMF<QuarkSmearingHandler,LevelKey,LevelKey,LattField> DH(*this,
                 files,"Laph--SmearedQuarkLevelFile","LaphEigenvectors");
       if (DH.queryFile(LevelKey(0)))
          printLaph("QuarkSmearingHandler file stub appears to be okay");
       else{
          errorLaph(make_strf("problem with QuarkSmearingHandler file stub: %s",
                    smeared_quark_file_stub));}}
    catch(const std::exception& xp){ 
      errorLaph("unable to allocate data handler in QuarkSmearingHandler");}}
 else{
    dh_ptr=0;}  */
}

    // use this to increase the number of Laplacian eigenvectors allowed;
    // need inside QuarkHandler since smearing sub-handler is static.
/*
void QuarkSmearingHandler::updateSmearing(const QuarkSmearingInfo& quark_smearing)
{
 check_info_set("updateQuarkSmearingInfo");
 qSmearPtr->increaseUpdate(quark_smearing);
}
*/

QuarkSmearingHandler::~QuarkSmearingHandler()
{
 clear();
}


// clears everything in the handler
void QuarkSmearingHandler::clear()
{
 try{
    delete gSmearPtr;
    delete qSmearPtr;
    delete uPtr;} 
 catch(const std::exception& xp) {errorLaph("abort");}
 smearedQuarkFileStub.clear();
 gSmearPtr=0;
 qSmearPtr=0;
 uPtr=0;
}


           // access to the info

//returns true if all three data class attributes are set
bool QuarkSmearingHandler::isInfoSet() const
{
 return ((gSmearPtr!=0)&&(uPtr!=0)&&(qSmearPtr!=0));
} 


   // check_mode = 0 means no check, 1 means check for read mode,
   // 2 means check for write mode

/*raises an error if the data attributes are not initialized
*@param check_mode default is 0, if 1 throws an error if `m_read_mode` is `false`,
*                  if 2 throws an error if `m_read_mode` is `true`
*/
void QuarkSmearingHandler::check_info_set(const string& name, int check_mode) const
{
 if (!isInfoSet()){
    errorLaph(make_strf("error in QuarkSmearingHandler: must setInfo before calling %s",name));}
 if (check_mode==1){
    if (!m_read_mode){
       errorLaph(make_strf("error in QuarkSmearingHandler: must be in read mode when calling %s",name));}}
 else if (check_mode==2){
    if (m_read_mode){
       errorLaph(make_strf("error in QuarkSmearingHandler: must not be in read mode when calling %s",name));}}
}

//return a reference to the gluon smearing info object; throws an error if the data is not initialized
const GluonSmearingInfo& QuarkSmearingHandler::getGluonSmearingInfo() const
{
 check_info_set("getGluonSmearingInfo");
 return *gSmearPtr;
}

//return a reference to the quark smearing info object; throws an error if the data is not initialized
const QuarkSmearingInfo& QuarkSmearingHandler::getQuarkSmearingInfo() const
{
 check_info_set("getQuarkSmearingInfo");
 return *qSmearPtr;
}

//return a reference to the gauge config. info object; throws an error if the data is not initialized
const GaugeConfigurationInfo& QuarkSmearingHandler::getGaugeConfigurationInfo() const
{
 check_info_set("getGaugeConfigurationInfo");
 return *uPtr;
}

//return the file name stub for the output eigenvector files; throws an error if the data is not initialized
const string& QuarkSmearingHandler::getSmearedQuarkFieldFileStub() const
{
 check_info_set("getSmearedQuarkFieldFileStub");
 return smearedQuarkFileStub;
}

//throws an error with the specified message
void QuarkSmearingHandler::failure(const string& message)
{
 errorLaph(make_strf("%s in QuarkSmearingHandler",message));
}


// *******************************************************************************


           // Compute the Laph Eigenvectors simultaneously on all
           // time slices. Put results into HostGlobal and, if
           // requested, output to level files.

/*Compute the Laph Eigenvectors simultaneously on all time slices and put the result into HostGlobal;
*if `print_eigvals` is `true` prints the eigenvalues to `stdout`; if `laph_eigvals_file` is not
*empty, writes the eigenvalues of -Laplacian to that file (see the header for the format).
*@note No-op (returns after logging) if any output file `<stub>_level.v` already
*      exists — the entire computation is skipped even if only one file is present.
*      In that case no eigenvalue file is written (warning if one was requested).
*      An existing eigenvalue file is never overwritten.  An unusable eigenvalue path
*      aborts before the eigensolve.  Throws if called in read mode.
*/
void QuarkSmearingHandler::computeLaphEigenvectors(
                             const LaphEigenSolverInfo& solver_info,
                             const string& smeared_gauge_file,
                             bool print_eigvals,
                             const string& laph_eigvals_file)
{
 check_info_set("computeLaphEigenvectors",2);

 StopWatch rolex,bulova;
 rolex.start();
 double iotime=0.0;

 int nTime = uPtr->getTimeExtent();
 int nEigvecs = qSmearPtr->getNumberOfLaplacianEigenvectors();

    // name of the optional eigenvalue output file, cleaned up as all other file names
    // (blanks trimmed; a name starting with "NOM_" counts as empty); empty = no eigenvalue file
 const string eigvals_file(tidyNameOfFile(laph_eigvals_file));

    // check to see if output files exist already
 for (int v=0;v<nEigvecs;++v){
    ostringstream oss;
    oss << smearedQuarkFileStub << "_level." << v;
    if (fileExists(oss.str())){
       printLaph(make_str("file ",oss.str()," already exists:\n",
                 " ... will not overwrite so computation aborted\n\n"));
          // The eigenvalues only come out of the eigensolve, which is skipped here, so a
          // requested eigenvalue file cannot be produced in this run: say so clearly, and say
          // whether an existing eigenvalue file is usable.  (fileExists and the inspection are
          // collective and broadcast, so all ranks take the same branch.)  The messages are
          // built with std::string "+" because make_str accepts at most 12 extra arguments.
       if (!eigvals_file.empty()){
          string problem;
          if (!fileExists(eigvals_file)){
             printLaph(warning_frame+"WARNING: the requested LapH eigenvalue file\n   "+eigvals_file
                       +"\nwas NOT written: the eigensolve was skipped because the LapH\n"
                       +"eigenvector files "+smearedQuarkFileStub+"_level.* already exist,\n"
                       +"and the eigenvalues are only available from an eigensolve.\n"
                       +"To obtain the eigenvalue file, remove (or move) the files\n"
                       +smearedQuarkFileStub+"_level.* and rerun this task: the\n"
                       +"eigenvectors and the eigenvalues are then both recomputed and written."
                       +warning_frame);}
          else if (inspectExistingLaphEigenvaluesFile(eigvals_file,problem)==EigvalsFileState::Matching){
             printLaph(make_str("LapH eigenvalue file ",eigvals_file,
                                " already exists and matches this task: left untouched\n"));}
          else{
             printLaph(warning_frame+"WARNING: the requested LapH eigenvalue file\n   "+eigvals_file
                       +"\nalready exists but "+problem+"\nIt is left untouched.  No valid eigenvalue "
                       +"file can be produced in this run,\nbecause the eigensolve was skipped (the "
                       +"LapH eigenvector files\n"+smearedQuarkFileStub+"_level.* already exist).  "
                       +"To obtain both, remove that file\nAND the files "+smearedQuarkFileStub
                       +"_level.*, then rerun this task."+warning_frame);}}
       return;}}

    // Eigenvalue file: check BEFORE the expensive eigensolve that the file can be created
    // (aborts otherwise) and whether it already exists (then it is not overwritten).
 bool write_eigvals=false;
 if (!eigvals_file.empty()){
    write_eigvals=prepareLaphEigenvaluesOutput(eigvals_file,smeared_gauge_file);}

   //   THIS IS A HACK UNTIL QUDA IS CHANGED
  if (!GB::theGaugeConfigIsSet(*uPtr)){ 
     printLaph("The gauge config has not been loaded and QUDA will barf");
     printLaph("Loading the gauge config to prevent the vomit");
     GaugeConfigurationHandler GHtemp(*uPtr);
     GHtemp.setData();
     GHtemp.copyDataToDevice();}



    // fire up the GluonSmearingHandler

 GluonSmearingHandler gHandler(*gSmearPtr,*uPtr,smeared_gauge_file);

 printLaph(make_str("Computation of Laplacian eigenvectors commencing",
                    " in FieldSmearingHandler"));
 printLaph(make_str("  number of requested eigenvectors = ",nEigvecs));
 printLaph(make_str("            time extent of lattice = ",nTime));

      // read smeared gauge field 
 StopWatch iotimer; iotimer.start();
 if (!gHandler.querySmearedGaugeField()){
    errorLaph("Unable to get the smeared gauge field: cannot continue");}
 gHandler.copyDataToDevice();
 if (!smeared_gauge_file.empty()){
    printLaph(make_str("\n\nSmeared gauge field obtained from ",smeared_gauge_file,"\n"));}
 
 iotimer.stop();
 iotime+=iotimer.getTimeInSeconds();

         // use the Krylov-spectral restarted Lanczos method (blocked version) to compute
         // the eigenvalues/eigenvectors of minus the 3d Laplacian on all time slices
 bulova.start();
 QudaInvertParam eig_inv_param;
 QudaEigParam eig_param;
 solver_info.setQudaParam(eig_inv_param,eig_param,*qSmearPtr);

   // allocate space for eigenvectors and eigenvalues on the host

 vector<LattField>& laphEigvecs(GB::setLaphEigvecs(*qSmearPtr,*gSmearPtr,*uPtr));
 laphEigvecs.resize(nEigvecs,FieldSiteType::ColorVector);
 vector<complex<double>> laphEigvals(nEigvecs*nTime);
 __complex__ double* h_evals=(__complex__ double*)(laphEigvals.data());
 vector<void*> h_evecs(nEigvecs);
 for (int v=0;v<nEigvecs;++v){
    h_evecs[v]=laphEigvecs[v].getDataPtr();}

    // set starting vector to be a constant one or set to zero for random
 if (solver_info.getStartingVectorType()=="equal_components"){
    complex<double> z(1.0/double(FieldNcolor*LayoutInfo::getLatticeNumSites()),0.0);
    setConstantField(laphEigvecs[0],z);}
 else{
    setZeroField(laphEigvecs[0]);}


   // now determine the eigenvectors!!

 eigensolveQuda(h_evecs.data(), h_evals, &eig_param);

 bulova.stop();
 printLaph(make_strf("\n\n SUCCESS: calculation time = %g seconds\n",
           bulova.getTimeInSeconds()));
 if (solver_info.getChebyshevOrder()>=2){
    printLaph(make_str("  Chebyshev acceleration was used"));}

     //  multiply each eigenvector by a
     //  phase so that the zero-th color component at site (0,0,0)
     //  is real and positive; this uniquely specifies the overall
     //  phase for each eigenvector, which is important since a
     //  change in these phases can change the effective Laph noise.
     //  Using this convention makes the results robust against
     //  eigenvector deletion and subsequent reconstruction.

 bulova.reset(); bulova.start();
 applyLaphPhaseConvention(laphEigvecs);
 bulova.stop();
 printLaph(make_strf(" Phase shift convention applied in %g seconds\n",
           bulova.getTimeInSeconds()));

 if (print_eigvals){
    printLaph("Eigenvalues of -Laplacian:");
    for (int t=0;t<nTime;++t)
    for (int v=0;v<nEigvecs;++v){
       printLaph(make_strf(" eigenvalue[%3d](t=%3d) = %20.15f",v,t,
                 6.0*real(laphEigvals[nEigvecs*t+v])));}} 

//  Do some checks of the results if requested

 if (solver_info.doCheckSolution()){
    printLaph("Performing extra slower checks");
    checkLaphEigvecComputation(laphEigvecs,gHandler.getSmearedGaugeField());}

    // Output the eigenvalues to file if requested.  This is done BEFORE the eigenvectors are
    // written: it takes a fraction of a second, and if it failed (e.g. disk quota) no
    // <stub>_level.* file would exist yet.  The next run then finds the incomplete eigenvalue
    // file and stops before the eigensolve (with a stub) or warns (without one); after that file
    // is removed, a rerun recomputes and writes everything.  The reverse order would let the
    // "eigenvector files exist" rule above block the eigenvalue file forever.
    // (If another job creates the file between the check below and the opening in
    // writeLaphEigenvalues, the run aborts; the other file is never truncated.)
 if (write_eigvals){
    StopWatch evtimer; evtimer.start();
    if (fileExists(eigvals_file)){
          // created by someone else (another job?) since the check before the eigensolve
       printLaph(make_str("\nWARNING: LapH eigenvalue file ",eigvals_file," appeared during this run:\n",
                          "  it is NOT overwritten, and the eigenvalues of this run are not saved\n"));}
    else{
       writeLaphEigenvalues(eigvals_file,laphEigvals,nEigvecs,nTime);}
    evtimer.stop();
    printLaph(make_strf("Time to write laph eigenvalues = %g seconds",evtimer.getTimeInSeconds()));
    iotime+=evtimer.getTimeInSeconds();}

    // fire up the data handler and output to file(s) if requested

 iotimer.reset();iotimer.start();
 if (!smearedQuarkFileStub.empty()){
    printLaph("Outputting results to file as requested");
    FileListInfo writeFiles(smearedQuarkFileStub+"_level",0,nEigvecs-1);
    DataPutHandlerMF<QuarkSmearingHandler,LevelKey,LevelKey,
          LattField> DHput(*this,writeFiles,"Laph--SmearedQuarkLevelFile",
                           "LaphEigenvectors",true,false);
//                          striping_factor,striping_unit);
    for (int k=0;k<nEigvecs;k++){
       DHput.open(LevelKey(k)); // open file, write header
       DHput.putData(LevelKey(k),laphEigvecs[k]);
       DHput.close();     // finalize current file
       printLaph(make_str("Level ",k," with max ",nEigvecs-1," done"));} }

 gHandler.clearData();  // clear smeared gauge time slices
 iotimer.stop();
 printLaph(make_strf("Time to write laph eigenvectors = %g seconds",iotimer.getTimeInSeconds()));
 iotime+=iotimer.getTimeInSeconds();
 gHandler.eraseDataOnDevice();
 
   //   THIS IS A HACK:  QUDA LAPH EV SOLVER might be screwing things up so undo
 QudaInfo::clearDeviceGaugeConfiguration();


 printLaph("Computation done \n");

// if (!QudaInfo::gauge_config_on_device){
//    freeGaugeQuda();}   // undoes the hack above in copyDataToDevice

    // Quda's device memory pool wastes a lot of memory if it is loaded
    // with Laplace-mode fields and then used for multigrid solvers.
    // Here we call a Quda internal function to free the pool.
// quda::pool::flush_device();   NEEDED????

 rolex.stop();
 printLaph(make_strf("computeLaphEigenvectors: total time = %g seconds",
           rolex.getTimeInSeconds()));
 printLaph(make_strf("Total file I/O time = %g seconds",iotime));
 printLaph("ran successfully\n");
}



// *************************************************************

    //  This is temporary; should be done on the device

//sets the phase of the input eigenvectors (0-th color component at site (0,0,0) real and positive, per time slice)
void QuarkSmearingHandler::applyLaphPhaseConvention(vector<LattField>& laph_evecs)
{
 int nev=laph_evecs.size();
 if (nev==0){
    return;}
 for (int v=0;v<nev;++v){
    if (laph_evecs[v].getFieldSiteType()!=FieldSiteType::ColorVector){
       errorLaph("Applying phase convention can only be done to ColorVector fields");}}

 bool dp=(laph_evecs[0].bytesPerWord()==sizeof(std::complex<double>));
 int loc_nsites=LayoutInfo::getRankLatticeNumSites();
 int loc_npsites=loc_nsites/2;
 int start_parity=LayoutInfo::getMyStartParity();
 int nloctime=LayoutInfo::getRankLattExtents()[3];
 int tstride=LayoutInfo::getRankLattExtents()[0]*LayoutInfo::getRankLattExtents()[1]
            *LayoutInfo::getRankLattExtents()[2];
 int incx=FieldNcolor;
 int cbytes=(dp)?sizeof(std::complex<double>):sizeof(std::complex<float>);
 int bps=laph_evecs[0].bytesPerSite();
 complex<double> rephasedp;
 complex<float> rephasesp;

        //  get the rephase factors for each eigvec and local time slice
 vector<char> rephase(nev*nloctime*cbytes);
 if ((LayoutInfo::getMyCommCoords()[0]==0)
   &&(LayoutInfo::getMyCommCoords()[1]==0)
   &&(LayoutInfo::getMyCommCoords()[2]==0)){
    char* rp=rephase.data();
    for (int v=0;v<nev;++v){
       char* fp=reinterpret_cast<char*>(laph_evecs[v].getDataPtr());
       for (int tloc=0;tloc<nloctime;++tloc,rp+=cbytes){
          int parshift=loc_npsites*((start_parity+tloc)%2);
          int start1=((tstride*tloc)/2) + parshift;
          char* x1=fp+bps*start1;         // location of (0,0,0,t)
          if (dp){
             complex<double>* zptr=reinterpret_cast<complex<double>*>(x1);
             complex<double> z(std::conj(*zptr));
             double r=std::abs(z);
             if (r<1e-12){
                errorLaph(make_str("problem applying phase convention: 0-th color component at site",
                          " (0,0,0) has very small magnitude ",r));}  // pray this does not happen!
             rephasedp=z/r;
             std::memcpy(rp,&rephasedp,cbytes);}
          else{
             complex<float>* zptr=reinterpret_cast<complex<float>*>(x1);
             complex<float> z(std::conj(*zptr));
             float r=std::abs(z);
             if (r<1e-8){
                errorLaph(make_str("problem applying phase convention: 0-th color component at site",
                          " (0,0,0) has very small magnitude ",r));}  // pray this does not happen!
             rephasesp=z/r;
             std::memcpy(rp,&rephasesp,cbytes);}}}}

#ifdef ARCH_PARALLEL
    // now broadcast these rephase factors to the ranks that need them
 vector<int> comm_coords(LayoutInfo::Ndim);
 comm_coords[LayoutInfo::Ndim-1]=LayoutInfo::getMyCommCoords()[LayoutInfo::Ndim-1];
 comm_coords[0]=0; comm_coords[1]=0; comm_coords[2]=0;
 int orig_sender_rank=LayoutInfo::getRankFromCommCoords(comm_coords);
 int sender_rank=0;
 vector<int> broadcast_ranks;
 int count=0;
 for (comm_coords[0]=0;comm_coords[0]<LayoutInfo::getCommNumPartitions()[0];++comm_coords[0])
 for (comm_coords[1]=0;comm_coords[1]<LayoutInfo::getCommNumPartitions()[1];++comm_coords[1])
 for (comm_coords[2]=0;comm_coords[2]<LayoutInfo::getCommNumPartitions()[2];++comm_coords[2],++count){
    int next_rank=LayoutInfo::getRankFromCommCoords(comm_coords);
    if (next_rank==orig_sender_rank){
       sender_rank=count;}
    broadcast_ranks.push_back(next_rank);}
 if (broadcast_ranks.size()>1){
    if (int(broadcast_ranks.size())==LayoutInfo::getNumRanks()){
       comm_broadcast(rephase.data(),nev*nloctime*cbytes,orig_sender_rank);}
    else{
       MPI_Group world_group;
       MPI_Comm_group(MPI_COMM_WORLD, &world_group);
       MPI_Group time_group;
       MPI_Group_incl(world_group, broadcast_ranks.size(), broadcast_ranks.data(), &time_group);
       MPI_Comm time_comm;
       MPI_Comm_create_group(MPI_COMM_WORLD, time_group, sender_rank, &time_comm);
       if (time_comm != MPI_COMM_NULL){
          int status=MPI_Bcast(rephase.data(), nev*nloctime*cbytes, MPI_BYTE, sender_rank, time_comm);
          if (status!=MPI_SUCCESS){
             errorLaph("Broadcast of re-phase factor in applyLaphPhaseConvention failed");}}
       MPI_Group_free(&time_group);
       MPI_Group_free(&world_group);
       MPI_Comm_free(&time_comm);}}
#endif

    // now apply the rephase factors
 const char* rf=rephase.data();
 for (int v=0;v<nev;++v){
    char* fp=reinterpret_cast<char*>(laph_evecs[v].getDataPtr());
    for (int tloc=0;tloc<nloctime;++tloc,rf+=cbytes){
       int parshift=loc_npsites*((start_parity+tloc)%2);
       int start1=((tstride*tloc)/2) + parshift;
       int stop1=((1+tstride*(tloc+1))/2) + parshift;
       int n1=stop1-start1;
       parshift=loc_npsites*((start_parity+1+tloc)%2);
       int start2=((1+tstride*tloc)/2) + parshift;
       int stop2=((tstride*(tloc+1))/2) + parshift;
       int n2=stop2-start2;
       char* x1=fp+bps*start1;         // location of (0,0,0,t)
       char* x2=fp+bps*start2;         // location of (1,0,0,t)
       for (int c=0;c<FieldNcolor;++c){
          if (dp){
             cblas_zscal(n1,rf,x1,incx);
             cblas_zscal(n2,rf,x2,incx);}
          else{
             cblas_cscal(n1,rf,x1,incx);
             cblas_cscal(n2,rf,x2,incx);}
          x1+=cbytes; x2+=cbytes;}
       }}
#ifdef ARCH_PARALLEL
 comm_barrier();
#endif
}

// **********************************************************************************

   // This is slow CPU code.  Use it only for debugging purposes, or as a one-time
   // run to ensure correct results, then do not use for subsequent runs.

//checks the result of the eigenvector computation
void QuarkSmearingHandler::checkLaphEigvecComputation(const vector<LattField>& laphEigvecs,
                                                      const vector<LattField>& smeared_gauge_field)
{
 int nTime = uPtr->getTimeExtent();
 int nEigvecs = qSmearPtr->getNumberOfLaplacianEigenvectors();
 Array<double> block_eigvals(nEigvecs,nTime); 
 vector<double> offmaxmag(nTime,0.0);
 LattField minus_delta_on_ev(FieldSiteType::ColorVector);
 for (int v=0;v<nEigvecs;++v){
       // act with the spatial Laplacian on this eigenvector  M=-Delta  M x = lambda x
    applyMinusSpatialLaplacian(minus_delta_on_ev,laphEigvecs[v],smeared_gauge_field);
    vector<complex<double>> eigvals(getTimeSlicedInnerProducts(laphEigvecs[v],minus_delta_on_ev));
    vector<complex<double>> norm(getTimeSlicedInnerProducts(laphEigvecs[v],laphEigvecs[v]));
    for (int t=0;t<nTime;++t){
    //   printLaph(make_strf(" eigval[%d] (t=%d) is (%20.15f, %20.15f)",v,t,real(eigvals[t]),imag(eigvals[t])));
    //   printLaph(make_strf(" norm[%d] (t=%d) is (%20.15f, %20.15f)",v,t,real(norm[t]),imag(norm[t])));
       block_eigvals(v,t)=real(eigvals[t])/real(norm[t]);}
    for (int vv=0;vv<nEigvecs;++vv){
       if (vv!=v){
          vector<complex<double>> offdiag(getTimeSlicedInnerProducts(laphEigvecs[vv],minus_delta_on_ev));
          for (int t=0;t<nTime;++t){
             double offdiagmag=std::abs(offdiag[t]);
             if (offdiagmag>offmaxmag[t]){
                offmaxmag[t]=offdiagmag;}}}}}
 for (int t=0;t<nTime;++t){
    printLaph(make_str("\nCheck of Laph eigenvectors for time = ",t));
    printLaph(make_strf("  Maximum magnitude of offdiagonal <eigvec[v] | -Delta | eigvec[vv]> = %g",
              offmaxmag[t]));
    for (int v=0;v<nEigvecs;++v){
       bool orderok=(v==0)||(block_eigvals(v,t)>=block_eigvals(v-1,t));
       string ok=(orderok)?"":" Wrong order";
       printLaph(make_strf("   Eigenvalue[%3d] = %20.15f %s",v,block_eigvals(v,t),ok));}}
}


// *************************************************************

     // if eigenvectors are in the HostGlobal, returns a reference to them;
     // if not, reads the eigenvectors from file(s) and places them in
     // the HostGlobal

//returns the laph eigenvectors
const std::vector<LattField>& QuarkSmearingHandler::getLaphEigenvectors()
{
 if (!GB::theLaphEigvecsAreSet(*qSmearPtr,*gSmearPtr,*uPtr)){
    if (!loadLaphEigenvectors()){
       errorLaph("Was unable to get the Laph Eigenvectors");}}
 return GB::getLaphEigvecs(*qSmearPtr,*gSmearPtr,*uPtr);
}


//checks for the laph eigenvectors, returns false if they cannot be read
bool QuarkSmearingHandler::queryLaphEigenvectors()
{
 if (!GB::theLaphEigvecsAreSet(*qSmearPtr,*gSmearPtr,*uPtr)){
    return loadLaphEigenvectors();}
 return true;
}


//reads the eigenvectors from file and puts them in HostGlobal, returns `true` if successful
bool QuarkSmearingHandler::loadLaphEigenvectors()
{
 check_info_set("getLaphEigenvector",1);
 if (!m_read_mode) return false;
 uint nlevels=qSmearPtr->getNumberOfLaplacianEigenvectors();
 vector<LattField>& theLaphEigvecs(GB::setLaphEigvecs(*qSmearPtr,*gSmearPtr,*uPtr));
 if (theLaphEigvecs.size()>=nlevels) return true;  // already in HostGlobal
 if (smearedQuarkFileStub.empty()) return false;

        // read from file(s)
 FileListInfo files(smearedQuarkFileStub+"_level",0,nlevels-1,false);
 try{ 
    theLaphEigvecs.resize(nlevels);
    DataGetHandlerMF<QuarkSmearingHandler,LevelKey,LevelKey,LattField> DH(*this,
              files,"Laph--SmearedQuarkLevelFile","LaphEigenvectors");
    for (uint eigpair_num=0;eigpair_num<nlevels;++eigpair_num){
       LevelKey key(eigpair_num);
       theLaphEigvecs[eigpair_num]=DH.getData(key,key);  // does a copy
       printLaph(make_strf("read LapH eigvec level %d",eigpair_num));
       DH.removeData(key,key);}}
 catch(const std::exception& xp){
   printLaph("unable to read Laph eigenvectors from file(s)");
   return false;}
 return true;
}


//writes the class info to xml output, throws an error if level suffix does not match file key
void QuarkSmearingHandler::writeHeader(XMLHandler& xmlw, const LevelKey& fkey, 
                                       int suffix)
{
 if (suffix!=fkey.value){
    errorLaph("level suffix does not match file key");}
 xmlw.set_root("LaphEigenvectors");
 XMLHandler xmltmp;
 gSmearPtr->output(xmltmp); xmlw.put_child(xmltmp);
 uPtr->output(xmltmp); xmlw.put_child(xmltmp);
 qSmearPtr->output(xmltmp); xmlw.put_child(xmltmp);
 fkey.output(xmltmp); xmlw.put_child(xmltmp);
}

//returns true if the eigenvector-file header has the same gluon smearing and, in read mode, the same
//quark smearing and level `suffix`; the gauge configuration is NOT compared (check commented out)
bool QuarkSmearingHandler::checkHeader(XMLHandler& xml_in, int suffix)
{
 if (xml_tag_count(xml_in,"LaphEigenvectors")!=1) return false;
 XMLHandler xmlr(xml_in,"LaphEigenvectors");
 try {
    //GaugeConfigurationInfo gauge_check(xmlr);   //  TO MATCH USQCD CHANGE LATER!!
    //uPtr->checkEqual(gauge_check);
    GluonSmearingInfo gsmear_check(xmlr);
    gSmearPtr->checkEqual(gsmear_check);
    QuarkSmearingInfo qsmear_check(xmlr);
    if (m_read_mode){
       qSmearPtr->checkEqual(qsmear_check);
       LevelKey level_check(xmlr);
       if (level_check.value!=suffix){throw(std::invalid_argument("error"));}}
  //  else{
  //     qSmearPtr->checkEqual(qsmear_check);
  //     TimeKey time_check(xmlr);
  //     if (time_check.value!=suffix){throw(std::invalid_argument("error"));}
  //     multi1d<double> eigvals;
  //     read(xmlr,"Eigenvalues",eigvals);
  //     for (int iL=0; iL<eigvals.size(); ++iL)
  //        Eigenvalues[iL][suffix-uPtr->getMinTime()]=eigvals[iL];}
    }
 catch(const std::exception& xp) { return false;}
 return true;
}


// ******************************************************************
// *                                                                *
// *   LapH eigenvalue file                                         *
// *                                                                *
// *   One IOMap file (path chosen freely, independent of the       *
// *   eigenvector stub), file ID "Laph--SmearedQuarkEigenvalues",  *
// *   an XML header <LaphEigenvalues> and nev records:             *
// *      key   = LevelKey(k)             (one uint32, k=0..nev-1)  *
// *      value = std::vector<double>(T)  lambda_k(t), t=0..T-1     *
// *   where lambda_k(t) is the k-th eigenvalue of -Laplacian on    *
// *   time slice t (lattice units).                                *
// *                                                                *
// ******************************************************************


//checks before the eigensolve whether the eigenvalue file can and should be written
bool QuarkSmearingHandler::prepareLaphEigenvaluesOutput(const string& eigvals_file,
                                                        const string& smeared_gauge_file)
{
    // (1) The eigenvalue file must not be one of the other files this task reads or writes.
    //     Only the spelled names are compared, so e.g. "./a" and "a" are not recognised as
    //     the same file; this check catches copy-and-paste mistakes in the input.
 if (eigvals_file==tidyNameOfFile(smeared_gauge_file)){
    errorLaph(make_str("The LapH eigenvalue file name ",eigvals_file," is the same as the",
                       " smeared gauge field file name: choose another <LaphEigenvaluesFileName>"));}
 if (!smearedQuarkFileStub.empty()){
    int nEigvecs=qSmearPtr->getNumberOfLaplacianEigenvectors();
    for (int v=0;v<nEigvecs;++v){
       ostringstream oss;
       oss << smearedQuarkFileStub << "_level." << v;     // same spelling as the eigenvector files
       if (eigvals_file==oss.str()){
          errorLaph(make_str("The LapH eigenvalue file name ",eigvals_file," is the name of an",
                             " eigenvector file: choose another <LaphEigenvaluesFileName>"));}}}

    // (2) State of the path on disk (decided on the primary rank, same answer on all ranks)
 string dir(parent_directory(eigvals_file));
 switch (check_output_path(eigvals_file)){

    case OutputPathStatus::NewFile:
       printLaph(make_str("LapH eigenvalues will be written to file ",eigvals_file));
       return true;

    case OutputPathStatus::ExistingFile:
     {   // Never overwrite.  Find out what the existing file is (never aborts; same answer on
         // all ranks).
      string problem;
      if (inspectExistingLaphEigenvaluesFile(eigvals_file,problem)==EigvalsFileState::Matching){
         printLaph(make_str("\nWARNING: LapH eigenvalue file ",eigvals_file," already exists.\n",
                   "  Its header matches this task (same gauge configuration and smearing), so it\n",
                   "  probably holds these eigenvalues already.  It is NOT overwritten.  The eigensolve\n",
                   "  still runs, because the following tasks need the eigenvectors.\n"));
         return false;}

         // The existing file is unusable for this task.  If eigenvector files are to be written
         // (non-empty stub), going on would leave eigenvector files WITHOUT valid eigenvalues,
         // and every later run would then skip the eigensolve (the "eigenvector files exist"
         // rule), so the eigenvalues could not be obtained without deleting the eigenvectors.
         // Nothing expensive has been done yet, so stop here.  Without a stub nothing is
         // locked in: warn and go on (the following tasks need the eigenvectors in memory).
      string mesg("LapH eigenvalue file "+eigvals_file+"\nalready exists but "+problem+"\n");
      if (!smearedQuarkFileStub.empty()){
            // the long explanation once (primary rank), then the abort on all ranks
         printLaph(warning_frame+"ERROR: "+mesg+"It is never overwritten.  Stopping BEFORE the "
                   +"eigensolve: going on would write the\neigenvector files "+smearedQuarkFileStub
                   +"_level.* without valid eigenvalues,\nand later runs would then skip the "
                   +"eigensolve.  Remove that file (or choose\nanother <LaphEigenvaluesFileName>) "
                   +"and rerun."+warning_frame);
         errorLaph(make_str("unusable existing LapH eigenvalue file ",eigvals_file,
                            " (see the message above)"));}
      printLaph(warning_frame+"WARNING: "+mesg+"It is NOT overwritten, so the eigenvalues of this "
                +"run will NOT be saved.\nRemove that file or choose another "
                +"<LaphEigenvaluesFileName>."+warning_frame);
      return false;
     }

    case OutputPathStatus::EndsWithSlash:
    case OutputPathStatus::IsDirectory:
       errorLaph(make_str("<LaphEigenvaluesFileName> ",eigvals_file," is a directory:",
                          " it must be the name of a file"));
       break;

    case OutputPathStatus::ParentMissing:
       errorLaph(make_str("Cannot create the LapH eigenvalue file ",eigvals_file,": the directory ",
                          dir," does not exist (create it before the run)"));
       break;

    case OutputPathStatus::ParentNotDirectory:
       errorLaph(make_str("Cannot create the LapH eigenvalue file ",eigvals_file,": ",
                          dir," is not a directory"));
       break;

    case OutputPathStatus::ParentNotWritable:
       errorLaph(make_str("Cannot create the LapH eigenvalue file ",eigvals_file,
                          ": no permission to create files in the directory ",dir));
       break;
    }
 return false;   // not reached: errorLaph aborts
}


//classifies an existing eigenvalue file without aborting (same answer on all ranks)
QuarkSmearingHandler::EigvalsFileState QuarkSmearingHandler::inspectExistingLaphEigenvaluesFile(
                                              const string& eigvals_file, string& problem)
{
 problem.clear();
    // peekHeader reads the file ID and the header string without aborting: it returns false if
    // the file is not an IOMap file with our ID.  In global mode the primary rank reads and
    // broadcasts, so all ranks get the same answer and the same header.  (The temporary IOMap
    // object only provides peekHeader; it never opens the file.)
 string headerxml;
 bool is_eigvals_file=false;
 {IOMap<LevelKey,vector<double>> iom(true);
  is_eigvals_file=iom.peekHeader(headerxml,eigvals_file,laph_eigvals_file_id);}
 if (!is_eigvals_file){
    problem="is not a LapH eigenvalue file (other file ID, a directory, or unreadable).";
    return EigvalsFileState::Foreign;}
    // the header is written when the file is created, so it is also present in a file whose
    // writing was interrupted: check that the file was closed properly as well
 if (!iomap_file_is_complete(eigvals_file)){
    problem="is INCOMPLETE: an earlier run stopped while writing it, and it cannot be read.";
    return EigvalsFileState::Incomplete;}
    // a file with our ID was written by this code, so its header is valid XML (set_from_string
    // would abort the run otherwise, which needs a corrupted file)
 XMLHandler xmlh;
 xmlh.set_from_string(headerxml);
 if (checkHeader(xmlh)) return EigvalsFileState::Matching;
 problem="belongs to a different gauge configuration, smearing or number of\n"
         "eigenvectors.  Header found in the file:\n"+headerxml;
 return EigvalsFileState::Mismatched;
}


//writes the eigenvalues of -Laplacian to the new eigenvalue file
void QuarkSmearingHandler::writeLaphEigenvalues(const string& eigvals_file,
                                                const vector<complex<double>>& quda_eigvals,
                                                int nEigvecs, int nTime)
{
 if (quda_eigvals.size()!=size_t(nEigvecs)*size_t(nTime)){
    errorLaph(make_str("writeLaphEigenvalues: expected ",nEigvecs," x ",nTime," eigenvalues but got ",
                       quda_eigvals.size()));}
 printLaph(make_str("Writing LapH eigenvalues to file ",eigvals_file));
 {
     // DataPutHandlerSF creates the file and writes the file ID and the header (through
     // writeHeader(XMLHandler&) below).  Default arguments: no overwriting of existing records,
     // global mode (all ranks take part; the primary rank writes these non-lattice data),
     // no checksums.
  DataPutHandlerSF<QuarkSmearingHandler,LevelKey,vector<double>> DHput(*this,eigvals_file,
                                                                       laph_eigvals_file_id);
  vector<double> lambda(nTime);
  for (int k=0;k<nEigvecs;++k){
        // QUDA stores the eigenvalue of level k on time slice t at index nEigvecs*t + k.
        // -Laplacian is Hermitian, so only the real part is kept; the factor 6 converts
        // QUDA's operator (-Laplacian)/6 back to -Laplacian.
     for (int t=0;t<nTime;++t){
        lambda[t]=quda_laplace_scale*real(quda_eigvals[size_t(nEigvecs)*size_t(t)+size_t(k)]);}
     DHput.putData(LevelKey(k),lambda);}
 }   // end of scope: the DHput destructor writes the record map and closes the file
 printLaph(make_str("LapH eigenvalues written: ",nEigvecs," records (one per level) of ",nTime,
                    " time slices each"));
}


//writes the header of the eigenvalue file (single-file version of writeHeader)
void QuarkSmearingHandler::writeHeader(XMLHandler& xmlw)
{
 xmlw.set_root("LaphEigenvalues");
 XMLHandler xmltmp;
 gSmearPtr->output(xmltmp); xmlw.put_child(xmltmp);
 uPtr->output(xmltmp); xmlw.put_child(xmltmp);
 qSmearPtr->output(xmltmp); xmlw.put_child(xmltmp);
}


//returns true if the header of an eigenvalue file matches this handler (single-file version)
bool QuarkSmearingHandler::checkHeader(XMLHandler& xml_in)
{
 if (xml_tag_count(xml_in,"LaphEigenvalues")!=1) return false;
 XMLHandler xmlr(xml_in,"LaphEigenvalues");
 try {
       // The info constructors throw if their XML is missing or invalid.  The comparisons use
       // operator== rather than checkEqual, because checkEqual prints the two infos before throwing
       // (the smearing infos on std::cerr of every rank); the caller prints one message instead.
       // (GaugeConfigurationInfo::operator== ignores the file name and format of the config.)
    GaugeConfigurationInfo gauge_check(xmlr);
    GluonSmearingInfo gsmear_check(xmlr);
    QuarkSmearingInfo qsmear_check(xmlr);
    return ((*uPtr==gauge_check)&&(*gSmearPtr==gsmear_check)&&(*qSmearPtr==qsmear_check));}
 catch(const std::exception& xp) { return false;}
}

// ******************************************************************
}
