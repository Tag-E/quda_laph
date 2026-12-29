#include "tier5_handlers/quark_smearing_handler.h"
#include "tier5_handlers/gluon_smearing_handler.h"
#include "tier5_handlers/field_ops.h"
#include "tier5_handlers/host_global.h"
#include "tier3_io/hdf5_handler.h"       // HDF5Handler: the HDF5 eigenvector and eigenvalue files
#include "tier3_io/laph_h5_layout.h"     // LaphH5Layout: their layout, attributes and file names
#include "tier1_infrastructure/stop_watch.h"
#include "tier1_infrastructure/laph_stdio.h"   // printLaph, errorLaph, make_str, make_strf
#include "tier1_infrastructure/utils.h"        // fileExists, tidyNameOfFile, isPrimaryRank
#include "tier2_containers/array.h"            // Array: the table of eigenvalues of the extra checks

#ifdef ARCH_PARALLEL
#include <mpi.h>        // MPI_Comm_create_group, MPI_Bcast: the broadcast of the phase factors
#endif

#if defined(USE_GSL_CBLAS)
#include "gsl_cblas.h"
#elif defined(USE_OPENBLAS)
#include "cblas.h"
#endif

#include <sys/stat.h>   // stat(), S_ISDIR: file type of a path (used for the eigenvalue output checks)
#include <unistd.h>     // access(): write permission of a directory


using namespace std;

namespace LaphEnv {


 // **************************************************************
 // *                                                            *
 // *   File-local helpers for the optional eigenvalue file      *
 // *                                                            *
 // **************************************************************

    // An anonymous namespace makes these names visible in this file only.
namespace {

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

    // The eigenvalues of -Laplacian as a (T, nev) table, eigenvalues[t, k] at index nev*t + k: the real parts of
    // QUDA's eigenvalues (index nev*t + k too) times quda_laplace_scale.  -Laplacian is Hermitian, so the
    // imaginary parts are rounding errors.
std::vector<double> laplacian_eigenvalues(const std::vector<std::complex<double>>& quda_eigvals)
{
 std::vector<double> lambda(quda_eigvals.size());
 for (size_t i=0;i<lambda.size();++i) lambda[i]=quda_laplace_scale*std::real(quda_eigvals[i]);
 return lambda;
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
           // requested, output to the HDF5 eigenvector file.

/*Compute the Laph Eigenvectors simultaneously on all time slices and put the result into HostGlobal;
*if `print_eigvals` is `true` prints the eigenvalues to `stdout`; if `laph_eigvals_file` is not
*empty, writes the eigenvalues of -Laplacian to that file (see the header for the format).
*@note No-op (returns after logging) if the HDF5 eigenvector file of the stub already
*      exists: the computation is skipped.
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
    // (blanks trimmed; a name starting with "NOM_" counts as empty; ".h5" appended if missing);
    // empty = no eigenvalue file
 const string eigvals_raw(tidyNameOfFile(laph_eigvals_file));
 const string eigvals_file((eigvals_raw.empty())?string():LaphH5Layout::fileName(eigvals_raw));

    // check to see if the eigenvector file exists already (a file under its final name is
    // complete: it is written under a temporary name and renamed at the end)
 if (!smearedQuarkFileStub.empty()){
    const string evec_file(eigenvectorFileName());
    if (fileExists(evec_file)){
       printLaph(make_str("file ",evec_file," already exists:\n",
                 " ... will not overwrite so computation aborted\n\n"));
          // The eigenvalues only come out of the eigensolve, which is skipped here, so a
          // requested eigenvalue file cannot be produced in this run: say so clearly, and say
          // whether an existing eigenvalue file is usable.  (fileExists and the inspection are
          // collective and broadcast, so all ranks take the same branch.)  The messages are
          // built with std::string "+" because make_str accepts at most 12 extra arguments.
          // Both warnings advise removing the eigenvector file and running again, which is
          // safe only before the first perambulator job of this configuration: perambulators
          // belong to the eigenvectors they were computed from, and a new eigensolve need not
          // reproduce them (wiki/quark_smearing_handler.md#the-eigenvalue-file-this-fork).
          // Each warning therefore ends with this caution.
       if (!eigvals_file.empty()){
          const string keep_evecs_caution(
                "\nDo not do this if perambulators were already computed from\n"+evec_file
                +":\nthey belong to its eigenvectors, which a new eigensolve need not\n"
                +"reproduce (nearly degenerate levels may come out in another basis).\n"
                +"Read the eigenvalues from the dataset eigenvalues of that file instead.");
          string problem;
          if (!fileExists(eigvals_file)){
             printLaph(warning_frame+"WARNING: the requested LapH eigenvalue file\n   "+eigvals_file
                       +"\nwas NOT written: the eigensolve was skipped because the LapH\n"
                       +"eigenvector file "+evec_file+" already exists,\n"
                       +"and the eigenvalues are only available from an eigensolve.\n"
                       +"The eigenvector file holds them too (its dataset eigenvalues).  To obtain\n"
                       +"the eigenvalue file, remove (or move) the file\n"
                       +evec_file+" and rerun this task: the\n"
                       +"eigenvectors and the eigenvalues are then both recomputed and written."
                       +keep_evecs_caution+warning_frame);}
          else if (inspectExistingLaphEigenvaluesFile(eigvals_file,problem)==EigvalsFileState::Matching){
             printLaph(make_str("LapH eigenvalue file ",eigvals_file,
                                " already exists and matches this task: left untouched\n"));}
          else{
             printLaph(warning_frame+"WARNING: the requested LapH eigenvalue file\n   "+eigvals_file
                       +"\nalready exists but "+problem+"\nIt is left untouched.  No valid eigenvalue "
                       +"file can be produced in this run,\nbecause the eigensolve was skipped (the "
                       +"LapH eigenvector file\n"+evec_file+" already exists).\n"
                       +"To obtain both, remove the eigenvalue file AND the file\n"+evec_file
                       +", then rerun this task."+keep_evecs_caution+warning_frame);}}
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
    // eigenvector file would exist yet, and a rerun recomputes and writes everything.  The
    // reverse order would let the "eigenvector file exists" rule above block the eigenvalue
    // file forever.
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

    // output the eigenvectors and their eigenvalues to the HDF5 eigenvector file if requested

 iotimer.reset();iotimer.start();
 if (!smearedQuarkFileStub.empty()){
    printLaph("Outputting results to file as requested");
    writeLaphEigenvectorFile(laphEigvecs,laphEigvals);}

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

    // the HDF5 eigenvector file: its header must match this handler's smearing (checked on the primary rank,
    // the answer broadcast), and its dataset eigvecs must hold nlevels eigenvectors of this lattice
 const string evec_file(eigenvectorFileName());
 if (!fileExists(evec_file)){
    printLaph(make_str("LapH eigenvector file ",evec_file," not found"));
    return false;}
 const string dset(LaphH5Layout::datasetName(LaphH5Kind::Eigenvectors));
 {HDF5Handler h5(evec_file,HDF5Handler::Mode::ReadOnly,HDF5Handler::Sharing::Primary);
  if (!h5.hasAttribute("/","header_xml")){
     printLaph(make_str("file ",evec_file," is not a LapH eigenvector file (no header_xml)"));
     return false;}
  XMLHandler header;
  header.set_from_string(h5.getStringAttribute("/","header_xml"));
  if (!checkEigenvectorHeader(header)){
        // both sides in the log: the header of the file, then the gauge configuration of this task (the
        // smearing parameters of the task are printed by the task itself, at its start)
     printLaph(make_str("the header of the LapH eigenvector file ",evec_file," does not match this task:\n",
                        header.output(),"\nthe gauge configuration of this task:\n",uPtr->output()));
     return false;}
  vector<uint64_t> dims=(h5.hasObject(dset))?h5.getDims(dset):vector<uint64_t>();
  if ((dims.size()!=6)||(dims[1]!=nlevels)){
     printLaph(make_str("the LapH eigenvector file ",evec_file," does not hold ",nlevels," eigenvectors"));
     return false;}}

    // every rank reads its sublattice of each eigenvector, collectively, in the precision of the file
    // (converted to the precision of the run if they differ)
 StopWatch iotimer; iotimer.start();
 theLaphEigvecs.resize(nlevels);
 {HDF5Handler h5(evec_file,HDF5Handler::Mode::ReadOnly,HDF5Handler::Sharing::Collective);
  for (uint k=0;k<nlevels;++k){
     h5.readLattField(dset,{HDF5Handler::AxisT,int64_t(k),HDF5Handler::AxisZ,HDF5Handler::AxisY,
                            HDF5Handler::AxisX},theLaphEigvecs[k],FieldSiteType::ColorVector);}}
 iotimer.stop();
 printLaph(make_strf("read %d LapH eigenvectors from %s in %g seconds",int(nlevels),evec_file,
                     iotimer.getTimeInSeconds()));
 return true;
}


//the name of the HDF5 eigenvector file
string QuarkSmearingHandler::eigenvectorFileName() const
{
 return LaphH5Layout::fileName(smearedQuarkFileStub);
}


//writes the eigenvectors and their eigenvalues to the HDF5 eigenvector file
void QuarkSmearingHandler::writeLaphEigenvectorFile(const vector<LattField>& laph_evecs,
                                                    const vector<complex<double>>& quda_eigvals)
{
 const int nEigvecs=laph_evecs.size();
 const int nTime=uPtr->getTimeExtent();
 const vector<int>& ext=LayoutInfo::getLattExtents();
 const string evec_file(eigenvectorFileName());
 const string tmp_file(HDF5Handler::temporaryName(evec_file));
 const string dset(LaphH5Layout::datasetName(LaphH5Kind::Eigenvectors));
 const string evdset(LaphH5Layout::datasetName(LaphH5Kind::Eigenvalues));
 if (quda_eigvals.size()!=size_t(nEigvecs)*size_t(nTime)){
    errorLaph(make_str("writeLaphEigenvectorFile: expected ",nEigvecs," x ",nTime," eigenvalues but got ",
                       quda_eigvals.size()));}
    // the eigenvectors are written in the host precision of the run (LattField::bytesPerWord)
 const bool dp=(LattField::bytesPerWord()==sizeof(complex<double>));
 const H5Number kind=(dp)?H5Number::Complex128:H5Number::Complex64;
 HDF5Handler::makeParentFolders(evec_file);

    // (1) the primary rank creates the file under its temporary name: the attributes, the eigenvalues (T, nev)
    //     and the dataset eigvecs (T, nev, Lz, Ly, Lx, 3), allocated but not yet written
 {HDF5Handler h5(tmp_file,HDF5Handler::Mode::Create,HDF5Handler::Sharing::Primary);
  XMLHandler header;
  eigenvectorHeader(header);
  LaphH5Layout::writeCommonAttributes(h5,LaphH5Kind::Eigenvectors,uPtr->getEnsembleName(),
                                      uPtr->getConfigNumber(),nEigvecs,header.str());
  LaphH5Layout::writePrecisionAndExtents(h5,(dp)?"double":"single");
  h5.setStringAttribute("/","phase_convention",LaphH5Layout::eigvecPhaseConventionText());
  h5.setBoolAttribute("/","eigenvalues_available",true);
  vector<double> lambda(laplacian_eigenvalues(quda_eigvals));
  h5.writeSmallDataset(evdset,H5Number::Float64,{uint64_t(nTime),uint64_t(nEigvecs)},lambda.data());
  h5.setStringAttribute(evdset,"axes",LaphH5Layout::axes(LaphH5Kind::Eigenvalues));
  h5.setStringAttribute(evdset,"source","computed by quda_laph's LapH eigensolve (6 times the eigenvalues of "
                        "QUDA's Laplace operator), in full double precision");
  h5.createDataset(dset,kind,{uint64_t(nTime),uint64_t(nEigvecs),uint64_t(ext[2]),uint64_t(ext[1]),
                              uint64_t(ext[0]),uint64_t(FieldNcolor)});}

    // (2) all ranks write their sublattice of each eigenvector, collectively, into eigvecs[:, k]
 {HDF5Handler h5(tmp_file,HDF5Handler::Mode::ReadWrite,HDF5Handler::Sharing::Collective);
  for (int k=0;k<nEigvecs;++k){
     h5.writeLattField(dset,{HDF5Handler::AxisT,int64_t(k),HDF5Handler::AxisZ,HDF5Handler::AxisY,
                             HDF5Handler::AxisX},laph_evecs[k]);
     printLaph(make_str("Level ",k," with max ",nEigvecs-1," done"));}}

    // (3) complete: the bookkeeping attributes, then the file gets its name
 {HDF5Handler h5(tmp_file,HDF5Handler::Mode::ReadWrite,HDF5Handler::Sharing::Primary);
  LaphH5Layout::writeCompleteness(h5,uint64_t(nEigvecs),0);}
 HDF5Handler::commitTemporary(tmp_file,evec_file);
 printLaph(make_str("LapH eigenvectors and eigenvalues written to ",evec_file));
}


//the header of the eigenvector file
void QuarkSmearingHandler::eigenvectorHeader(XMLHandler& xmlw) const
{
 xmlw.set_root("LaphEigenvectors");
 XMLHandler xmltmp;
 gSmearPtr->output(xmltmp); xmlw.put_child(xmltmp);
 uPtr->output(xmltmp); xmlw.put_child(xmltmp);
 qSmearPtr->output(xmltmp); xmlw.put_child(xmltmp);
}

//returns true if the eigenvector-file header has the same gluon smearing, quark smearing (sigma and number
//of eigenvectors) and gauge configuration as this handler; for the configuration only its identity is compared
//(ensemble name, configuration number, Markov chain number), see below
bool QuarkSmearingHandler::checkEigenvectorHeader(XMLHandler& xml_in)
{
 if (xml_tag_count(xml_in,"LaphEigenvectors")!=1) return false;
 XMLHandler xmlr(xml_in,"LaphEigenvectors");
 try {
    GluonSmearingInfo gsmear_check(xmlr);
    gSmearPtr->checkEqual(gsmear_check);
    QuarkSmearingInfo qsmear_check(xmlr);
    qSmearPtr->checkEqual(qsmear_check);
       // The gauge configuration of the file.  Upstream had this comparison commented out ("TO MATCH USQCD
       // CHANGE LATER!!"), so the eigenvectors of another configuration were read without a message; this fork
       // compares it (wiki/quark_smearing_handler.md#notes).  The constructor throws if the header has no
       // readable <GaugeConfigurationInfo> (every eigenvector file written by quda_laph has one, see
       // eigenvectorHeader): the catch below then refuses the file.  Only the identity of the configuration is
       // compared, not GaugeConfigurationInfo::operator==: the Laplacian is built from the spatial links of
       // this configuration alone, so the eigenvectors do not depend on the fermion boundary condition in time,
       // the anisotropy or the label <ConfigType>, which a perambulator task may set differently (nor on the
       // file name and format, which operator== ignores as well).
    GaugeConfigurationInfo gauge_check(xmlr);
    if ((gauge_check.getEnsembleName()!=uPtr->getEnsembleName())
      ||(gauge_check.getConfigNumber()!=uPtr->getConfigNumber())
      ||(gauge_check.getMarkovChainNumber()!=uPtr->getMarkovChainNumber())) return false;}
 catch(const std::exception& xp) { return false;}
 return true;
}


// ******************************************************************
// *                                                                *
// *   LapH eigenvalue file                                         *
// *                                                                *
// *   One HDF5 file (path chosen freely, independent of the        *
// *   eigenvector stub, ".h5" appended if missing) with the        *
// *   dataset eigenvalues (T, nev): eigenvalues[t, k] =            *
// *   lambda_k(t), the k-th eigenvalue of -Laplacian on time       *
// *   slice t (lattice units), and the attributes of               *
// *   wiki/Output-files.md (header_xml: <LaphEigenvalues>).        *
// *                                                                *
// ******************************************************************


//checks before the eigensolve whether the eigenvalue file can and should be written
bool QuarkSmearingHandler::prepareLaphEigenvaluesOutput(const string& eigvals_file,
                                                        const string& smeared_gauge_file)
{
    // (1) The eigenvalue file must not be one of the other files this task reads or writes.
    //     Only the spelled names are compared, so e.g. "./a" and "a" are not recognised as
    //     the same file; this check catches copy-and-paste mistakes in the input.
 const string gauge_file(tidyNameOfFile(smeared_gauge_file));
 if ((!gauge_file.empty())&&(eigvals_file==LaphH5Layout::fileName(gauge_file))){
    errorLaph(make_str("The LapH eigenvalue file name ",eigvals_file," is the same as the",
                       " smeared gauge field file name: choose another <LaphEigenvaluesFileName>"));}
 if ((!smearedQuarkFileStub.empty())&&(eigvals_file==eigenvectorFileName())){
    errorLaph(make_str("The LapH eigenvalue file name ",eigvals_file," is the name of the",
                       " eigenvector file: choose another <LaphEigenvaluesFileName>"));}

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

         // The existing file is unusable for this task.  If the eigenvector file is to be written
         // (non-empty stub), going on would leave an eigenvector file without a valid eigenvalue
         // file, and every later run would then skip the eigensolve (the "eigenvector file exists"
         // rule), so the eigenvalue file could not be obtained without deleting the eigenvectors.
         // Nothing expensive has been done yet, so stop here.  Without a stub nothing is
         // locked in: warn and go on (the following tasks need the eigenvectors in memory).
      string mesg("LapH eigenvalue file "+eigvals_file+"\nalready exists but "+problem+"\n");
      if (!smearedQuarkFileStub.empty()){
            // the long explanation once (primary rank), then the abort on all ranks
         printLaph(warning_frame+"ERROR: "+mesg+"It is never overwritten.  Stopping BEFORE the "
                   +"eigensolve: going on would write the\neigenvector file "+eigenvectorFileName()
                   +" without a valid eigenvalue file,\nand later runs would then skip the "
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
          // the missing folders are created, as for the other HDF5 output files (all ranks call it; the primary
          // rank creates them, and the run stops if that fails)
       HDF5Handler::makeParentFolders(eigvals_file);
       printLaph(make_str("Created the folder ",dir," of the LapH eigenvalue file"));
       printLaph(make_str("LapH eigenvalues will be written to file ",eigvals_file));
       return true;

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
    // isHDF5File never aborts (the primary rank looks, all ranks get its answer); only an HDF5 file is opened
 if (!HDF5Handler::isHDF5File(eigvals_file)){
    problem="is not a LapH eigenvalue file (not an HDF5 file, a directory, or unreadable).";
    return EigvalsFileState::Foreign;}
 HDF5Handler h5(eigvals_file,HDF5Handler::Mode::ReadOnly,HDF5Handler::Sharing::Primary);
 if (!h5.hasAttribute("/","header_xml")){
    problem="is not a LapH eigenvalue file (an HDF5 file without the attribute header_xml).";
    return EigvalsFileState::Foreign;}
 const string dset(LaphH5Layout::datasetName(LaphH5Kind::Eigenvalues));
 if ((!h5.hasObject(dset))||(!h5.hasAttribute("/","complete"))||(!h5.getBoolAttribute("/","complete"))){
    problem="is INCOMPLETE: it has no complete dataset "+dset+".";
    return EigvalsFileState::Incomplete;}
 string headerxml=h5.getStringAttribute("/","header_xml");
 XMLHandler xmlh;
 xmlh.set_from_string(headerxml);
 if (checkEigenvalueHeader(xmlh)) return EigvalsFileState::Matching;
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
    // written by the primary rank under a temporary name, then renamed: the file appears complete or not at all
 const string tmp_file(HDF5Handler::temporaryName(eigvals_file));
 {HDF5Handler h5(tmp_file,HDF5Handler::Mode::Create,HDF5Handler::Sharing::Primary);
  XMLHandler header;
  eigenvalueHeader(header);
  LaphH5Layout::writeCommonAttributes(h5,LaphH5Kind::Eigenvalues,uPtr->getEnsembleName(),
                                      uPtr->getConfigNumber(),nEigvecs,header.str());
  LaphH5Layout::writePrecisionAndExtents(h5,"double");      // eigenvalues are doubles, whatever the host precision
  h5.setStringAttribute("/","stored_quantity",LaphH5Layout::storedQuantity(LaphH5Kind::Eigenvalues));
  h5.setStringAttribute("/","ordering",LaphH5Layout::eigenvalueOrderingText());
     // eigenvalues[t, k] = 6 Re(quda_eigvals[nEigvecs*t + k]): QUDA's order is already (t, k)
  vector<double> lambda(laplacian_eigenvalues(quda_eigvals));
  h5.writeSmallDataset(LaphH5Layout::datasetName(LaphH5Kind::Eigenvalues),H5Number::Float64,
                       {uint64_t(nTime),uint64_t(nEigvecs)},lambda.data());
  LaphH5Layout::writeCompleteness(h5,uint64_t(nEigvecs),0);}
 HDF5Handler::commitTemporary(tmp_file,eigvals_file);
 printLaph(make_str("LapH eigenvalues written: ",nTime," time slices x ",nEigvecs," levels"));
}


//the header of the eigenvalue file
void QuarkSmearingHandler::eigenvalueHeader(XMLHandler& xmlw) const
{
 xmlw.set_root("LaphEigenvalues");
 XMLHandler xmltmp;
 gSmearPtr->output(xmltmp); xmlw.put_child(xmltmp);
 uPtr->output(xmltmp); xmlw.put_child(xmltmp);
 qSmearPtr->output(xmltmp); xmlw.put_child(xmltmp);
}


//returns true if the header of an eigenvalue file matches this handler
bool QuarkSmearingHandler::checkEigenvalueHeader(XMLHandler& xml_in)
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
