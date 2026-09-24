#ifndef PERAMBULATOR_HANDLER_H
#define PERAMBULATOR_HANDLER_H

//include local headers
#include "gauge_configuration_handler.h"
#include "quark_smearing_handler.h"
#include "inverter_info.h"
#include "array.h"


//general namespace for Laph library
namespace LaphEnv {


// *****************************************************************
// *                                                               *
// *  "PerambulatorHandler" handles computation of and subsequent  *
// *  access to the quark perambulators.                           *
// *                                                               *
// *  This handler operators in one of four modes:                 *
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
// *  File structure and contents:                                 *
// *                                                               *
// *   - Results manipulated by one handler are contained in       *
// *     several files.  Each file has the same stub, but          *
// *     different positive integer suffices.                      *
// *             stub.0                                            *
// *             stub.1                                            *
// *             ...                                               *
// *             stub.N                                            *
// *     The files included are specified in a FileListInfo.       *
// *                                                               *
// *   - The header info in each file has a common part and a      *
// *     part that is specific to that one file:                   *
// *        <PerambulatorHandlerDataFile>                          *
// *           - common part                                       *
// *           - specific part                                     *
// *        </PerambulatorHandlerDataFile>                         *
// *                                                               *
// *   - The common header info includes                           *
// *         GaugeConfigurationInfo                                *
// *         GluonSmearingInfo                                     *
// *         QuarkSmearingInfo                                     *
// *         QuarkActionInfo                                       *
// *         Nspin  (4 or 2)                                       *
// *                                                               *
// *   - The specific header info includes (FileKey)               *
// *         int src_time, src_spin                                *
// *                                                               *
// *   - Each file contains several records whose access is given  *
// *     by a RecordKey.  The RecordKey contains an integer        *
// *     that specifies sink spin, sink time, and source eigenvec  *
// *     index.  The data in each record (DataType) is a           *
// *     vector<complex<double>> containing "nev" complex numbers, *
// *     where "nev" is the number of Laph eigenvectors.   The     *
// *     Dirac-Pauli spin convention is used.                      *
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
// *  Usually all of the perambulators for all source ev indices   *
// *  cannot be done in a single run, and so for safety, the       *
// *  data for different sets of source ev indices will get saved  *
// *  into separate files.  These then need to be combined into    *
// *  a single file for subsequent reading to compute the pion     *
// *  and nucleon correlator.  The method                          *
// *                                                               *
// *     mergeData(...)                                            *
// *                                                               *
// *  is provided to accomplish this.                              *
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
 * On-disk layout: results are distributed across files with a common stub and integer suffixes
 * (stub.0, stub.1, …).  Each file corresponds to a unique (src_time, src_spin) pair (FileKey)
 * and contains records addressed by a RecordKey (snk_spin, snk_time, src_eigvec_index).
 * Each record stores a vector of @c nev complex doubles representing a column of τ projected
 * onto the LapH eigenbasis at the sink.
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
    * @brief Bit-packed integer key addressing one record within a perambulator data file.
    *
    * A record holds the vector τ_{α,k}(t',t) of length @c nev for fixed sink spin α,
    * sink time t', and source eigenvector index k (over all sink eigenvector indices n).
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
      
      explicit RecordKey(const unsigned int* buf) {code=*buf;}
      static int numints() {return 1;}
      size_t numbytes() const {return sizeof(unsigned int);}
      void copyTo(unsigned int* buf) const {*buf=code;}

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


   /**
    * @brief Identifies a single perambulator data file by source time and source Dirac spin.
    *
    * The complete set of perambulators is partitioned across multiple files; each file holds
    * all records sharing the same (src_time, src_spin) combination and is uniquely identified
    * by a FileKey.  The key is serialised into and reconstructed from the per-file XML header
    * under the tag @c \<FileKey\> with child elements @c \<SourceTime\> and @c \<SourceSpin\>.
    */
   struct FileKey
   {
      int src_time;
      int src_spin;

      FileKey() : src_time(0), src_spin(1)  {}
      FileKey(int in_srctime, int in_srcspin);
      FileKey(XMLHandler& xmlr);
      FileKey(const FileKey& rhs);
      FileKey& operator=(const FileKey& rhs);
      ~FileKey(){}
      void output(XMLHandler& xmlw) const;
      std::string output(int indent=0) const;
      bool operator<(const FileKey& rhs) const;
      bool operator==(const FileKey& rhs) const;
      bool operator!=(const FileKey& rhs) const;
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


       // data I/O handler pointers

   DataPutHandlerMF<PerambulatorHandler,FileKey,RecordKey,DataType> *DHputPtr; //pointer to handler to put data into binary file
   DataGetHandlerMF<PerambulatorHandler,FileKey,RecordKey,DataType> *DHgetPtr; //pointer to handler to get data from binary file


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
    * @param flist                      List of output files (stub and integer suffixes).
    * @param smeared_quark_filestub     File stub for the LapH eigenvector data,
    *                                   used to locate eigenvectors in @c Compute mode.
    * @param upper_spin_components_only If @c true, Nspin = 2 (upper two Dirac components only);
    *                                   otherwise Nspin = 4 (full Dirac spinor).
    * @param in_mode                    Handler mode (default @c ReadOnly).
    * @param gauge_str                  Registry label for the gauge field handler
    *                                   (default @c "default_gauge_field"); only relevant in @c Compute mode.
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

   //return true if the essential class pointers to data have been set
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

   //if the class is initialised, writes the FileMap to `xmlout`
   void getFileMap(XMLHandler& xmlout) const;

   //prints the suffix map to stdout
   void outputSuffixMap();

   //returns the suffix map of type <int, FileKey>
   std::map<int,FileKey> getSuffixMap() const;

   //writes the suffix map to `xmlout`
   void outputSuffixMap(XMLHandler& xmlout);

   //stores a pointer to `invinfo` in the class and sets up the QUDA invert parameters;
   //throws an error unless in Compute mode, if the class is uninitialized, if there
   //is an allocation error, or if the Dirac-Pauli basis is not in use
   void setInverter(const InverterInfo& invinfo);

   //return a reference to the `InverterInfo` class instance stored in the class; throws an error if the inverter is not set
   const InverterInfo& getInverterInfo() const;

   //initializes the GCR_MULTIGRID solver in QUDA; returns true if successful, false if a different solver was specified;
   //throws an error unless in Compute mode, if the class is uninitialized, or if the multigrid parameters are not configured
   bool setUpPreconditioning(QudaInvertParam& invParam);

        // compute quark perambulators

   //clears the list with the info regarding the individual computations (sink time and eigenvec indices set)
   void clearComputationSet();
      
   /**
    * @brief Configures the set of perambulator inversions to perform, from an XML specification.
    *
    * Parses a @c \<ComputationSet\> block in @p xmlcmp and populates the internal
    * PerambComputations record.  Each @c \<Computation\> child specifies a source time slice
    * and a set of source LapH eigenvector indices; the index set can be given as:
    *   - @c \<SourceLaphEigvecIndices\>  — an explicit list of integers,
    *   - @c \<SourceLaphEigvecIndexMin\> / @c \<SourceLaphEigvecIndexMax\> — an inclusive range, or
    *   - (absent)  — all indices 0..nev-1.
    *
    * Required parameters inside @c \<ComputationSet\>:
    *   - @c \<NumSinksBeforeProject\>  — quark solutions to accumulate before LapH projection (max nev × Nspin).
    *   - @c \<NumSinksInProjectBatch\> — sub-batch size passed to laphSinkProject() at once.
    *   - @c \<NumEigsInProjectBatch\>  — eigenvectors per laphSinkProject() call.
    *   - @c \<UseMultiSrcInverter\>    — @c "yes" (default) uses invertMultiSrcQuda();
    *                                     any other value uses invertQuda() one source at a time.
    *
    * @param xmlcmp  XML handler containing a @c \<ComputationSet\> block.
    *
    * @throws errorLaph unless in @c Compute mode, if the class is uninitialized, if the
    *         @c \<ComputationSet\> tag is absent, or if any index or batching parameter is invalid.
    */
   void setComputationSet(const XMLHandler& xmlcmp);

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
    * @param extra_soln_check  If @c true, verifies each solution by applying the Dirac
    *                          operator via MatQuda and comparing the result to the source.
    * @param print_coeffs      If @c true, prints all computed perambulator matrix elements
    *                          to stdout.
    * @param report_gflops     If @c true, reports QUDA inversion throughput in Gflop/s.
    *
    * @throws errorLaph if not in @c Compute mode, or if info or inverter have not been set.
    */
   void computePerambulators(bool extra_soln_check=false,
                             bool print_coeffs=false,
                             bool report_gflops=false);

        // get routines

   //returns a vector of nev complex doubles τ_{n, src_eigvec_index}(snk_time, src_time, snk_spin, src_spin)
   //for all sink eigenvector indices n = 0..nev-1;
   //throws an error if in Compute mode, if the class is uninitialized, or if any index is out of range
   const DataType& getData(int snk_time, int snk_spin, int src_time, int src_spin,
                           int src_eigvec_index) const;

   //returns the nEigsUse×nEigsUse matrix of perambulator elements result(n, k) = τ_{n,k}(snk_time, src_time, snk_spin, src_spin)
   //for all sink eigenvector indices n and source eigenvector indices k in 0..nEigsUse-1;
   //note: each record is evicted from the in-memory cache after reading (calls removeData internally);
   //throws an error if in Compute mode, if the class is uninitialized, or if any index is out of range
   Array<std::complex<double>> getFullData(int snk_time, int snk_spin, 
                                           int src_time, int src_spin, int nEigsUse) const;

   //returns true if the record for (snk_time, snk_spin, src_time, src_spin, src_eigvec_index)
   //exists on disk; returns false if the class is uninitialized or in Compute mode
   bool queryData(int snk_time, int snk_spin, int src_time, int src_spin,
                  int src_eigvec_index) const;

   //returns true if records for all source eigenvector indices 0..nEigsUse-1 exist on disk
   //for the specified (snk_time, snk_spin, src_time, src_spin); returns false otherwise
   bool queryFullData(int snk_time, int snk_spin, int src_time, int src_spin, int nEigsUse) const;

        // merge data

   /**
    * @brief Merges perambulator data from multiple input files into the handler's output files.
    *
    * Opens a read handler over @p input_files, iterates over all (FileKey, RecordKey) pairs
    * found there, and copies each record into the output files managed by @c DHputPtr.
    * Records are evicted from the read cache as they are copied.  This is the intended mechanism
    * for combining partial output files from separate @c Compute runs (e.g. different source
    * eigenvector index ranges) into a single unified file set.
    *
    * @param input_files  FileListInfo describing the source files to merge from.
    *
    * @throws errorLaph if the class is uninitialized or not in @c Merge mode.
    */
   void mergeData(const FileListInfo& input_files);
   
        // check data
   
   //parses `xmlin` to populate the list of perambulator computations to be validated by doChecks();
   //throws an error unless in Check mode, if the class is uninitialized, or if `xmlin` lacks a <CheckSet> tag
   void setChecks(const XMLHandler& xmlin);
   
   //validates all perambulator computations registered via setChecks() for all source spins;
   //writes per-(computation, spin) check reports to files named `logfilestub`_i.checklog;
   //if `verbose_output`, details of failed individual record checks are included in the log files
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


   //returns true if the perambulator header in `xmlin` matches the class attributes; `suffix` is unused
   bool checkHeader(XMLHandler& xmlr, int suffix);
   //writes the per-file XML header block to `xmlout`, including all common parameters plus
   //the FileKey (src_time, src_spin) from `fkey`; the `suffix` parameter is unused
   void writeHeader(XMLHandler& xmlout, const FileKey& fkey,
                    int suffix);

   //throws an error if the class is not initialised; `name` flags the position in the code
   void check_info_set(const std::string& name) const;

         //  sub-handler connections

   //lazily initialises the static gaugeHandler (shared across all PerambulatorHandler instances);
   //no-op if already set; throws an error if there is an allocation problem
   void connectGaugeConfigurationHandler();
   //lazily initialises the static qSmearHandler (shared across all PerambulatorHandler instances);
   //no-op if already set; throws an error if there is an allocation problem
   void connectQuarkSmearingHandler(const std::string& smeared_quark_filestub);

   //resets the static gaugeHandler, releasing the gauge field and all associated data;
   //throws an error if the reset fails
   void disconnectGaugeConfigurationHandler();
   //resets the static qSmearHandler, releasing the eigenvectors and all associated data;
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
    * @param extra_soln_check       If @c true, verifies solutions via MatQuda.
    * @param report_gflops          If @c true, reports inversion throughput in Gflop/s.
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
    * @param extra_soln_check  If @c true, verifies solutions via MatQuda.
    * @param report_gflops   If @c true, reports inversion throughput in Gflop/s.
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
    * @param extra_soln_check  If @c true, verifies solutions via MatQuda.
    * @param report_gflops   If @c true, reports inversion throughput in Gflop/s.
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
    * @brief Validates on-disk perambulator data for one (PerambComputation, src_spin) pair.
    *
    * Writes a log to @p logfile reporting whether the following three checks all pass:
    *   1. The file for (pcomp.src_time, @p src_spin) exists on disk.
    *   2. For every (sink_time, sink_spin, src_eigvec_index) in the requested set, the
    *      corresponding record is present and has the correct number of elements (@c nev).
    *   3. No record contains NaN values in any complex component.
    *
    * @param pcomp           PerambComputation describing the src_time and eigenvec index set to check.
    * @param src_spin        Source Dirac spin index (1–Nspin).
    * @param logfile         Path to the output log file.
    * @param verbose_output  If @c true, writes details of each failed sub-check to the log file.
    */
   void doACheck(const PerambComputation& pcomp, int src_spin,
                 const std::string& logfile, bool verbose_output);

   friend class DataPutHandlerMF<PerambulatorHandler,FileKey,RecordKey,DataType>;
   friend class DataGetHandlerMF<PerambulatorHandler,FileKey,RecordKey,DataType>;

};



// **************************************************************************************
// **************************************************************************************
// *                                                                                    *
// *  "GenPerambulatorHandler" handles computation of and subsequent access to the      *
// *  GENERALIZED quark perambulators (Peardon et al., PRD 80 054506, Eq. 22):          *
// *                                                                                    *
// *     J_G(t_f, t, t_i) = V^dag(t_f) M^{-1}(t_f,t) G M^{-1}(t,t_i) V(t_i)             *
// *                                                                                    *
// *  where G is a local (zero-momentum, undisplaced) Dirac matrix inserted on          *
// *  time slice t and summed over all spatial sites of that slice.                     *
// *                                                                                    *
// *  This class is a sibling of "PerambulatorHandler": most of its members are         *
// *  duplicated from there, so that the (working) perambulator code is untouched.      *
// *  It operates in one of two modes:                                                  *
// *      enum Mode { ReadOnly, Compute };                                              *
// *                                                                                    *
// *  --------------------------------------------------------------------------------  *
// *  METHOD ("two-sided" inversions, paper Sec. II C)                                  *
// *  --------------------------------------------------------------------------------  *
// *                                                                                    *
// *  Notation: S = M^{-1} (QUDA, Dirac-Pauli basis), eta_{k,b}(t) = v_k(t) (x) e_b,    *
// *  eps_s = +1 for s=1,2 and -1 for s=3,4 (so gamma_4 e_s = eps_s e_s in DP).         *
// *                                                                                    *
// *   - source leg: from t_i, requested source eigvecs k, all 4 source spins b:        *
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
// *  obtained by a purely local contraction on each insertion time slice t:            *
// *                                                                                    *
// *     rec[n] = r^2 eps_{a'} sum_{x in slice t} B_{n,a'}(x)^dag (P G) F_{k,b}(x)      *
// *            = [ J_G(t_f,t,t_i) gamma_4 ]_{a b}^{n k}                                *
// *                                                                                    *
// *  (r = QuarkActionInfo::getSolutionRescaleFactor(), i.e. the same QUDA mass         *
// *  normalization as the perambulators).  NOTE the trailing gamma_4: exactly as       *
// *  for the ordinary perambulator files (which store tau gamma_4), the source         *
// *  carries a gamma_4 because the chi = psibar gamma_4 field operator is used.        *
// *  gamma_4 = diag(1,1,-1,-1), so to get J_G itself flip the sign of all              *
// *  entries with source spin b = 3,4.                                                 *
// *                                                                                    *
// *  Cost: 4*nev inversions per sink time t_f (cached between consecutive              *
// *  computations with the same t_f) plus 4*|K| per source time, independent of        *
// *  the number of G's and insertion times.  Only the insertion time slices of the     *
// *  sink leg are kept in host memory:                                                 *
// *     16 bytes * 12 * (spatial volume) * (#insertion times) * 4*nev   (total over    *
// *  all MPI ranks; each rank stores only the slices it owns).                         *
// *  Requires all 4 spin components (no UpperSpinComponentsOnly).                      *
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
// *  In the input, each <Gamma> is a product of the space-separated factors            *
// *     1 | gamma1 gamma2 gamma3 gamma4 gamma5 | gammax gammay gammaz gammat |         *
// *     gamma0 (= gamma4, time direction)                                              *
// *  multiplied left to right, e.g.  <Gamma>gamma3 gamma5</Gamma>  is  gamma_3 gamma_5.*
// *  The resulting 4x4 matrices are also written into every file header.               *
// *                                                                                    *
// *  --------------------------------------------------------------------------------  *
// *  FILE STRUCTURE AND CONTENTS                                                       *
// *  --------------------------------------------------------------------------------  *
// *                                                                                    *
// *   - files  stub.0, stub.1, ...  given by a FileListInfo (use a DIFFERENT stub      *
// *     from the ordinary perambulator files: the file ID differs).                    *
// *   - one file per GenFileKey = (source time t_i, sink time t_f, source spin b);     *
// *     the key is stored in the XML header, NOT in the suffix.                        *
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
// *        </GenPerambulatorHandlerDataFile>                                           *
// *     <Matrix> is row-major: entry (row,col) = (snk-side spin, src-side spin).       *
// *   - records: one per GenRecordKey = (sink spin a, insertion time t, source         *
// *     eigvec k, gamma index g), each holding nev complex<double>: rec[n], n = sink    *
// *     eigvec index (see formula above).                                              *
// *                                                                                    *
// *  Binary layout of each file (IOMap / IOFMHandler, see io_map.h, io_fm_handler.cc;  *
// *  "rel" offsets are relative to byte 33 = 1 + 32):                                  *
// *     byte 0        char      endianness 'L' or 'B'                                  *
// *     bytes 1..32   char[32]  file ID "Laph--QuarkGenPeramb" (space padded)          *
// *     byte 33       uint64    start of the record map (rel)                          *
// *     byte 41       char      'Y'/'N' checksums present                              *
// *     byte 42       int32     header length h, followed by h bytes of XML header     *
// *     ...           records:  uint64 size (=4+16*nev) | int32 nev |                  *
// *                             nev x complex128 (re,im) | [uint32 checksum]           *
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
// *  Suggested numpy tensor (0-based spins):                                           *
// *     Jg4[i_ti, i_tf, g, i_t, a, b, n, k] = rec[n] of file (t_i,t_f,b+1),            *
// *                                           key (a+1, t, k, g)                       *
// *     and J = Jg4 with the b = 2,3 entries multiplied by -1.                         *
// *                                                                                    *
// **************************************************************************************


/**
 * @brief Manages computation of and I/O access to generalized quark perambulators
 *        J_Γ(t_f,t,t_i) = V†(t_f) M⁻¹(t_f,t) Γ M⁻¹(t,t_i) V(t_i) in the LapH distillation framework.
 *
 * Sibling class of PerambulatorHandler: most members are duplicated from there so that the
 * existing (tested) perambulator code is not modified.  The generalized perambulator is computed
 * with the two-sided method: inversions from the source time t_i (requested source eigenvectors)
 * and from the sink time t_f (all eigenvectors), glued together with γ5-hermiticity by a local
 * contraction on each requested insertion time slice t, for each requested Dirac matrix Γ.
 * The stored records are [J_Γ(t_f,t,t_i) γ4]_{αβ}^{nk} (same γ4 convention as PerambulatorHandler).
 * See the banner comment above for the full formulae and the byte-by-byte file format.
 *
 * The handler operates in one of two modes (see Mode):
 *   - @c Compute  — inverts the Dirac matrix via QUDA, contracts, and writes results to disk.
 *   - @c ReadOnly — provides random access to stored generalized perambulators.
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
    * A record holds the vector rec[n] (n = sink LapH eigenvector index, length @c nev) for fixed
    * sink spin α, insertion time t, source eigenvector index k and Dirac-matrix index g.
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
      uint nSinkLaphBatch;       // number of sources inverted in one batch before contracting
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

       // structure containing the computations to perform
   GenPerambComputations genComps;

       // cache of the sink leg: insertion time slices of all 4*nev sink-leg
       // solutions for sink time cachedSinkTime.  sinkSlices[t] (only for the
       // insertion times t owned by this rank) is a column-major L x (4*nev)
       // matrix, L = 12 * (local spatial volume), column a = (spin-1)*nev + n
   int cachedSinkTime;
   std::vector<int> cachedInsTimes;
   std::map<int,std::vector<std::complex<double>>> sinkSlices;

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

       // accumulated timings (seconds) of a computeGenPerambulators() call
   struct GenTimers {
      double makesrc=0.0, inv=0.0, extract=0.0, contract=0.0, write=0.0;
   };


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
    * @param insertion_gammas           Names of the inserted Dirac matrices (see parseInsertionGammas());
    *                                   their order defines the gamma index g stored in the record keys,
    *                                   and existing files are accepted only if they have the same list.
    * @param in_mode                    Handler mode (default @c ReadOnly).
    * @param gauge_str                  Registry label for the gauge field handler
    *                                   (default @c "default_gauge_field"); only relevant in @c Compute mode.
    */
   GenPerambulatorHandler(const GaugeConfigurationInfo& gaugeinfo,
                          const GluonSmearingInfo& gluonsmear,
                          const QuarkSmearingInfo& quarksmear,
                          const QuarkActionInfo& quark,
                          const FileListInfo& flist,
                          const std::string& smeared_quark_filestub,
                          const std::vector<std::string>& insertion_gammas,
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
                Mode in_mode=ReadOnly,
                const std::string& gauge_str="default_gauge_field");

   //clears the class
   ~GenPerambulatorHandler();

   //clears the class
   void clear();

   //return true if the essential class pointers to data have been set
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

   //return the number of Laph eigenvectors
   uint getNumberOfLaplacianEigenvectors() const;

   //return the temporal extent of the lattice
   int getTimeExtent() const;

   //fills `xmlout`, with all the parameters relevant for the generalized perambulator, as a canonical data-file header block
   void getHeader(XMLHandler& xmlout) const;

   //if the class is initialised, writes the FileMap to `xmlout`
   void getFileMap(XMLHandler& xmlout) const;

   //prints the suffix map to stdout
   void outputSuffixMap();

   //returns the suffix map of type <int, GenFileKey>
   std::map<int,GenFileKey> getSuffixMap() const;

   //writes the suffix map to `xmlout`
   void outputSuffixMap(XMLHandler& xmlout);

   //stores a pointer to `invinfo` in the class and sets up the QUDA invert parameters;
   //throws an error unless in Compute mode, if the class is uninitialized, if there
   //is an allocation error, or if the Dirac-Pauli basis is not in use
   void setInverter(const InverterInfo& invinfo);

   //return a reference to the `InverterInfo` class instance stored in the class; throws an error if the inverter is not set
   const InverterInfo& getInverterInfo() const;

   //initializes the GCR_MULTIGRID solver in QUDA; returns true if successful, false if a different solver was specified;
   //throws an error unless in Compute mode, if the class is uninitialized, or if the multigrid parameters are not configured
   bool setUpPreconditioning(QudaInvertParam& invParam);

        // compute generalized perambulators

   //clears the list with the info regarding the individual computations
   void clearComputationSet();

   /**
    * @brief Configures the set of generalized perambulator computations, from an XML specification.
    *
    * Parses a @c \<ComputationSet\> block in @p xmlcmp.  Shared parameters:
    *   - @c \<NumSinksBeforeProject\>  — number of sources inverted together in one batch before
    *                                     the contraction (between 1 and 4*nev).
    *   - @c \<UseMultiSrcInverter\>    — @c "yes" (default) uses invertMultiSrcQuda();
    *                                     any other value uses invertQuda() one source at a time.
    *   - @c \<InsertionGammas\>        — (optional here) if present it must coincide with the
    *                                     list given to the constructor.
    *   - @c \<NumSinksInProjectBatch\>, @c \<NumEigsInProjectBatch\> — accepted but ignored
    *                                     (no laphSinkProject is used here).
    *
    * Each @c \<Computation\> child specifies
    *   - @c \<SourceTime\> (t_i) and @c \<SinkTime\> (t_f),
    *   - the insertion times, either @c \<InsertionTimes\> (explicit list) or
    *     @c \<InsertionTimeMin\> / @c \<InsertionTimeMax\> (inclusive range); required,
    *   - the source LapH eigenvector indices, exactly as for PerambulatorHandler:
    *     @c \<SourceLaphEigvecIndices\>, or @c \<SourceLaphEigvecIndexMin\>/@c \<SourceLaphEigvecIndexMax\>,
    *     or absent (all indices 0..nev-1).
    *
    * @param xmlcmp  XML handler containing a @c \<ComputationSet\> block.
    *
    * @throws errorLaph unless in @c Compute mode, if the class is uninitialized, if the
    *         @c \<ComputationSet\> tag is absent, or if any time, index or batching parameter is invalid.
    */
   void setComputationSet(const XMLHandler& xmlcmp);

   /**
    * @brief Executes the full generalized perambulator computation for all entries in the computation set.
    *
    * Loads the gauge field, clover term and LapH eigenvectors once, optionally initialises a
    * multigrid preconditioner, then iterates over every GenPerambComputation registered via
    * setComputationSet().  For each computation the sink leg (4*nev inversions from t_f) is
    * computed lazily (only if some record is missing) or taken from the cache, then the source
    * leg is inverted in batches, contracted with the sink leg on the insertion time slices for
    * every Dirac matrix, and written to the output files specified by the FileListInfo.
    *
    * @param extra_soln_check  If @c true, verifies each solution via MatQuda.
    * @param print_coeffs      If @c true, prints all computed matrix elements to stdout.
    * @param report_gflops     If @c true, reports QUDA inversion throughput in Gflop/s.
    *
    * @throws errorLaph if not in @c Compute mode, if info or inverter have not been set, or if
    *         a sink-leg inversion fails to converge.
    */
   void computeGenPerambulators(bool extra_soln_check=false,
                                bool print_coeffs=false,
                                bool report_gflops=false);

        // get routines

   //returns the record rec[n], n = 0..nev-1 (see banner comment), for the given file key
   //(src_time, snk_time, src_spin) and record key (snk_spin, ins_time, src_eigvec_index, gamma_index);
   //throws an error if in Compute mode, if the class is uninitialized, or if any index is out of range
   const DataType& getData(int src_time, int snk_time, int src_spin, int snk_spin,
                           int ins_time, int src_eigvec_index, int gamma_index) const;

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
                 const std::string& gauge_str, Mode in_mode);

   //writes the <InsertionGammas> block (names and matrices) to `xmlout`
   void outputInsertionGammas(XMLHandler& xmlout) const;

   //returns true if the header in `xmlin` matches the class attributes (including the list
   //of inserted Dirac matrices); `suffix` is unused
   bool checkHeader(XMLHandler& xmlr, int suffix);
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

   //resets the static gaugeHandler, releasing the gauge field and all associated data
   void disconnectGaugeConfigurationHandler();
   //resets the static qSmearHandler, releasing the eigenvectors and all associated data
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
    * @param extra_soln_check  If @c true, verifies each solution via MatQuda.
    * @param report_gflops     If @c true, reports inversion throughput in Gflop/s.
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
    * only the time slices in @p ins_times owned by this rank (in #sinkSlices).  Any previous
    * cache is discarded.
    *
    * @throws errorLaph if any sink-leg inversion fails to converge (J would be incomplete).
    */
   void computeSinkLeg(int snk_time, const std::vector<int>& ins_times,
                       const std::vector<void*>& evList, bool extra_soln_check,
                       bool report_gflops, GenTimers& timers);

   /**
    * @brief Computes and writes the generalized perambulators for one GenPerambComputation.
    *
    * Loops over source spins b (one output file per (t_i, t_f, b)) and over the requested source
    * eigenvector indices in batches; records already on file are skipped unless the file mode is
    * overwrite.  The sink leg is computed (or taken from the cache) only if needed.  Each converged
    * batch of source-leg solutions is passed to contractAndWrite().
    */
   void computeGenPerambulators(const GenPerambComputation& comp,
                                const std::vector<void*>& evList, bool print_coeffs,
                                bool extra_soln_check, bool report_gflops,
                                GenTimers& timers);

   /**
    * @brief Contracts a batch of source-leg solutions with the cached sink leg and writes the records.
    *
    * For every insertion time t of @p comp owned by this rank and every Dirac matrix g, computes
    * C = B^dag (P Γ_g) F with a single zgemm (B = cached sink-leg slice, F = source-leg slices),
    * sums over all MPI ranks, applies the eps/rescale factors and writes one record per
    * (sink spin, t, source eigvec, g) into the currently open file.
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
