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
}
#endif  
