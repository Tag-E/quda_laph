#ifndef TASKS_H
#define TASKS_H

//include local headers
#include "xml_handler.h"

// ******************************************************************
// *                                                                *
// *   The various tasks that quda_laph can do are declared here.   *
// *   Consult the individual cc files for each task for more       *
// *   information on each task and the required XML input format   *
// *                                                                *
// ******************************************************************


//general namespace for Laph library
namespace LaphEnv {

// ************************************************


/**
 * @brief Task to stout-smear the gauge field and store it in HostGlobal.
 *
 * Reads a GaugeConfigurationInfo and a GluonSmearingInfo (stout-smearing
 * parameters) from the @c \<Task\> XML block, then computes the stout-smeared
 * gauge field on the GPU device via a GluonSmearingHandler. The result is
 * always left in HostGlobal and remains resident on the GPU device after the
 * task completes; if the optional @c \<SmearedGaugeFileName\> tag is present,
 * the smeared field is also written to file.
 *
 * Expected XML input:
 * @code
 * <Task>
 *    <Name>SMEAR_GAUGE_FIELD</Name>
 *    <GaugeConfigurationInfo> ... </GaugeConfigurationInfo>
 *    <GluonStoutSmearingInfo>
 *       <LinkIterations>20</LinkIterations>
 *       <LinkStapleWeight>0.1</LinkStapleWeight>
 *    </GluonStoutSmearingInfo>
 *    <SmearedGaugeFileName>smg_field</SmearedGaugeFileName>  (optional)
 * </Task>
 * @endcode
 *
 * @param xmltask XML handler positioned at the @c \<Task\> element for this task.
 */
void doSmearGaugeField(XMLHandler& xmltask);

/**
 * @brief Task to LapH-smear the quark field by computing eigenvectors of the
 * smeared-covariant Laplacian, and store them in HostGlobal.
 *
 * Reads a GaugeConfigurationInfo, GluonSmearingInfo, QuarkSmearingInfo, and
 * LaphEigenSolverInfo from the @c \<Task\> XML block, then computes the LapH
 * eigenvectors via a QuarkSmearingHandler. If the optional
 * @c \<SmearedGaugeFileName\> tag is set, the smeared gauge field is read
 * from file; otherwise it must already reside in HostGlobal (an error
 * results if not). The eigenvectors are always returned in HostGlobal; if
 * the optional @c \<SmearedQuarkFileStub\> tag is set, they are also written
 * to file. Unlike the smeared gauge field, the LapH eigenvectors are removed
 * from GPU device memory afterward, since that memory is assumed to be
 * needed next for quark propagator computations.
 *
 * Expected XML input:
 * @code
 * <Task>
 *    <Name>SMEAR_QUARK_FIELD</Name>
 *    <GaugeConfigurationInfo> ... </GaugeConfigurationInfo>
 *    <GluonStoutSmearingInfo>
 *       <LinkIterations>20</LinkIterations>
 *       <LinkStapleWeight>0.1</LinkStapleWeight>
 *    </GluonStoutSmearingInfo>
 *    <SmearedGaugeFileName>/path/smg_field</SmearedGaugeFileName>  (optional)
 *    <QuarkLaphSmearingInfo>
 *       <LaphSigmaCutoff>0.32</LaphSigmaCutoff>
 *       <NumberLaphEigvecs> 164 </NumberLaphEigvecs>
 *    </QuarkLaphSmearingInfo>
 *    <SmearedQuarkFileStub>/path/smq_field</SmearedQuarkFileStub>  (optional)
 *    <LaphEigenSolverInfo>
 *       <ResidualTolerance>1.0e-11</ResidualTolerance>
 *       <MaxIterations>200</MaxIterations>
 *       <KrylovDimension>200</KrylovDimension>
 *       <ChebyshevOrder>6</ChebyshevOrder>
 *       <MaxEigenvalue>15.0</MaxEigenvalue>
 *       <CutoffEigenvalue>0.5</CutoffEigenvalue>
 *       <StartingVectorType>equal_components</StartingVectorType>
 *       <CheckSolution/>    (optional)
 *    </LaphEigenSolverInfo>
 *    <Verbosity>low</Verbosity>  (optional: override default)
 *    <PrintEigenvalues/>  (optional)
 * </Task>
 * @endcode
 *
 * @param xmltask XML handler positioned at the @c \<Task\> element for this task.
 */
void doSmearQuarkField(XMLHandler& xmltask);

//Function `doLaphQuarkLineEnds` not yet defined
void doLaphQuarkLineEnds(XMLHandler& xmltask);

/**
 * @brief Task to compute the LapH quark perambulators τ(t',t) and write them to file(s).
 *
 * Reads a GaugeConfigurationInfo, GluonSmearingInfo, QuarkSmearingInfo,
 * QuarkActionInfo, FileListInfo, and InverterInfo from the nested
 * @c \<QuarkPerambulatorInfo\> XML block, then drives a PerambulatorHandler in
 * @c Compute mode to invert the Dirac matrix via QUDA and write the resulting
 * perambulators directly to the output file(s) described by FileListInfo.
 * If the optional @c \<SmearedQuarkFileStub\> tag is set, the LapH
 * eigenvectors are read from file; otherwise they must already reside in
 * HostGlobal (an error results if not) — the perambulators themselves are
 * never stored in HostGlobal. The @c \<ComputationSet\> block selects which
 * source time slices and source LapH eigenvector indices to compute, along
 * with batching parameters for the projection step.
 *
 * Since all perambulators for all source eigenvector indices often cannot be
 * computed in a single run, results from separate runs get saved to separate
 * files; the @c LAPH_MERGE_PERAMBULATORS task (doLaphMergePerambulators)
 * combines these into a single file for subsequent correlator construction.
 *
 * Expected XML input:
 * @code
 * <Task>
 *    <Name>LAPH_QUARK_PERAMBULATORS</Name>
 *    <QuarkPerambulatorInfo>
 *       <GaugeConfigurationInfo> ... </GaugeConfigurationInfo>
 *       <GluonStoutSmearingInfo> ... </GluonStoutSmearingInfo>
 *       <QuarkLaphSmearingInfo> ... </QuarkLaphSmearingInfo>
 *       <SmearedQuarkFileStub>/path/sq_field</SmearedQuarkFileStub>  (optional)
 *       <QuarkActionInfo> ... </QuarkActionInfo>
 *       <FileListInfo>/path/quark_perambs_1</FileListInfo>
 *       <InverterInfo> ... </InverterInfo>
 *       <ExtraSolutionChecks/>  (optional)
 *    </QuarkPerambulatorInfo>
 *    <ComputationSet>
 *       <UseMultiSrcInverter> yes </UseMultiSrcInverter>  (optional: yes default)
 *       <NumSinksBeforeProject>  4 </NumSinksBeforeProject>
 *       <NumSinksInProjectBatch> 4 </NumSinksInProjectBatch>
 *       <NumEigsInProjectBatch>  4 </NumEigsInProjectBatch>
 *       <Computation>
 *          <SourceTime>8</SourceTime>
 *          <SourceLaphEigvecIndices>12 17 23 24 25</SourceLaphEigvecIndices>
 *       </Computation>
 *       ...
 *    </ComputationSet>
 *    <Verbosity>full</Verbosity>  (optional: override default)
 *    <PrintCoefficients/>  (optional)
 *    <ReportGflops/>  (optional)
 * </Task>
 * @endcode
 *
 * @param xmltask XML handler positioned at the @c \<Task\> element for this task.
 */
void doLaphQuarkPerambulators(XMLHandler& xmltask);

/**
 * @brief Task to compute the LapH generalized quark perambulators J_Γ(t_f,t,t_i) and write them to file(s).
 *
 * Computes J_Γ(t_f,t,t_i) = V†(t_f) M⁻¹(t_f,t) Γ M⁻¹(t,t_i) V(t_i) (Peardon et al., Eq. 22) for
 * local, zero-momentum Dirac matrices Γ inserted on time slice t, with the two-sided method:
 * inversions from the source time t_i (requested source eigenvectors, 4 spins) and from the
 * sink time t_f (all nev eigenvectors, 4 spins), glued by γ5-hermiticity with a contraction on
 * each insertion time slice.  The stored records are [J_Γ γ4]_{αβ}^{nk}, i.e. the same γ4
 * convention as the ordinary perambulator files.
 *
 * Reads a GaugeConfigurationInfo, GluonSmearingInfo, QuarkSmearingInfo, QuarkActionInfo,
 * FileListInfo, and InverterInfo from the nested @c \<QuarkPerambulatorInfo\> XML block
 * (same as for LAPH_QUARK_PERAMBULATORS), and the inserted Dirac matrices, batching parameters
 * and computations from @c \<ComputationSet\>, then drives a GenPerambulatorHandler in
 * @c Compute mode.  If the optional @c \<SmearedQuarkFileStub\> tag is set, the LapH
 * eigenvectors are read from file; otherwise they must already reside in HostGlobal.
 *
 * Each @c \<Computation\> needs a @c \<SourceTime\>, a @c \<SinkTime\>, the insertion times
 * (@c \<InsertionTimes\> list or @c \<InsertionTimeMin\>/@c \<InsertionTimeMax\>), and optionally
 * the source eigenvector indices (as for the perambulators; all if absent).
 * Consecutive computations with the same sink time (and insertion times contained in those of
 * the first) reuse the 4*nev sink-leg inversions.  Records already on file are skipped unless
 * the file mode is overwrite.
 *
 * Output: one file per (source time, sink time, source spin), with records keyed by
 * (sink spin, insertion time, source eigvec, Γ index) and holding nev complex doubles (sink
 * eigvec index).  The byte-by-byte format is documented in perambulator_handler.h
 * (GenPerambulatorHandler).  Use a @c FileNameStub different from the ordinary perambulator one.
 *
 * @note All 4 spin components are required: @c \<UpperSpinComponentsOnly/\> is an error.
 * @note There is no merge/check task for these files (yet).
 *
 * Expected XML input:
 * @code
 * <Task>
 *    <Name>LAPH_GENER_PERAMBULATORS</Name>
 *    <QuarkPerambulatorInfo>
 *       <GaugeConfigurationInfo> ... </GaugeConfigurationInfo>
 *       <GluonStoutSmearingInfo> ... </GluonStoutSmearingInfo>
 *       <QuarkLaphSmearingInfo> ... </QuarkLaphSmearingInfo>
 *       <SmearedQuarkFileStub>/path/sq_field</SmearedQuarkFileStub>  (optional)
 *       <QuarkActionInfo> ... </QuarkActionInfo>
 *       <FileListInfo> ... /path/quark_gen_perambs_1 ... </FileListInfo>
 *       <InverterInfo> ... </InverterInfo>
 *       <ExtraSolutionChecks/>  (optional)
 *    </QuarkPerambulatorInfo>
 *    <ComputationSet>
 *       <UseMultiSrcInverter> yes </UseMultiSrcInverter>  (optional: yes default)
 *       <NumSinksBeforeProject>  8 </NumSinksBeforeProject>  (sources per inversion batch)
 *       <InsertionGammas>
 *          <Gamma>gamma4</Gamma>          (factors: 1 gamma1..gamma5 gammax/y/z/t gamma0=gamma4)
 *          <Gamma>gamma3 gamma5</Gamma>   (product left to right)
 *       </InsertionGammas>
 *       <Computation>
 *          <SourceTime>0</SourceTime>
 *          <SinkTime>12</SinkTime>
 *          <InsertionTimes>2 4 6 8 10</InsertionTimes>
 *          <SourceLaphEigvecIndexMin>0</SourceLaphEigvecIndexMin>
 *          <SourceLaphEigvecIndexMax>15</SourceLaphEigvecIndexMax>
 *       </Computation>
 *       ...
 *    </ComputationSet>
 *    <Verbosity>full</Verbosity>  (optional: override default)
 *    <PrintCoefficients/>  (optional)
 *    <ReportGflops/>  (optional)
 * </Task>
 * @endcode
 *
 * @param xmltask XML handler positioned at the @c \<Task\> element for this task.
 */
void doLaphGenerPerambulators(XMLHandler& xmltask);

/**
 * @brief Task to check previously-computed LapH quark perambulators for correctness.
 *
 * Reads a GaugeConfigurationInfo, GluonSmearingInfo, QuarkSmearingInfo,
 * QuarkActionInfo, and FileListInfo from the nested
 * @c \<QuarkPerambulatorInfo\> XML block, then drives a PerambulatorHandler in
 * @c Check mode to load the pre-computed perambulators named by FileListInfo
 * and validate them (e.g. completeness, absence of NaNs), writing the
 * results to the log file named by @c \<LogFileStub\>. The @c \<CheckSet\>
 * block selects which source time slices and source LapH eigenvector indices
 * to check.
 *
 * Expected XML input:
 * @code
 * <Task>
 *    <Name>LAPH_CHECK_PERAMBULATORS</Name>
 *    <QuarkPerambulatorInfo>
 *       <GaugeConfigurationInfo> ... </GaugeConfigurationInfo>
 *       <GluonStoutSmearingInfo> ... </GluonStoutSmearingInfo>
 *       <QuarkLaphSmearingInfo> ... </QuarkLaphSmearingInfo>
 *       <QuarkActionInfo> ... </QuarkActionInfo>
 *       <FileListInfo>/path/quark_perambs_1</FileListInfo>
 *    </QuarkPerambulatorInfo>
 *    <CheckSet>
 *       <Check>
 *          <SourceTime>8</SourceTime>
 *          <SourceLaphEigvecIndices>12 17 23 24 25</SourceLaphEigvecIndices>
 *       </Check>
 *       ...
 *    </CheckSet>
 *    <LogFileStub>/path/logfilestub</LogFileStub>
 *    <VerboseOutput/>  (optional)
 * </Task>
 * @endcode
 *
 * @param xmltask XML handler positioned at the @c \<Task\> element for this task.
 */
void doLaphCheckPerambulators(XMLHandler& xmltask);

/**
 * @brief Task to merge previously-computed LapH quark perambulator files into one.
 *
 * Reads a GaugeConfigurationInfo, GluonSmearingInfo, QuarkSmearingInfo,
 * QuarkActionInfo, and FileListInfo (describing the merged output) from the
 * nested @c \<QuarkPerambulatorInfo\> XML block, then drives a
 * PerambulatorHandler in @c Merge mode to consolidate the perambulator files
 * listed under @c \<InputFileListInfos\> (each a separate FileListInfo,
 * typically produced by separate @c LAPH_QUARK_PERAMBULATORS runs covering
 * different source eigenvector indices) into a single combined output.
 *
 * Expected XML input:
 * @code
 * <Task>
 *    <Name>LAPH_MERGE_PERAMBULATORS</Name>
 *    <QuarkPerambulatorInfo>
 *       <GaugeConfigurationInfo> ... </GaugeConfigurationInfo>
 *       <GluonStoutSmearingInfo> ... </GluonStoutSmearingInfo>
 *       <QuarkLaphSmearingInfo> ... </QuarkLaphSmearingInfo>
 *       <SmearedQuarkFileStub>/path/sq_field</SmearedQuarkFileStub>
 *       <QuarkActionInfo> ... </QuarkActionInfo>
 *       <FileListInfo>/path/quark_perambs_1</FileListInfo>
 *    </QuarkPerambulatorInfo>
 *    <InputFileListInfos>
 *       <FileListInfo>/path/quark_perambs_1</FileListInfo>
 *       <FileListInfo>/path/quark_perambs_2</FileListInfo>
 *       ...
 *    </InputFileListInfos>
 * </Task>
 * @endcode
 *
 * @param xmltask XML handler positioned at the @c \<Task\> element for this task.
 */
void doLaphMergePerambulators(XMLHandler& xmltask);

//void doLaphSmearTune(XMLHandler& xmltask);


// ***********************************************************
}
#endif
