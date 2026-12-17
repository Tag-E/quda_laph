#ifndef TASKS_H
#define TASKS_H

//include local headers
#include "tier1_infrastructure/xml_handler.h"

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
 * gauge field on the GPU device via a GluonSmearingHandler. The result is put
 * into HostGlobal and, if the optional @c \<SmearedGaugeFileName\> tag is
 * present, also written to that file, an HDF5 file (".h5" appended if
 * missing; dataset gauge (4, T, Lz, Ly, Lx, 3, 3), wiki/Output-files.md).
 * The smeared field is then freed on the
 * GPU; the (unsmeared) gauge field stays there and in HostGlobal, unless the
 * optional flag @c \<RemoveUnsmearedGaugeField/\> is given: then it is removed
 * from both, and a later task that needs it reads it again from its file.
 *
 * Nothing is computed if HostGlobal already holds this smeared field (then no
 * file is written either), or if the file of @c \<SmearedGaugeFileName\>
 * already exists (then nothing is put into HostGlobal: a later task must read
 * the file).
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
 *    <RemoveUnsmearedGaugeField/>                            (optional)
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
 * eigenvectors via a QuarkSmearingHandler. The smeared gauge field is taken
 * from HostGlobal or, if it is not there, read from the file named by the
 * optional @c \<SmearedGaugeFileName\> tag; without either, the run stops.
 * The eigenvectors are put into HostGlobal; if the optional
 * @c \<SmearedQuarkFileStub\> tag is set, they are also written, with their
 * eigenvalues, to one HDF5 file: the stub with ".h5" appended if missing
 * (datasets eigvecs (T, nev, Lz, Ly, Lx, 3) and eigenvalues (T, nev),
 * wiki/Output-files.md). If that file already exists, the eigensolve is
 * skipped and nothing is put into HostGlobal (a later task must read the
 * file). After the eigensolve the smeared gauge
 * field is removed from HostGlobal and from the GPU, and the gauge field is
 * freed on the GPU, since that memory is assumed to be needed next for quark
 * propagator computations; the eigenvectors stay in host memory.
 *
 * If the optional @c \<LaphEigenvaluesFileName\> tag is set, the eigenvalues
 * of minus the Laplacian (nev x T real numbers, one spectrum per time slice,
 * lattice units) are written to that single file. Its full path is
 * independent of @c \<SmearedQuarkFileStub\>: either, both or neither may be
 * given. It is an HDF5 file (".h5" appended if missing) with the dataset
 * eigenvalues (T, nev), eigenvalues[t, k] = lambda_k(t), and the header
 * @c \<LaphEigenvalues\> in its attribute header_xml. The file is only written
 * when the eigensolve actually runs (a warning is printed if the
 * computation is skipped because the eigenvector file exists), an existing
 * eigenvalue file is never overwritten, and an unusable path (a read-only
 * directory, a directory name, a clash with another output file) stops the
 * run before the eigensolve; a missing directory is created. So does an unusable existing
 * eigenvalue file (incomplete, of another configuration/smearing/nev, or not
 * an eigenvalue file) when the eigenvector file is to be written; without
 * @c \<SmearedQuarkFileStub\> it only gives a warning.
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
 *    <LaphEigenvaluesFileName>/path2/eigvals</LaphEigenvaluesFileName>  (optional)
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
 * perambulators to the output files described by FileListInfo: one HDF5 file per
 * source time, named after its @c \<FileNameStub\> (with {tsrc} replaced by the
 * source time, or _tsrc<t> appended, and the extension .h5), holding
 * peram[t, n, k, a, b] = τ (without the γ₄ of the sources), NaN where not computed
 * (wiki/Output-files.md).  @c \<MinFileNumber\> and @c \<MaxFileNumber\> are ignored.
 * The LapH eigenvectors are taken from HostGlobal or, if they are not there,
 * read from the files of the optional @c \<SmearedQuarkFileStub\> tag;
 * without either, the run stops. The perambulators themselves are never
 * stored in HostGlobal. The @c \<ComputationSet\> block selects which
 * source time slices to compute, along with the batch sizes of the
 * inversions and of the projection onto the LapH eigenvectors.
 *
 * By default every source time gets the FULL perambulator: all nev source and
 * all nev sink LapH eigenvectors, all sink times and spins, i.e.
 * T x nev x nev x Nspin x Nspin complex numbers per source time.  A subset of
 * source eigenvector indices (@c \<SourceLaphEigvecIndices\> or
 * @c \<SourceLaphEigvecIndexMin\>/@c \<SourceLaphEigvecIndexMax\> in a
 * @c \<Computation\>) is honoured only with @c \<TestingMode\>true\</TestingMode\>
 * in the task; without it these tags must select all nev eigenvectors.
 *
 * A file is held in memory while it is computed (split over the MPI ranks) and
 * written whole after each source spin.  A run that stops early can be restarted
 * with the same input: the records on file (up to the last of these checkpoints)
 * are not recomputed.  Results of separate runs saved to separate files can be
 * combined with the @c LAPH_MERGE_PERAMBULATORS task (doLaphMergePerambulators)
 * for subsequent correlator construction.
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
 *       <FileListInfo>
 *          <FileNameStub>/path/quark_perambs_1</FileNameStub>   (files quark_perambs_1_tsrc<t>.h5)
 *       </FileListInfo>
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
 *          <SourceLaphEigvecIndices>12 17 23 24 25</SourceLaphEigvecIndices>  (testing mode only;
 *                                                         absent = all eigvecs, the default)
 *       </Computation>
 *       ...
 *    </ComputationSet>
 *    <Verbosity>full</Verbosity>  (optional: override default)
 *    <PrintCoefficients/>  (optional)
 *    <ReportGflops/>  (optional)
 *    <TestingMode>true</TestingMode>  (optional: false default; allows subsets)
 * </Task>
 * @endcode
 *
 * @param xmltask XML handler positioned at the @c \<Task\> element for this task.
 */
void doLaphQuarkPerambulators(XMLHandler& xmltask);

/**
 * @brief Task to compute the LapH generalized quark perambulators J_Γ(t_f,t,t_i;q), projected to the
 *        momenta q of the current, and write them to file(s).
 *
 * Computes J_Γ(t_f,t,t_i;q) = Σ_x e^{−iq·x} V†(t_f) M⁻¹(t_f;x,t) Γ M⁻¹(x,t;t_i) V(t_i)
 * (Peardon et al., Eq. 22, Fourier transformed in the insertion point x) for local Dirac matrices Γ
 * inserted at the site (x,t), with the two-sided method: inversions from the source time t_i
 * (source eigenvectors, 4 spins) and from the sink time t_f (all nev eigenvectors, 4 spins), glued by
 * γ5-hermiticity with a contraction on each insertion time slice.  x is the global spatial coordinate
 * and q = 2π n/L for all integer n with n² ≤ @c \<InsertionMomentumSquaredMax\> (q²max, optional in
 * @c \<ComputationSet\>, default 0 = zero momentum only, the original quantity; N_q = 1, 7, 19, 27,
 * 33, 57, 81 momenta for q²max = 0..6).  The stored records are [J_Γ γ4]_{αβ}^{nk}, i.e. the same γ4
 * convention as the ordinary perambulator files; one record holds all momenta (entry iq·nev + n).
 *
 * By default each computation (t_i, t_f) covers the FULL set, which needs no extra inversion:
 * all nev source eigenvectors, all insertion times t = min(t_i,t_f)..max(t_i,t_f)
 * (|t_f − t_i| + 1 values, no wrap-around) and all 16 Γ_g = γ1^i γ2^j γ3^k γ4^l
 * (i,j,k,l ∈ {0,1}, gamma index g = i + 2j + 4k + 8l), for each of the N_q momenta, i.e.
 * 16 × N_q × (|t_f − t_i| + 1) × nev × nev × 4 × 4 complex numbers.  Subsets (@c \<InsertionGammas\>, @c \<InsertionTimes\>/@c \<InsertionTimeMin\>/
 * @c \<InsertionTimeMax\>, @c \<SourceLaphEigvecIndices\>/@c \<SourceLaphEigvecIndexMin\>/
 * @c \<SourceLaphEigvecIndexMax\>) are honoured only with @c \<TestingMode\>true\</TestingMode\>
 * in the task; without it these tags must select exactly the default set.
 *
 * The ORDINARY perambulators τ(t',t0) = V†(t') M⁻¹(t',t0) V(t0) are always computed alongside,
 * with the same inversions (no extra inversion, since the inversions dominate the cost):
 * for t0 = t_i and the computed source eigenvectors (source leg, all by default), and for t0 = t_f and all
 * eigenvectors (sink leg, whenever it is inverted).  They are written to the files of
 * @c \<PerambulatorFileListInfo\> in exactly the LAPH_QUARK_PERAMBULATORS format, so that
 * LAPH_CHECK_PERAMBULATORS, LAPH_MERGE_PERAMBULATORS and PerambulatorHandler can use them.
 *
 * Reads a GaugeConfigurationInfo, GluonSmearingInfo, QuarkSmearingInfo, QuarkActionInfo,
 * two FileListInfos and an InverterInfo from the nested @c \<QuarkPerambulatorInfo\> XML block:
 * the @c \<FileListInfo\> that is a direct child of it (generalized perambulator files) and the
 * one inside @c \<PerambulatorFileListInfo\> (ordinary perambulator files; required).  The inserted
 * Dirac matrices, batching parameters and computations come from @c \<ComputationSet\>; then a
 * GenPerambulatorHandler is driven in @c Compute mode.  The LapH eigenvectors are taken from HostGlobal
 * or, if they are not there, read from the files of the optional @c \<SmearedQuarkFileStub\> tag.
 *
 * Each @c \<Computation\> needs a @c \<SourceTime\> and a @c \<SinkTime\>; in testing mode it may
 * also give the insertion times (@c \<InsertionTimes\> list or @c \<InsertionTimeMin\>/
 * @c \<InsertionTimeMax\>) and the source eigenvector indices (as for the perambulators).
 * The computations are sorted by sink time and the 4*nev sink-leg inversions are done once per
 * sink time (the sink leg keeps the union of the insertion times of the computations with that
 * sink time; its host memory is printed in the log).  A source is inverted if its generalized or
 * its ordinary perambulator records are missing, and only the missing kind is written; records
 * already on file are kept unless the file mode of their file list is overwrite.
 * @c \<NumSinksInProjectBatch\> and @c \<NumEigsInProjectBatch\> (required) are the tile sizes of
 * the LapH projection of the ordinary perambulators, exactly as in LAPH_QUARK_PERAMBULATORS.
 *
 * Output: generalized perambulators, one HDF5 file per (source time, sink time), named after the
 * @c \<FileNameStub\> (with {tsrc} and {tsnk} replaced by the times, or _tsrc<t_i>_tsnk<t_f> appended,
 * and the extension .h5), holding genperamb[g, iq, jt, n, k, a, b] = J_Γ (without the γ₄ of the
 * sources), NaN where not computed, and the datasets ins_times, gamma_names, gamma_matrices and
 * momenta (wiki/Output-files.md); the file is held in memory while it is computed and written after
 * each source spin.  Files with another q²max, Γ list or set of insertion times need a new
 * @c FileNameStub; @c \<MinFileNumber\> and @c \<MaxFileNumber\> are ignored.  Ordinary
 * perambulators: one HDF5 file per source time, as for LAPH_QUARK_PERAMBULATORS (held in memory while
 * computed, at most two at a time, written after each source spin of the source leg and at the end of
 * each sink leg).  The two @c FileNameStub values must differ.
 *
 * @note All 4 spin components are required: @c \<UpperSpinComponentsOnly/\> is an error.
 * @note There is no merge/check task for the generalized perambulator files (yet).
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
 *       <FileListInfo>                                       (generalized perambulators)
 *          <FileNameStub>/path/quark_gen_perambs_1</FileNameStub>
 *       </FileListInfo>
 *       <PerambulatorFileListInfo>                           (ordinary perambulators)
 *          <FileListInfo>
 *             <FileNameStub>/path/quark_perambs_1</FileNameStub>
 *          </FileListInfo>
 *       </PerambulatorFileListInfo>
 *       <InverterInfo> ... </InverterInfo>
 *       <ExtraSolutionChecks/>  (optional)
 *    </QuarkPerambulatorInfo>
 *    <ComputationSet>
 *       <UseMultiSrcInverter> yes </UseMultiSrcInverter>  (optional: yes default)
 *       <NumSinksBeforeProject>  8 </NumSinksBeforeProject>  (sources per inversion batch)
 *       <NumSinksInProjectBatch> 8 </NumSinksInProjectBatch> (laphSinkProject: solutions per tile)
 *       <NumEigsInProjectBatch>  8 </NumEigsInProjectBatch>  (laphSinkProject: eigvecs per tile)
 *       <InsertionMomentumSquaredMax> 6 </InsertionMomentumSquaredMax>  (optional, default 0:
 *                                          momenta of the current, here all 81 with n² ≤ 6)
 *       <InsertionGammas>                 (testing mode only; absent = the 16 default matrices)
 *          <Gamma>gamma4</Gamma>          (factors: 1 gamma1..gamma5 gammax/y/z/t gamma0=gamma4)
 *          <Gamma>gamma3 gamma5</Gamma>   (product left to right)
 *       </InsertionGammas>
 *       <Computation>
 *          <SourceTime>0</SourceTime>
 *          <SinkTime>12</SinkTime>
 *          <InsertionTimes>2 4 6 8 10</InsertionTimes>             (testing mode only; absent = 0..12)
 *          <SourceLaphEigvecIndexMin>0</SourceLaphEigvecIndexMin>  (testing mode only;
 *          <SourceLaphEigvecIndexMax>15</SourceLaphEigvecIndexMax>  absent = all eigvecs)
 *       </Computation>
 *       ...
 *    </ComputationSet>
 *    <Verbosity>full</Verbosity>  (optional: override default)
 *    <PrintCoefficients/>  (optional)
 *    <ReportGflops/>  (optional)
 *    <TestingMode>true</TestingMode>  (optional: false default; allows subsets)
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
 * @c Check mode to read the HDF5 perambulator files named by FileListInfo
 * (one per source time) and validate them (the file matches; no record
 * missing, i.e. NaN), writing the results to the log files
 * \<LogFileStub\>_\<n\>.checklog, one per (check, source spin); each check is
 * done by one MPI rank, which reads its file alone (the optional
 * @c \<LogFileStub\> defaults to perambs_check). The @c \<CheckSet\>
 * block selects which source time slices and source LapH eigenvector indices
 * to check (all eigenvectors by default; a subset needs no testing mode).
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
 *       <FileListInfo>
 *          <FileNameStub>/path/quark_perambs_1</FileNameStub>
 *       </FileListInfo>
 *    </QuarkPerambulatorInfo>
 *    <CheckSet>
 *       <Check>
 *          <SourceTime>8</SourceTime>
 *          <SourceLaphEigvecIndices>12 17 23 24 25</SourceLaphEigvecIndices>
 *       </Check>
 *       ...
 *    </CheckSet>
 *    <LogFileStub>/path/logfilestub</LogFileStub>  (optional)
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
 * typically produced by separate @c LAPH_QUARK_PERAMBULATORS runs covering,
 * in testing mode, different source eigenvector indices) into one HDF5 file
 * per source time.  For every source time whose input file exists, the entries
 * computed there (not NaN) are copied into the output file, which is created
 * or read back.  An entry already in the output with a different value stops
 * the program, unless the output file list is in overwrite mode (then it is
 * replaced); equal entries are fine.
 *
 * Expected XML input:
 * @code
 * <Task>
 *    <Name>LAPH_MERGE_PERAMBULATORS</Name>
 *    <QuarkPerambulatorInfo>
 *       <GaugeConfigurationInfo> ... </GaugeConfigurationInfo>
 *       <GluonStoutSmearingInfo> ... </GluonStoutSmearingInfo>
 *       <QuarkLaphSmearingInfo> ... </QuarkLaphSmearingInfo>
 *       <QuarkActionInfo> ... </QuarkActionInfo>
 *       <FileListInfo>                                  (the merged output)
 *          <FileNameStub>/path/quark_perambs</FileNameStub>
 *          <FileMode>overwrite</FileMode>               (optional: protect default)
 *       </FileListInfo>
 *    </QuarkPerambulatorInfo>
 *    <InputFileListInfos>
 *       <FileListInfo> <FileNameStub>/path/quark_perambs_1</FileNameStub> ... </FileListInfo>
 *       <FileListInfo> <FileNameStub>/path/quark_perambs_2</FileNameStub> ... </FileListInfo>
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
