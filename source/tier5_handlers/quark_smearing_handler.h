#ifndef QUARK_SMEARING_HANDLER_H
#define QUARK_SMEARING_HANDLER_H

//include local headers
#include "tier4_info/gauge_configuration_info.h"
#include "tier3_io/data_io_handler.h"
#include "tier4_info/laph_eigen_info.h"

//include standard headers (std::complex is used for the QUDA eigenvalues)
#include <complex>
#include <string>
#include <vector>

//general namespace for Laph library
namespace LaphEnv {


// *****************************************************************
// *                                                               *
// *  QuarkSmearingHandler:                                        *
// *                                                               *
// *     -- computes the Laplacian eigenvectors, saving to the     *
// *          HostGlobal or writing to files                       *
// *     -- also used to read from files                           *
// *                                                               *
// *  A note concerning the phases multiplying each eigenvector:   *
// *                                                               *
// *   Due to the way that noise is introduced, changing the       *
// *   overall phase of any given Laph eigenvector changes the     *
// *   value of the quark line for one particular noise.  The      *
// *   effect of the phase change is to change the noise (the      *
// *   noise is effectively U(1)).  This is not a problem, but     *
// *   erroneous results can occur if the original eigenvector     *
// *   files used to determine the quark sinks get deleted and     *
// *   the eigenvectors have to be reconstructed for making the    *
// *   hadrons.  With different run parameters, the eigensolver    *
// *   could produce a different phase.  The introduction of a     *
// *   phase convention eliminates this potential problem.         *
// *   The phase convention adopted here is as follows:            *
// *                                                               *
// *   *** each eigenvector is multiplied by a phase so that       *
// *       the 0-th color component at site (0,0,0)                *
// *       is real and positive (abort if component very small)    *
// *                                                               *
// *                                                               *
// *  All Laph Handlers follow the member naming convention:       *
// *                                                               *
// *    compute....()  to do original computation                  *
// *    set...()       to internally set from file or HostGlobal   *
// *                                                               *
// *    get...()       provides access to results                  *
// *                                                               *
// *****************************************************************


/**
 * @brief Manages the LapH eigenvectors used in the LapH distillation workflow.
 *
 * Computes and stores the low eigenvectors \f$|v_k(t)\rangle\f$ of minus the
 * 3D gauge-covariant Laplacian \f$-\Delta_3\f$, evaluated on each time slice of the
 * stout-smeared gauge background.  These eigenvectors define the LapH subspace.
 *
 * In **compute mode** (@p read_mode = @c false) the handler:
 *   - loads the smeared gauge field via `GluonSmearingHandler` and copies it to the GPU,
 *   - calls QUDA's thick-restarted Lanczos eigensolver for the 3D Laplacian (`eigensolveQuda`,
 *     QUDA_EIG_TR_LANCZOS_3D, block size 1) on all time slices
 *     simultaneously according to `LaphEigenSolverInfo` and `QuarkSmearingInfo`,
 *   - applies the phase convention (see note below) to each eigenvector,
 *   - stores the results in HostGlobal, keyed by
 *     (`QuarkSmearingInfo`, `GluonSmearingInfo`, `GaugeConfigurationInfo`),
 *   - optionally writes one file per eigenvector level: `<smearedQuarkFileStub>_level.k`,
 *   - optionally writes the eigenvalues to ONE file whose full path is chosen
 *     independently of the eigenvector stub (argument @c laph_eigvals_file of
 *     computeLaphEigenvectors(), XML tag @c \<LaphEigenvaluesFileName\> of the
 *     SMEAR_QUARK_FIELD task).
 *
 * In **read mode** (@p read_mode = @c true, the default) the handler:
 *   - loads eigenvectors from the per-level files into HostGlobal on demand.
 *
 * **Eigenvalues.** The Laplacian is three-dimensional, so every time slice t has its own
 * spectrum: there are nev x T eigenvalues \f$\lambda_k(t)\f$ of \f$-\Delta_3\f$, all real and
 * non-negative, in lattice units, ascending in k on each time slice (QUDA sorts them, smallest
 * real part first; this code does not re-sort them).  (QUDA solves for the
 * eigenvalues of \f$(-\Delta_3)/6\f$; the factor 6 is restored before anything is printed or
 * written.)  The eigenvalues are not used anywhere else in the code (LapH smearing is a sharp
 * cutoff), so they are written purely for later analysis.  The eigenvalue file is an IOMap file
 * with file ID "Laph--SmearedQuarkEigenvalues", an XML header @c \<LaphEigenvalues\> (gluon
 * smearing, gauge configuration and quark smearing infos) and one record per level k: key
 * LevelKey(k), value std::vector<double> of length T holding \f$\lambda_k(0..T-1)\f$.  Record k
 * therefore belongs to the eigenvector in the file `<smearedQuarkFileStub>_level.k`.
 *
 * **Phase convention:** each eigenvector is rephased so that its 0-th color component
 * at spatial site (0,0,0) is real and positive on every time slice.  This ensures
 * reproducibility if the eigenvectors must be recomputed (changing the phase would
 * alter the effective LapH noise).
 *
 * The class is non-copyable because it may proxy a large set of 4D color-vector fields.
 */
class QuarkSmearingHandler
{

   /** @brief IOMap key wrapping a time-slice index.
    *
    * Satisfies the key contract of the LaphEnv I/O framework: ordered comparison,
    * XML serialisation, and fixed-width binary serialisation via `copyTo`/`numints`.
    * Was used as the outer key in the (now commented-out) per-time-slice file layout.
    */
   struct TimeKey
   {
    int value;

    TimeKey() : value(0) {}
    TimeKey(int in_val) : value(in_val) {}
    TimeKey(XMLHandler& xmlr)
    {xmlread(xmlr,"TimeSlice",value,"QuarkSmearingHandler::TimeKey");}
    TimeKey(const TimeKey& in) : value(in.value) {}
    ~TimeKey() {}

    bool operator<(const TimeKey& rhs) const
    {return (value<rhs.value);}

    bool operator==(const TimeKey& rhs) const
    {return (value==rhs.value);}

    void output(XMLHandler& xmlw) const 
    {xmlw.set_root("TimeSlice",make_string(value));}

    explicit TimeKey(const unsigned int* buf) : value(*buf) {}
    static int numints() {return 1;} 
    size_t numbytes() const {return sizeof(unsigned int);}
    void copyTo(unsigned int* buf) const { *buf=value;}

   };

   /** @brief IOMap key wrapping an eigenvector level index.
    *
    * Satisfies the key contract of the LaphEnv I/O framework: ordered comparison,
    * XML serialisation, and fixed-width binary serialisation via `copyTo`/`numints`.
    * Used as the key in the active per-level file layout: eigenvector level @p k is
    * stored in the file `<smearedQuarkFileStub>_level.k`.
    */
   struct LevelKey
   {
    int value;

    LevelKey() : value(0) {}
    LevelKey(int in_val) : value(in_val) {}
    LevelKey(XMLHandler& xmlr)
    {xmlread(xmlr,"Level",value,"QuarkSmearingHandler::LevelKey");}
    LevelKey(const LevelKey& in) : value(in.value) {}
    ~LevelKey() {}

    bool operator<(const LevelKey& rhs) const
    {return (value<rhs.value);}

    bool operator==(const LevelKey& rhs) const
    {return (value==rhs.value);}

    void output(XMLHandler& xmlw) const 
    {xmlw.set_root("Level",make_string(value));}

    explicit LevelKey(const unsigned int* buf) : value(*buf) {}
    static int numints() {return 1;} 
    size_t numbytes() const {return sizeof(unsigned int);}
    void copyTo(unsigned int* buf) const { *buf=value;}

   };

      // Key that combines the eigenvector level number with the
      // details of a covariant displacement.  Must fit in a 32-bit 
      // unsigned integer.
/*
   struct LevelDispKey
   {
    uint value;

    LevelDispKey() : value(0) {}
    LevelDispKey(uint in_val, const DirPath& displace);
    LevelDispKey(XMLHandler& xmlr);
    LevelDispKey(const LevelDispKey& in) : value(in.value) {}
    ~LevelDispKey() {}

    bool operator<(const LevelDispKey& rhs) const
    {return (value<rhs.value);}

    bool operator==(const LevelDispKey& rhs) const
    {return (value==rhs.value);}

    void output(XMLHandler& xmlw) const;
    void encode(uint in_val, const DirPath& displace);
    
    uint getLevel() const;
    DirPath getDisplacement() const;

    explicit LevelDispKey(const unsigned int* buf) : value(*buf) {}
    static int numints() {return 1;} 
    size_t numbytes() const {return sizeof(unsigned int);}
    void copyTo(unsigned int* buf) const { *buf=value;}

   };
*/
       // pointers to internal infos (managed by this handler
       // with new and delete)

   const GaugeConfigurationInfo *uPtr; //pointer to the gauge config. info class
   const GluonSmearingInfo *gSmearPtr; //pointer to the gluon smearing info class
   QuarkSmearingInfo *qSmearPtr;       //pointer to the quark smearing info class
   std::string smearedQuarkFileStub;   //file name stub (prefix) for output eigenvector files; actual filenames: <stub>_level.k
   bool m_read_mode;                   //if true, no writing or computation can be done

       // storage and/or references to internal data, and other handlers
/*
#if (QDP_ND == 3)
   multi1d<double> Eigenvalues;
   DataGetHandlerMFO<QuarkSmearingHandler,TimeKey,LevelKey,
                     LattField> *dh_ptr;
   DataGetHandlerMFO<QuarkSmearingHandler,TimeKey,LevelDispKey,
                     LattField> *dph_ptr;
   std::string smearedDispQuarkFileStub; 
#elif (QDP_ND == 4) */

//   Array<double> Eigenvalues;
//   DataGetHandlerMF<QuarkSmearingHandler,LevelKey,LevelKey,
//                    LattField> *dh_ptr;


       // prevent copying ... handler might contain large
       // amounts of data

   QuarkSmearingHandler(const QuarkSmearingHandler&);
   QuarkSmearingHandler& operator=(const QuarkSmearingHandler&);


 //public methods and attributes
 public:

   // Constructors, destructors //


   QuarkSmearingHandler();

   QuarkSmearingHandler(const GluonSmearingInfo& gluon_smearing,
                        const GaugeConfigurationInfo& gauge,
                        const QuarkSmearingInfo& quark_smearing,
                        const std::string& smeared_quark_file_stub,
                        bool read_mode=true); 

   //clears the class, then initializes it
   void setInfo(const GluonSmearingInfo& gluon_smearing,
                const GaugeConfigurationInfo& gauge,
                const QuarkSmearingInfo& quark_smearing,
                const std::string& smeared_quark_file_stub,
                bool read_mode=true);

          // update if number of eigenvectors needs to be increased
//   void updateSmearing(const QuarkSmearingInfo& quark_smearing);

   ~QuarkSmearingHandler();

   void clear();      // clears everything in the handler


           // access to the info

   //returns true if all three class attributes (pointers to the info objects) are set
   bool isInfoSet() const;

   //return a reference to the gluon smearing info object; throws an error if the data is not initialized
   const GluonSmearingInfo& getGluonSmearingInfo() const;

   //return a reference to the quark smearing info object; throws an error if the data is not initialized
   const QuarkSmearingInfo& getQuarkSmearingInfo() const;

   //return a reference to the gauge config. info object; throws an error if the data is not initialized
   const GaugeConfigurationInfo& getGaugeConfigurationInfo() const;

   //return the file name stub for the output eigenvector files; throws an error if the data is not initialized
   const std::string& getSmearedQuarkFieldFileStub() const;

   //return the number of laph eigenvectors
   uint getNumberOfLaplacianEigenvectors() const
    {return qSmearPtr->getNumberOfLaplacianEigenvectors();}

//   void getFileMap(XMLHandler& xmlout) const;

//   void outputKeys(XMLHandler& xmlout);


           // Compute the Laph Eigenvectors, store in HostGlobal, 
           // optionally output to file

   /** @brief Compute the LapH eigenvectors simultaneously on all time slices and put them into
    *         HostGlobal; optionally write the eigenvectors and/or the eigenvalues to file.
    *
    * @param solver_info         parameters of QUDA's 3D thick-restarted Lanczos eigensolver
    * @param smeared_gauge_file  file to read the smeared gauge field from ("" = take it from HostGlobal)
    * @param print_eigvals       if true, print the eigenvalues of -Laplacian for every time slice
    * @param laph_eigvals_file   full path of the eigenvalue output file; "" (the default, so that
    *                            existing calls are unchanged) means that no eigenvalue file is written.
    *                            Independent of the eigenvector stub: either, both or neither may be set.
    *
    * @note No-op (returns after logging) if any eigenvector output file `<stub>_level.v` already
    *       exists: the entire computation is skipped even if only one file is present.  In that case
    *       no eigenvalue file can be produced (the eigenvalues only come out of an eigensolve), and a
    *       warning says so if @p laph_eigvals_file is set and the file does not exist.
    * @note If @p laph_eigvals_file already exists it is never overwritten.  If it is a complete
    *       eigenvalue file matching this task, a warning is printed and the eigensolve still runs
    *       (the following tasks need the eigenvectors in HostGlobal).  If it is unusable (incomplete,
    *       another configuration/smearing/nev, or not an eigenvalue file), the run aborts before the
    *       eigensolve when eigenvector files are to be written, and otherwise warns and goes on.
    * @note Aborts BEFORE the (expensive) eigensolve if @p laph_eigvals_file cannot be created: its
    *       directory is missing or not writable, it names a directory, or it is the same as the smeared
    *       gauge file or one of the eigenvector files.
    * @note Throws if called in read mode.
    */
   void computeLaphEigenvectors(const LaphEigenSolverInfo& solver_info,
                                const std::string& smeared_gauge_file,
                                bool print_eigvals,
                                const std::string& laph_eigvals_file="");
/*
           // Compute covariantly displaced Laph Eigenvectors

   void displaceLaphEigenvectors(const std::set<DirPath>& displacements, int disp_length,
                                 uint timeval, const std::string& smeared_gauge_file,
                                 const std::string& disp_lapheigvec_file_stub);

   void displaceLaphEigenvectors(const std::set<DirPath>& displacements, int disp_length,
                                 uint timeval, GluonSmearingHandler& gHandler,
                                 const std::string& disp_lapheigvec_file_stub);

           // get and query data when in read mode

   const LattField& getLaphEigenvector(int time, int eigpair_num);

   bool queryLaphEigenvector(int time, int eigpair_num);

   void removeLaphEigenvector(int time, int eigpair_num);*/

   //not implemented
   void clearLaphEigenvectors();

/*   const LattField& getDisplacedLaphEigenvector(int time, int eigpair_num, 
                                                         const DirPath& dirpath);

   bool queryDisplacedLaphEigenvector(int time, int eigpair_num, const DirPath& dirpath);

   void removeDisplacedLaphEigenvector(int time, int eigpair_num, const DirPath& dirpath);

   void clearDisplacedLaphEigenvectors();
*/
/*
#elif (QDP_ND == 4)


           // Compute the Laph Eigenvectors and store in HostGlobal

   void computeLaphEigenvectors(const LaphEigenSolverInfo& solver_info,
                                const std::string& smeared_gauge_file,
                                int striping_factor=1, int striping_unit=0,
                                int mintime=0, int maxtime=-1);   // -1 means as large as possible
*/

           // if eigenvectors are in the HostGlobal, returns a reference to them;
           // if not, reads the eigenvectors from file(s) and places them in
           // the HostGlobal

   /* if eigenvectors are in the HostGlobal, returns a reference to them;
    * if not, reads the eigenvectors from file(s) and places them in
    * the HostGlobal; throws an error if the reading fails
    */
   const std::vector<LattField>& getLaphEigenvectors();

   /* if the eigenvectors are not already in the HostGlobal, reads them from file(s) 
    * and places them in the HostGlobal; returns `false` if the reading fails
    */
   bool queryLaphEigenvectors();
/*
   const LattField& getLaphEigenvector(int eigpair_num);

   bool queryLaphEigenvector(int eigpair_num);

   void removeLaphEigenvector(int eigpair_num);

   void clearLaphEigenvectors();
   
   void closeLaphLevelFiles();

           // checks to see if all _level files exist.

   bool checkAllLevelFilesExist();
*/
/*

#endif
*/
 //private methods and attributes
 private:

   //initialize the class
   void set_info(const GluonSmearingInfo& gluon_smearing,
                 const GaugeConfigurationInfo& gauge,
                 const QuarkSmearingInfo& quark_smearing,
                 const std::string& smearedQuarkFileStub,
                 bool read_mode);

   /*raises an error if the data attributes are not initialized
    *@param check_mode default is 0, if 1 throws an error if `m_read_mode` is `false`,
    *                  if 2 throws an error if `m_read_mode` is `true`
    */
   void check_info_set(const std::string& name,
                       int check_mode=0) const;

   //reads the eigenvectors from file and puts them in HostGlobal, returns `true` if successful
   bool loadLaphEigenvectors();

   //throws an error with the specified message
   void failure(const std::string& message);

   //returns true if the eigenvector-file header has the same gluon smearing and, in read mode, the same
   //quark smearing and level `suffix`; the gauge configuration is NOT compared (check commented out)
   bool checkHeader(XMLHandler& xmlr, int suffix);
   
   //sets the phase of the input eigenvectors `laph_eigvecs` such that for each the 0-th color component
   // at site (0,0,0) is real and positive; throws an error if one of this components has
   // a very small magnitude (pray this does not happen!)
   void applyLaphPhaseConvention(std::vector<LattField>& laph_eigvecs);

   //checks the result of the eigenvector computation
   //@note This is slow CPU code.  Use it only for debugging purposes
   void checkLaphEigvecComputation(const std::vector<LattField>& laphEigvecs,
                          const std::vector<LattField>& smeared_gauge_field);

   //writes the class info to xml output, throws an error if level suffix does not match file key
   void writeHeader(XMLHandler& xmlw, const LevelKey& fkey, int suffix);

          // ---- LapH eigenvalue file (single IOMap file, one record per level) ----

   /** @brief Checks, before the eigensolve, whether the eigenvalue file @p eigvals_file can and
    *         should be written; returns true if it is to be written after the eigensolve.
    *
    *  Aborts (errorLaph) if the path cannot be used for a new file: its directory is missing or not
    *  writable, it names a directory, or it coincides with @p smeared_gauge_file or with one of the
    *  eigenvector files `<stub>_level.k`.
    *  If a file already exists at that path it is never overwritten:
    *    - a complete eigenvalue file matching this task: warning, returns false (the run goes on);
    *    - an unusable file (incomplete, another configuration/smearing/nev, or not an eigenvalue
    *      file) while eigenvector files are to be written (non-empty stub): aborts, because going
    *      on would write the eigenvector files without valid eigenvalues, and every later run
    *      would then skip the eigensolve; nothing expensive has been done at this point;
    *    - an unusable file without a stub: warning, returns false (nothing is locked in).
    *  All decisions are taken on the primary rank and broadcast, so every rank returns the same value.
    */
   bool prepareLaphEigenvaluesOutput(const std::string& eigvals_file,
                                     const std::string& smeared_gauge_file);

   /** @brief What an already existing eigenvalue file is (see inspectExistingLaphEigenvaluesFile). */
   enum class EigvalsFileState {
      Matching,     // a complete eigenvalue file whose header matches this task
      Mismatched,   // a complete eigenvalue file of another configuration, smearing or nev
      Incomplete,   // an eigenvalue file left by a run that stopped while writing it (unreadable)
      Foreign       // not an eigenvalue file at all (other file ID, a directory, unreadable)
   };

   /** @brief Classifies the existing file @p eigvals_file without ever aborting; for every state
    *         except Matching, @p problem receives a description for the log ("is INCOMPLETE ...").
    *  Must be called on all ranks: the primary rank reads the file and broadcasts what it found,
    *  so the result is the same on all ranks. */
   EigvalsFileState inspectExistingLaphEigenvaluesFile(const std::string& eigvals_file,
                                                       std::string& problem);

   /** @brief Writes the eigenvalues of -Laplacian to the new IOMap file @p eigvals_file.
    *
    *  @param quda_eigvals  eigenvalues as returned by eigensolveQuda: index [nEigvecs*t + k], values
    *                       of QUDA's operator (-Laplacian)/6, complex with negligible imaginary parts
    *  @param nEigvecs      number of LapH eigenvectors (nev)
    *  @param nTime         number of time slices T
    *
    *  Record k (key LevelKey(k)) receives the T doubles 6*Re(quda_eigvals[nEigvecs*t + k]),
    *  t = 0..T-1.  Must be called on all ranks (collective file I/O).
    */
   void writeLaphEigenvalues(const std::string& eigvals_file,
                             const std::vector<std::complex<double>>& quda_eigvals,
                             int nEigvecs, int nTime);

   /** @brief Writes the header of the eigenvalue file: root @c \<LaphEigenvalues\> containing the
    *         gluon smearing, gauge configuration and quark smearing infos.
    *  (Single-file version, called by DataPutHandlerSF; the three-argument overload above is the
    *  multi-file version used for the eigenvector files.) */
   void writeHeader(XMLHandler& xmlw);

   /** @brief Returns true if the header of an eigenvalue file matches this handler: exactly one
    *         @c \<LaphEigenvalues\> root, and the same gauge configuration (ensemble, config type,
    *         config number, Markov chain, anisotropy, fermion time BC; not the file name or format),
    *         the same gluon smearing and the same quark smearing (sigma and number of eigenvectors).
    *         Prints nothing.
    *  (Single-file version, called by DataPutHandlerSF/DataGetHandlerSF.) */
   bool checkHeader(XMLHandler& xmlr);

   friend class DataGetHandlerMF<QuarkSmearingHandler,LevelKey,LevelKey,LattField>;
   friend class DataPutHandlerMF<QuarkSmearingHandler,LevelKey,LevelKey,LattField>;
       // the single-file handlers of the eigenvalue file need the private header functions above
   friend class DataGetHandlerSF<QuarkSmearingHandler,LevelKey,std::vector<double>>;
   friend class DataPutHandlerSF<QuarkSmearingHandler,LevelKey,std::vector<double>>;
};

// ***************************************************************
}
#endif  
