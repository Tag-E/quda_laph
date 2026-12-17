#ifndef LAPH_H5_LAYOUT_H
#define LAPH_H5_LAYOUT_H

//include local headers
#include "tier3_io/hdf5_handler.h"    // HDF5Handler: the file access

//include std headers
#include <cstdint>
#include <string>
#include <vector>


//general namespace for Laph library
namespace LaphEnv {


// **************************************************************************************
// *                                                                                    *
// *  The layout of quda_laph's HDF5 output files, in one place.                        *
// *                                                                                    *
// *  quda_laph writes five kinds of files (wiki/Output-files.md):                      *
// *                                                                                    *
// *    kind                       main dataset  shape (C order)                         *
// *    smeared gauge field        gauge         (4, Lt, Lz, Ly, Lx, 3, 3)              *
// *    LapH eigenvectors          eigvecs       (Lt, Nev, Lz, Ly, Lx, 3)               *
// *                               eigenvalues   (Lt, Nev)                              *
// *    LapH eigenvalues           eigenvalues   (Lt, Nev)                              *
// *    perambulators              peram         (Lt, Nev, Nev, Ns, Ns)                 *
// *    generalized perambulators  genperamb     (n_g, N_q, n_t, Nev, Nev, 4, 4)        *
// *                               ins_times, gamma_names, gamma_matrices, momenta      *
// *                                                                                    *
// *  The eigenvector, eigenvalue, perambulator and generalized-perambulator files      *
// *  have exactly the datasets, axes, number types and physics attributes of the       *
// *  HDF5 files that distillation_workspace's converter (quda-laph-run/scripts/        *
// *  h5_convert.py, its wiki page H5-conversion) made from the earlier binary files,   *
// *  so that analysis code reads both alike.  In particular:                           *
// *                                                                                    *
// *   - perambulators and generalized perambulators hold tau and J themselves: the    *
// *     trailing gamma_4 of quda_laph's sources (the chi = psi-bar gamma_4 field) is   *
// *     removed when a record is stored, i.e. source spins 2 and 3 (0-based) are      *
// *     negated, since gamma_4 = diag(1,1,-1,-1) in the Dirac-Pauli basis            *
// *     (gamma4Sign);                                                                  *
// *   - spins are 0-based, times are absolute time slices 0..Lt-1;                     *
// *   - entries not (yet) computed are NaN + NaN i;                                    *
// *   - the attribute names and texts are the converter's.  The converter's own        *
// *     bookkeeping attributes (source_stub, source_files, source_signature,           *
// *     spot_checked_records, converted_at, converter_version) are replaced by         *
// *     layout_version (the same numbers as converter_version) and written_at.         *
// *                                                                                    *
// *  The smeared gauge field had no converted form: its file keeps the layout of the   *
// *  binary file, the four directions mu = x, y, z, t one after the other, each a      *
// *  lattice of color matrices (row-major) in lexicographic site order.                *
// *                                                                                    *
// *  FILE NAMES.  The files of perambulators are one per source time, those of         *
// *  generalized perambulators one per pair (source time, sink time).  Their names     *
// *  come from a stub (<FileNameStub>): the placeholders {tsrc} and {tsnk} in it are   *
// *  replaced by the times (so distillation_workspace can give its own path            *
// *  templates); a stub without them gets _tsrc<t> (and _tsnk<t>) appended.  Every     *
// *  file name gets the extension .h5, unless it ends in .h5 or .hdf5 already.         *
// *                                                                                    *
// **************************************************************************************


 /** @brief The kinds of quda_laph's HDF5 files. */
enum class LaphH5Kind { SmearedGaugeField, Eigenvectors, Eigenvalues, Perambulators, GenPerambulators };


 /**
  * @brief Names, texts and conventions of quda_laph's HDF5 files (see the banner above).
  *
  * A class of static members only, like LayoutInfo: it is never instantiated.
  */
class LaphH5Layout
{
 public:

     /** @brief The name of the main dataset of a kind: gauge, eigvecs, eigenvalues, peram, genperamb. */
   static std::string datasetName(LaphH5Kind kind);

     /** @brief The axes of the main dataset, as the attribute "axes" names them, e.g. "t_snk, n_snk, k_src, s_snk,
      *         s_src". */
   static std::string axes(LaphH5Kind kind);

     /**
      * @brief The version of the layout of a kind (attribute "layout_version"): the version in which the layout last
      *        changed, numbered as distillation_workspace's converter numbers it (its attribute "converter_version"):
      *        2 for eigenvectors, eigenvalues and perambulators, 3 for generalized perambulators (the momenta of the
      *        current); 1 for the smeared gauge field, which had no converted form.
      */
   static int layoutVersion(LaphH5Kind kind);

     /** @brief The text of the attribute "stored_quantity" of a kind (the formula of the stored numbers). */
   static std::string storedQuantity(LaphH5Kind kind);

     /** @brief The text of the attribute "format", the same in every file. */
   static std::string formatText();

     /** @brief The local date and time, as Python's datetime.now().isoformat(timespec="seconds"):
      *         YYYY-MM-DDTHH:MM:SS.  Taken on the primary rank (broadcast). */
   static std::string writtenAt();

     /**
      * @brief The sign that removes quda_laph's trailing gamma_4 from a stored record of source spin @p src_spin
      *        (0-based): [tau gamma_4]_{ab} = tau_{ab} (gamma_4)_{bb}, and gamma_4 = diag(1, 1, -1, -1) in the
      *        Dirac-Pauli basis, so tau_{ab} = (gamma_4)_{bb} [tau gamma_4]_{ab}: +1 for spins 0, 1, -1 for 2, 3.
      */
   static double gamma4Sign(int src_spin) {return (src_spin<2)?1.0:-1.0;}

     /** @brief The value of "missing_value": NaN + NaN j for every entry that is not on file. */
   static std::string missingValueText();

     /** @brief The value of "spin_indexing" ("0-based: s = 0, 1, 2, 3"). */
   static std::string spinIndexingText();

     /** @brief The value of "gamma_basis" ("Dirac-Pauli"). */
   static std::string gammaBasisText() {return "Dirac-Pauli";}

     /** @brief The value of "phase_convention" of the eigenvector files. */
   static std::string eigvecPhaseConventionText();

     /** @brief The value of "momentum_phase_convention" of the generalized perambulator files. */
   static std::string momentumPhaseConventionText();

     /** @brief The value of "ordering" of the eigenvalue files. */
   static std::string eigenvalueOrderingText();


   // ******************  attributes common to all files  ******************

     /**
      * @brief Writes the attributes that every file has, on the file ("/"): format, layout_version, ensemble, cfg,
      *        lattice_extents (from LayoutInfo, [Lx, Ly, Lz, Lt]), nt, nev (not for the smeared gauge field, for
      *        which @p nev is ignored), axes, header_xml, job_name and slurm_job_id (the environment variables
      *        SLURM_JOB_NAME and SLURM_JOB_ID of the job, empty outside SLURM).
      *
      * The handler must be open in the Primary (or Local) mode.  The bookkeeping of missing entries is written by
      * writeCompleteness when the file has its data.
      */
   static void writeCommonAttributes(HDF5Handler& h5, LaphH5Kind kind, const std::string& ensemble, int cfg,
                                     int nev, const std::string& header_xml);

     /**
      * @brief Writes n_expected_records, n_missing_records, complete (no record missing) and written_at, on the
      *        file.  A "record" is what the converter counted: one (time, eigenvector, spin) column of a
      *        perambulator file (Nev numbers), one level of an eigenvector or eigenvalue file.  Primary mode.
      */
   static void writeCompleteness(HDF5Handler& h5, uint64_t expected, uint64_t missing);

     /** @brief Writes "precision" (@p precision: "double" or "single") and "extents_xyzt" (the lattice extents
      *         [Lx, Ly, Lz, Lt], from LayoutInfo) on the file, as the files of lattice fields and eigenvalues have
      *         them.  Primary mode. */
   static void writePrecisionAndExtents(HDF5Handler& h5, const std::string& precision);


   // ******************  file names  ******************

     /** @brief @p name, with ".h5" appended unless it ends in ".h5" or ".hdf5"; an empty name or one ending in '/'
      *         (a folder) is returned unchanged. */
   static std::string fileName(const std::string& name);

     /**
      * @brief The file of the source time @p tsrc of the stub @p stub: {tsrc} replaced by the time, or "_tsrc<t>"
      *        appended (before the extension, if the stub has one); then fileName().  Stops the run if the stub
      *        holds {tsnk} or any other placeholder (checkStub).
      */
   static std::string fileName(const std::string& stub, int tsrc);

     /** @brief The file of the pair (@p tsrc, @p tsnk): {tsrc} and {tsnk} replaced, or "_tsrc<t>_tsnk<t>"
      *         appended; then fileName(). */
   static std::string fileName(const std::string& stub, int tsrc, int tsnk);

     /**
      * @brief Checks a stub before it is used: not empty, and its only placeholders (a "{...}" in it) are {tsrc}
      *        and, if @p pairs, {tsnk}.  Stops the run otherwise, with @p where in the message.
      */
   static void checkStub(const std::string& stub, bool pairs, const std::string& where);

 private:

   static std::string fill_in(const std::string& stub, int tsrc, int tsnk, bool pairs);

   LaphH5Layout() = delete;
};


// **************************************************************************************
}
#endif
