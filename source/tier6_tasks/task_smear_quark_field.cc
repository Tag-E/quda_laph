#include "tier6_tasks/tasks.h"
#include "tier5_handlers/quark_smearing_handler.h"
#include "tier1_infrastructure/stop_watch.h"
#include "tier1_infrastructure/laph_stdio.h"   // printLaph, errorLaph, make_str, make_strf
#include "tier1_infrastructure/utils.h"        // fileExists, tidyNameOfFile, isPrimaryRank

using namespace std;

namespace LaphEnv {


// ************************************************************************************
// *                                                                                  *
// *   Task to smear the quark field with LapH smearing and optionally write to       *
// *   file.  The eigenvectors will be stored in HostGlobal.  The input XML is        *
// *   expected to have the following form:                                           *
// *                                                                                  *
// *    <Task>                                                                        *
// *       <Name>SMEAR_QUARK_FIELD</Name>                                             *
// *       <GaugeConfigurationInfo>                                                   *
// *          <EnsembleName>CLS_A653</EnsembleName>                                   *
// *          <FileFormat>CERN</FileFormat>                                           *
// *          <ConfigType>WilsonImproved</ConfigType>                                 *
// *          <FileName>/path/cfgs/A653r000n1</FileName>                              *
// *          <ConfigNumber>1</ConfigNumber>                                          *
// *       </GaugeConfigurationInfo>                                                  *
// *       <GluonStoutSmearingInfo>                                                   *
// *          <LinkIterations>20</LinkIterations>                                     *
// *          <LinkStapleWeight>0.1</LinkStapleWeight>                                *
// *       </GluonStoutSmearingInfo>                                                  *
// *       <SmearedGaugeFileName>/path/smg_field</SmearedGaugeFileName> (see below)   *
// *       <QuarkLaphSmearingInfo>                                                    *
// *          <LaphSigmaCutoff>0.32</LaphSigmaCutoff>                                 *
// *          <NumberLaphEigvecs> 164 </NumberLaphEigvecs>                            *
// *       </QuarkLaphSmearingInfo>                                                   *
// *       <SmearedQuarkFileStub>/path/smq_field</SmearedQuarkFileStub> (see below)   *
// *       <LaphEigenvaluesFileName>/path2/eigvals</LaphEigenvaluesFileName> (below)  *
// *       <LaphEigenSolverInfo>                                                      *
// *          <ResidualTolerance>1.0e-11</ResidualTolerance>                          *
// *          <MaxIterations>200</MaxIterations>                                      *
// *          <KrylovDimension>200</KrylovDimension>                                  *
// *          <ChebyshevOrder>6</ChebyshevOrder>                                      *
// *          <MaxEigenvalue>15.0</MaxEigenvalue>                                     *
// *          <CutoffEigenvalue>0.5</CutoffEigenvalue>                                *
// *          <StartingVectorType>equal_components</StartingVectorType>               *
// *          <CheckSolution/>    (optional)                                          *
// *       </LaphEigenSolverInfo>                                                     *
// *       <Verbosity>low</Verbosity> (optional: override default)                    *
// *       <PrintEigenvalues/> (optional)                                             *
// *    </Task>                                                                       *
// *                                                                                  *
// *   If the tag <SmearedGaugeFileName> is set, then the smeared gauge field is      *
// *   read from file.  Otherwise, this routine expects that the smeared gauge        *
// *   field resides in HostGlobal; if not there, an error results.                   *
// *                                                                                  *
// *   If the tag <SmearedQuarkFileStub> is set, then the LapH eigenvectors are       *
// *   written out to ONE HDF5 file, the stub with ".h5" appended if it does not end  *
// *   in .h5 or .hdf5: dataset eigvecs (T, nev, Lz, Ly, Lx, 3), with the             *
// *   eigenvalues in the dataset eigenvalues (T, nev) (wiki/Output-files.md).        *
// *   In any case, the eigenvectors are returned in HostGlobal.                      *
// *                                                                                  *
// *   If the tag <LaphEigenvaluesFileName> is set, then the eigenvalues of           *
// *   -Laplacian (nev x T real numbers: one spectrum per time slice, lattice units)  *
// *   are written to that ONE HDF5 file (".h5" appended if missing): dataset         *
// *   eigenvalues (T, nev), header <LaphEigenvalues> in the attribute header_xml.    *
// *   Its full path is independent of the stub above: either tag, both or neither    *
// *   may be given.                                                                  *
// *     - written only when the eigensolve runs: if the eigenvector file already     *
// *       exists, the computation is skipped as before and a WARNING says that no    *
// *       eigenvalue file was written;                                               *
// *     - an existing eigenvalue file is never overwritten.  If it matches this      *
// *       task (complete, same configuration and smearing): WARNING, and the         *
// *       eigensolve still runs.  If it is unusable (incomplete, other config,       *
// *       smearing or nev, or not an eigenvalue file): the run aborts BEFORE the     *
// *       eigensolve when <SmearedQuarkFileStub> is set (going on would write the    *
// *       eigenvector file without an eigenvalue file, and later runs would then     *
// *       skip the eigensolve); without a stub: WARNING, and the run goes on;        *
// *     - the run aborts BEFORE the eigensolve if the file cannot be created         *
// *       (read-only directory, the name is a directory, or it equals the smeared    *
// *       gauge file or the eigenvector file name); a missing directory is created;  *
// *     - the tag may appear at most once, and must not be empty.                    *
// *                                                                                  *
// *   The LapH eigenvectors are removed from the gpu device memory since it is       *
// *   assumed quark propagators will subsequently be computed, so gpu memory         *
// *   will be needed for those computations.                                         *
// *                                                                                  *
// *   The default verbosity from the main program is used, unless overridden by      *
// *   the <Verbosity> tag above.                                                     *
// *                                                                                  *
// *   If the <PrintEigenvalues/> is present, then the eigenvalues on each time       *
// *   slice are printed to standard output.                                          *
// *                                                                                  *
// ************************************************************************************
	

//reads GaugeConfigurationInfo, GluonSmearingInfo,QuarkSmearingInfo and LaphEigenSolverInfo from `xmltask`;
//computes the quark smearing handler and laph eigenvectors and places them in HostGlobal;
//optionally writes the eigenvectors (<SmearedQuarkFileStub>) and/or the eigenvalues
//(<LaphEigenvaluesFileName>) to file
void doSmearQuarkField(XMLHandler& xmltask)
{

 // build info classes from xmltask, and read the optional gauge/quark file names //

 GaugeConfigurationInfo gaugeinfo(xmltask);
 GluonSmearingInfo gsmear(xmltask);
 string smeared_gauge_filename;
 xmlreadif(xmltask,"SmearedGaugeFileName",smeared_gauge_filename,"SMEAR_QUARK_FIELD");
 QuarkSmearingInfo qsmear(xmltask);
 string smeared_quark_filestub;
 xmlreadif(xmltask,"SmearedQuarkFileStub",smeared_quark_filestub,"SMEAR_QUARK_FIELD");

    // optional output file for the eigenvalues of -Laplacian: a full path, chosen independently
    // of <SmearedQuarkFileStub>.  xmlreadif reads a tag only if it appears exactly once, so a
    // repeated tag would be silently ignored: reject it explicitly instead.
 int n_eigvals_tags=xml_tag_count(xmltask,"LaphEigenvaluesFileName");
 if (n_eigvals_tags>1){
    errorLaph("SMEAR_QUARK_FIELD: the tag <LaphEigenvaluesFileName> may appear at most once");}
 string laph_eigvals_filename;
    // The XML reader throws if the tag has no text (<LaphEigenvaluesFileName/>, or only blanks);
    // the task loop would then abort with the bare message "err".  Give a clear message instead.
 try{
    xmlreadif(xmltask,"LaphEigenvaluesFileName",laph_eigvals_filename,"SMEAR_QUARK_FIELD");}
 catch(const std::exception& xp){
    errorLaph("SMEAR_QUARK_FIELD: could not read a file name from <LaphEigenvaluesFileName>"
              " (empty tag?): give a file name, or remove the tag");}
    // same clean-up as for every file name in the code (trim blanks; "NOM_..." means empty)
 laph_eigvals_filename=tidyNameOfFile(laph_eigvals_filename);

 LaphEigenSolverInfo eigsolveinfo(xmltask);
    // change verbosity from default if requested
 Verbosity task_verbosity(getVerbosity());
 if (xml_read_if(xmltask,task_verbosity)){
    setVerbosity(task_verbosity.getQudaValue());}
 bool print_eigvals=false;
 if (xml_tag_count(xmltask,"PrintEigenvalues")>0){
    print_eigvals=true;}

 // print banner and info-class summaries to stdout //

 printLaph("\n");
 printLaph(" *************************************************************");
 printLaph(" *                                                           *");
 printLaph(" *   Laph Task: Smear the quark field by computing the       *");
 printLaph(" *              eigenvectors of the smeared-covariant        *");
 printLaph(" *              Laplacian, write to file or the Host Global  *");
 printLaph(" *                                                           *");
 printLaph(" *************************************************************\n\n");
 printLaph(make_strf("%s",gaugeinfo.output()));
 printLaph(make_strf("\n%s",gsmear.output()));
 if (!smeared_gauge_filename.empty()){
    printLaph(make_strf("Smeared gauge field file name = %s",smeared_gauge_filename));}
 printLaph(make_strf("\n%s",qsmear.output()));
 if (!smeared_quark_filestub.empty()){
    printLaph(make_strf("Smeared quark field file stub = %s",smeared_quark_filestub));}
 if (!laph_eigvals_filename.empty()){
    printLaph(make_str("LapH eigenvalues file name = ",laph_eigvals_filename));}
 else if (n_eigvals_tags==1){     // only possible with a "NOM_..." name (see tidyNameOfFile)
    printLaph("Note: <LaphEigenvaluesFileName> is empty: no eigenvalue file will be written");}
 printLaph(make_strf("\n%s",eigsolveinfo.output()));

    // create the handler (in write mode)

 QuarkSmearingHandler Q(gsmear,gaugeinfo,qsmear,smeared_quark_filestub,false);
 StopWatch outer; outer.start();
 Q.computeLaphEigenvectors(eigsolveinfo,smeared_gauge_filename,print_eigvals,
                           laph_eigvals_filename);

 // stop timer and report total time + success to stdout //

 outer.stop();
 printLaph(make_strf("SMEAR_QUARK_FIELD task: total time = %g seconds",
                     outer.getTimeInSeconds()));
 printLaph("SMEARED_QUARK_FIELD task: ran successfully\n");
} 

// ******************************************************************
}
