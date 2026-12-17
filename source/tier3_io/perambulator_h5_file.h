#ifndef PERAMBULATOR_H5_FILE_H
#define PERAMBULATOR_H5_FILE_H

//include local headers
#include "tier3_io/hdf5_handler.h"      // HDF5Handler: the file access
#include "tier3_io/laph_h5_layout.h"    // LaphH5Kind, LaphH5Layout: names and attributes of the files

//include std headers
#include <complex>
#include <cstdint>
#include <functional>   // std::function: the callbacks of the owner
#include <string>
#include <vector>


//general namespace for Laph library
namespace LaphEnv {


// **************************************************************************************
// *                                                                                    *
// *  PerambulatorH5File: one HDF5 file of perambulators or generalized perambulators,  *
// *  held in memory while it is computed, split by rows over the MPI ranks.            *
// *                                                                                    *
// *  WHY.  The perambulator tasks produce their numbers in the order of the            *
// *  computation (source spin, then source eigenvector, then batches of solutions),    *
// *  but the files have the layout that analysis code wants (laph_h5_layout.h), where  *
// *  the source eigenvector k and the source spin b are the fastest axes, e.g.         *
// *                                                                                    *
// *     peram[t, n, k, a, b]       (Lt, Nev, Nev, Ns, Ns).                             *
// *                                                                                    *
// *  Writing each computed piece into the file would be a write of many small pieces,  *
// *  spread over the whole file.  Instead, the whole dataset is kept in memory in its  *
// *  final layout, each rank holding a contiguous range of its "rows", and written in  *
// *  one parallel (collective) write at a checkpoint: few, large, contiguous           *
// *  accesses of the file, the fastest way to write a parallel file system.            *
// *                                                                                    *
// *  ROWS AND COLUMNS.  The axes of the dataset are split in two: the leading "row"    *
// *  axes, which are split over the ranks, and the trailing "column" axes, which each  *
// *  rank holds whole.  A row is one index of all row axes; its numbers (one per       *
// *  column) are contiguous in the file.  Rank r of R holds the rows                   *
// *  [r*Nrows/R, (r+1)*Nrows/R), so the memory of the dataset is shared evenly:        *
// *                                                                                    *
// *     perambulators              rows (t, n)               columns (k, a, b)         *
// *     generalized perambulators  rows (g, i_q, i_t, n)     columns (k, a, b)         *
// *                                                                                    *
// *  RECORDS.  A "record" is what the computation gives at once: for one column, the   *
// *  numbers along some of the row axes (the "record axes"); the remaining row axes    *
// *  (the "group axes") are fixed.  A record is located by its group (an index over    *
// *  the group axes) and its column:                                                   *
// *                                                                                    *
// *     perambulators              record axes (n)        group (t)        Nev numbers  *
// *     generalized perambulators  record axes (i_q, n)   group (g, i_t)   N_q*Nev      *
// *                                                                                    *
// *  These are the records of the earlier binary files and of distillation_workspace's *
// *  converter (its n_expected_records and n_missing_records count them).  The         *
// *  numbers of a record are passed in the C order of the record axes, e.g.            *
// *  rec[i_q*Nev + n].  EVERY RANK PUTS EVERY RECORD (putRecord is collective in that  *
// *  sense, without communication): after QUDA's projection and the MPI sum of the     *
// *  contraction, every rank has all records; each one keeps the numbers of its own    *
// *  rows, and all ranks keep the same table of missing records.                       *
// *                                                                                    *
// *  MISSING ENTRIES are NaN + NaN i, as in the converter's files: the dataset starts   *
// *  as NaN, and a record is missing if any of its numbers is NaN.  A computation that *
// *  gave NaN is therefore treated as missing, and computed again on a restart.        *
// *                                                                                    *
// *  WRITING (write()).  Every write writes the WHOLE file, atomically: under a        *
// *  temporary name first (HDF5Handler::temporaryName), then renamed to the final      *
// *  name.  The file under its final name is therefore always complete and             *
// *  consistent, the state of the last checkpoint: a job killed during a write leaves  *
// *  the previous file intact (and a stray temporary file ".<name>.tmp-<tag>").  The   *
// *  write itself is: the primary rank creates the file with its attributes and small  *
// *  datasets (written by the owner's MetadataWriter, plus the completeness            *
// *  attributes) and the empty main dataset; then all ranks write their rows           *
// *  together (collective MPI-IO, in pieces of at most 512 MiB per rank).              *
// *                                                                                    *
// *  RESTARTS (load()).  An existing file is checked by the owner's FileChecker (its   *
// *  header must match the computation) and read back, each rank reading its rows:    *
// *  the records already computed are known (not NaN) and need not be computed again.  *
// *                                                                                    *
// *  MEMORY.  The constructor allocates the rows of this rank, and stops the run if    *
// *  the ranks of a node would need more memory than the node has available            *
// *  (MemAvailable of /proc/meminfo; the check is skipped where that is unknown).      *
// *                                                                                    *
// *  COLLECTIVE CALLS.  The constructor, load(), write(), mergeFrom(), and putRecord() *
// *  (in the sense above) must be called by all ranks, in the same order, with the     *
// *  same arguments.                                                                   *
// *                                                                                    *
// **************************************************************************************


/**
 * @brief An HDF5 file of (generalized) perambulators held in memory, its rows split over the MPI ranks.
 *
 * See the banner above.  The owner (PerambulatorHandler or GenPerambulatorHandler) says what the file is (a Layout),
 * how its attributes are written (a MetadataWriter) and how an existing file is checked (a FileChecker); this class
 * keeps the numbers, the table of missing records, and does the parallel reads and writes.  It knows nothing of the
 * physics beyond the layout.  It cannot be copied.
 */
class PerambulatorH5File
{
 public:

     /**
      * @brief The shape of the main dataset and of its records.
      *
      * The dataset has the axes rowDims followed by colDims (C order).  recordAxes lists, in increasing order, the
      * positions (in rowDims) of the row axes that one record spans.  Example, perambulators: kind Perambulators,
      * rowDims {Lt, Nev}, colDims {Nev, Ns, Ns}, recordAxes {1}.
      */
   struct Layout
   {
      LaphH5Kind kind;                    ///< Perambulators or GenPerambulators: the name of the main dataset
      std::vector<uint64_t> rowDims;      ///< the leading axes, split over the ranks
      std::vector<uint64_t> colDims;      ///< the trailing axes, held whole by every rank
      std::vector<int> recordAxes;        ///< the row axes spanned by one record (positions in rowDims, increasing)
   };

     /**
      * @brief Writes the attributes and small datasets of the file (everything but the main dataset and the
      *        completeness attributes), into a handler open in the Primary mode.  Called by every write().
      */
   using MetadataWriter = std::function<void(HDF5Handler&)>;

     /**
      * @brief Checks an existing file before it is read (load()), through a handler open in the Primary mode; stops
      *        the run (errorLaph) if the file does not belong to the computation.  The shape and type of the main
      *        dataset are checked by load() itself.
      */
   using FileChecker = std::function<void(HDF5Handler&)>;

     /** @brief Counts of a mergeFrom(), summed over all ranks: entries (single complex numbers), not records. */
   struct MergeCounts
   {
      uint64_t added=0;        ///< missing here, taken from the other file
      uint64_t identical=0;    ///< present in both, equal
      uint64_t replaced=0;     ///< present in both, different, replaced by the other's (overwrite)
      uint64_t conflicts=0;    ///< present in both, different, kept (no overwrite)
   };

     /**
      * @brief Prepares the file @p filename of layout @p layout: allocates the rows of this rank, all NaN.  Nothing
      *        is read or written yet (see load() and write()).  Collective.
      *
      * Stops the run if the layout is invalid or the memory is not available (see the banner).  @p writer is kept
      * and called by every write().
      */
   PerambulatorH5File(const std::string& filename, const Layout& layout, MetadataWriter writer);

   ~PerambulatorH5File() = default;

     /**
      * @brief Reads the existing file, if there is one: returns false if there is none (the numbers stay NaN).
      *
      * The file must be an HDF5 file, pass @p checker, and have the main dataset of the layout's shape, of complex
      * doubles; otherwise the run stops (errorLaph).  Each rank reads its rows (collectively), then the table of
      * missing records is set up.  Collective.
      */
   bool load(const FileChecker& checker);

     /**
      * @brief Stores the record of group @p group and column @p column: @p values (recordLength() numbers, in the C
      *        order of the record axes), each multiplied by @p factor.
      *
      * Each rank keeps the numbers of its own rows.  The record is marked missing if any of its numbers is NaN, and
      * present otherwise.  All ranks must put the same records (see the banner).
      */
   void putRecord(uint64_t group, uint64_t column, const std::complex<double>* values, double factor);

     /** @brief True if the record (@p group, @p column) is missing (some of its numbers are NaN).  The same answer
      *         on all ranks; no communication. */
   bool isRecordMissing(uint64_t group, uint64_t column) const;

     /** @brief The number of records of the file, groups x columns (the converter's n_expected_records). */
   uint64_t numRecords() const {return m_ngroups*m_ncols;}

     /** @brief The number of missing records (n_missing_records).  No communication. */
   uint64_t numMissingRecords() const;

     /** @brief The number of groups (product of the dimensions of the row axes that are not record axes). */
   uint64_t numGroups() const {return m_ngroups;}

     /** @brief The number of columns (product of colDims). */
   uint64_t numColumns() const {return m_ncols;}

     /** @brief The number of numbers of one record (product of the dimensions of the record axes). */
   uint64_t recordLength() const {return m_reclen;}

     /** @brief True if records were put or merged since the last load() or write(). */
   bool isModified() const {return m_modified;}

     /**
      * @brief Writes the whole file, atomically (see the banner).  The folders of the file name are created if
      *        missing.  Collective.  (The caller times it: this tier includes no header of QUDA, whose timer
      *        StopWatch uses.)
      */
   void write();

     /**
      * @brief Takes the entries of @p other (a file of the same layout, e.g. loaded from another file) that are
      *        present there: an entry missing here is added; an entry present in both and different is replaced if
      *        @p overwrite, and counted as a conflict (and kept) otherwise.  Returns the counts, summed over the
      *        ranks.  Collective.
      */
   MergeCounts mergeFrom(const PerambulatorH5File& other, bool overwrite);

     /** @brief The name of the file. */
   const std::string& getFileName() const {return m_filename;}

     /** @brief The shape of the main dataset (rowDims followed by colDims). */
   std::vector<uint64_t> datasetDims() const;

     /** @brief The first row of this rank. */
   uint64_t localRowBegin() const {return m_row_begin;}

     /** @brief One past the last row of this rank. */
   uint64_t localRowEnd() const {return m_row_end;}

     /** @brief The numbers of this rank: its rows, each of numColumns() numbers. */
   const std::vector<std::complex<double>>& localData() const {return m_data;}

     /** @brief Bytes of memory that the rows of one rank take, for a dataset of @p nrows rows of @p ncols numbers
      *         over @p nranks ranks (the largest share). */
   static uint64_t bytesPerRank(uint64_t nrows, uint64_t ncols, uint64_t nranks);

 private:

   std::string m_filename;
   Layout m_layout;
   MetadataWriter m_writer;
   uint64_t m_nrows, m_ncols;              // rows (product of rowDims), columns (product of colDims)
   uint64_t m_ngroups, m_reclen;           // groups, numbers per record
   std::vector<unsigned char> m_is_record_axis;   // per row axis: 1 if it is a record axis
   std::vector<uint64_t> m_group_dims;     // dimensions of the group axes (the row axes that are not record axes)
   std::vector<uint64_t> m_group_strides;  // row strides of the group axes
   std::vector<uint64_t> m_record_offsets; // row offset of each number of a record from the first row of its group
   uint64_t m_row_begin, m_row_end;        // the rows of this rank
   std::vector<std::complex<double>> m_data;   // the rows of this rank, C order
   std::vector<unsigned char> m_missing;   // per (group, column): 1 if the record is missing; same on all ranks
   bool m_modified;

   uint64_t group_of_row(uint64_t row) const;
   uint64_t first_row_of_group(uint64_t group) const;
   void rebuild_missing();
   void transfer(HDF5Handler& h5, bool write);
   void check_host_memory(uint64_t local_bytes) const;

   PerambulatorH5File(const PerambulatorH5File&) = delete;
   PerambulatorH5File& operator=(const PerambulatorH5File&) = delete;
};


// **************************************************************************************
}
#endif
