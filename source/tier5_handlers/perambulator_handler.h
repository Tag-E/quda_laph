#ifndef PERAMBULATOR_HANDLER_H
#define PERAMBULATOR_HANDLER_H

//include local headers
#include "tier5_handlers/gauge_configuration_handler.h"
#include "tier5_handlers/quark_smearing_handler.h"
#include "tier4_info/inverter_info.h"
#include "tier3_io/data_io_handler.h"     // DataPutHandlerMF, DataGetHandlerMF: the binary generalized perambulator files
#include "tier3_io/perambulator_h5_file.h"   // PerambulatorH5File: the HDF5 perambulator files
#include "tier2_containers/array.h"
#include "tier2_containers/momenta.h"                   // Momentum: integer three-momentum of the current
#include "tier5_handlers/gen_perambulator_kernels.h"  // host kernels of the generalized perambulator contraction
#include "tier5_handlers/gen_perambulator_gpu.h"      // GPU (cuBLAS) contraction; empty unless USE_CUBLAS_CONTRACTION

//include std headers
#include <set>     // std::set (sets of indices, record bookkeeping)
#include <list>    // std::list (computation lists, PerambulatorHandler::openFilesUse)
#include <map>     // std::map (PerambulatorHandler::openFiles)
#include <tuple>   // std::tuple (GenPerambulatorHandler::perambWritten)
#include <memory>  // std::unique_ptr (GenPerambulatorHandler::momPhases)


//general namespace for Laph library
namespace LaphEnv {


// *****************************************************************
// *                                                               *
// *  "PerambulatorHandler" handles computation of and subsequent  *
// *  access to the quark perambulators.                           *
// *                                                               *
// *  This handler operates in one of four modes:                  *
// *      enum Mode { ReadOnly, Merge, Compute, Check };           *
// *                                                               *
// *  Computations are done in "Compute" mode.  If computations    *
// *  for all source eigvec indices cannot be done in a single     *
// *  run and are sent to separate files, then these results       *
// *  can be merged when in "Merge" mode.  In "Check" mode,        *
// *  the results in the files are checked that they are all       *
// *  available and are not NaNs.  "ReadOnly" mode is used for     *
// *  accessing the results when computing correlators, for        *
// *  example.                                                     *
// *                                                               *
// *  One of these handlers deals with quark perambulators         *
// *  for **one** set of info parameters, given by                 *
// *                                                               *
// *         GaugeConfigurationInfo                                *
// *         GluonSmearingInfo                                     *
// *         QuarkSmearingInfo                                     *
// *         Nspin  (4 or 2)                                       *
// *         QuarkActionInfo                                       *
// *         FileListInfo                                          *
// *                                                               *
// *  but one handler deals with different                         *
// *                                                               *
// *         src_time, snk_time, spin and Laph eigvec indices      *
// *                                                               *
// *  File structure and contents (wiki/Output-files.md):          *
// *                                                               *
// *   - One HDF5 file per source time t0.  Its name comes from    *
// *     the <FileNameStub> of the FileListInfo: the stub with     *
// *     {tsrc} replaced by t0, or with _tsrc<t0> appended, and    *
// *     the extension .h5 (LaphH5Layout::fileName), e.g.          *
// *             peramb_tsrc0.h5                                   *
// *             peramb_tsrc1.h5                                   *
// *             ...                                               *
// *                                                               *
// *   - The file holds the dataset                                *
// *        peram[t, n, k, a, b]    shape (T, nev, nev, Ns, Ns)    *
// *     of complex doubles: tau(t,t0) for the sink time t, sink   *
// *     eigvec n, source eigvec k, sink spin a and source spin    *
// *     b (spins 0-based, Dirac-Pauli basis), NaN where not       *
// *     computed: the layout of distillation_workspace's former   *
// *     conversion of the binary files.                           *
// *                                                               *
// *   - It holds tau itself.  The sources carry gamma_4 (the      *
// *     chi = psi-bar gamma_4 field, see make_source), so the     *
// *     computation gives tau gamma_4; the sign                   *
// *     LaphH5Layout::gamma4Sign(b) removes gamma_4 when a        *
// *     record is stored.                                         *
// *                                                               *
// *   - Its attributes (wiki/Output-files.md) include the XML     *
// *     header (attribute header_xml):                            *
// *        <PerambulatorHandlerDataFile>                          *
// *           GaugeConfigurationInfo, GluonSmearingInfo,          *
// *           QuarkSmearingInfo, QuarkActionInfo,                 *
// *           <FileKey><SourceTime>t0</SourceTime></FileKey>      *
// *           <NumSpinComponents>4</NumSpinComponents>            *
// *        </PerambulatorHandlerDataFile>                         *
// *     An existing file is used only if its header matches       *
// *     (the FileKey aside) and its attribute src_time is t0.     *
// *                                                               *
// *   - A record (RecordKey) is what the computation gives at     *
// *     once: the nev numbers n for one sink spin a, sink time    *
// *     t and source eigvec k, of one source spin b.  The files   *
// *     count records (n_expected_records, n_missing_records).    *
// *                                                               *
// *   - While a file is computed it is held in memory, split      *
// *     over the MPI ranks by rows (t, n), and written whole in   *
// *     one parallel write after each source spin (the            *
// *     checkpoints), under a temporary name that is then         *
// *     renamed (PerambulatorH5File).                             *
// *                                                               *
// *  All Laph Handlers follow the member naming convention:       *
// *                                                               *
// *    compute....()  to do original computation                  *
// *                                                               *
// *    get...()       provides access to results                  *
// *                                                               *
// *  When using "set" and "get", individual spin components and   *
// *  time slices are returned.  At this time, no quark            *
// *  covariant displacements are accommodated.                    *
// *                                                               *
// *  The usual use of a PerambulatorHandler is as follows:        *
// *                                                               *
// *   - to compute the quark sources/sinks:                       *
// *                                                               *
// *       PerambulatorHandler Q;  // declare                      *
// *       Q.setInfo(...);            // input common info         *
// *       Q.setInverter(...);        // input inverter info       *
// *       Q.computePerambulators(...);                            *
// *                                                               *
// *   - to subsequently use results to compute                    *
// *     hadron source/sinks:                                      *
// *                                                               *
// *       PerambulatorHandler Q;                                  *
// *       Q.setInfo(...);                                         *
// *       Q.getData(...);                                         *
// *                                                               *
// *  DEFAULT: FULL SET.  In Compute mode every source time gets   *
// *  the complete perambulator: all sink times, all sink and      *
// *  source spins, all nev sink AND all nev source eigvecs, i.e.  *
// *  T x nev x nev x Nspin x Nspin numbers per source time.  A    *
// *  subset of source eigvec indices can be selected only in      *
// *  testing mode (<TestingMode>true</TestingMode> in the task),  *
// *  see setComputationSet.                                       *
// *                                                               *
// *  RESTARTS.  A run that stops before the end (e.g. job time    *
// *  limit) can simply be restarted with the same input: the      *
// *  file of a source time holds what was computed up to its      *
// *  last checkpoint, and the records on file are not             *
// *  recomputed (unless the file mode is overwrite).  A job       *
// *  killed during a write leaves the file of the previous        *
// *  checkpoint intact, and a stray temporary file                *
// *  .<name>.tmp-<tag> that can be deleted.                       *
// *  Results of separate runs saved into separate file sets       *
// *  (e.g. in testing mode, different sets of source ev           *
// *  indices) can be combined into a single file set with the     *
// *  method                                                       *
// *                                                               *
// *     mergeData(...)                                            *
// *                                                               *
// *  (task LAPH_MERGE_PERAMBULATORS).  Jobs running at the        *
// *  SAME TIME must not compute the same source time into the     *
// *  same file (the last one to write would win).  See            *
// *  wiki/perambulator_handler.md#repeated-and-concurrent-runs    *
// *                                                               *
// *****************************************************************


/**
 * @brief Manages computation of and I/O access to quark perambulators in the LapH distillation framework.
 *
 * Implements the full perambulator τ(t',t) = V†(t') M⁻¹(t',t) V(t), where V(t) is the
 * matrix of @c nev LapH eigenvectors at time @c t and M⁻¹ is the quark propagator computed
 * by QUDA.  One handler instance corresponds to a fixed set of physics parameters
 * (gauge configuration, gluon smearing, quark smearing, quark action, output file list) and
 * covers all source/sink time slices, all Dirac spin indices (Nspin = 2 or 4), and all LapH
 * eigenvector indices.
 *
 * The handler operates in one of four modes (see Mode):
 *   - @c Compute  — inverts the Dirac matrix via QUDA and writes results to disk.
 *   - @c Merge    — consolidates partial output files from separate @c Compute runs.
 *   - @c Check    — validates on-disk data for completeness and absence of NaNs.
 *   - @c ReadOnly — provides random access to stored perambulators for correlator construction.
 *
 * On-disk layout (see the banner above and wiki/Output-files.md): one HDF5 file per source time t0,
 * holding the dataset peram[t, n, k, a, b] = τ(t,t0)_{ab}^{nk}, of shape (T, nev, nev, Nspin, Nspin).
 * The computation gives records (RecordKey: sink spin, sink time, source eigenvector; nev numbers n)
 * of τγ₄ (the source carries γ₄, see make_source()); γ₄ is removed when a record is stored, so the
 * files hold τ itself.  A file is held in memory while it is computed (PerambulatorH5File) and
 * written at checkpoints, after each source spin.
 *
 * @note The Dirac-Pauli gamma-matrix convention is used throughout.
 * @note Copying is disabled; the handler may hold large amounts of lattice data.
 */
class PerambulatorHandler
{

 //public methods and attributes
 public:

   enum Mode { ReadOnly, Merge, Compute, Check }; //handler modes: ReadOnly, Merge, Compute, Check


       // sink spin is 1,2,3,4  (but stored as 0,1,2,3 in right-most two bits)
       // sink time (next 15 bits)
       // source_laphev_index (next 15 bits)

   /**
    * @brief Bit-packed integer key naming one record of a perambulator computation.
    *
    * A record is the vector [τ(t',t)γ₄]_{α b}^{n k}, n = 0..nev-1, of length @c nev for fixed sink spin α,
    * sink time t' and source eigenvector index k (and one source spin b), as the computation gives it; in the
    * HDF5 file it is the entries peram[t', :, k, α-1, b-1], stored without the γ₄.  The key names records in
    * the logs of LAPH_CHECK_PERAMBULATORS (it was the record key of the earlier binary files).
    * The three indices are packed into a single <tt>unsigned long</tt>:
    *   - bits  1–0  : sink Dirac spin minus one (0–3, representing spins 1–4)
    *   - bits 16–2  : sink time slice (15 bits, supports up to 32768 time slices)
    *   - bits 31–17 : source LapH eigenvector index (15 bits, supports up to 32768 eigenvectors)
    *
    * Ordering is defined by the packed integer value, placing the source eigenvector index
    * as the most significant field and the sink spin as the least significant field.
    */
   class RecordKey
   {
      unsigned long code;   // at least 32 bit integer

    public:

      RecordKey() : code(0) {}
      RecordKey(int snkspin, int snktime, int srcev_index)
       {encode(snkspin,snktime,srcev_index);}
      RecordKey(const RecordKey& in) : code(in.code) {}
      RecordKey& operator=(const RecordKey& in) {code=in.code; return *this;}
      RecordKey& set(int snkspin, int snktime, int srcev_index)
       {encode(snkspin,snktime,srcev_index); return *this;}
      ~RecordKey() {}

      bool operator<(const RecordKey& rhs) const {return (code<rhs.code);}
      bool operator==(const RecordKey& rhs) const {return (code==rhs.code);}
      bool operator!=(const RecordKey& rhs) const {return (code!=rhs.code);}

      unsigned int getSinkSpin() const
       {const unsigned long spinmask=0x3ul; return (code&spinmask)+1;}
      unsigned int getSinkTime() const 
       {const unsigned long mask15bit=0x7FFFul; return (code>>2)&mask15bit;}
      unsigned int getSourceLaphEigvecIndex() const {return (code>>17);}

      void output(XMLHandler& xmlw) const;
      std::string output(int indent=0) const;

    //  void applyGamma5Herm(int& g5sign)
    //  {const unsigned long spinmask=0x3ul;
    //   g5sign=((code&spinmask)<2)?-1:1;
    //   code^=0x2ul;}   // flip the bit second from right

    private:

      void encode(int snkspin, int snktime, int srcev_index)
      {
       const int imax=32768;
       if  ((snkspin<1)||(snkspin>4)||(snktime<0)||(srcev_index<0)){
          errorLaph("invalid indices in QuarkHandler::RecordKey");}
       if  ((snktime>=imax)||(srcev_index>=imax)){
          errorLaph("indices in QuarkHandler::RecordKey exceed maximum");}
       code=srcev_index; code<<=15; 
       code|=snktime; code<<=2; code|=snkspin-1;
      }

   };


   //struct containing the information of a single perambulation computation
   struct PerambComputation {
      int src_time;                          //source time
      std::set<int> src_lapheigvec_indices;  //set of indices for the source laph eigenvectors
      PerambComputation(int in_src_time, const std::set<int>& src_evinds)
               : src_time(in_src_time), src_lapheigvec_indices(src_evinds) {}
   };

   //struct containing the information of all the needed perambulation computations
   struct PerambComputations {
      std::list<PerambComputation> computations; //list of PerambComputation entries, each describing one (source time, eigenvec index set) batch
      uint nSinkLaphBatch;      // number of inversions before projecting on Laph evs
      uint nSinkQudaBatch;      // number of quark sinks to project at a time as one batch
      uint nEigQudaBatch;       // number of Laph evs to project at a time as one batch
      bool useMultiSrcInverter;  //true if the multi source inverter has to be used
   };

   typedef std::vector<std::complex<double>> DataType;   // store in double precision even if single precision

 //private methods and attributes
 private:

       // pointers to internal infos (managed by this handler
       // with new and delete)

   const GaugeConfigurationInfo *uPtr; //pointer to the gauge configuration info class instance
   const GluonSmearingInfo *gSmearPtr; //pointer to the gluon smearing info class instance
   const QuarkSmearingInfo *qSmearPtr; //pointer to the quark smearing info class instance
   const QuarkActionInfo *qactionPtr;  //pointer to the quark action info class instance
   const FileListInfo *fPtr;           //pointer to the FileListInfo class instance with the results manipulated by the handler
   const InverterInfo *invertPtr;      //pointer to the inverter info class instance
   uint Nspin;                         //number of spins
   Mode mode;                          //handler operative mode (ReadOnly, Merge, Compute or Check)
   void* preconditioner;               //opaque QUDA multigrid handle; stores the return value of newMultigridQuda

       // structure containing the computations to perform
   PerambComputations perambComps;

       // necessary quda data
   QudaInvertParam quda_inv_param;

       // sub-handler pointers

   static std::unique_ptr<QuarkSmearingHandler> qSmearHandler;     //unique pointer to the QuarkSmearingHandler class instance
   static std::unique_ptr<GaugeConfigurationHandler> gaugeHandler; //unique pointer to the GaugeConfigurationHandler class instance

       // Prevent copying ... handler might contain large
       // amounts of data

   PerambulatorHandler(const PerambulatorHandler&);
   PerambulatorHandler& operator=(const PerambulatorHandler&);


       // the HDF5 files being computed or merged (Compute and Merge mode), by source time.  At most
       // maxOpenFiles are held in memory at a time: when another one is needed, the least recently
       // used one is written and released first (see openFile)
   std::map<int,std::unique_ptr<PerambulatorH5File>> openFiles;
   std::list<int> openFilesUse;        // the source times of openFiles, the least recently used first
   uint maxOpenFiles;                  // 1, or 2 for the files of LAPH_GENER_PERAMBULATORS (t_i and t_f)

       // ReadOnly mode: the source times whose file header has been checked (once per file)
   mutable std::set<int> checkedFiles;


 //public methods and attributes
 public:

   // Constructors, destructors //

   //initialize the class empty, and in ReadOnly mode
   PerambulatorHandler();

   /**
    * @brief Constructs a fully initialised PerambulatorHandler.
    *
    * @param gaugeinfo                  Gauge configuration metadata.
    * @param gluonsmear                 Gluon smearing parameters.
    * @param quarksmear                 Quark smearing parameters (also provides the LapH eigenvector count).
    * @param quark                      Quark action parameters.
    * @param flist                      Output files: <FileNameStub> (one HDF5 file per source time) and <FileMode>.
    * @param smeared_quark_filestub     File stub for the LapH eigenvector data,
    *                                   used to locate eigenvectors in @c Compute mode.
    * @param upper_spin_components_only If @c true, Nspin = 2 (upper two Dirac components only);
    *                                   otherwise Nspin = 4 (full Dirac spinor).
    * @param in_mode                    Handler mode (default @c ReadOnly).
    * @param gauge_str                  Not used (kept in the interface; default
    *                                   @c "default_gauge_field").
    */
   PerambulatorHandler(const GaugeConfigurationInfo& gaugeinfo,
                       const GluonSmearingInfo& gluonsmear,
                       const QuarkSmearingInfo& quarksmear,
                       const QuarkActionInfo& quark,
                       const FileListInfo& flist,
                       const std::string& smeared_quark_filestub,
                       bool upper_spin_components_only=false,
                       Mode in_mode=ReadOnly,
                       const std::string& gauge_str="default_gauge_field");

   /**
    * @brief Clears the handler and re-initialises it with a new set of parameters.
    *
    * Equivalent to calling clear() followed by the parameterised constructor.
    * See the constructor documentation for a description of all parameters.
    */
   void setInfo(const GaugeConfigurationInfo& gaugeinfo,
                const GluonSmearingInfo& gluonsmear,
                const QuarkSmearingInfo& quarksmear,
                const QuarkActionInfo& quark,
                const FileListInfo& flist,
                const std::string& smeared_quark_filestub,
                bool upper_spin_components_only=false,
                Mode in_mode=ReadOnly,
                const std::string& gauge_str="default_gauge_field");

   //clears the class
   ~PerambulatorHandler();

   //clears the class
   void clear();

   //return true if the pointers to the info objects have been set
   bool isInfoSet() const;

   // Getters //

   //return a reference to the gauge configuration info object in the class
   const GaugeConfigurationInfo& getGaugeConfigurationInfo() const;

   //return a reference to the gluon smearing info object in the class
   const GluonSmearingInfo& getGluonSmearingInfo() const;

   //return a reference to the quark smearing info object in the class
   const QuarkSmearingInfo& getQuarkSmearingInfo() const;

   //return a reference to the quark action info object in the class
   const QuarkActionInfo& getQuarkActionInfo() const;

   //return a reference to the `FileListInfo` class instance with the results handled by the class
   const FileListInfo& getFileListInfo() const;

   //return the number of Laph eigenvectors
   uint getNumberOfLaplacianEigenvectors() const;

   //return the temporal extent of the lattice
   int getTimeExtent() const;

   //fills `xmlout`, with all the parameters relevant for the perambulator, as a canonical data-file header block
   void getHeader(XMLHandler& xmlout) const;

   //the name of the HDF5 file of the source time `src_time`: the <FileNameStub> of the FileListInfo with {tsrc}
   //replaced by the time, or with _tsrc<src_time> appended, and the extension .h5 (LaphH5Layout::fileName)
   std::string getFileName(int src_time) const;

   /**
    * @brief Prints, for every source time whose file exists, the name of the file and how many of its records
    *        are missing (its attribute n_missing_records).
    *
    * It looks at the files on disk: files held in memory (Compute and Merge mode) count as written at their last
    * checkpoint.  The tasks call it before and after their computation.  Collective (the primary rank looks at
    * the files and prints; the other ranks wait).
    */
   void outputFileList();

   //stores a copy of `invinfo` in the class and sets up the QUDA invert parameters;
   //throws an error unless in Compute mode, if the class is uninitialized, if there
   //is an allocation error, or if the Dirac-Pauli basis is not in use
   void setInverter(const InverterInfo& invinfo);

   //return a reference to the `InverterInfo` class instance stored in the class; meant to throw if the
   //inverter is not set, but the test is inverted: it throws when the inverter IS set
   const InverterInfo& getInverterInfo() const;

   //creates QUDA's multigrid preconditioner (newMultigridQuda) for the GCR_MULTIGRID solver; returns true if successful, false if a different solver was specified;
   //throws an error unless in Compute mode, if the class is uninitialized, or if the multigrid parameters are not configured
   bool setUpPreconditioning(QudaInvertParam& invParam);

        // compute quark perambulators

   //clears the list with the info regarding the individual computations (source time and source eigvec index set)
   void clearComputationSet();
      
   /**
    * @brief Configures the set of perambulator inversions to perform, from an XML specification.
    *
    * Parses a @c \<ComputationSet\> block in @p xmlcmp and populates the internal
    * PerambComputations record.  Each @c \<Computation\> child specifies a source time slice
    * and, optionally, a set of source LapH eigenvector indices:
    *   - (absent)  — DEFAULT: all indices 0..nev-1, so that every source time gets the complete
    *                 perambulator, T x nev x nev x Nspin x Nspin numbers (the sink side always
    *                 has all nev eigenvectors);
    *   - @c \<SourceLaphEigvecIndices\>  — an explicit list of integers,
    *   - @c \<SourceLaphEigvecIndexMin\> / @c \<SourceLaphEigvecIndexMax\> — an inclusive range.
    * The last two select a subset, which is allowed only if @p testing_mode is @c true
    * (task tag @c \<TestingMode\>true\</TestingMode\>).  Without testing mode they are accepted
    * only if they select all nev eigenvectors (e.g. Min = 0, Max = nev-1); otherwise errorLaph.
    *
    * Required parameters inside @c \<ComputationSet\>:
    *   - @c \<NumSinksBeforeProject\>  — quark solutions to accumulate before LapH projection (max nev × Nspin).
    *   - @c \<NumSinksInProjectBatch\> — sub-batch size passed to laphSinkProject() at once.
    *   - @c \<NumEigsInProjectBatch\>  — eigenvector tile (batch) size inside each laphSinkProject() call.
    *   - @c \<UseMultiSrcInverter\>    — @c "yes" (default; also YES, Yes, Y, y) uses invertMultiSrcQuda();
    *                                     any other value uses invertQuda() one source at a time.
    *
    * @param xmlcmp        XML handler containing a @c \<ComputationSet\> block.
    * @param testing_mode  If @c true, subsets of source eigenvectors may be selected (default
    *                      @c false: the full set is required; the default argument keeps old
    *                      calls with one argument valid).
    *
    * @throws errorLaph unless in @c Compute mode, if the class is uninitialized, if the
    *         @c \<ComputationSet\> tag is absent, if any index or batching parameter is invalid,
    *         if a selection tag is repeated or only one of Min/Max is given (this would
    *         otherwise silently give the full set), or if a subset of source eigenvectors is
    *         selected without testing mode.
    */
   void setComputationSet(const XMLHandler& xmlcmp, bool testing_mode=false);

   /**
    * @brief Executes the full perambulator computation for all entries in the computation set.
    *
    * Loads the gauge field and LapH eigenvectors once, optionally initialises a multigrid
    * preconditioner, then iterates over every PerambComputation registered via
    * setComputationSet().  For each (source time, source eigenvector index set) entry the
    * appropriate inversion kernel is invoked (multi-source or single-source, depending on
    * PerambComputations::useMultiSrcInverter), solutions are projected onto the LapH
    * eigenbasis at the sink, and the resulting perambulator matrix elements are written to
    * the output files specified by the FileListInfo.
    *
    * Requires the handler to be in @c Compute mode with both info and inverter set.
    *
    * @param extra_soln_check  If @c true, applies the Dirac operator to each solution (MatQuda) and
    *                          prints the largest |M x - source|; no pass/fail test.
    * @param print_coeffs      If @c true, prints all computed perambulator matrix elements
    *                          to stdout.
    * @param report_gflops     If @c true, prints QUDA's `gflops` value of each solve (a GFLOP count, not a rate, in QUDA's develop branch).
    *
    * @throws errorLaph if not in @c Compute mode, or if info or inverter have not been set.
    */
   void computePerambulators(bool extra_soln_check=false,
                             bool print_coeffs=false,
                             bool report_gflops=false);

        // get routines (ReadOnly and Check mode).  They read the HDF5 file of the source time on the primary
        // rank and broadcast the numbers: collective, all ranks call them.  The spins are 1-based here, and the
        // numbers are those of the computation, [τ γ4]: the γ4 removed in the file is put back (sign of
        // LaphH5Layout::gamma4Sign), so that these functions return what they returned with the binary files.

   //returns a vector of nev complex doubles [τ(snk_time,src_time) γ4]_{snk_spin,src_spin}^{n,src_eigvec_index}
   //for all sink eigenvector indices n = 0..nev-1 (by value: a const reference bound to the result stays valid);
   //throws an error if in Compute or Merge mode, if the class is uninitialized, if any index is out of range,
   //or if the file is missing or does not match this handler
   DataType getData(int snk_time, int snk_spin, int src_time, int src_spin,
                    int src_eigvec_index) const;

   //returns the nEigsUse×nEigsUse matrix of perambulator elements result(n, k) = [τ(snk_time,src_time) γ4]_{snk_spin,src_spin}^{n,k}
   //for all sink eigenvector indices n and source eigenvector indices k in 0..nEigsUse-1 (one read of the file);
   //throws an error as getData
   Array<std::complex<double>> getFullData(int snk_time, int snk_spin, 
                                           int src_time, int src_spin, int nEigsUse) const;

   //returns true if the record for (snk_time, snk_spin, src_time, src_spin, src_eigvec_index)
   //is on disk (the file exists and the record has no NaN); returns false if the class is uninitialized,
   //in Compute or Merge mode, or if an index is out of range
   bool queryData(int snk_time, int snk_spin, int src_time, int src_spin,
                  int src_eigvec_index) const;

   //returns true if records for all source eigenvector indices 0..nEigsUse-1 are on disk
   //for the specified (snk_time, snk_spin, src_time, src_spin); returns false otherwise
   bool queryFullData(int snk_time, int snk_spin, int src_time, int src_spin, int nEigsUse) const;

        // merge data

   /**
    * @brief Merges the perambulator files of @p input_files into the handler's output files.
    *
    * For every source time t0 whose input file (the stub of @p input_files, LaphH5Layout::fileName) exists,
    * the file is read (its header must match this handler) and its entries are copied into the output file of
    * t0, which is created if it does not exist and read back if it does.  An entry that is NaN in the input is
    * skipped; an entry present in both files and different is replaced in overwrite mode (<FileMode> of the
    * handler's FileListInfo) and is an error otherwise.  The output file is then written (atomically).  This
    * combines the partial files of separate @c Compute runs (e.g. different source eigenvector index ranges
    * in testing mode) into one file per source time.  Collective.
    *
    * @param input_files  FileListInfo describing the files to merge from (its stub; the file mode is not used).
    *
    * @throws errorLaph if the class is uninitialized or not in @c Merge mode, if an input file does not match,
    *         or on a conflict in protect mode.
    */
   void mergeData(const FileListInfo& input_files);
   
        // check data
   
   //parses `xmlin` to populate the list of perambulator computations to be validated by doChecks();
   //throws an error unless in Check mode, if the class is uninitialized, or if `xmlin` lacks a <CheckSet> tag
   void setChecks(const XMLHandler& xmlin);
   
   //validates all perambulator computations registered via setChecks() for all source spins;
   //writes per-(computation, spin) check reports to files named `logfilestub`_i.checklog, i = (index of the
   //check) * Nspin + (source spin - 1); each check is done by one rank (check index modulo the number of ranks),
   //which reads the file alone; if `verbose_output`, the failed records are listed in the log files
   void doChecks(const std::string& logfilestub, bool verbose_output=true);
   

 //private methods and attributes
 private:


   //initialize the class; throws an error if there is an allocation problem
   void set_info(const GaugeConfigurationInfo& gaugeinfo,
                 const GluonSmearingInfo& gluonsmear,
                 const QuarkSmearingInfo& quarksmear,
                 const QuarkActionInfo& quark,
                 const FileListInfo& flist,
                 const std::string& smeared_quark_filestub,
                 bool upper_spin_components_only,
                 const std::string& gauge_str, Mode in_mode);


   //returns true if the perambulator header in `xmlin` matches the class attributes (the FileKey is not compared)
   bool checkHeader(XMLHandler& xmlr) const;
   //writes the XML header of the file of source time `src_time` to `xmlout` (the attribute header_xml): all
   //common parameters plus <FileKey><SourceTime>src_time</SourceTime></FileKey>
   void writeHeader(XMLHandler& xmlout, int src_time) const;

         //  the HDF5 files (Compute and Merge mode: held in memory, see openFile)

   //the layout of a perambulator file for PerambulatorH5File: rows (t, n), columns (k, a, b), records along n
   PerambulatorH5File::Layout fileLayout() const;

   //writes the attributes of the file of source time `src_time` (all but the completeness attributes) into
   //`h5`, open in the Primary mode: called by every PerambulatorH5File::write()
   void writeFileAttributes(HDF5Handler& h5, int src_time) const;

   //checks an existing file of source time `src_time` (handler `h5` open in the Primary mode): its header
   //(attribute header_xml) must match this handler, its src_time be `src_time`, and gamma4_removed be true;
   //returns an explanation of the mismatch, empty if it matches
   std::string checkFile(HDF5Handler& h5, int src_time) const;

   //returns the file of source time `src_time`, held in memory: read from disk if it exists (checkFile; a
   //mismatch stops the run), all NaN otherwise.  If maxOpenFiles files are held already, the least recently
   //used one is written (if modified) and released first.  Collective
   PerambulatorH5File& openFile(int src_time);

   //writes the file of source time `src_time` if it is held in memory and modified since its last write
   //(a checkpoint); returns the seconds it took (0 if nothing was written).  Collective
   double writeFile(int src_time);

   //writes (if modified) and releases the file of source time `src_time`, if held.  Collective
   double closeFile(int src_time);

   //writes (if modified) and releases all files held in memory.  Collective
   double closeAllFiles();

   //the column of the record of sink spin `snk_spin`, source eigvec `srcev` and source spin `src_spin` (spins
   //1-based): (srcev*Nspin + snk_spin-1)*Nspin + src_spin-1
   uint64_t recordColumn(int snk_spin, int srcev, int src_spin) const;

   //stores the record [τ(snk_time,src_time) γ4] (`data`: nev numbers n, as computed) of sink spin `snk_spin`,
   //source eigvec `srcev`, source spin `src_spin` (1-based) in the file of `src_time`, without the γ4
   //(sign LaphH5Layout::gamma4Sign(src_spin-1)).  All ranks put the same records.  Collective (openFile)
   void putRecord(int src_time, int snk_time, int snk_spin, int srcev, int src_spin, const DataType& data);

   //true if the record is in the file of `src_time` (not missing).  Collective (openFile)
   bool isRecordOnFile(int src_time, int snk_time, int snk_spin, int srcev, int src_spin);

   //true if all records of source (src_time, src_spin, srcev) are in the file: all sink times, all sink spins.
   //Collective (openFile)
   bool isSourceComplete(int src_time, int src_spin, int srcev);

   //ReadOnly and Check mode: reads the block of the file of `src_time` at offset `offset` and of extent `count`
   //(5 axes of peram) on the primary rank, broadcast; checks the file (once) first.  Stops the run if the file is
   //missing or does not match.  Collective
   std::vector<std::complex<double>> readFileBlock(int src_time, const std::vector<uint64_t>& offset,
                                                   const std::vector<uint64_t>& count) const;

   //throws an error if the class is not initialised; `name` flags the position in the code
   void check_info_set(const std::string& name) const;

         //  sub-handler connections

   //lazily initialises the static gaugeHandler (shared across all PerambulatorHandler instances);
   //no-op if already set; throws an error if there is an allocation problem
   void connectGaugeConfigurationHandler();
   //lazily initialises the static qSmearHandler (shared across all PerambulatorHandler instances);
   //no-op if already set; throws an error if there is an allocation problem
   void connectQuarkSmearingHandler(const std::string& smeared_quark_filestub);

   //resets the static gaugeHandler, (the handler only: the gauge field stays in HostGlobal and on the device);
   //throws an error if the reset fails
   void disconnectGaugeConfigurationHandler();
   //resets the static qSmearHandler, (the handler only: the eigenvectors stay in HostGlobal);
   //throws an error if the reset fails
   void disconnectQuarkSmearingHandler();

   /**
    * @brief Dispatches the inversion for one source time and a set of source eigenvector indices.
    *
    * Routes computation to computePerambulatorsMS() when @p use_multisrc_inverter is @c true,
    * or to computePerambulatorsSS() otherwise, and accumulates timing results into the
    * caller-supplied accumulators.
    *
    * @param src_time               Source time slice index.
    * @param src_evindices          Set of source LapH eigenvector indices to invert.
    * @param evList                 Host pointers to each LapH eigenvector field.
    * @param print_coeffs           If @c true, prints perambulator coefficients to stdout.
    * @param extra_soln_check       If @c true, prints the largest |M x - source| (MatQuda); no pass/fail test.
    * @param report_gflops          If @c true, prints QUDA's `gflops` value of each solve (a GFLOP count, not a rate, in QUDA's develop branch).
    * @param makesrc_time           Accumulated source-construction time (seconds, updated in place).
    * @param inv_time               Accumulated inversion time (seconds, updated in place).
    * @param evproj_time            Accumulated LapH projection time (seconds, updated in place).
    * @param write_time             Accumulated file-write time (seconds, updated in place).
    * @param use_multisrc_inverter  If @c true, use invertMultiSrcQuda; otherwise use invertQuda.
    */
   void computePerambulators(int src_time, const std::set<int>& src_evindices,
                             const std::vector<void*>& evList, bool print_coeffs,
                             bool extra_soln_check, bool report_gflops, 
                             double& makesrc_time, double& inv_time,
                             double& evproj_time, double& write_time,
                             bool use_multisrc_inverter);

   /**
    * @brief Computes perambulators for one source time using the QUDA multi-source inverter.
    *
    * Iterates over all source Dirac spin components and the specified source eigenvector
    * indices.  Sources are constructed in the Dirac-Pauli basis (with γ₄ applied) and
    * batched up to nSinkLaphBatch before being passed together to invertMultiSrcQuda().
    * Successfully converged solutions are projected onto the LapH eigenbasis via
    * laphSinkProject() in sub-batches of nSinkQudaBatch (eigenvectors in groups of
    * nEigQudaBatch), and the perambulator matrix elements are written to disk.
    *
    * @param src_time        Source time slice index.
    * @param src_evindices   Set of source LapH eigenvector indices to invert.
    * @param evList          Host pointers to each LapH eigenvector field.
    * @param print_coeffs    If @c true, prints perambulator coefficients to stdout.
    * @param extra_soln_check  If @c true, prints the largest |M x - source| (MatQuda); no pass/fail test.
    * @param report_gflops   If @c true, prints QUDA's `gflops` value of each solve (a GFLOP count, not a rate, in QUDA's develop branch).
    * @param makesrc_time    Accumulated source-construction time (seconds, updated in place).
    * @param inv_time        Accumulated inversion time (seconds, updated in place).
    * @param evproj_time     Accumulated LapH projection time (seconds, updated in place).
    * @param write_time      Accumulated file-write time (seconds, updated in place).
    */
   void computePerambulatorsMS(int src_time, const std::set<int>& src_evindices,
                               const std::vector<void*>& evList, bool print_coeffs,
                               bool extra_soln_check, bool report_gflops, 
                               double& makesrc_time, double& inv_time,
                               double& evproj_time, double& write_time);

   /**
    * @brief Computes perambulators for one source time using the QUDA single-source inverter.
    *
    * Iterates over all source Dirac spin components and the specified source eigenvector
    * indices, calling invertQuda() separately for each source vector.  Successfully converged
    * solutions are collected into a batch; once the batch reaches nSinkLaphBatch entries
    * (or all inversions for the current spin component are done), laphSinkProject() projects
    * the batch onto the LapH eigenbasis and the perambulator matrix elements are written
    * to disk.
    *
    * @param src_time        Source time slice index.
    * @param src_evindices   Set of source LapH eigenvector indices to invert.
    * @param evList          Host pointers to each LapH eigenvector field.
    * @param print_coeffs    If @c true, prints perambulator coefficients to stdout.
    * @param extra_soln_check  If @c true, prints the largest |M x - source| (MatQuda); no pass/fail test.
    * @param report_gflops   If @c true, prints QUDA's `gflops` value of each solve (a GFLOP count, not a rate, in QUDA's develop branch).
    * @param makesrc_time    Accumulated source-construction time (seconds, updated in place).
    * @param inv_time        Accumulated inversion time (seconds, updated in place).
    * @param evproj_time     Accumulated LapH projection time (seconds, updated in place).
    * @param write_time      Accumulated file-write time (seconds, updated in place).
    */
   void computePerambulatorsSS(int src_time, const std::set<int>& src_evindices,
                               const std::vector<void*>& evList, bool print_coeffs,
                               bool extra_soln_check, bool report_gflops, 
                               double& makesrc_time, double& inv_time,
                               double& evproj_time, double& write_time);

          // Makes the source in the Dirac-Pauli basis.  The source is
	  // gamma_4 times the usual source since we use the chi = psi-bar gamma_4
	  // field operator.   "src_spin" is 1,2,3,4

   /**
    * @brief Constructs the distillation source vector for one time slice and Dirac spin.
    *
    * Initialises @p ferm_src to zero and fills its colour-spin entries at time slice
    * @p src_time with the colour components of the LapH eigenvector @p ev_src_ptr placed
    * in spin component @p src_spin.  The field is multiplied by γ₄ in the Dirac-Pauli
    * convention: spin components 1–2 acquire a factor of +1 and spin components 3–4 acquire
    * a factor of −1.  Both double- and single-precision field layouts are supported.
    *
    * @param ferm_src    Output lattice spinor (ColorSpinVector); reset and filled on return.
    * @param ev_src_ptr  Pointer to the source LapH eigenvector (colour vector, all spatial sites).
    * @param src_time    Source time slice index (global lattice coordinate).
    * @param src_spin    Source Dirac spin index in the Dirac-Pauli basis (1–4).
    */
   void make_source(LattField& ferm_src, const void* ev_src_ptr, 
                    int src_time, int src_spin);

   /**
    * @brief Validates the perambulator file of one PerambComputation (all source spins), on this rank alone.
    *
    * Writes one log per source spin b, to @p logfilestub_i.checklog with i = @p first_log + b - 1, reporting
    * whether these checks all pass:
    *   1. The file of pcomp.src_time exists, is an HDF5 file and matches this handler (header, src_time,
    *      shape of peram).
    *   2. For every (sink_time, sink_spin, src_eigvec_index) in the requested set, the record is on file: none
    *      of its nev numbers is NaN (NaN marks an entry that was not computed; a computation that gave NaN
    *      counts as missing too).
    * The file is read alone by this rank (HDF5 Local mode), one sink time at a time.
    *
    * @param pcomp           PerambComputation describing the src_time and eigenvec index set to check.
    * @param first_log       Number of the log file of source spin 1.
    * @param logfilestub     Stub of the log files.
    * @param verbose_output  If @c true, writes details of each failed sub-check to the log files.
    */
   void doACheck(const PerambComputation& pcomp, int first_log, const std::string& logfilestub,
                 bool verbose_output);

       // GenPerambulatorHandler computes the ordinary perambulators together with the
       // generalized ones (the source-leg inversions are shared).  It owns a
       // PerambulatorHandler in Merge mode and writes into its output files through
       // the private functions putRecord, isSourceComplete, writeFile and closeAllFiles:
       // "friend" grants it that access (and only that is used).
   friend class GenPerambulatorHandler;

};



// **************************************************************************************
// **************************************************************************************
// *                                                                                    *
// *  "GenPerambulatorHandler" handles computation of and subsequent access to the      *
// *  GENERALIZED quark perambulators (Peardon et al., PRD 80 054506, Eq. 22),          *
// *  projected to a definite three-momentum q of the inserted current:                 *
// *                                                                                    *
// *     J_G(t_f, t, t_i; q) = sum_{x in slice t} exp(-i q.x)                           *
// *                             V^dag(t_f) M^{-1}(t_f; x,t) G M^{-1}(x,t; t_i) V(t_i)  *
// *                                                                                    *
// *  where G is a local (undisplaced) Dirac matrix inserted at the site (x,t), x is    *
// *  the GLOBAL spatial coordinate of the site (origin at the lattice site 0), and     *
// *                                                                                    *
// *     q = 2 pi (nx/Lx, ny/Ly, nz/Lz),   n = (nx,ny,nz) integers,                     *
// *                                                                                    *
// *  for ALL n with nx^2 + ny^2 + nz^2 <= <InsertionMomentumSquaredMax> (q^2max, in    *
// *  units of (2 pi/L)^2; default 0, i.e. only q = 0, the original behaviour).         *
// *  Instead of keeping the open spatial index x (L^3 values per entry), only the      *
// *  N_q requested Fourier components are kept.  N_q = 1, 7, 19, 27, 33, 57, 81 for    *
// *  q^2max = 0, 1, ..., 6.  The phase is that of makeMomentumPhaseField (field_ops):  *
// *  exp(-i q.x) = exp(-2 pi i (nx X/Lx + ny Y/Ly + nz Z/Lz)).  The list of momenta    *
// *  is symmetric under q -> -q; with this sign, and the usual hadron interpolators    *
// *  O(p) = sum_x exp(-i p.x) O(x) at the sink and their conjugates at the source,     *
// *  momentum conservation reads p_f = p_i - q (use the record at -q for p_f = p_i+q). *
// *  On a lattice with q^2max components that alias (2*floor(sqrt(q^2max)) >= L_i)     *
// *  the task aborts.                                                                  *
// *                                                                                    *
// *  This class is a sibling of "PerambulatorHandler": most of its members are         *
// *  duplicated from there, so that the (working) perambulator code is untouched.      *
// *  It operates in one of two modes:                                                  *
// *      enum Mode { ReadOnly, Compute };                                              *
// *                                                                                    *
// *  --------------------------------------------------------------------------------  *
// *  DEFAULT: THE FULL SET (subsets only in testing mode)                              *
// *  --------------------------------------------------------------------------------  *
// *                                                                                    *
// *  For each computation (t_i, t_f) everything that needs no further inversion is     *
// *  computed by default:                                                              *
// *   - all nev source eigvecs k (the sink side always has all nev eigvecs n),         *
// *   - all insertion times between source and sink, t = min(t_i,t_f)..max(t_i,t_f)    *
// *     (both included, no wrap-around): |t_f - t_i| + 1 times,                        *
// *   - all 16 Dirac matrices G_g = gamma1^i gamma2^j gamma3^k gamma4^l,               *
// *     i,j,k,l = 0,1, gamma index g = i + 2j + 4k + 8l (see defaultInsertionGammas),  *
// *   - all 4 source spins b and 4 sink spins a,                                       *
// *   - all N_q momenta q of the current with q^2 <= q^2max (this one is a physics     *
// *     choice, not a subset: it is set in every mode, default q^2max = 0).            *
// *  The generalized perambulator of one (t_i, t_f) then has                           *
// *     16 x N_q x (|t_f - t_i| + 1) x nev x nev x 4 x 4  complex numbers.             *
// *  The cost in inversions does not change (4*nev from t_f, 4*nev from t_i); the      *
// *  contraction cost and the file size grow as (#times) x (#gammas) x N_q, and the    *
// *  host memory of the sink-leg cache as (#times), see "Cost" below.                  *
// *  Subsets (<SourceLaphEigvecIndices>, <SourceLaphEigvecIndexMin/Max>,               *
// *  <InsertionTimes>, <InsertionTimeMin/Max>, <InsertionGammas>) are honoured only    *
// *  with <TestingMode>true</TestingMode> in the task; without it these tags must      *
// *  select exactly the default set (otherwise the task aborts).                       *
// *                                                                                    *
// *  --------------------------------------------------------------------------------  *
// *  METHOD ("two-sided" inversions, paper Sec. II C)                                  *
// *  --------------------------------------------------------------------------------  *
// *                                                                                    *
// *  Notation: S = M^{-1} (QUDA, Dirac-Pauli basis), eta_{k,b}(t) = v_k(t) (x) e_b,    *
// *  eps_s = +1 for s=1,2 and -1 for s=3,4 (so gamma_4 e_s = eps_s e_s in DP).         *
// *                                                                                    *
// *   - source leg: from t_i, source eigvecs k (all by default), all 4 source spins b: *
// *        F_{k,b} = S gamma_4 eta_{k,b}(t_i)       (same solves as perambulators)     *
// *   - sink leg:   from t_f, ALL nev eigvecs n, all 4 spins s:                        *
// *        B_{n,s} = S gamma_4 eta_{n,s}(t_f)                                          *
// *                                                                                    *
// *  gamma_5-hermiticity  S(y;x) = gamma_5 S(x;y)^dag gamma_5  with                    *
// *  gamma_5 = gamma_4 gamma_1 gamma_2 gamma_3 = [[0,1],[1,0]] =: P (DP basis) gives   *
// *                                                                                    *
// *     eta_{n,a}(t_f)^dag S(t_f; x) = eps_{a'} B_{n,a'}(x)^dag P,                     *
// *                                                                                    *
// *  where a' = a+2 for a=1,2 and a' = a-2 for a=3,4.  The stored quantity is then     *
// *  obtained by a purely local contraction on each insertion time slice t (the phase  *
// *  is a number at the site x, so it does not interfere with the gamma_5 trick):      *
// *                                                                                    *
// *     rec[iq*nev + n] = r^2 eps_{a'} sum_{x in slice t} exp(-i q_iq.x)               *
// *                          B_{n,a'}(x)^dag (P G) F_{k,b}(x)                          *
// *                     = [ J_G(t_f,t,t_i;q_iq) gamma_4 ]_{a b}^{n k}                  *
// *                                                                                    *
// *  i.e. ONE record holds all N_q momenta: entry iq*nev + n is momentum iq (position  *
// *  in the header's <InsertionMomenta> list) and sink eigvec n.                       *
// *                                                                                    *
// *  (r = QuarkActionInfo::getSolutionRescaleFactor(), i.e. the same QUDA mass         *
// *  normalization as the perambulators).  NOTE the trailing gamma_4: exactly as       *
// *  for the ordinary perambulator files (which store tau gamma_4), the source         *
// *  carries a gamma_4 because the chi = psibar gamma_4 field operator is used.        *
// *  gamma_4 = diag(1,1,-1,-1), so to get J_G itself flip the sign of all              *
// *  entries with source spin b = 3,4.                                                 *
// *                                                                                    *
// *  Cost: 4*nev inversions per sink time t_f plus 4*|K| per computation (t_i, t_f)    *
// *  (|K| = nev by default), independent of the number of G's and insertion times.     *
// *  The computations are sorted by sink time, and the sink leg of t_f keeps the       *
// *  union of the insertion times of all the computations with that t_f, so it is      *
// *  inverted once for all of them (if some have t_i < t_f and others t_i > t_f, the   *
// *  union spans both sides: put them in separate tasks to limit memory).  Only these  *
// *  insertion time slices of the sink leg are kept in host memory:                    *
// *     16 bytes * 12 * (spatial volume) * (#kept slices) * 4*nev   (total over        *
// *  all MPI ranks; each rank stores only the slices it owns).                         *
// *  E.g. 24^3 x 48, nev = 32: 0.34 GB per slice; 96^3 x 192, nev = 768: 0.52 TB       *
// *  per slice.  Requires all 4 spin components (no UpperSpinComponentsOnly).          *
// *                                                                                    *
// *  Contraction (CPU, host BLAS; see gen_perambulator_kernels.h): the time slices     *
// *  are stored "spin-split", so that the sum over x and color with the two spin       *
// *  indices left open is ONE zgemm per (slice, momentum):                             *
// *     D_q[(a,s'),(b,s)] = sum_{x,c} conj(B_a(x)_{s'c}) exp(-i q.x) F_b(x)_{s c},     *
// *  (4*4nev) x (4 nb) x (3V); the 16 G's follow as C_G = sum_{s',s} (P G)_{s's} D_q,  *
// *  which costs 4 products per G and (a,b).  Per source batch of nb solutions this    *
// *  is 8 * 16 * 4nev * nb * 3V * N_q flops per slice: 4 times fewer than one zgemm    *
// *  per (slice, G, q), and the sink-leg slice is read once per momentum instead of    *
// *  16 times.  Each rank contracts its own slices, then one MPI_Allreduce sums over   *
// *  the ranks.  The result buffer holds (#times) x 16 x N_q x 4nev x nbc complex      *
// *  numbers per rank, so the batch is contracted in column chunks of nbc <= nb        *
// *  solutions such that this stays below 1 GiB (at least one solution per chunk).     *
// *                                                                                    *
// *  --------------------------------------------------------------------------------  *
// *  ORDINARY PERAMBULATORS, COMPUTED ALONGSIDE (shared inversions)                    *
// *  --------------------------------------------------------------------------------  *
// *                                                                                    *
// *  The inversions are by far the most expensive part of the computation, and the     *
// *  solves of both legs are ordinary perambulator solves (same gamma_4 source, same   *
// *  QUDA parameters as in PerambulatorHandler).  Hence every computation ALSO writes  *
// *  the ordinary perambulators, i.e. the records                                      *
// *     [tau(t',t0) gamma_4]_{a b}^{n k}   for all sink times t', sink spins a and     *
// *     sink eigvecs n,  tau(t',t0) = V^dag(t') M^{-1}(t',t0) V(t0),                   *
// *  into a SECOND file list, in exactly the PerambulatorHandler file format:          *
// *   - from the source leg: source time t0 = t_i, the computed source eigvecs k       *
// *     (all nev by default), all 4 source spins b  (what LAPH_QUARK_PERAMBULATORS     *
// *     would compute);                                                                *
// *   - from the sink leg (whenever it is inverted): source time t0 = t_f, ALL nev     *
// *     eigvecs, all 4 spins  (a free by-product: no extra inversion).                 *
// *  The projection onto the LapH eigenvectors uses QUDA's laphSinkProject, as in      *
// *  PerambulatorHandler::computePerambulatorsMS/SS.  A record already on file is      *
// *  never rewritten unless that file list is in overwrite mode (and then at most      *
// *  once per run), so the list may be shared with LAPH_QUARK_PERAMBULATORS runs.      *
// *  The second file list is set with setPerambulatorFileList() (Compute mode) and     *
// *  must have a different file stub.  The writing is done by an internal              *
// *  PerambulatorHandler in Merge mode (which only opens files for writing), so the    *
// *  files are readable by PerambulatorHandler in ReadOnly, Check and Merge modes.     *
// *  Extra cost: no inversions; per source one projection and 4*T records.             *
// *                                                                                    *
// *  --------------------------------------------------------------------------------  *
// *  DIRAC MATRICES (Dirac-Pauli basis, same basis as QUDA_DIRAC_PAULI_GAMMA_BASIS     *
// *  and as field_ops.cc; spin index order 1,2,3,4 = rows/columns 0..3):               *
// *  --------------------------------------------------------------------------------  *
// *                                                                                    *
// *     gamma_k = [[ 0, -i sigma_k ], [ i sigma_k, 0 ]]    k = 1,2,3                   *
// *     gamma_4 = diag(1, 1, -1, -1)                       (Euclidean time)            *
// *     gamma_5 = gamma_4 gamma_1 gamma_2 gamma_3 = [[0, 1],[1, 0]]                    *
// *                                                                                    *
// *  DEFAULT list (no <InsertionGammas> in the input): the 16 products                 *
// *     G_g = gamma1^i gamma2^j gamma3^k gamma4^l,   g = i + 2j + 4k + 8l,             *
// *  i.e. bit (mu-1) of g tells whether gamma_mu is a factor (left-to-right product):  *
// *     g : name                        g : name                                       *
// *     0 : 1                           8 : gamma4                                     *
// *     1 : gamma1                      9 : gamma1 gamma4                              *
// *     2 : gamma2                     10 : gamma2 gamma4                              *
// *     3 : gamma1 gamma2              11 : gamma1 gamma2 gamma4                       *
// *     4 : gamma3                     12 : gamma3 gamma4                              *
// *     5 : gamma1 gamma3              13 : gamma1 gamma3 gamma4                       *
// *     6 : gamma2 gamma3              14 : gamma2 gamma3 gamma4                       *
// *     7 : gamma1 gamma2 gamma3       15 : gamma1 gamma2 gamma3 gamma4                *
// *  They form a basis of the 4x4 matrices (Tr(G_g^dag G_h) = 4 delta_gh), so any      *
// *  local Dirac structure is +-1 or +-i times one of them; e.g. gamma_5 = -G_15.      *
// *                                                                                    *
// *  In testing mode a list can be given instead: each <Gamma> is a product of the     *
// *  space-separated factors                                                           *
// *     1 | gamma1 gamma2 gamma3 gamma4 gamma5 | gammax gammay gammaz gammat |         *
// *     gamma0 (= gamma4, time direction)                                              *
// *  multiplied left to right, e.g.  <Gamma>gamma3 gamma5</Gamma>  is  gamma_3 gamma_5.*
// *  The list (names and 4x4 matrices) is also written into every file header; the     *
// *  position in the list is the gamma index g of the record keys.                     *
// *                                                                                    *
// *  --------------------------------------------------------------------------------  *
// *  FILE STRUCTURE AND CONTENTS                                                       *
// *  --------------------------------------------------------------------------------  *
// *                                                                                    *
// *   - files  stub.0, stub.1, ...  given by a FileListInfo (use a DIFFERENT stub      *
// *     from the ordinary perambulator files: the file ID differs).                    *
// *   - one file per GenFileKey = (source time t_i, sink time t_f, source spin b);     *
// *     the key is stored in the XML header, NOT in the suffix.                        *
// *     The suffix carries no meaning: when a handler is created, it reads the         *
// *     headers of all existing files of the stub, and a key not yet on file gets      *
// *     a new file with the first free suffix.  So runs done one after another with    *
// *     the same stubs and different (t_i, t_f) never overwrite or skip each other;    *
// *     jobs running at the SAME TIME must use different stubs (see                    *
// *     wiki/perambulator_handler.md#repeated-and-concurrent-runs).                    *
// *   - XML header:                                                                    *
// *        <GenPerambulatorHandlerDataFile>                                            *
// *           <GaugeConfigurationInfo>, <GluonStoutSmearingInfo>,                      *
// *           <QuarkLaphSmearingInfo>, <QuarkActionInfo>,                              *
// *           <FileKey><SourceTime/><SinkTime/><SourceSpin/></FileKey>                 *
// *           <NumSpinComponents>4</NumSpinComponents>                                 *
// *           <InsertionGammas>                                                        *
// *              <NumGammas>N</NumGammas>                                              *
// *              <Gamma><Index>g</Index><Name>gamma3 gamma5</Name>                     *
// *                 <Matrix>re00 im00 re01 im01 ... re33 im33</Matrix></Gamma>         *
// *              ...                                                                   *
// *           </InsertionGammas>                                                       *
// *           <InsertionMomenta>                                                       *
// *              <MaxMomentumSquared>q2max</MaxMomentumSquared>                        *
// *              <NumMomenta>N_q</NumMomenta>                                          *
// *              <PhaseConvention>...</PhaseConvention>                                *
// *              <RecordLayout>...</RecordLayout>                                      *
// *              <Momentum><Index>iq</Index>                                           *
// *                 <Components>nx ny nz</Components></Momentum>                       *
// *              ...                                                                   *
// *           </InsertionMomenta>                                                      *
// *        </GenPerambulatorHandlerDataFile>                                           *
// *     <Matrix> is row-major: entry (row,col) = (snk-side spin, src-side spin).       *
// *     Momentum order: increasing n^2, then lexicographic in (nx,ny,nz); iq = 0 is    *
// *     always (0,0,0).  A header WITHOUT <InsertionMomenta> (files written before     *
// *     the momenta were introduced) is read as q2max = 0: such files are exactly the  *
// *     q2max = 0 files of today (same keys, records of nev numbers), so they can be   *
// *     read and extended with q2max = 0.  Files with another q2max (or gamma list)    *
// *     do not match the header check: use a new FileNameStub.                         *
// *   - records: one per GenRecordKey = (sink spin a, insertion time t, source         *
// *     eigvec k, gamma index g), each holding N_q*nev complex<double>:                *
// *     rec[iq*nev + n], iq = momentum index, n = sink eigvec index (see above).       *
// *                                                                                    *
// *  Binary layout of each file (IOMap / IOFMHandler, see io_map.h, io_fm_handler.cc;  *
// *  "rel" offsets are relative to byte 33 = 1 + 32):                                  *
// *     byte 0        char      endianness 'L' or 'B'                                  *
// *     bytes 1..32   char[32]  file ID "Laph--QuarkGenPeramb" (space padded)          *
// *     byte 33       uint64    start of the record map (rel)                          *
// *     byte 41       char      'Y'/'N' checksums present                              *
// *     byte 42       int32     header length h, followed by h bytes of XML header     *
// *     ...           records:  uint64 size (=4+16*N_q*nev) | int32 N_q*nev |          *
// *                             N_q*nev x complex128 (re,im) | [uint32 checksum]       *
// *     map (at rel mapstart):  uint64 nrec | uint64 keysize (= 8) |                   *
// *                             nrec x (uint32 word0, uint32 word1) |                  *
// *                             nrec x uint64 record position (rel) |                  *
// *                             [uint32 checksum] | 'E'                                *
// *     key decoding:  word0 bits  0-1  : sink spin - 1       (0..3)                   *
// *                    word0 bits  2-16 : insertion time t    (0..32767)               *
// *                    word0 bits 17-31 : source eigvec index k                        *
// *                    word1            : gamma index g (position in the header's      *
// *                                       <InsertionGammas> list)                      *
// *     (word0 has exactly the layout of the ordinary perambulator key, with the       *
// *      sink time replaced by the insertion time.)                                    *
// *                                                                                    *
// *  Suggested numpy tensor for one (t_i, t_f) with the default full set (0-based      *
// *  spins; tmin = min(t_i,t_f), nT = |t_f - t_i| + 1):                                *
// *     Jg4[g, iq, t - tmin, n, k, a, b] = rec[iq*nev + n]                             *
// *                         of file (t_i,t_f,b+1), key (a+1,t,k,g)                     *
// *     i.e. rec.reshape(N_q, nev) gives [iq, n];  shape (16, N_q, nT, nev, nev, 4, 4) *
// *     and J = Jg4 with the b = 2,3 entries multiplied by -1.                         *
// *  The file set of a run holds 4 files per (t_i, t_f), each with 4*nT*nev*16         *
// *  records of N_q*nev complex numbers.  Gen. files written with another gamma list   *
// *  (e.g. an older 3-matrix test list) or another q2max do not match the header       *
// *  check: use a new stub.                                                            *
// *                                                                                    *
// **************************************************************************************


/**
 * @brief Manages computation of and I/O access to momentum-projected generalized quark perambulators
 *        J_Γ(t_f,t,t_i;q) = Σ_{x} e^{−iq·x} V†(t_f) M⁻¹(t_f;x,t) Γ M⁻¹(x,t;t_i) V(t_i) in the LapH
 *        distillation framework.
 *
 * Sibling class of PerambulatorHandler: most members are duplicated from there so that the
 * existing (tested) perambulator code is not modified.  The generalized perambulator is computed
 * with the two-sided method: inversions from the source time t_i (source eigenvectors) and from
 * the sink time t_f (all eigenvectors), glued together with γ5-hermiticity by a local
 * contraction on each insertion time slice t, for each Dirac matrix Γ and each momentum q of the
 * current (all integer n with n² ≤ q²max, q = 2π n/L; q²max = 0 gives the original zero-momentum
 * quantity).  The momentum phase is applied in the contraction, so the inversions are unchanged.
 * By default the full set is computed: all nev source eigenvectors, all insertion times
 * min(t_i,t_f)..max(t_i,t_f) and all 16 Γ_g = γ1^i γ2^j γ3^k γ4^l (g = i+2j+4k+8l); subsets
 * only in testing mode (see setComputationSet()).
 * The stored records are [J_Γ(t_f,t,t_i;q) γ4]_{αβ}^{nk} (same γ4 convention as PerambulatorHandler),
 * one record per (α, t, k, Γ) holding all momenta: entry iq·nev + n.
 * See the banner comment above for the full formulae and the byte-by-byte file format, and
 * wiki/perambulator_handler.md#the-method for the derivation.
 *
 * Because the inversions dominate the cost and both legs are ordinary perambulator solves, in
 * @c Compute mode the handler ALSO writes the ordinary perambulators [τ(t',t0) γ4] (all sink times t')
 * into a second file list (see setPerambulatorFileList()), in the PerambulatorHandler format:
 * for t0 = t_i (computed source eigenvectors, all by default, from the source leg) and for t0 = t_f (all
 * eigenvectors, from the sink leg, whenever the latter is inverted).  No extra inversion is needed.
 *
 * The handler operates in one of two modes (see Mode):
 *   - @c Compute  — inverts the Dirac matrix via QUDA, contracts, projects, and writes results to disk.
 *   - @c ReadOnly — provides random access to stored generalized perambulators (the ordinary
 *                   perambulators are read with a PerambulatorHandler).
 *
 * @note The Dirac-Pauli gamma-matrix convention is used throughout; Nspin is always 4.
 * @note Copying is disabled; the handler may hold large amounts of lattice data.
 */
class GenPerambulatorHandler
{

 //public methods and attributes
 public:

   enum Mode { ReadOnly, Compute }; //handler modes: ReadOnly, Compute


   /**
    * @brief Bit-packed key (two 32-bit words) addressing one record within a generalized perambulator file.
    *
    * A record holds rec[iq*nev + n] (iq = momentum index, n = sink LapH eigenvector index; length
    * N_q*nev) for fixed sink spin α, insertion time t, source eigenvector index k and Dirac-matrix index g.
    *   - word0 bits  1–0  : sink Dirac spin minus one (0–3, representing spins 1–4)
    *   - word0 bits 16–2  : insertion time slice (15 bits)
    *   - word0 bits 31–17 : source LapH eigenvector index (15 bits)
    *   - word1            : index g of the Dirac matrix in the <InsertionGammas> list of the header
    *
    * word0 has the same layout as PerambulatorHandler::RecordKey (with the sink time replaced by
    * the insertion time).  Ordering is by (word1, word0).
    */
   class GenRecordKey
   {
      unsigned int code;     // word0: sink spin, insertion time, source eigvec index
      unsigned int gindex;   // word1: gamma index

    public:

      GenRecordKey() : code(0), gindex(0) {}
      GenRecordKey(int snkspin, int instime, int srcev_index, int gamma_index)
       {encode(snkspin,instime,srcev_index,gamma_index);}
      GenRecordKey(const GenRecordKey& in) : code(in.code), gindex(in.gindex) {}
      GenRecordKey& operator=(const GenRecordKey& in) {code=in.code; gindex=in.gindex; return *this;}
      GenRecordKey& set(int snkspin, int instime, int srcev_index, int gamma_index)
       {encode(snkspin,instime,srcev_index,gamma_index); return *this;}
      ~GenRecordKey() {}

      bool operator<(const GenRecordKey& rhs) const
       {return ((gindex<rhs.gindex)||((gindex==rhs.gindex)&&(code<rhs.code)));}
      bool operator==(const GenRecordKey& rhs) const {return ((code==rhs.code)&&(gindex==rhs.gindex));}
      bool operator!=(const GenRecordKey& rhs) const {return !(*this==rhs);}

      unsigned int getSinkSpin() const
       {const unsigned int spinmask=0x3u; return (code&spinmask)+1;}
      unsigned int getInsertionTime() const
       {const unsigned int mask15bit=0x7FFFu; return (code>>2)&mask15bit;}
      unsigned int getSourceLaphEigvecIndex() const {return (code>>17);}
      unsigned int getGammaIndex() const {return gindex;}

      void output(XMLHandler& xmlw) const;
      std::string output(int indent=0) const;

         // I/O helpers required by IOMap (two unsigned ints per key, 8 bytes)
      explicit GenRecordKey(const unsigned int* buf) {code=buf[0]; gindex=buf[1];}
      static int numints() {return 2;}
      size_t numbytes() const {return 2*sizeof(unsigned int);}
      void copyTo(unsigned int* buf) const {buf[0]=code; buf[1]=gindex;}

    private:

      void encode(int snkspin, int instime, int srcev_index, int gamma_index)
      {
       const int imax=32768;
       if  ((snkspin<1)||(snkspin>4)||(instime<0)||(srcev_index<0)||(gamma_index<0)){
          errorLaph("invalid indices in GenPerambulatorHandler::GenRecordKey");}
       if  ((instime>=imax)||(srcev_index>=imax)){
          errorLaph("indices in GenPerambulatorHandler::GenRecordKey exceed maximum");}
       code=srcev_index; code<<=15;
       code|=instime; code<<=2; code|=snkspin-1;
       gindex=gamma_index;
      }

   };


   /**
    * @brief Identifies a single generalized perambulator file by (source time, sink time, source spin).
    *
    * Serialised into and reconstructed from the per-file XML header under the tag @c \<FileKey\>
    * with child elements @c \<SourceTime\>, @c \<SinkTime\> and @c \<SourceSpin\>.
    */
   struct GenFileKey
   {
      int src_time;
      int snk_time;
      int src_spin;

      GenFileKey() : src_time(0), snk_time(0), src_spin(1)  {}
      GenFileKey(int in_srctime, int in_snktime, int in_srcspin);
      GenFileKey(XMLHandler& xmlr);
      GenFileKey(const GenFileKey& rhs);
      GenFileKey& operator=(const GenFileKey& rhs);
      ~GenFileKey(){}
      void output(XMLHandler& xmlw) const;
      std::string output(int indent=0) const;
      bool operator<(const GenFileKey& rhs) const;
      bool operator==(const GenFileKey& rhs) const;
      bool operator!=(const GenFileKey& rhs) const;
   };

   //struct containing the information of a single generalized perambulator computation
   struct GenPerambComputation {
      int src_time;                          //source time t_i
      int snk_time;                          //sink time t_f
      std::vector<int> ins_times;            //insertion times t (sorted, no duplicates)
      std::set<int> src_lapheigvec_indices;  //set of indices for the source laph eigenvectors
      GenPerambComputation(int in_src_time, int in_snk_time, const std::vector<int>& in_ins_times,
                           const std::set<int>& src_evinds)
               : src_time(in_src_time), snk_time(in_snk_time), ins_times(in_ins_times),
                 src_lapheigvec_indices(src_evinds) {}
   };

   //struct containing the information of all the needed generalized perambulator computations
   struct GenPerambComputations {
      std::list<GenPerambComputation> computations; //list of GenPerambComputation entries
      uint nSinkLaphBatch;       // number of sources inverted in one batch before contracting/projecting
      uint nSinkQudaBatch;       // ordinary perambulators: number of solutions projected at a time by laphSinkProject
      uint nEigQudaBatch;        // ordinary perambulators: number of Laph evs projected at a time by laphSinkProject
      bool useMultiSrcInverter;  //true if the multi source inverter has to be used
   };

   typedef std::vector<std::complex<double>> DataType;   // store in double precision even if single precision

   typedef std::vector<std::complex<double>> SpinMatrix; // 4x4 complex spin matrix, row-major (16 entries)

 //private methods and attributes
 private:

       // pointers to internal infos (managed by this handler
       // with new and delete)

   const GaugeConfigurationInfo *uPtr; //pointer to the gauge configuration info class instance
   const GluonSmearingInfo *gSmearPtr; //pointer to the gluon smearing info class instance
   const QuarkSmearingInfo *qSmearPtr; //pointer to the quark smearing info class instance
   const QuarkActionInfo *qactionPtr;  //pointer to the quark action info class instance
   const FileListInfo *fPtr;           //pointer to the FileListInfo class instance with the results manipulated by the handler
   const InverterInfo *invertPtr;      //pointer to the inverter info class instance
   Mode mode;                          //handler operative mode (ReadOnly or Compute)
   void* preconditioner;               //opaque QUDA multigrid handle; stores the return value of newMultigridQuda

       // inserted Dirac matrices: canonical names and 4x4 DP matrices (row-major)
   std::vector<std::string> gammaNames;
   std::vector<SpinMatrix> gammaMats;

       // momenta of the inserted current: all integer n with n^2 <= momsqMax, in the
       // canonical order of insertionMomentumList (the position iq in this list is the
       // momentum index of the record entries rec[iq*nev + n]; part of the file headers)
   int momsqMax;
   std::vector<Momentum> insMomenta;

       // phase tables exp(-i q.x) of insMomenta on the sites of this rank, built at the
       // start of computeGenPerambulators() (they need the lattice layout) and released at
       // its end; null otherwise.  std::unique_ptr deletes the object it owns automatically.
   std::unique_ptr<InsertionMomentumPhases> momPhases;

#ifdef USE_CUBLAS_CONTRACTION
       // GPU contraction (built with -DGENPERAMB_CONTRACT=CUBLAS): owns the GPU copies of the
       // sink-leg slices and of the phase tables.  Created at the start of
       // computeGenPerambulators() and destroyed at its end, which frees its GPU memory.
   std::unique_ptr<GpuGenPerambContraction> gpuContract;
#endif

       // structure containing the computations to perform
   GenPerambComputations genComps;

       // cache of the sink leg: insertion time slices of all 4*nev sink-leg
       // solutions for sink time cachedSinkTime.  sinkSlices[t] (only for the
       // insertion times t owned by this rank) holds, for each sink-leg solution
       // a = (spin-1)*nev + n, its L = 12 * (local spatial volume) numbers of slice t
       // "spin-split" (extractTimeSliceSpinSplit): block a starts at a*L and is
       // ordered [spin s'][site][color].  Seen as one matrix it is column-major
       // (3V) x (4*4nev) with column 4a+s', which the spin-resolved zgemm uses.
   int cachedSinkTime;
   std::vector<int> cachedInsTimes;
   std::map<int,std::vector<std::complex<double>>> sinkSlices;

       // time slices the sink leg keeps, per sink time: the union (sorted, unique) of
       // the insertion times of all computations with that sink time.  Set up by
       // setComputationSet, so that the sink leg of t_f is inverted once for all the
       // (consecutive, since sorted) computations with sink time t_f.
   std::map<int,std::vector<int>> sinkLegInsTimes;

       // necessary quda data
   QudaInvertParam quda_inv_param;

       // sub-handler pointers

   static std::unique_ptr<QuarkSmearingHandler> qSmearHandler;     //unique pointer to the QuarkSmearingHandler class instance
   static std::unique_ptr<GaugeConfigurationHandler> gaugeHandler; //unique pointer to the GaugeConfigurationHandler class instance

       // Prevent copying ... handler might contain large
       // amounts of data

   GenPerambulatorHandler(const GenPerambulatorHandler&);
   GenPerambulatorHandler& operator=(const GenPerambulatorHandler&);


       // data I/O handler pointers

   DataPutHandlerMF<GenPerambulatorHandler,GenFileKey,GenRecordKey,DataType> *DHputPtr; //pointer to handler to put data into binary file
   DataGetHandlerMF<GenPerambulatorHandler,GenFileKey,GenRecordKey,DataType> *DHgetPtr; //pointer to handler to get data from binary file

       // Writer of the ORDINARY perambulators computed alongside (Compute mode only).
       // It is a PerambulatorHandler created (with new, deleted in clear()) in Merge
       // mode by setPerambulatorFileList(): in that mode it only owns an output data
       // handler for its FileListInfo (it loads no gauge field, eigenvectors or
       // clover term).  Using the real PerambulatorHandler (instead of a copy of its
       // header-writing code) guarantees that the files have exactly its format.
       // Null (0) until setPerambulatorFileList() is called.
   PerambulatorHandler *perambPtr;

       // Ordinary perambulators already (re)written during the current
       // computeGenPerambulators() call, as (source time, source spin, source eigvec)
       // triplets.  std::set keeps unique, sorted elements with fast lookup, and
       // std::tuple<int,int,int> is a fixed group of three ints, compared
       // lexicographically.  It is only needed in overwrite mode, so that a record
       // reached again (same t_i and eigvec in two computations, or t_i == t_f) is
       // not projected and overwritten a second time.
   std::set<std::tuple<int,int,int>> perambWritten;

       // accumulated timings (seconds) of a computeGenPerambulators() call
       // (evproj and perambwrite refer to the ordinary perambulators; contract is the
       // phase multiplication + zgemm + projection onto the G's (+ host <-> GPU copies of
       // the GPU path), reduce the MPI sum; parts splits contract into these pieces and
       // counts the zgemm flops, see ContractionTimers in gen_perambulator_kernels.h)
   struct GenTimers {
      double makesrc=0.0, inv=0.0, extract=0.0, contract=0.0, reduce=0.0, write=0.0;
      double evproj=0.0, perambwrite=0.0;
      ContractionTimers parts;
   };

       // upper limit (bytes, per rank) of the buffer holding the contracted sums of one
       // column chunk in contractAndWrite: (#ins. times) x (#G) x N_q x 4nev x nbc complex
       // numbers.  The source-leg batch is split into chunks of nbc solutions to respect it
       // (but at least one solution per chunk, see contractionColumnChunk)
   //   (constexpr: a compile-time constant; in C++17 such a static member is implicitly
   //    "inline", so it needs no separate definition in the .cc file)
   static constexpr size_t maxContractionBufferBytes = size_t(1)<<30;   // 1 GiB

       // upper limit (bytes, per rank) of the GPU work buffers of the cuBLAS contraction
       // (GPU path only): the source-leg chunk, its phase-multiplied copies for nQc momenta
       // and the nQc blocks of D.  The momenta are processed nQc at a time to respect it
       // (GpuGenPerambContraction::momentumChunk).  The resident sink-leg slices and phase
       // tables on the GPU are NOT included (their size is printed by setComputationSet).
   static constexpr size_t maxDeviceContractionBytes = size_t(2)<<30;   // 2 GiB


 //public methods and attributes
 public:

   // Constructors, destructors //

   //initialize the class empty, and in ReadOnly mode
   GenPerambulatorHandler();

   /**
    * @brief Constructs a fully initialised GenPerambulatorHandler.
    *
    * @param gaugeinfo                  Gauge configuration metadata.
    * @param gluonsmear                 Gluon smearing parameters.
    * @param quarksmear                 Quark smearing parameters (also provides the LapH eigenvector count).
    * @param quark                      Quark action parameters.
    * @param flist                      List of output files (stub and integer suffixes).
    * @param smeared_quark_filestub     File stub for the LapH eigenvector data,
    *                                   used to locate eigenvectors in @c Compute mode.
    * @param insertion_gammas           Names of the inserted Dirac matrices; normally
    *                                   defaultInsertionGammas() (all 16), another list (see
    *                                   parseInsertionGammas()) only in testing mode.  Their order
    *                                   defines the gamma index g stored in the record keys, and
    *                                   existing files are accepted only if they have the same list.
    * @param insertion_momsq_max        q²max: the momenta of the current are all integer n with
    *                                   n² ≤ q²max (units of 2π/L, see insertionMomentumList());
    *                                   0 = zero momentum only (the original quantity).  Part of the
    *                                   file headers: existing files are accepted only if they have
    *                                   the same momenta (files without momentum info count as 0).
    * @param in_mode                    Handler mode (default @c ReadOnly).
    * @param gauge_str                  Not used (kept in the interface; default
    *                                   @c "default_gauge_field").
    *
    * @throws errorLaph if q²max < 0 or if its momenta alias on this lattice.
    */
   GenPerambulatorHandler(const GaugeConfigurationInfo& gaugeinfo,
                          const GluonSmearingInfo& gluonsmear,
                          const QuarkSmearingInfo& quarksmear,
                          const QuarkActionInfo& quark,
                          const FileListInfo& flist,
                          const std::string& smeared_quark_filestub,
                          const std::vector<std::string>& insertion_gammas,
                          int insertion_momsq_max,
                          Mode in_mode=ReadOnly,
                          const std::string& gauge_str="default_gauge_field");

   /**
    * @brief Clears the handler and re-initialises it with a new set of parameters.
    *
    * Equivalent to calling clear() followed by the parameterised constructor.
    * See the constructor documentation for a description of all parameters.
    */
   void setInfo(const GaugeConfigurationInfo& gaugeinfo,
                const GluonSmearingInfo& gluonsmear,
                const QuarkSmearingInfo& quarksmear,
                const QuarkActionInfo& quark,
                const FileListInfo& flist,
                const std::string& smeared_quark_filestub,
                const std::vector<std::string>& insertion_gammas,
                int insertion_momsq_max,
                Mode in_mode=ReadOnly,
                const std::string& gauge_str="default_gauge_field");

   //clears the class
   ~GenPerambulatorHandler();

   //clears the class
   void clear();

   //return true if the pointers to the info objects have been set
   bool isInfoSet() const;

   // Static helpers for the Dirac matrices //

   /**
    * @brief Reads the list of inserted Dirac matrices from an @c \<InsertionGammas\> block.
    *
    * @p xmlin must contain (as root or direct child) exactly one
    * @c \<InsertionGammas\> tag holding one or more @c \<Gamma\> children, e.g.
    * @code
    * <InsertionGammas>
    *    <Gamma>gamma4</Gamma>
    *    <Gamma>gamma3 gamma5</Gamma>
    *    <Gamma>1</Gamma>
    * </InsertionGammas>
    * @endcode
    * Each name is validated and returned in canonical form (see canonicalGammaName()).
    *
    * @throws errorLaph if the tag is absent, empty, contains an invalid or a repeated name.
    */
   static std::vector<std::string> parseInsertionGammas(XMLHandler& xmlin);

   //returns the canonical form of a Dirac-matrix name: factors separated by single spaces,
   //with the aliases gamma0/gammat -> gamma4, gammax/y/z -> gamma1/2/3, identity -> 1 resolved;
   //throws an error if a factor is not recognized
   static std::string canonicalGammaName(const std::string& name);

   //returns the 4x4 Dirac-Pauli matrix (row-major) corresponding to the (canonical or not) name `name`
   static SpinMatrix gammaMatrixFromName(const std::string& name);

   /**
    * @brief Returns the canonical names of the 16 default inserted Dirac matrices.
    *
    * Γ_g = γ1^i γ2^j γ3^k γ4^l with i,j,k,l ∈ {0,1} and gamma index g = i + 2j + 4k + 8l
    * (bit μ−1 of g set ⇔ γ_μ is a factor; factors multiplied left to right):
    * g = 0 → "1", 1 → "gamma1", 2 → "gamma2", 3 → "gamma1 gamma2", 4 → "gamma3", …,
    * 8 → "gamma4", …, 15 → "gamma1 gamma2 gamma3 gamma4".
    * The 16 matrices are a basis of the 4×4 complex matrices (Tr(Γ_g† Γ_h) = 4 δ_gh), so any
    * local Dirac structure is ±1 or ±i times one of them (e.g. γ5 = γ4γ1γ2γ3 = −Γ_15).
    * This is the list used by LAPH_GENER_PERAMBULATORS unless testing mode selects another one;
    * pass it to the constructor to read files written with the default list.
    */
   static std::vector<std::string> defaultInsertionGammas();

   /**
    * @brief Returns the default insertion times of a computation: all times between source and sink.
    *
    * The times min(src_time,snk_time), …, max(src_time,snk_time) in increasing order (both ends
    * included, no wrap-around through the time boundary), i.e. |snk_time − src_time| + 1 values.
    */
   static std::vector<int> defaultInsertionTimes(int src_time, int snk_time);

   /**
    * @brief Returns the list of inserted Dirac matrices to use for a @c \<ComputationSet\>.
    *
    * If @p xmlcmp (root or direct child) has no @c \<InsertionGammas\> tag, returns
    * defaultInsertionGammas().  Otherwise returns parseInsertionGammas(xmlcmp); unless
    * @p testing_mode is @c true, that list must be exactly the default one (same names in the
    * same order, since the position is the gamma index g), otherwise errorLaph.
    */
   static std::vector<std::string> selectInsertionGammas(XMLHandler& xmlcmp, bool testing_mode);

   /**
    * @brief Reads q²max, the maximum squared momentum of the current, for a @c \<ComputationSet\>.
    *
    * Reads the optional tag @c \<InsertionMomentumSquaredMax\> (an integer ≥ 0, in units of
    * (2π/L)²) from the root of @p xmlcmp or its direct children.  Absent: returns 0, i.e. only
    * zero momentum, which reproduces the output of the code before momenta were introduced, so
    * that old input files keep working.  The momenta used are then insertionMomentumList(q²max).
    * Unlike the subsets of eigenvectors, times and Γ's, this is a physics choice allowed in every
    * mode (there is no "full set" of momenta to fall back on).
    *
    * @throws errorLaph if the tag is repeated or its value is negative.
    */
   static int selectInsertionMomentumSqMax(XMLHandler& xmlcmp);

   // Getters //

   //return a reference to the gauge configuration info object in the class
   const GaugeConfigurationInfo& getGaugeConfigurationInfo() const;

   //return a reference to the gluon smearing info object in the class
   const GluonSmearingInfo& getGluonSmearingInfo() const;

   //return a reference to the quark smearing info object in the class
   const QuarkSmearingInfo& getQuarkSmearingInfo() const;

   //return a reference to the quark action info object in the class
   const QuarkActionInfo& getQuarkActionInfo() const;

   //return a reference to the `FileListInfo` class instance with the results handled by the class
   const FileListInfo& getFileListInfo() const;

   //return the (canonical) names of the inserted Dirac matrices, in gamma-index order
   const std::vector<std::string>& getInsertionGammaNames() const;

   //return q^2max, the maximum squared momentum (units of (2 pi/L)^2) of the current
   int getMaxInsertionMomentumSquared() const;

   //return the momenta of the current, in momentum-index order (record entry iq*nev + n)
   const std::vector<Momentum>& getInsertionMomenta() const;

   //return the momentum index iq of `mom` (its position in getInsertionMomenta()), or -1 if
   //`mom` is not one of the momenta of the handler
   int getMomentumIndex(const Momentum& mom) const;

   //return the number of Laph eigenvectors
   uint getNumberOfLaplacianEigenvectors() const;

   //return the temporal extent of the lattice
   int getTimeExtent() const;

   //fills `xmlout`, with all the parameters relevant for the generalized perambulator, as a canonical data-file header block
   void getHeader(XMLHandler& xmlout) const;

   //if the class is initialised, writes the FileMap to `xmlout`
   void getFileMap(XMLHandler& xmlout) const;

   //prints the suffix map (suffix N of file stub.N -> GenFileKey (t_i, t_f, source spin)) to stdout,
   //on the primary rank only.  It lists the files found on disk when the handler was created plus,
   //in Compute mode, the files created since (new file keys get a new file during the run).
   //It only reads the data handler's in-memory file map: no file access, no MPI communication,
   //so it is cheap enough to call before and after a computation (the task does so)
   void outputSuffixMap();

   //returns the suffix map of type <int, GenFileKey> (in-memory, see outputSuffixMap)
   std::map<int,GenFileKey> getSuffixMap() const;

   //writes the suffix map to `xmlout`
   void outputSuffixMap(XMLHandler& xmlout);

   //stores a copy of `invinfo` in the class and sets up the QUDA invert parameters;
   //throws an error unless in Compute mode, if the class is uninitialized, if there
   //is an allocation error, or if the Dirac-Pauli basis is not in use
   void setInverter(const InverterInfo& invinfo);

   //return a reference to the `InverterInfo` class instance stored in the class; throws an error if the inverter is not set
   const InverterInfo& getInverterInfo() const;

   //creates QUDA's multigrid preconditioner (newMultigridQuda) for the GCR_MULTIGRID solver; returns true if successful, false if a different solver was specified;
   //throws an error unless in Compute mode, if the class is uninitialized, or if the multigrid parameters are not configured
   bool setUpPreconditioning(QudaInvertParam& invParam);

        // output files of the ordinary perambulators computed alongside

   /**
    * @brief Sets the output files for the ordinary perambulators that are computed together with
    *        the generalized ones (required before computeGenPerambulators()).
    *
    * Creates the internal writer #perambPtr: a PerambulatorHandler in @c Merge mode built from the
    * same gauge, smearing and quark-action infos as this handler, with 4 spin components and the
    * file list @p peramb_flist.  @c Merge mode is used because it only writes files (one HDF5 file per
    * source time, held in memory while computed, at most two at a time: t_i and t_f); it does not load any
    * lattice data.  The files written are therefore identical in format to those of
    * LAPH_QUARK_PERAMBULATORS, and @p peramb_flist may point to files already (partly) filled by that task:
    * existing records are not recomputed.  An existing file must match (header), or the run stops when it is
    * first needed.  Calling it again replaces the previous file list (the files of the previous one are
    * written first).  setInfo() / clear() remove it.
    *
    * @param peramb_flist  File list (stub, file mode) of the ordinary perambulator files.
    *
    * @throws errorLaph unless in @c Compute mode, if the info is not set, or if the file stub coincides
    *         with the one of the generalized perambulators.
    */
   void setPerambulatorFileList(const FileListInfo& peramb_flist);

   //return the file list of the ordinary perambulators; throws an error if setPerambulatorFileList was not called
   const FileListInfo& getPerambulatorFileListInfo() const;

   //prints the ordinary perambulator files that exist (PerambulatorHandler::outputFileList: one per source
   //time, with its number of missing records); collective; throws an error if setPerambulatorFileList was
   //not called
   void outputPerambulatorFileList();

        // compute generalized perambulators

   //clears the list with the info regarding the individual computations
   void clearComputationSet();

   /**
    * @brief Configures the set of generalized perambulator computations, from an XML specification.
    *
    * By default every computation covers the FULL set: all nev source eigenvectors, all
    * insertion times defaultInsertionTimes(t_i,t_f) = min(t_i,t_f)..max(t_i,t_f) and all 16
    * defaultInsertionGammas().  The tags selecting subsets (listed below) are honoured only if
    * @p testing_mode is @c true; without it they are accepted only if they select exactly the
    * default set, otherwise errorLaph.  The same holds for the handler's list of Dirac matrices.
    *
    * After parsing, the computations are stably sorted by sink time, and for every sink time the
    * union of the insertion times of its computations is stored in #sinkLegInsTimes, so that the
    * sink leg is inverted only once per sink time.
    *
    * Parses a @c \<ComputationSet\> block in @p xmlcmp.  Shared parameters:
    *   - @c \<NumSinksBeforeProject\>  — number of sources inverted together in one batch before
    *                                     the contraction and the projection (between 1 and 4*nev).
    *   - @c \<NumSinksInProjectBatch\> — (required) ordinary perambulators: number of solutions
    *                                     laphSinkProject() projects at a time (1..NumSinksBeforeProject),
    *                                     same meaning as for LAPH_QUARK_PERAMBULATORS.
    *   - @c \<NumEigsInProjectBatch\>  — (required) ordinary perambulators: number of LapH
    *                                     eigenvectors per laphSinkProject() tile (1..nev).
    *   - @c \<UseMultiSrcInverter\>    — @c "yes" (default; also YES, Yes, Y, y) uses invertMultiSrcQuda();
    *                                     any other value uses invertQuda() one source at a time.
    *   - @c \<InsertionGammas\>        — (optional here) if present it must coincide with the
    *                                     list given to the constructor.
    *   - @c \<InsertionMomentumSquaredMax\> — (optional here) if present it must coincide with the
    *                                     q²max given to the constructor.
    *
    * The printout includes the momenta, the size of each computation (now × N_q) and the
    * per-rank memory of the contraction buffer.
    *
    * Each @c \<Computation\> child specifies
    *   - @c \<SourceTime\> (t_i) and @c \<SinkTime\> (t_f),
    *   - the insertion times (testing mode only), either @c \<InsertionTimes\> (explicit list) or
    *     @c \<InsertionTimeMin\> / @c \<InsertionTimeMax\> (inclusive range), any times in 0..T-1;
    *     absent: DEFAULT, all times between source and sink (|t_f − t_i| + 1 values),
    *   - the source LapH eigenvector indices (testing mode only), exactly as for PerambulatorHandler:
    *     @c \<SourceLaphEigvecIndices\>, or @c \<SourceLaphEigvecIndexMin\>/@c \<SourceLaphEigvecIndexMax\>;
    *     absent: DEFAULT, all indices 0..nev-1.
    *
    * @param xmlcmp        XML handler containing a @c \<ComputationSet\> block.
    * @param testing_mode  If @c true, subsets may be selected (default @c false: full set required).
    *
    * @throws errorLaph unless in @c Compute mode, if the class is uninitialized, if the
    *         @c \<ComputationSet\> tag is absent, if any time, index or batching parameter is invalid,
    *         if a selection tag is repeated or only one of Min/Max is given, or if a subset is
    *         selected (or the handler has a non-default gamma list) without testing mode.
    */
   void setComputationSet(const XMLHandler& xmlcmp, bool testing_mode=false);

   /**
    * @brief Executes the full generalized perambulator computation for all entries in the computation set.
    *
    * Loads the gauge field, clover term and LapH eigenvectors once, optionally initialises a
    * multigrid preconditioner, then iterates over every GenPerambComputation registered via
    * setComputationSet().  For each computation the sink leg (4*nev inversions from t_f) is
    * computed lazily (only if some generalized record is missing) or taken from the cache, then
    * the source leg is inverted in batches, contracted with the sink leg on the insertion time
    * slices for every Dirac matrix and every momentum of the current, and written to the output
    * files specified by the FileListInfo.  The momentum phase tables (#momPhases) are built at
    * the start and released at the end.
    *
    * The same source-leg solutions are also projected onto the LapH eigenvectors of every time
    * slice and written as ordinary perambulators (source time t_i) to the files given by
    * setPerambulatorFileList(); when the sink leg is inverted, its solutions give the ordinary
    * perambulators for source time t_f (all eigenvectors) in the same way.  A source is inverted
    * if its generalized OR its ordinary perambulator records are missing (or the corresponding
    * file list is in overwrite mode), and only the missing kind is written.
    *
    * @param extra_soln_check  If @c true, prints the largest |M x - source| (MatQuda); no pass/fail test.
    * @param print_coeffs      If @c true, prints all computed matrix elements to stdout.
    * @param report_gflops     If @c true, prints QUDA's `gflops` value of each solve (a GFLOP count, not a rate, in QUDA's develop branch).
    *
    * @throws errorLaph if not in @c Compute mode, if info, inverter or the perambulator file list
    *         (setPerambulatorFileList()) have not been set, or if a sink-leg inversion fails to converge.
    */
   void computeGenPerambulators(bool extra_soln_check=false,
                                bool print_coeffs=false,
                                bool report_gflops=false);

        // get routines

   //returns the whole record rec[iq*nev + n], iq = 0..N_q-1 (momentum index, see
   //getInsertionMomenta), n = 0..nev-1 (see banner comment), for the given file key
   //(src_time, snk_time, src_spin) and record key (snk_spin, ins_time, src_eigvec_index, gamma_index);
   //throws an error if in Compute mode, if the class is uninitialized, or if any index is out of range
   const DataType& getData(int src_time, int snk_time, int src_spin, int snk_spin,
                           int ins_time, int src_eigvec_index, int gamma_index) const;

   //returns the nev numbers of ONE momentum `mom` of that record, i.e. rec[iq*nev + n],
   //n = 0..nev-1, with iq = getMomentumIndex(mom) (a copy, since it is part of a record);
   //throws an error as getData above, or if `mom` is not one of the momenta of the handler
   DataType getData(int src_time, int snk_time, int src_spin, int snk_spin,
                    int ins_time, int src_eigvec_index, int gamma_index,
                    const Momentum& mom) const;

   //returns true if the record for the given indices exists on disk;
   //returns false if the class is uninitialized, in Compute mode, or an index is out of range
   bool queryData(int src_time, int snk_time, int src_spin, int snk_spin,
                  int ins_time, int src_eigvec_index, int gamma_index) const;


 //private methods and attributes
 private:


   //initialize the class; throws an error if there is an allocation problem
   void set_info(const GaugeConfigurationInfo& gaugeinfo,
                 const GluonSmearingInfo& gluonsmear,
                 const QuarkSmearingInfo& quarksmear,
                 const QuarkActionInfo& quark,
                 const FileListInfo& flist,
                 const std::string& smeared_quark_filestub,
                 const std::vector<std::string>& insertion_gammas,
                 int insertion_momsq_max,
                 const std::string& gauge_str, Mode in_mode);

   //writes the <InsertionGammas> block (names and matrices) to `xmlout`
   void outputInsertionGammas(XMLHandler& xmlout) const;

   //writes the <InsertionMomenta> block (q^2max, phase convention, record layout and the list of
   //momenta with their index iq) to `xmlout`
   void outputInsertionMomenta(XMLHandler& xmlout) const;

   //returns true if the header in `xmlin` matches the class attributes (including the list
   //of inserted Dirac matrices and the momenta; a header without <InsertionMomenta> counts as
   //q^2max = 0, i.e. momentum (0,0,0) only); `suffix` is unused
   bool checkHeader(XMLHandler& xmlr, int suffix);

   //returns the number nbc of source-leg solutions contracted together in contractAndWrite, for a
   //computation with `ninstimes` insertion times and a batch of `nbatch` solutions: the largest
   //nbc <= nbatch whose result buffer (ninstimes x #G x N_q x 4nev x nbc complex numbers) fits
   //in maxContractionBufferBytes, but at least 1
   int contractionColumnChunk(int ninstimes, int nbatch) const;
   //writes the per-file XML header block to `xmlout`, including all common parameters plus
   //the GenFileKey from `fkey`; the `suffix` parameter is unused
   void writeHeader(XMLHandler& xmlout, const GenFileKey& fkey,
                    int suffix);

   //throws an error if the class is not initialised; `name` flags the position in the code
   void check_info_set(const std::string& name) const;

         //  sub-handler connections

   //lazily initialises the static gaugeHandler; no-op if already set;
   //throws an error if there is an allocation problem
   void connectGaugeConfigurationHandler();
   //lazily initialises the static qSmearHandler; no-op if already set;
   //throws an error if there is an allocation problem
   void connectQuarkSmearingHandler(const std::string& smeared_quark_filestub);

   //resets the static gaugeHandler, (the handler only: the gauge field stays in HostGlobal and on the device)
   void disconnectGaugeConfigurationHandler();
   //resets the static qSmearHandler, (the handler only: the eigenvectors stay in HostGlobal)
   void disconnectQuarkSmearingHandler();

   /**
    * @brief Inverts a batch of sources with QUDA (multi-source or single-source inverter).
    *
    * The inversion and convergence logic is duplicated from
    * PerambulatorHandler::computePerambulatorsMS() / computePerambulatorsSS().
    *
    * @param srcBatchData      Sources (host, Dirac-Pauli basis); only the first @p nSinks are used.
    * @param sinkBatchData     Output solutions; only the first @p nSinks are filled.
    * @param nSinks            Number of sources in this batch.
    * @param extra_soln_check  If @c true, prints the largest |M x - source| (MatQuda); no pass/fail test.
    * @param report_gflops     If @c true, prints QUDA's `gflops` value of each solve (a GFLOP count, not a rate, in QUDA's develop branch).
    * @param converged         On return, converged[i] is @c true if solution i can be used.
    * @param timers            Accumulated timings (inversion time updated in place).
    */
   void solveBatch(std::vector<LattField>& srcBatchData, std::vector<LattField>& sinkBatchData,
                   int nSinks, bool extra_soln_check, bool report_gflops,
                   std::vector<bool>& converged, GenTimers& timers);

   //returns true if the sink-leg cache holds sink time `snk_time` and all times in `ins_times`
   bool sinkLegCached(int snk_time, const std::vector<int>& ins_times) const;

   /**
    * @brief Computes the sink leg for sink time @p snk_time and stores its insertion time slices.
    *
    * Inverts all 4*nev sources gamma_4 (v_n(t_f) (x) e_s), s = 1..4, n = 0..nev-1, in batches, and keeps
    * only the time slices in @p ins_times owned by this rank (in #sinkSlices, spin-split by
    * extractTimeSliceSpinSplit(), ready for the spin-resolved contraction).  The caller passes
    * the union of the insertion times of all computations with this sink time (#sinkLegInsTimes),
    * so that they can all use the cache.  Any previous
    * cache is discarded.  Since these are exactly the ordinary perambulator solves for source
    * time t_f, each batch is also projected onto the LapH eigenvectors and written as ordinary
    * perambulators (file of source time t_f, source spin s, source eigvec n) by
    * projectAndWritePerambulators(), for the sources whose records are still needed (see
    * perambulatorNeeded()); the file of t_f is written (a checkpoint) at the end.
    *
    * @param print_coeffs  If @c true, the ordinary perambulator coefficients are printed to stdout.
    *
    * @throws errorLaph if any sink-leg inversion fails to converge (J would be incomplete).
    */
   void computeSinkLeg(int snk_time, const std::vector<int>& ins_times,
                       const std::vector<void*>& evList, bool extra_soln_check,
                       bool report_gflops, bool print_coeffs, GenTimers& timers);

   /**
    * @brief Computes and writes the generalized AND the ordinary perambulators for one GenPerambComputation.
    *
    * Loops over source spins b (one generalized output file per (t_i, t_f, b); the ordinary
    * perambulators go into the HDF5 file of t_i) and over the source eigenvector indices (all by default)
    * in batches.  After each source spin, the ordinary perambulator files held in memory are written (a
    * checkpoint).
    * For each source (k, b) two independent decisions are taken:
    *   - generalized records needed: some record (a, t, k, g) is missing, or overwrite mode;
    *   - ordinary records needed: see perambulatorNeeded().
    * A source whose records of both kinds are already done is skipped (no inversion).  The sink leg
    * is computed (or taken from the cache) only if the generalized records of some source are needed.
    * After the inversion of each batch, the converged solutions that need generalized records go to
    * contractAndWrite(), and those that need ordinary records go to projectAndWritePerambulators().
    */
   void computeGenPerambulators(const GenPerambComputation& comp,
                                const std::vector<void*>& evList, bool print_coeffs,
                                bool extra_soln_check, bool report_gflops,
                                GenTimers& timers);

   /**
    * @brief Contracts a batch of source-leg solutions with the cached sink leg and writes the records.
    *
    * For every insertion time t of @p comp owned by this rank, every Dirac matrix g and every
    * momentum q of the current, computes C = Σ_x B(x)^dag e^{−iq·x} (P Γ_g) F(x)
    * (B = cached sink-leg slice, F = source-leg slices).  Host build: contractTimeSliceAllMomenta(),
    * one spin-resolved host zgemm per (t, q), then the projection onto the Γ_g.  GPU build
    * (-DGENPERAMB_CONTRACT=CUBLAS): GpuGenPerambContraction::contract(), with the sink leg and the
    * phases resident on the GPU and one cuBLAS zgemm per (t, group of momenta); same result.  The
    * times of the parts are added to timers.parts.  The batch is processed in
    * column chunks (contractionColumnChunk()) to bound the memory.  For each chunk all ranks
    * contract their own slices, the sums are added over the MPI ranks (allreduceSumInPlace()),
    * and one record per (sink spin, t, source eigvec, g), holding all momenta
    * (rec[iq*nev + n], assembleGenPerambRecord()), is written into the currently open file.
    * Requires #momPhases (built by computeGenPerambulators()).
    *
    * @param comp         The computation (provides the insertion times).
    * @param srcspin      Source spin b (1..4) of this batch.
    * @param solutions    Pointers to the converged source-leg solutions.
    * @param srcev_inds   Source eigenvector index of each solution.
    * @param print_coeffs If @c true, prints the records to stdout.
    * @param timers       Accumulated timings (updated in place).
    */
   void contractAndWrite(const GenPerambComputation& comp, int srcspin,
                         const std::vector<const LattField*>& solutions,
                         const std::vector<int>& srcev_inds, bool print_coeffs,
                         GenTimers& timers);

   /**
    * @brief Tells whether the ordinary perambulator records of one source still have to be written.
    *
    * The source is (source time @p src_time, source spin @p srcspin, source eigvec @p srcev_ind);
    * its records live in the HDF5 file of src_time and are RecordKey(a, t', srcev_ind) for all sink spins
    * a = 1..4 and sink times t' = 0..T-1.  Returns
    *   - @c false if this source was already written during the current computeGenPerambulators() call
    *     (it appears in #perambWritten);
    *   - otherwise @c true if the perambulator file list is in overwrite mode;
    *   - otherwise @c true if and only if at least one of its 4*T records is missing on file.
    *
    * The answer only depends on file contents (the table of missing records of the file held in memory,
    * the same on all MPI ranks), so all ranks take the same decision (needed because the projection is a
    * collective operation).  Collective (the file may have to be read first).
    */
   bool perambulatorNeeded(int src_time, int srcspin, int srcev_ind);

   /**
    * @brief Projects quark solutions onto the LapH eigenvectors and writes them as ordinary perambulators.
    *
    * Solution i must be M⁻¹ γ4 (v_{srcev_inds[i]}(src_time) ⊗ e_{srcspins[i]}), i.e. what
    * PerambulatorHandler::make_source() + inversion produce.  One call to QUDA's laphSinkProject()
    * computes, for all solutions i, all sink times t', sink spins a and sink eigvecs n,
    *    qudaRes(a-1, t', n, i) = Σ_{x in slice t'} Σ_c v_n(x)_c^* [solution_i(x)]_{a c},
    * and the record RecordKey(a, t', srcev_inds[i]) of source spin srcspins[i] is
    *    rec[n] = r · qudaRes(a-1, t', n, i) = [τ(t',src_time) γ4]_{a, srcspins[i]}^{n, srcev_inds[i]},
    * with r = QuarkActionInfo::getSolutionRescaleFactor() — exactly as in
    * PerambulatorHandler::computePerambulatorsMS(); it is stored (without the γ4) in the file of src_time,
    * held in memory (PerambulatorHandler::putRecord).  A record already on file is kept unless the
    * file list is in overwrite mode.  Every written source is added to #perambWritten.  The files are
    * written at the checkpoints of the caller, not here.
    * The solutions may have different source spins (needed for the sink leg).
    *
    * @param src_time      Source time of all the solutions (t_i for the source leg, t_f for the sink leg).
    * @param solutions     Pointers to the (converged) solution fields; not modified.
    * @param srcspins      Source spin (1..4) of each solution.
    * @param srcev_inds    Source eigenvector index of each solution.
    * @param evList        Host pointers to the LapH eigenvector fields (all nev).
    * @param print_coeffs  If @c true, prints the records to stdout.
    * @param timers        Accumulated timings (evproj and perambwrite updated in place).
    */
   void projectAndWritePerambulators(int src_time,
                                     const std::vector<const LattField*>& solutions,
                                     const std::vector<int>& srcspins,
                                     const std::vector<int>& srcev_inds,
                                     const std::vector<void*>& evList,
                                     bool print_coeffs, GenTimers& timers);

   /**
    * @brief Constructs the distillation source vector for one time slice and Dirac spin.
    *
    * Identical to PerambulatorHandler::make_source(): the eigenvector @p ev_src_ptr is placed in
    * spin component @p src_spin on time slice @p src_time and multiplied by γ₄ (Dirac-Pauli basis).
    */
   void make_source(LattField& ferm_src, const void* ev_src_ptr,
                    int src_time, int src_spin);

   friend class DataPutHandlerMF<GenPerambulatorHandler,GenFileKey,GenRecordKey,DataType>;
   friend class DataGetHandlerMF<GenPerambulatorHandler,GenFileKey,GenRecordKey,DataType>;

};



// **************************************************************************************
}
#endif
