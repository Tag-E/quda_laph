#include "tier6_tasks/tasks.h"
#include "tier5_handlers/perambulator_handler.h"
#include "tier1_infrastructure/stop_watch.h"
#include <algorithm>   // std::transform (lower-casing the <TestingMode> value)
#include <cctype>      // std::tolower

using namespace std;

namespace LaphEnv {


/**
 * @brief Reads the optional task flag @c \<TestingMode\> (a direct child of @c \<Task\>).
 *
 * The perambulator tasks compute the FULL set by default (all source LapH eigenvectors, and for
 * LAPH_GENER_PERAMBULATORS also all insertion times between source and sink and all 16 inserted
 * Dirac matrices).  Selecting subsets of these is allowed only in testing mode:
 * @code
 *   <Task>
 *      <Name>LAPH_GENER_PERAMBULATORS</Name>
 *      <TestingMode>true</TestingMode>
 *      ...
 * @endcode
 * Accepted values (case insensitive, surrounding blanks ignored):
 *   - @c true, @c yes, @c y, @c 1, or an empty tag @c \<TestingMode/\>  -> testing mode ON;
 *   - @c false, @c no, @c n, @c 0                                      -> OFF (same as no tag).
 * Anything else, or more than one @c \<TestingMode\> tag, is an error (a typo must not silently
 * switch the mode).
 *
 * @param xmltask   the @c \<Task\> XML element
 * @param taskname  task name, used in the messages
 * @return @c true if testing mode is on
 */
static bool read_testing_mode(XMLHandler& xmltask, const string& taskname)
{
     // xml_tag_count counts the root (<Task>) and its direct children only
 int ntags=xml_tag_count(xmltask,"TestingMode");
 if (ntags==0) return false;                       // default: no testing mode
 if (ntags>1){
    errorLaph(make_str(taskname,": more than one <TestingMode> tag"));}
     // new handler rooted at the <TestingMode> element; the third argument "true" restricts
     // the search to the root and its direct children (as for xml_tag_count above)
 XMLHandler xmlt(xmltask,string("TestingMode"),true);
 string value;
 if (xmlt.is_simple_element()){
       // the element has exactly one text child: take it, without tabs/newlines and
       // leading/trailing blanks (tidyString), and in lower case (std::transform applies
       // std::tolower to each character, writing the result in place)
    value=tidyString(xmlt.get_text_content());
    std::transform(value.begin(),value.end(),value.begin(),
                   [](unsigned char c){return char(std::tolower(c));});}
 else if (!xmlt.is_empty_tag()){
       // neither text nor empty (e.g. it contains other tags)
    errorLaph(make_str(taskname,": <TestingMode> must contain true or false"));}
     // an empty tag <TestingMode/> (or <TestingMode></TestingMode>) means "on",
     // like the other flags of the tasks (<PrintCoefficients/>, <ExtraSolutionChecks/>)
 if ((value.empty())||(value=="true")||(value=="yes")||(value=="y")||(value=="1")) return true;
 if ((value=="false")||(value=="no")||(value=="n")||(value=="0")) return false;
 errorLaph(make_str(taskname,": invalid value '",value,"' in <TestingMode>: use true or false"));
 return false;   // not reached (errorLaph aborts); avoids a "missing return" warning
}


//prints a prominent notice when testing mode is on, so that it cannot go unnoticed in the log
static void print_testing_mode_banner(const string& taskname, const string& what)
{
 printLaph("\n ###########################################################################");
 printLaph(make_str(" #  ",taskname,": TESTING MODE is ON"));
 printLaph(make_str(" #  Subsets of ",what," may be selected in the input,"));
 printLaph(" #  so the output files may NOT contain the full set.  Do not use this");
 printLaph(" #  mode for production runs.");
 printLaph(" ###########################################################################\n");
}

	
// *****************************************************************************************
// *                                                                                       *
// *   Task to compute the LapH quark perambulators and write to file(s).                  *
// *   The input XML is expected to have the following  form:                              *
// *                                                                                       *
// *      <Task>                                                                           *
// *         <Name>LAPH_QUARK_PERAMBULATORS</Name>                                         *
// *         <QuarkPerambulatorInfo>                                                       *
// *            <GaugeConfigurationInfo>                                                   *
// *               <EnsembleName>CLS_A653</EnsembleName>                                   *
// *               <FileFormat>CERN</FileFormat>                                           *
// *               <ConfigType>WilsonImproved</ConfigType>                                 *
// *               <FileName>/path/A653r000n1</FileName>                                   *
// *               <ConfigNumber>1</ConfigNumber>                                          *
// *               <FermionTimeBC>antiperiodic</FermionTimeBC>                             *
// *            </GaugeConfigurationInfo>                                                  *
// *            <GluonStoutSmearingInfo>                                                   *
// *               <LinkIterations>20</LinkIterations>                                     *
// *               <LinkStapleWeight>0.1</LinkStapleWeight>                                *
// *            </GluonStoutSmearingInfo>                                                  *
// *            <QuarkLaphSmearingInfo>                                                    *
// *               <LaphSigmaCutoff>0.32</LaphSigmaCutoff>                                 *
// *               <NumberLaphEigvecs> 32 </NumberLaphEigvecs>                             *
// *            </QuarkLaphSmearingInfo>                                                   *
// *            <SmearedQuarkFileStub>/path/sq_field</SmearedQuarkFileStub> (see below)    *
// *            <QuarkActionInfo>                                                          *
// *               <Name> WILSON_CLOVER </Name>                                            *
// *               <Flavor> ud </Flavor>                                                   *
// *               <Kappa>0.1365716</Kappa>                                                *
// *               <clovCoeff>2.0668577</clovCoeff>                                        *
// *               <TimeBC> antiperiodic </TimeBC>                                         *
// *             </QuarkActionInfo>                                                        *
// *            <FileListInfo>/path/quark_perambs_1</FileNameStub>                         *
// *               <MinFileNumber>0</MinFileNumber>                                        *
// *               <MaxFileNumber>200</MaxFileNumber>                                      *
// *            </FileListInfo>                                                            *
// *            <InverterInfo>                                                             *
// *               <Name>BICGSTAB</Name>                                                   *
// *               <Tolerance>1.0e-11</Tolerance>                                          *
// *               <MaxIterations>35000</MaxIterations>                                    *
// *            </InverterInfo>                                                            *
// *            <ExtraSolutionChecks/> (optional)                                          *
// *         </QuarkPerambulatorInfo>                                                      *
// *         <ComputationSet>                                                              *
// *            <UseMultiSrcInverter> yes </UseMultiSrcInverter> (optional: yes default)   *
// *            <NumSinksBeforeProject>  4 </NumSinksBeforeProject>                        *
// *            <NumSinksInProjectBatch> 4 </NumSinksInProjectBatch>                       *
// *            <NumEigsInProjectBatch>  4 </NumEigsInProjectBatch>                        *
// *            <Computation>                                                              *
// *               <SourceTime>8</SourceTime>          (all source eigvecs: the default)   *
// *            </Computation>                                                             *
// *            <Computation>                                                              *
// *               <SourceTime>12</SourceTime>                                             *
// *            </Computation>                                                             *
// *         </ComputationSet>                                                             *
// *         <Verbosity>full</Verbosity>  (optional: override default)                     *
// *         <PrintCoefficients/>  (optional)                                              *
// *         <ReportGflops/>  (optional)                                                   *
// *         <TestingMode>false</TestingMode>  (optional: false default, see below)        *
// *      </Task>                                                                          *
// *                                                                                       *
// *   By default every <Computation> computes the FULL perambulator of its source time:   *
// *   all sink times, all sink and source spins, all nev sink AND all nev source LapH     *
// *   eigvecs, i.e. T x nev x nev x Nspin x Nspin complex numbers per source time.        *
// *                                                                                       *
// *   TESTING MODE: with <TestingMode>true</TestingMode> a subset of source eigvecs may   *
// *   be selected in a <Computation>, with either of                                      *
// *               <SourceLaphEigvecIndices>12 17 23 24 25</SourceLaphEigvecIndices>       *
// *               <SourceLaphEigvecIndexMin>24</SourceLaphEigvecIndexMin>                 *
// *               <SourceLaphEigvecIndexMax>31</SourceLaphEigvecIndexMax>                 *
// *   Without testing mode these tags are accepted only if they select all nev eigvecs    *
// *   (e.g. Min 0, Max nev-1); a real subset aborts the task.  A repeated tag, or only    *
// *   one of Min/Max, also aborts (it would silently give all eigvecs).  (Values of       *
// *   <TestingMode>: true/yes/1 or empty tag = on; false/no/0 = off.)                     *
// *                                                                                       *
// *   If the tag <SmearedQuarkFileStub> is set, then the LapH eigenvectors will be read   *
// *   from file.  Otherwise, this task expects that the LapH eigenvectors already         *
// *   reside in HostGlobal; otherwise, an error results.                                  *
// *                                                                                       *
// *   The default verbosity from the main program is used, unless overridden by           *
// *   the <Verbosity> tag above.                                                          *
// *                                                                                       *
// *   The following tags relate to control of the computations:                           *
// *      <UseMultiSrcInverter>  -- yes or no (yes can speed up, uses more memory)         *
// *      <NumSinksBeforeProject>  -- number of inversions to do before projecting         *
// *                                  onto Laph evs (the number to do in multi-src)        *
// *      <NumSinksInProjectBatch> -- while projecting onto Laph evs, the number of        *
// *                                  quark sinks to project at a time as one batch        *
// *                                  (generally should be same as value for previous tag) *
// *      <NumEigsInProjectBatch> -- number of Laph evs to project at a time as one batch  *
// *                                                                                       *
// *   If the <PrintCoefficients/> is present, then the coefficients are printed           *
// *   to standard output.                                                                 *
// *                                                                                       *
// *   If a run stops before the end (e.g. job time limit), it can simply be restarted     *
// *   with the same input: the records already on file are not recomputed (unless the     *
// *   file mode is overwrite).  Results of separate runs saved into separate file sets    *
// *   (e.g. different source times, or, in testing mode, different sets of source ev      *
// *   indices) can be combined into a single file set for subsequent reading to compute   *
// *   correlators with the LAPH_MERGE_PERAMBULATORS task.                                 *
// *                                                                                       *
// *   FILE NAMES AND REPEATED RUNS.  The files are FileNameStub.N, N = MinFileNumber ..   *
// *   MaxFileNumber; N says nothing about the content.  The source time and source spin   *
// *   of a file (its FileKey) are in its XML header.  When the task starts, it reads the  *
// *   headers of all existing files of the stub; a FileKey not yet on file gets a new     *
// *   file with the first free suffix N.  Hence runs done ONE AFTER ANOTHER with the same *
// *   stub (e.g. one source time per run) never overwrite or skip each other's data.      *
// *   Two jobs running AT THE SAME TIME must NOT share a FileNameStub (suffix race,       *
// *   duplicated FileKeys): give each job its own stub.  The suffix map (suffix -> source *
// *   time, source spin) is printed before and after the computation; the second print    *
// *   also lists the files created by this run.  See                                      *
// *   wiki/perambulator_handler.md#repeated-and-concurrent-runs.                          *
// *                                                                                       *
// *****************************************************************************************


//reads GaugeConfigurationInfo, GluonSmearingInfo,QuarkSmearingInfo, QuarkActionInfo, FileListInfo and InverterInfo from `xmltask`;
//computes perambulators and writes them directly to file (LapH eigenvectors are taken from HostGlobal, or read from
//the files of <SmearedQuarkFileStub> if they are not there)
void doLaphQuarkPerambulators(XMLHandler& xmltask)
{

 // build info classes from xmltask, and read the various control flags and options //

 if (xml_tag_count(xmltask,"QuarkPerambulatorInfo")!=1){
    errorLaph("Must have one <QuarkPerambulatorInfo> tag");}
 XMLHandler xmlr(xmltask,"QuarkPerambulatorInfo");
 GaugeConfigurationInfo gaugeinfo(xmlr);
 GluonSmearingInfo gSmear(xmlr);
 QuarkSmearingInfo qSmear(xmlr);
 string smeared_quark_filestub;
 xmlreadif(xmlr,"SmearedQuarkFileStub",smeared_quark_filestub,"LAPH_QUARK_PERAMBULATORS");
 QuarkActionInfo quark(xmlr);
 FileListInfo files(xmlr);
 InverterInfo invinfo(xmlr);
 bool upper_spin_only=false;
 if (xml_tag_count(xmlr,"UpperSpinComponentsOnly")>0){
    upper_spin_only=true;}
 bool extra_soln_check=false;
 if (xml_tag_count(xmlr,"ExtraSolutionChecks")>0){
    extra_soln_check=true;}
    // change verbosity from default if requested
 Verbosity task_verbosity(getVerbosity());
 if (xml_read_if(xmltask,task_verbosity)){
    setVerbosity(task_verbosity.getQudaValue());}
 bool print_coeffs=false;
 if (xml_tag_count(xmltask,"PrintCoefficients")>0){
    print_coeffs=true;}
 bool report_gflops=false;
 if (xml_tag_count(xmltask,"ReportGflops")>0){
    report_gflops=true;}
    // testing mode: only then may a subset of source LapH eigvecs be selected
    // (by default all nev are computed for every source time)
 bool testing_mode=read_testing_mode(xmltask,"LAPH_QUARK_PERAMBULATORS");
 PerambulatorHandler::Mode mode=PerambulatorHandler::Compute;

 // print banner and info-class summaries to stdout //

 printLaph("\n");
 printLaph(" ***********************************************************");
 printLaph(" *                                                         *");
 printLaph(" *   Laph Task: Compute the quark perambulators            *");
 printLaph(" *              and write to file                          *");
 printLaph(" *                                                         *");
 printLaph(" ***********************************************************\n");
 if (testing_mode){
    print_testing_mode_banner("LAPH_QUARK_PERAMBULATORS","source LapH eigenvectors");}
 printLaph(make_strf("\n%s\n",gaugeinfo.output()));
 printLaph(make_strf("\n\nGluon Smearing:\n%s\n",gSmear.output()));
 printLaph(make_strf("\n\nQuark Smearing:\n%s\n",qSmear.output()));
 if (!smeared_quark_filestub.empty()){
    printLaph(make_strf("SmearedQuarkFileStub: %s",smeared_quark_filestub));}
 printLaph(make_str("\nQuarkAction:\n",quark.output()));
 printLaph(make_str("\nInverter Info:\n",invinfo.output()));
 if (upper_spin_only){
    printLaph("Only upper spin components used");}
 else{
    printLaph("All spin components used");}
 if (extra_soln_check){
    printLaph("Extra solution checks will be performed");}

     // create handler
 PerambulatorHandler Q(gaugeinfo,gSmear,qSmear,quark,files,
                       smeared_quark_filestub,upper_spin_only,mode);

    // read the set of computations (time sources, src eigvec indices: all by default,
    // a subset only in testing mode) as well as the batching parameters
 XMLHandler xmlcmp(xmltask,"ComputationSet");
 Q.setComputationSet(xmlcmp,testing_mode);

     // set the inverter info

 Q.setInverter(invinfo);
 printLaph("Inverter initialized in PerambulatorHandler");
    // suffix map = which file FileNameStub.N holds which FileKey (source time, source
    // spin).  At this point it lists only the files that were already on disk when the
    // handler was created (their headers are read by the constructor).
 printLaph("\nSuffix map BEFORE the computation (files already on disk):");
 Q.outputSuffixMap();

     // now do the computations!
 StopWatch outer; outer.start();
 Q.computePerambulators(extra_soln_check,print_coeffs,report_gflops);

 // stop timer and report total time + success to stdout //

 outer.stop();

    // Print the suffix map again.  A FileKey that was not on file gets a NEW file during
    // computePerambulators (first free suffix N), and the output handler adds it to its
    // in-memory file map.  This second print is therefore the only place in the log that
    // says which suffix N holds the source times computed by this run (the file name
    // itself does not contain the source time).  Cost: outputSuffixMap() only loops over
    // that in-memory std::map (at most MaxFileNumber-MinFileNumber+1 entries) and prints on
    // the primary rank; no file is opened and no MPI communication is done, so the run
    // time is unaffected.  It is printed after outer.stop(), so the reported total time
    // is that of the computation alone.
 printLaph("\nSuffix map AFTER the computation (includes the files created by this run):");
 Q.outputSuffixMap();

 printLaph(make_strf("LAPH_PERAMBULATORS: total time = %g secs",
           outer.getTimeInSeconds()));
 printLaph("LAPH_PERAMBULATORS: ran successfully\n"); 
} 


// *****************************************************************************************
// *                                                                                       *
// *   Task to compute the LapH generalized quark perambulators, projected to the          *
// *   momentum q of the inserted current,                                                 *
// *                                                                                       *
// *      J_G(t_f,t,t_i;q) = sum_{x} exp(-i q.x)                                           *
// *                           V^dag(t_f) M^{-1}(t_f;x,t) G M^{-1}(x,t;t_i) V(t_i)         *
// *                                                                                       *
// *   (x = global spatial coordinate of the insertion site on slice t), for all integer   *
// *   n = L q / (2 pi) with n^2 <= <InsertionMomentumSquaredMax> (q^2max, default 0 =     *
// *   zero momentum only), and write them to file(s) (records store J_G gamma_4, as for   *
// *   the perambulators, one record holding all momenta: entry iq*nev + n; see            *
// *   perambulator_handler.h for conventions and the binary file format, and              *
// *   wiki/perambulator_handler.md#the-method).                                           *
// *                                                                                       *
// *   The ORDINARY perambulators tau(t',t0) = V^dag(t') M^{-1}(t',t0) V(t0) are ALWAYS    *
// *   computed alongside, reusing the same inversions (no extra inversion), and written   *
// *   to the files of <PerambulatorFileListInfo> in the LAPH_QUARK_PERAMBULATORS format:  *
// *    - t0 = <SourceTime>, for the computed source eigvecs (all of them by default;      *
// *      source-leg inversions);                                                          *
// *    - t0 = <SinkTime>, for all eigvecs (sink-leg inversions, whenever these are done). *
// *                                                                                       *
// *   DEFAULT = FULL SET.  For each <Computation> (t_i = <SourceTime>, t_f = <SinkTime>)  *
// *   everything that needs no further inversion is computed:                             *
// *    - all nev source eigvecs (and, as always, all nev sink eigvecs),                   *
// *    - all insertion times t = min(t_i,t_f) ... max(t_i,t_f)  (|t_f-t_i|+1 times,       *
// *      both ends included, no wrap-around through the time boundary),                   *
// *    - all 16 inserted Dirac matrices G_g = gamma1^i gamma2^j gamma3^k gamma4^l,        *
// *      i,j,k,l = 0,1, gamma index g = i + 2j + 4k + 8l (Dirac-Pauli basis; the list     *
// *      with the 4x4 matrices is written into every file header),                        *
// *    - all N_q momenta of the current with n^2 <= q^2max (N_q = 1, 7, 19, 27, 33, 57,   *
// *      81 for q^2max = 0..6; q^2max is a physics choice, set in every mode),            *
// *   i.e. 16 x N_q x (|t_f-t_i|+1) x nev x nev x 4 x 4 complex numbers per computation.  *
// *   The inversions do not depend on the number of times, G's and momenta, but the       *
// *   sink-leg host memory grows with the number of times, and the contraction time and   *
// *   the file size with times x G's x momenta (all printed in the log).                  *
// *                                                                                       *
// *   TESTING MODE: with <TestingMode>true</TestingMode> subsets may be selected with     *
// *   <InsertionGammas> (in <ComputationSet>), <InsertionTimes> or <InsertionTimeMin>/    *
// *   <InsertionTimeMax>, and <SourceLaphEigvecIndices> or <SourceLaphEigvecIndexMin>/    *
// *   <SourceLaphEigvecIndexMax> (in a <Computation>), see the commented lines below.     *
// *   Without testing mode these tags are accepted only if they select exactly the        *
// *   default set; otherwise the task aborts.  A repeated tag, or only one of a Min/Max   *
// *   pair, also aborts (it would silently give the default set).                         *
// *                                                                                       *
// *   The input XML is expected to have the following form:                               *
// *                                                                                       *
// *      <Task>                                                                           *
// *         <Name>LAPH_GENER_PERAMBULATORS</Name>                                         *
// *         <QuarkPerambulatorInfo>                                                       *
// *            <GaugeConfigurationInfo> ... </GaugeConfigurationInfo>                     *
// *            <GluonStoutSmearingInfo> ... </GluonStoutSmearingInfo>                     *
// *            <QuarkLaphSmearingInfo> ... </QuarkLaphSmearingInfo>                       *
// *            <SmearedQuarkFileStub>/path/sq_field</SmearedQuarkFileStub> (optional)     *
// *            <QuarkActionInfo> ... </QuarkActionInfo>                                   *
// *            <FileListInfo>                        (generalized perambulator files)     *
// *               <FileNameStub>/path/quark_gen_perambs_1</FileNameStub>                  *
// *               <MinFileNumber>0</MinFileNumber>                                        *
// *               <MaxFileNumber>1000</MaxFileNumber>                                     *
// *            </FileListInfo>                                                            *
// *            <PerambulatorFileListInfo>            (ordinary perambulator files)        *
// *               <FileListInfo>                                                          *
// *                  <FileNameStub>/path/quark_perambs_1</FileNameStub>                   *
// *                  <MinFileNumber>0</MinFileNumber>                                     *
// *                  <MaxFileNumber>200</MaxFileNumber>                                   *
// *               </FileListInfo>                                                         *
// *            </PerambulatorFileListInfo>                                                *
// *            <InverterInfo> ... </InverterInfo>                                         *
// *            <ExtraSolutionChecks/> (optional)                                          *
// *         </QuarkPerambulatorInfo>                                                      *
// *         <ComputationSet>                                                              *
// *            <UseMultiSrcInverter> yes </UseMultiSrcInverter> (optional: yes default)   *
// *            <NumSinksBeforeProject>  8 </NumSinksBeforeProject> (inversion batch size) *
// *            <NumSinksInProjectBatch> 8 </NumSinksInProjectBatch> (see below)           *
// *            <NumEigsInProjectBatch>  8 </NumEigsInProjectBatch>  (see below)           *
// *            <InsertionMomentumSquaredMax> 6 </InsertionMomentumSquaredMax>             *
// *                         (optional, default 0: momenta n^2 <= 6 of the current, 81)    *
// *            (testing mode only:                                                        *
// *            <InsertionGammas>                                                          *
// *               <Gamma>gamma4</Gamma>                                                   *
// *               <Gamma>gamma3 gamma5</Gamma>                                            *
// *               <Gamma>1</Gamma>                                                        *
// *            </InsertionGammas>               default: the 16 gamma1^i..gamma4^l)       *
// *            <Computation>                                                              *
// *               <SourceTime>0</SourceTime>                                              *
// *               <SinkTime>12</SinkTime>                                                 *
// *               (testing mode only:                                                     *
// *               <InsertionTimes>2 4 6 8 10</InsertionTimes>                             *
// *                 or <InsertionTimeMin>1</InsertionTimeMin>                             *
// *                    <InsertionTimeMax>11</InsertionTimeMax>                            *
// *                                             default: all times 0..12)                 *
// *               (testing mode only:                                                     *
// *               <SourceLaphEigvecIndices>0 1 2 3</SourceLaphEigvecIndices>              *
// *                 or <SourceLaphEigvecIndexMin>/<SourceLaphEigvecIndexMax>              *
// *                                             default: all eigvecs)                     *
// *            </Computation>                                                             *
// *               ....                                                                    *
// *         </ComputationSet>                                                             *
// *         <Verbosity>full</Verbosity> (optional: override default)                      *
// *         <PrintCoefficients/> (optional)                                               *
// *         <ReportGflops/> (optional)                                                    *
// *         <TestingMode>false</TestingMode> (optional: false default)                    *
// *      </Task>                                                                          *
// *                                                                                       *
// *   Notes:                                                                              *
// *    - all 4 spin components are required (<UpperSpinComponentsOnly/> is an error)      *
// *    - the two FileNameStubs must differ; the ordinary perambulator file list may be    *
// *      shared with LAPH_QUARK_PERAMBULATORS runs (records on file are not recomputed)   *
// *    - <NumSinksInProjectBatch> (1..NumSinksBeforeProject) and <NumEigsInProjectBatch>  *
// *      (1..nev) are the laphSinkProject tile sizes for the ordinary perambulators,      *
// *      exactly as in LAPH_QUARK_PERAMBULATORS                                           *
// *    - a source is inverted if its generalized OR its ordinary perambulator records are *
// *      missing (or the file mode is overwrite); only the missing kind is written        *
// *    - the computations are sorted by <SinkTime>; the 4*nev sink-leg inversions are     *
// *      done once per sink time and reused by all its computations (the sink leg keeps   *
// *      the union of their insertion times)                                              *
// *    - generalized perambulator files written with another list of Dirac matrices       *
// *      (e.g. an older 3-matrix test list) or another q^2max do not match: use a new     *
// *      <FileNameStub>.  Files written before the momenta existed count as q^2max = 0.   *
// *    - momentum convention: phase exp(-i q.x), q = 2 pi n / L, x = global coordinates;  *
// *      with O(p) = sum_x exp(-i p.x) O(x) at the sink, p_f = p_i - q.  The aliasing     *
// *      check requires 2*floor(sqrt(q^2max)) < L in each spatial direction.              *
// *    - file names and repeated runs: the files are FileNameStub.N; the suffix N says    *
// *      nothing about the content.  The key of a file, (t_i, t_f, source spin) for the   *
// *      generalized and (t0, source spin) for the ordinary perambulators, is in its XML  *
// *      header.  At start the headers of all existing files are read, and a key not yet  *
// *      on file gets a new file with the first free suffix.  Hence runs done ONE AFTER   *
// *      ANOTHER with the same stubs and different (t_i, t_f) never overwrite or skip     *
// *      each other's data (only the ordinary perambulators of a t0 already on file are   *
// *      not rewritten: they are the same data).  Two jobs running AT THE SAME TIME must  *
// *      NOT share a FileNameStub (suffix race; a common t0 would give two files with the *
// *      same key): give each job its own pair of stubs, e.g. with t_i and t_f in them.   *
// *      Both suffix maps are printed before and after the computation (the second print  *
// *      also lists the files created by this run).                                       *
// *      See wiki/perambulator_handler.md#repeated-and-concurrent-runs.                   *
// *****************************************************************************************

//reads GaugeConfigurationInfo, GluonSmearingInfo, QuarkSmearingInfo, QuarkActionInfo, the two FileListInfos (generalized
//and ordinary perambulator files) and InverterInfo from `xmltask`, and the inserted Dirac matrices and q^2max (momenta of the
//current) from its <ComputationSet>; computes the momentum-projected generalized perambulators and, with the same
//inversions, the ordinary perambulators, and writes them directly
//to file (LapH eigenvectors are taken from HostGlobal, or read from the files of <SmearedQuarkFileStub> if they are not there)
void doLaphGenerPerambulators(XMLHandler& xmltask)
{

 // build info classes from xmltask, and read the various control flags and options //

 if (xml_tag_count(xmltask,"QuarkPerambulatorInfo")!=1){
    errorLaph("Must have one <QuarkPerambulatorInfo> tag");}
 XMLHandler xmlr(xmltask,"QuarkPerambulatorInfo");
 GaugeConfigurationInfo gaugeinfo(xmlr);
 GluonSmearingInfo gSmear(xmlr);
 QuarkSmearingInfo qSmear(xmlr);
 string smeared_quark_filestub;
 xmlreadif(xmlr,"SmearedQuarkFileStub",smeared_quark_filestub,"LAPH_GENER_PERAMBULATORS");
 QuarkActionInfo quark(xmlr);

    // Two file lists are needed: the generalized perambulator files (the <FileListInfo>
    // that is a DIRECT child of <QuarkPerambulatorInfo>) and the ordinary perambulator
    // files (the <FileListInfo> inside <PerambulatorFileListInfo>).  FileListInfo(xmlr)
    // would search the whole <QuarkPerambulatorInfo> block and find both, so the first
    // one is located among the direct children only: the third argument "true" of the
    // XMLHandler constructor restricts the search to the root and its direct children.
    // xml_tag_count also counts only the root and its direct children.
 if (xml_tag_count(xmlr,"FileListInfo")!=1){
    errorLaph("Must have one <FileListInfo> (generalized perambulator files) directly inside <QuarkPerambulatorInfo>");}
 XMLHandler xmlgenfiles(xmlr,"FileListInfo",true);
 FileListInfo files(xmlgenfiles);
 if (xml_tag_count(xmlr,"PerambulatorFileListInfo")!=1){
    errorLaph(make_str("Must have one <PerambulatorFileListInfo><FileListInfo>...</FileListInfo></PerambulatorFileListInfo> ",
              "inside <QuarkPerambulatorInfo>: the ordinary perambulators are always computed alongside"));}
    // FileListInfo(xml,outertag) reads the <FileListInfo> inside the direct child <outertag>
 FileListInfo peramb_files(xmlr,"PerambulatorFileListInfo");

 InverterInfo invinfo(xmlr);
    // the gamma_5-hermiticity trick used for the sink leg needs all 4 spin components
 if (xml_tag_count(xmlr,"UpperSpinComponentsOnly")>0){
    errorLaph("<UpperSpinComponentsOnly/> is not allowed in LAPH_GENER_PERAMBULATORS");}
 bool extra_soln_check=false;
 if (xml_tag_count(xmlr,"ExtraSolutionChecks")>0){
    extra_soln_check=true;}
    // change verbosity from default if requested
 Verbosity task_verbosity(getVerbosity());
 if (xml_read_if(xmltask,task_verbosity)){
    setVerbosity(task_verbosity.getQudaValue());}
 bool print_coeffs=false;
 if (xml_tag_count(xmltask,"PrintCoefficients")>0){
    print_coeffs=true;}
 bool report_gflops=false;
 if (xml_tag_count(xmltask,"ReportGflops")>0){
    report_gflops=true;}
    // testing mode: only then may subsets of source eigvecs, insertion times and
    // inserted Dirac matrices be selected (by default the full set is computed)
 bool testing_mode=read_testing_mode(xmltask,"LAPH_GENER_PERAMBULATORS");
 GenPerambulatorHandler::Mode mode=GenPerambulatorHandler::Compute;

    // the inserted Dirac matrices are needed already when the handler is created
    // (their list is part of the file headers and is checked against existing files):
    // by default all 16 gamma1^i gamma2^j gamma3^k gamma4^l (gamma index g = i+2j+4k+8l);
    // an <InsertionGammas> list in <ComputationSet> is used instead only in testing mode
    // (without it, such a list must be exactly the default one)
 if (xml_tag_count(xmltask,"ComputationSet")!=1){
    errorLaph("Must have one <ComputationSet> tag");}
 XMLHandler xmlcmp(xmltask,"ComputationSet");
 vector<string> insertion_gammas(GenPerambulatorHandler::selectInsertionGammas(xmlcmp,testing_mode));

    // the momenta of the current are also part of the file headers: all integer n with
    // n^2 <= q^2max = <InsertionMomentumSquaredMax> (in <ComputationSet>, units of (2 pi/L)^2);
    // absent tag = 0, i.e. zero momentum only, as before this option existed.  This is a
    // physics choice, allowed in every mode (the list is printed by setComputationSet)
 int insertion_momsq_max=GenPerambulatorHandler::selectInsertionMomentumSqMax(xmlcmp);

 // print banner and info-class summaries to stdout //

 printLaph("\n");
 printLaph(" ****************************************************************");
 printLaph(" *                                                              *");
 printLaph(" *   Laph Task: Compute the gen. quark perambulators            *");
 printLaph(" *              and write to file                               *");
 printLaph(" *                                                              *");
 printLaph(" ****************************************************************\n");
 if (testing_mode){
    print_testing_mode_banner("LAPH_GENER_PERAMBULATORS",
                              "source LapH eigenvectors, insertion times and inserted Dirac matrices");}
 printLaph(make_strf("\n%s\n",gaugeinfo.output()));
 printLaph(make_strf("\n\nGluon Smearing:\n%s\n",gSmear.output()));
 printLaph(make_strf("\n\nQuark Smearing:\n%s\n",qSmear.output()));
 if (!smeared_quark_filestub.empty()){
    printLaph(make_strf("SmearedQuarkFileStub: %s",smeared_quark_filestub));}
 printLaph(make_str("\nQuarkAction:\n",quark.output()));
 printLaph(make_str("\nGeneralized perambulator files:\n",files.output()));
 printLaph(make_str("\nOrdinary perambulator files (computed alongside):\n",peramb_files.output()));
 printLaph(make_str("\nInverter Info:\n",invinfo.output()));
 printLaph("All spin components used");
 if (extra_soln_check){
    printLaph("Extra solution checks will be performed");}

     // create handler
 GenPerambulatorHandler Q(gaugeinfo,gSmear,qSmear,quark,files,
                          smeared_quark_filestub,insertion_gammas,insertion_momsq_max,mode);

     // set the output files of the ordinary perambulators, computed with the same
     // inversions (checks the headers of existing files in that list)
 Q.setPerambulatorFileList(peramb_files);

    // read the set of computations (source/sink/insertion times, src eigvec indices;
    // full set by default, subsets only in testing mode) as well as the batching parameters
 Q.setComputationSet(xmlcmp,testing_mode);

     // set the inverter info

 Q.setInverter(invinfo);
 printLaph("Inverter initialized in GenPerambulatorHandler");
    // suffix maps = which file FileNameStub.N holds which file key: (t_i, t_f, source
    // spin) for the generalized and (t0, source spin) for the ordinary perambulators.
    // At this point they list only the files that were already on disk when the
    // output handlers were created (their headers are read by the constructors).
 printLaph("\nSuffix maps BEFORE the computation (files already on disk):");
 Q.outputSuffixMap();               // generalized perambulator files
 Q.outputPerambulatorSuffixMap();   // ordinary perambulator files

     // now do the computations!
 StopWatch outer; outer.start();
 Q.computeGenPerambulators(extra_soln_check,print_coeffs,report_gflops);

 // stop timer and report total time + success to stdout //

 outer.stop();

    // Print both suffix maps again.  A file key that was not on file gets a NEW file
    // during computeGenPerambulators (first free suffix N), and the output handler adds
    // it to its in-memory file map.  This second print is therefore the only place in
    // the log that says which suffix N holds the (t_i, t_f) and t0 computed by this run
    // (the file names themselves do not contain the times).  Cost: each call only loops
    // over that in-memory std::map (at most MaxFileNumber-MinFileNumber+1 entries) and
    // prints on the primary rank; no file is opened and no MPI communication is done,
    // so the run time is unaffected.  It is printed after outer.stop(), so the reported
    // total time is that of the computation alone.
 printLaph("\nSuffix maps AFTER the computation (include the files created by this run):");
 Q.outputSuffixMap();               // generalized perambulator files
 Q.outputPerambulatorSuffixMap();   // ordinary perambulator files

 printLaph(make_strf("LAPH_GENER_PERAMBULATORS: total time = %g secs",
           outer.getTimeInSeconds()));
 printLaph("LAPH_GENER_PERAMBULATORS: ran successfully\n");
} 



// *****************************************************************************************
// *                                                                                       *
// *   Task to check the LapH quark perambulators previously computed and written to       *
// *   file.  The input XML is expected to have the following  form:                       *
// *                                                                                       *
// *      <Task>                                                                           *
// *         <Name>LAPH_CHECK_PERAMBULATORS</Name>                                         *
// *         <QuarkPerambulatorInfo>                                                       *
// *            <GaugeConfigurationInfo>                                                   *
// *               <EnsembleName>CLS_A653</EnsembleName>                                   *
// *               <FileFormat>CERN</FileFormat>                                           *
// *               <ConfigType>WilsonImproved</ConfigType>                                 *
// *               <FileName>/path/A653r000n1</FileName>                                   *
// *               <ConfigNumber>1</ConfigNumber>                                          *
// *               <FermionTimeBC>antiperiodic</FermionTimeBC>                             *
// *            </GaugeConfigurationInfo>                                                  *
// *            <GluonStoutSmearingInfo>                                                   *
// *               <LinkIterations>20</LinkIterations>                                     *
// *               <LinkStapleWeight>0.1</LinkStapleWeight>                                *
// *            </GluonStoutSmearingInfo>                                                  *
// *            <QuarkLaphSmearingInfo>                                                    *
// *               <LaphSigmaCutoff>0.32</LaphSigmaCutoff>                                 *
// *               <NumberLaphEigvecs> 32 </NumberLaphEigvecs>                             *
// *            </QuarkLaphSmearingInfo>                                                   *
// *            <QuarkActionInfo>                                                          *
// *               <Name> WILSON_CLOVER </Name>                                            *
// *               <Flavor> ud </Flavor>                                                   *
// *               <Kappa>0.1365716</Kappa>                                                *
// *               <clovCoeff>2.0668577</clovCoeff>                                        *
// *               <TimeBC> antiperiodic </TimeBC>                                         *
// *             </QuarkActionInfo>                                                        *
// *            <FileListInfo>/path/quark_perambs_1</FileNameStub>                         *
// *               <MinFileNumber>0</MinFileNumber>                                        *
// *               <MaxFileNumber>200</MaxFileNumber>                                      *
// *            </FileListInfo>                                                            *
// *         </QuarkPerambulatorInfo>                                                      *
// *         <CheckSet>                                                                    *
// *            <Check>                                                                    *
// *               <SourceTime>8</SourceTime>                                              *
// *               <SourceLaphEigvecIndices>12 17 23 24 25</SourceLaphEigvecIndices>       *
// *            </Check>                                                                   *
// *            <Check>                                                                    *
// *               <SourceTime>12</SourceTime>                                             *
// *               <SourceLaphEigvecIndexMin>24</SourceLaphEigvecIndexMin>                 *
// *               <SourceLaphEigvecIndexMax>32</SourceLaphEigvecIndexMax>                 *
// *            </Check>                                                                   *
// *         </CheckSet>                                                                   *
// *         <LogFileStub>/path/logfilestub</LogFileStub>                                  *
// *         <VerboseOutput/> (optional)                                                   *
// *      </Task>                                                                          *
// *                                                                                       *
// *   Without <SourceLaphEigvecIndices> or <SourceLaphEigvecIndexMin/Max> a <Check>       *
// *   covers all nev source eigvecs.  Unlike the computing tasks, a subset can be         *
// *   checked without <TestingMode> (this task only reads the files).                     *
// *                                                                                       *
// *****************************************************************************************

//reads GaugeConfigurationInfo, GluonSmearingInfo,QuarkSmearingInfo, QuarkActionInfo and FileListInfo from `xmltask`;
//loads the pre-computed perambulators and performs consistency checks on them, writing the results to log files
void doLaphCheckPerambulators(XMLHandler& xmltask)
{

 // build info classes from xmltask, and read the various control flags and options //

 if (xml_tag_count(xmltask,"QuarkPerambulatorInfo")!=1){
    errorLaph("Must have one <QuarkPerambulatorInfo> tag");}
 XMLHandler xmlr(xmltask,"QuarkPerambulatorInfo");
 GaugeConfigurationInfo gaugeinfo(xmlr);
 GluonSmearingInfo gSmear(xmlr);
 QuarkSmearingInfo qSmear(xmlr);
 QuarkActionInfo quark(xmlr);
 FileListInfo files(xmlr);
 bool upper_spin_only=false;
 if (xml_tag_count(xmlr,"UpperSpinComponentsOnly")>0){
    upper_spin_only=true;}
 bool verbose_output=false;
 if (xml_tag_count(xmltask,"VerboseOutput")>0){
    verbose_output=true;}
 string logfilestub("perambs_check");
 xmlreadif(xmltask,"LogFileStub",logfilestub,"LAPH_CHECK_PERAMBULATORS");
 PerambulatorHandler::Mode mode=PerambulatorHandler::Check;

 // print banner and info-class summaries to stdout //

 printLaph("\n");
 printLaph(" ***********************************************************");
 printLaph(" *                                                         *");
 printLaph(" *   Laph Task: Check the quark perambulators and          *");
 printLaph(" *              output results to log files                *");
 printLaph(" *                                                         *");
 printLaph(" ***********************************************************\n");
 printLaph(make_strf("\n%s\n",gaugeinfo.output()));
 printLaph(make_strf("\n\nGluon Smearing:\n%s\n",gSmear.output()));
 printLaph(make_strf("\n\nQuark Smearing:\n%s\n",qSmear.output()));
 printLaph(make_str("\nQuarkAction:\n",quark.output()));
 if (upper_spin_only){
    printLaph("Only upper spin components used");}
 else{
    printLaph("All spin components used");}
 printLaph(make_strf("LogFileStub: %s",logfilestub));

     // create handler
 PerambulatorHandler Q(gaugeinfo,gSmear,qSmear,quark,files,
                       "",upper_spin_only,mode);

    // read the set of computations (time sources, src eigvec indices)
    // as well as the batching parameters
 XMLHandler xmlchk(xmltask,"CheckSet");
 Q.setChecks(xmlchk);

     // now do the checks!
 StopWatch outer; outer.start();
 Q.doChecks(logfilestub,verbose_output);

 // stop timer and report total time + success to stdout //

 outer.stop();
 printLaph(make_strf("LAPH_CHECK_PERAMBULATORS: total time = %g secs",
           outer.getTimeInSeconds()));
 printLaph("LAPH_CHECK_PERAMBULATORS: ran successfully\n"); 
} 


// *****************************************************************************************
// *                                                                                       *
// *   Task to merge the LapH quark perambulators previously computed and written to       *
// *   file.  The input XML is expected to have the following  form:                       *
// *                                                                                       *
// *      <Task>                                                                           *
// *         <Name>LAPH_MERGE_PERAMBULATORS</Name>                                         *
// *         <QuarkPerambulatorInfo>                                                       *
// *            <GaugeConfigurationInfo>                                                   *
// *               <EnsembleName>CLS_A653</EnsembleName>                                   *
// *               <FileFormat>CERN</FileFormat>                                           *
// *               <ConfigType>WilsonImproved</ConfigType>                                 *
// *               <FileName>/path/A653r000n1</FileName>                                   *
// *               <ConfigNumber>1</ConfigNumber>                                          *
// *               <FermionTimeBC>antiperiodic</FermionTimeBC>                             *
// *            </GaugeConfigurationInfo>                                                  *
// *            <GluonStoutSmearingInfo>                                                   *
// *               <LinkIterations>20</LinkIterations>                                     *
// *               <LinkStapleWeight>0.1</LinkStapleWeight>                                *
// *            </GluonStoutSmearingInfo>                                                  *
// *            <QuarkLaphSmearingInfo>                                                    *
// *               <LaphSigmaCutoff>0.32</LaphSigmaCutoff>                                 *
// *               <NumberLaphEigvecs> 32 </NumberLaphEigvecs>                             *
// *            </QuarkLaphSmearingInfo>                                                   *
// *            <SmearedQuarkFileStub>/path/sq_field</SmearedQuarkFileStub>                *
// *            <QuarkActionInfo>                                                          *
// *               <Name> WILSON_CLOVER </Name>                                            *
// *               <Flavor> ud </Flavor>                                                   *
// *               <Kappa>0.1365716</Kappa>                                                *
// *               <clovCoeff>2.0668577</clovCoeff>                                        *
// *               <TimeBC> antiperiodic </TimeBC>                                         *
// *             </QuarkActionInfo>                                                        *
// *            <FileListInfo>/path/quark_perambs_1</FileNameStub>                         *
// *               <MinFileNumber>0</MinFileNumber>                                        *
// *               <MaxFileNumber>200</MaxFileNumber>                                      *
// *            </FileListInfo>                                                            *
// *         </QuarkPerambulatorInfo>                                                      *
// *         <InputFileListInfos>                                                          *
// *            <FileListInfo>/path/quark_perambs_1</FileNameStub>                         *
// *               <MinFileNumber>0</MinFileNumber>                                        *
// *               <MaxFileNumber>200</MaxFileNumber>                                      *
// *            </FileListInfo>                                                            *
// *            <FileListInfo>/path/quark_perambs_2</FileNameStub>                         *
// *               <MinFileNumber>0</MinFileNumber>                                        *
// *               <MaxFileNumber>200</MaxFileNumber>                                      *
// *            </FileListInfo>                                                            *
// *                    ...                                                                *
// *         </InputFileListInfos>                                                         *
// *      </Task>                                                                          *
// *                                                                                       *
// *****************************************************************************************

//reads GaugeConfigurationInfo, GluonSmearingInfo,QuarkSmearingInfo, QuarkActionInfo and FileListInfo from `xmltask`;
//loads the pre-computed perambulators and merges them
void doLaphMergePerambulators(XMLHandler& xmltask)
{

 // build info classes from xmltask, and read the various control flags and options //

 if (xml_tag_count(xmltask,"QuarkPerambulatorInfo")!=1){
    errorLaph("Must have one <QuarkPerambulatorInfo> tag");}
 XMLHandler xmlr(xmltask,"QuarkPerambulatorInfo");
 GaugeConfigurationInfo gaugeinfo(xmlr);
 GluonSmearingInfo gSmear(xmlr);
 QuarkSmearingInfo qSmear(xmlr);
 QuarkActionInfo quark(xmlr);
 FileListInfo files(xmlr);
 bool upper_spin_only=false;
 if (xml_tag_count(xmlr,"UpperSpinComponentsOnly")>0){
    upper_spin_only=true;}
 PerambulatorHandler::Mode mode=PerambulatorHandler::Merge;

 // print banner and info-class summaries to stdout //

 printLaph("\n");
 printLaph(" ***********************************************************");
 printLaph(" *                                                         *");
 printLaph(" *   Laph Task: Merge the quark perambulators              *");
 printLaph(" *                                                         *");
 printLaph(" ***********************************************************\n");
 printLaph(make_strf("\n%s\n",gaugeinfo.output()));
 printLaph(make_strf("\n\nGluon Smearing:\n%s\n",gSmear.output()));
 printLaph(make_strf("\n\nQuark Smearing:\n%s\n",qSmear.output()));
 printLaph(make_str("\nQuarkAction:\n",quark.output()));
 if (upper_spin_only){
    printLaph("Only upper spin components used");}
 else{
    printLaph("All spin components used");}

 if (xml_tag_count(xmltask,"InputFileListInfos")!=1){
    errorLaph("Must have one <InputFileListInfos> tag");}
 XMLHandler xmlinf(xmltask,"InputFileListInfos");
 list<XMLHandler> infxmls=xmlinf.find_among_children("FileListInfo");
 list<FileListInfo> inflos;
 for (list<XMLHandler>::iterator it=infxmls.begin();it!=infxmls.end();++it){
    inflos.push_back(FileListInfo(*it));}

     // create handler
 PerambulatorHandler Q(gaugeinfo,gSmear,qSmear,quark,files,
                       "",upper_spin_only,mode);

    // read the set of computations (time sources, src eigvec indices)
    // as well as the batching parameters
    // ! -> setChecks requires Check mode, but Q is in Merge mode here, so this always aborted; not part of Merge's XML schema
 //XMLHandler xmlchk(xmltask,"CheckSet");
 //Q.setChecks(xmlchk);

     // now do the checks!
 StopWatch outer; outer.start();
 for (list<FileListInfo>::iterator it=inflos.begin();it!=inflos.end();++it){
    Q.mergeData(*it);}

 // stop timer and report total time + success to stdout //

 outer.stop();
 printLaph(make_strf("LAPH_MERGE_PERAMBULATORS: total time = %g secs",
           outer.getTimeInSeconds()));
 printLaph("LAPH_MERGE_PERAMBULATORS: ran successfully\n"); 
} 


// *****************************************************************************
}
