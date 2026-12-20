#ifndef HDF5_HANDLER_H
#define HDF5_HANDLER_H

//include local headers
#include "tier2_containers/latt_field.h"   // LattField: host lattice fields (even-odd site order)

//include std headers
#include <cstdint>
#include <string>
#include <vector>


//general namespace for Laph library
namespace LaphEnv {


// **************************************************************************************
// *                                                                                    *
// *  HDF5Handler: reading and writing HDF5 files, serially or from all MPI ranks.      *
// *                                                                                    *
// *  HDF5 (https://www.hdfgroup.org) is a self-describing file format: a file holds    *
// *  named "datasets" (multi-dimensional arrays of numbers, with their shape and type) *
// *  in a tree of groups, and named "attributes" (small values: strings, integers)     *
// *  attached to the file or to a dataset.  Python reads it with h5py.  quda_laph      *
// *  writes all its output files in HDF5; their layout is in laph_h5_layout.h and on   *
// *  wiki/Output-files.md.  This class wraps the part of HDF5's C library that         *
// *  quda_laph needs, so that no other file has to call HDF5 directly:                 *
// *                                                                                    *
// *   - every HDF5 object (file, dataset, dataspace, type, property list) is closed    *
// *     when it goes out of scope (an internal RAII wrapper of the "hid_t" ids);       *
// *   - every HDF5 call is checked: on failure, HDF5's error stack is printed and      *
// *     the run stops through errorLaph, with the file name and the operation;         *
// *   - the numbers are stored with exactly the HDF5 types that h5py/numpy use         *
// *     (H5Number below), so that the files look like those written by h5py;          *
// *   - the large datasets are written and read in parallel: each MPI rank transfers   *
// *     its own part (a block of the dataset, a range of its elements, or its          *
// *     sublattice of a lattice field), all ranks at the same time through MPI-IO      *
// *     ("collective" transfer: the MPI library combines the pieces of all ranks into  *
// *     few large accesses of the file).                                               *
// *                                                                                    *
// *  SHARING.  A file is opened in one of three ways (Sharing):                        *
// *                                                                                    *
// *   Collective  every rank opens the file, together, through MPI-IO (HDF5's "mpio"   *
// *               driver; parallel HDF5 needed in a parallel build).  All ranks must   *
// *               make the same calls in the same order (like any collective MPI       *
// *               call).  For the transfers of the large datasets.  Attributes, small  *
// *               datasets and strings are not written in this mode (parallel HDF5     *
// *               cannot write strings of variable length): write them through the     *
// *               Primary mode, before or after.  In a parallel build, open() first    *
// *               and close() last wait for all ranks (MPI barriers): a Collective     *
// *               handler sees all that a Primary one wrote before it, and a Primary   *
// *               one (or commitTemporary) all that a Collective one wrote.            *
// *   Primary     only the primary rank opens the file, with the plain (serial) driver;*
// *               every rank still makes the same calls: on the other ranks the writes *
// *               do nothing, and the reads return the primary rank's result           *
// *               (broadcast).  For the metadata: attributes, small datasets.          *
// *   Local       the calling rank alone opens the file (serial driver), without any   *
// *               communication; the other ranks do not call.  For a file that one     *
// *               rank works on by itself (no code of quda_laph uses it at present).   *
// *                                                                                    *
// *  In a serial build (ARCH_SERIAL) the three ways are the same.                      *
// *                                                                                    *
// *  DATASETS.  The large datasets are created "contiguous" (one block of the file, in *
// *  C order: the last index runs fastest), "allocated early" (the block is reserved   *
// *  when the dataset is created) and "never filled" (HDF5 does not write fill values: *
// *  the caller writes every element).  Such a dataset can also be read with           *
// *  numpy.memmap, and parallel writes of it go straight to their place in the file.   *
// *  A transfer never converts numbers: the buffer must hold numbers of the type of    *
// *  the dataset (a conversion would also make HDF5 fall back from a collective to an  *
// *  independent MPI-IO transfer).                                                     *
// *                                                                                    *
// *  NEW FILES are best created under a temporary name (temporaryName) and renamed     *
// *  when complete (commitTemporary): a file under its final name then never holds     *
// *  data that were not written.                                                       *
// *                                                                                    *
// *  Typical use (all ranks):                                                          *
// *                                                                                    *
// *    {HDF5Handler h(tmpname,HDF5Handler::Mode::Create,HDF5Handler::Sharing::Primary);*
// *     h.createDataset("eigvecs",H5Number::Complex128,{T,nev,Lz,Ly,Lx,3});            *
// *     h.setStringAttribute("/","header_xml",header);}       // closed at the "}"     *
// *    {HDF5Handler h(tmpname,HDF5Handler::Mode::ReadWrite,                            *
// *                   HDF5Handler::Sharing::Collective);                               *
// *     for (int k=0;k<nev;++k)                                                       *
// *        h.writeLattField("eigvecs",{HDF5Handler::AxisT,k,HDF5Handler::AxisZ,         *
// *                         HDF5Handler::AxisY,HDF5Handler::AxisX},evecs[k]);}         *
// *    HDF5Handler::commitTemporary(tmpname,filename);                                 *
// *                                                                                    *
// **************************************************************************************


 /**
  * @brief The kinds of numbers that quda_laph stores in HDF5 files, with the HDF5 types that h5py uses.
  *
  * The file types are little-endian, as numpy's on the machines quda_laph runs on (the code checks at compile time
  * that the host is little-endian, so that the numbers in memory have exactly these bytes):
  *  - Float64:    IEEE double (numpy "<f8");
  *  - Int64:      64-bit signed integer (numpy "<i8");
  *  - Complex128: a compound type {r: double, i: double}, the real then the imaginary part (numpy "<c16" as h5py
  *                stores it; the bytes of std::complex<double>);
  *  - Complex64:  the same with floats (numpy "<c8"; the bytes of std::complex<float>).
  * HDF5 2.0 also has a native complex type, which older readers cannot open: it is not used.
  */
enum class H5Number { Float64, Int64, Complex128, Complex64 };

/** @brief Bytes of one number of kind @p kind (8, 8, 16, 8). */
size_t h5NumberBytes(H5Number kind);

/** @brief A name for messages: "float64", "int64", "complex128" or "complex64". */
std::string h5NumberName(H5Number kind);


 /**
  * @brief A rectangular block of a dataset: for every axis (in the order of the dataset's shape, C order) the first
  *        index and the number of indices.
  *
  * A block with a zero count holds no element: in a collective transfer, a rank that has nothing to transfer passes
  * such a block.  The buffer of a block holds its elements in C order (the last axis runs fastest).
  */
struct H5Block
{
   std::vector<uint64_t> offset;   ///< first index on each axis
   std::vector<uint64_t> count;    ///< number of indices on each axis

   /** @brief Number of elements of the block, the product of the counts. */
   uint64_t numElements() const;
};


 /**
  * @brief One HDF5 file, opened collectively by all MPI ranks, by the primary rank for all, or by one rank alone.
  *
  * See the banner above for the three ways of sharing a file and the conventions.  The handler cannot be copied;
  * the file is closed by close() or by the destructor (which closes it collectively in the Collective mode, so the
  * handler must then be destroyed on all ranks at the same point).
  *
  * Paths of datasets and objects are HDF5 paths within the file: "/" is the file itself (its root group), "eigvecs"
  * or "/eigvecs" the dataset eigvecs of the root group.
  */
class HDF5Handler
{
 public:

     /** @brief How a file is opened: created (an existing file of the name is replaced), or an existing file opened
      *         for reading and writing, or for reading only. */
   enum class Mode { Create, ReadWrite, ReadOnly };

     /** @brief Which ranks access the file (see the banner). */
   enum class Sharing { Collective, Primary, Local };

     /** @brief A handler with no file open. */
   HDF5Handler();

     /** @brief Opens @p filename (see open()). */
   HDF5Handler(const std::string& filename, Mode mode, Sharing sharing);

     /** @brief Closes the file, if one is open (collectively in the Collective mode). */
   ~HDF5Handler();

     /**
      * @brief Opens @p filename in the way @p mode, shared as @p sharing; a file already open is closed first.
      *
      * Create: a new file, replacing an existing one of that name; objects of 1 MiB or more are aligned to 1 MiB in
      * the file (as distillation_workspace's converter does), which parallel file systems handle better.
      * ReadWrite, ReadOnly: the file must exist and be an HDF5 file.
      * In the Collective mode of a parallel build, the file is opened through MPI-IO on MPI_COMM_WORLD, with the
      * metadata (the structure of the file) read and written collectively.  Before that, all ranks wait for each
      * other (an MPI barrier), so that whatever the primary rank wrote to the file through a Primary handler, which
      * it has closed, is complete before any rank opens the file.
      * Stops the run (errorLaph) if the file cannot be opened.
      */
   void open(const std::string& filename, Mode mode, Sharing sharing);

     /**
      * @brief Closes the file (collectively in the Collective mode).  Does nothing if none is open.
      *
      * In the Collective mode of a parallel build, all ranks then wait for each other (an MPI barrier), so that
      * the file holds the writes of every rank before the primary rank opens it again or renames it.
      */
   void close();

     /** @brief Writes HDF5's buffers of the file to disk (H5Fflush).  Collective in the Collective mode. */
   void flush();

     /** @brief True if a file is open (on every rank that called open()). */
   bool isOpen() const {return m_open;}

     /** @brief True if this rank accesses the file itself: every rank in the Collective mode, the primary rank in the
      *         Primary mode, the calling rank in the Local mode. */
   bool doesIO() const {return m_open&&m_does_io;}

     /** @brief The name of the open file (empty if none). */
   const std::string& getFileName() const {return m_filename;}

     /** @brief The way the open file is shared. */
   Sharing getSharing() const {return m_sharing;}


   // ************************  datasets  ************************

     /** @brief True if the file has an object at @p path (a dataset or a group).  Primary mode: the primary rank's
      *         answer, on all ranks. */
   bool hasObject(const std::string& path);

     /** @brief The shape of the dataset @p path (one entry per axis).  Primary mode: broadcast. */
   std::vector<uint64_t> getDims(const std::string& path);

     /** @brief The kind of numbers of the dataset @p path; stops the run if it is none of H5Number.  Primary mode:
      *         broadcast. */
   H5Number getNumber(const std::string& path);

     /**
      * @brief Creates the dataset @p path of numbers @p kind and shape @p dims: contiguous, allocated at once, not
      *        filled (see the banner).  Its elements are undefined until written.
      *
      * Collective mode: all ranks call it with the same arguments.  Stops the run if the dataset exists.
      */
   void createDataset(const std::string& path, H5Number kind, const std::vector<uint64_t>& dims);

     /**
      * @brief Creates the dataset @p path (numbers @p kind, shape @p dims) and writes all of @p data into it, in C
      *        order; for small datasets (lists of times, momenta, eigenvalues).  Primary or Local mode only.
      */
   void writeSmallDataset(const std::string& path, H5Number kind, const std::vector<uint64_t>& dims,
                          const void* data);

     /**
      * @brief Creates the one-dimensional dataset @p path of variable-length UTF-8 strings, the type h5py gives to
      *        a list of Python strings, and writes @p values into it.  Primary or Local mode only.
      */
   void writeStringDataset(const std::string& path, const std::vector<std::string>& values);

     /**
      * @brief Reads the whole dataset @p path, which must hold numbers @p kind, into @p data (room for all its
      *        elements, C order).  Primary mode: read by the primary rank and broadcast.
      */
   void readSmallDataset(const std::string& path, H5Number kind, void* data);

     /**
      * @brief Reads the one-dimensional dataset @p path of strings (written by writeStringDataset or by h5py).
      *        Primary mode: broadcast.
      */
   std::vector<std::string> readStringDataset(const std::string& path);

     /**
      * @brief Writes @p data (numbers @p kind, C order of the block) into the block @p block of the dataset @p path.
      *
      * Collective mode: all ranks call it, each with its own block (possibly empty, count 0), and the blocks are
      * written together.  The numbers must be of the dataset's kind.
      */
   void writeBlock(const std::string& path, H5Number kind, const H5Block& block, const void* data);

     /** @brief Reads the block @p block of the dataset @p path into @p data (as writeBlock, the other way). */
   void readBlock(const std::string& path, H5Number kind, const H5Block& block, void* data);

     /**
      * @brief Writes @p data into the elements [@p begin, @p end) of the dataset @p path, counted in C order over
      *        the whole dataset (element i is the i-th number of the dataset's contiguous block in the file).
      *
      * The range need not be a rectangular block: it is selected as a union of at most 2d-1 blocks for a dataset of
      * d axes.  Collective mode: all ranks call it, each with its own range (possibly empty).
      */
   void writeFlatRange(const std::string& path, H5Number kind, uint64_t begin, uint64_t end, const void* data);

     /** @brief Reads the elements [@p begin, @p end) of the dataset @p path into @p data (as writeFlatRange). */
   void readFlatRange(const std::string& path, H5Number kind, uint64_t begin, uint64_t end, void* data);

     /** @brief Markers of the lattice axes in the @p axes of writeLattField and readLattField (negative, so that
      *         they cannot be taken for an index). */
   static constexpr int64_t AxisT=-4, AxisZ=-3, AxisY=-2, AxisX=-1;

     /**
      * @brief Writes the lattice field @p field into the dataset @p path, at the place that @p axes gives.
      *
      * @p axes has one entry for each axis of the dataset before its site axes: AxisT, AxisZ, AxisY and AxisX mark
      * the axes of the lattice (each once, in this order: the file is in lexicographic site order, x fastest), and
      * a non-negative number is a fixed index of an axis that is not the lattice's.  The remaining axes of the
      * dataset are the site axes; their product must be the number of complex numbers per site of the field (3 for
      * a color vector, (3, 3) for a color matrix).  Examples: the eigenvector k of a dataset (Lt, Nev, Lz, Ly, Lx,
      * 3) is at {AxisT, k, AxisZ, AxisY, AxisX}; the direction mu of a gauge field (4, Lt, Lz, Ly, Lx, 3, 3) at
      * {mu, AxisT, AxisZ, AxisY, AxisX}.  The numbers of the dataset must be complex of the field's precision.
      *
      * Every rank writes its own sublattice (LayoutInfo): the field is put from the even-odd site order of
      * LattField into the lexicographic order of the sublattice, which is the C order of its block, and written as
      * one block.  Collective mode: all ranks call it.
      */
   void writeLattField(const std::string& path, const std::vector<int64_t>& axes, const LattField& field);

     /**
      * @brief Reads the lattice field at the place @p axes (as in writeLattField) of the dataset @p path into
      *        @p field.
      *
      * The field is read in the precision of the file and then converted to the host precision of the run
      * (LattField::to_quda_precision), as for the earlier binary files.  The site type is taken from the file and
      * must be @p sitetype (stops the run otherwise).  Collective mode: all ranks call it.
      */
   void readLattField(const std::string& path, const std::vector<int64_t>& axes, LattField& field,
                      FieldSiteType sitetype);

     /**
      * @brief True if the last transfer of this handler (write or read of a block, a range or a field) was done
      *        collectively by MPI-IO.  In a serial build, or in the Primary and Local modes, false.  For tests: HDF5
      *        silently falls back to independent transfers in some cases (e.g. a type conversion).
      */
   bool lastTransferWasCollective() const {return m_last_collective;}


   // ************************  attributes  ************************
   //
   //  An attribute is attached to the object at "path": "/" for the file itself, or a dataset.  An existing
   //  attribute of the same name is replaced.  Writes: Primary or Local mode only.  Reads: Primary mode broadcasts.

     /** @brief A scalar variable-length UTF-8 string attribute (h5py's type for a Python str). */
   void setStringAttribute(const std::string& path, const std::string& name, const std::string& value);

     /** @brief A scalar 64-bit integer attribute (h5py's type for a Python int). */
   void setIntAttribute(const std::string& path, const std::string& name, int64_t value);

     /** @brief A scalar double attribute (h5py's type for a Python float). */
   void setRealAttribute(const std::string& path, const std::string& name, double value);

     /** @brief A boolean attribute, as h5py stores numpy.bool_: an enumeration {FALSE=0, TRUE=1} on 8-bit integers. */
   void setBoolAttribute(const std::string& path, const std::string& name, bool value);

     /** @brief A one-dimensional array of 64-bit integers (h5py's type for numpy.int64 arrays). */
   void setIntArrayAttribute(const std::string& path, const std::string& name, const std::vector<int64_t>& values);

     /** @brief A one-dimensional array of variable-length UTF-8 strings (h5py's type for a numpy array of str). */
   void setStringArrayAttribute(const std::string& path, const std::string& name,
                                const std::vector<std::string>& values);

     /** @brief True if the object at @p path has the attribute @p name. */
   bool hasAttribute(const std::string& path, const std::string& name);

     /** @brief The value of a string attribute (fixed or variable length).  Stops the run if it is not a string. */
   std::string getStringAttribute(const std::string& path, const std::string& name);

     /** @brief The value of an integer attribute (any integer type).  Stops the run if it is not an integer. */
   int64_t getIntAttribute(const std::string& path, const std::string& name);

     /** @brief The value of a boolean attribute (h5py's enumeration, or an integer: non-zero is true). */
   bool getBoolAttribute(const std::string& path, const std::string& name);


   // ************************  files  ************************

     /**
      * @brief The temporary name under which a new file @p filename is written: ".<name>.tmp-<tag>" in the same
      *        folder, so that the final rename stays within one file system and is atomic.  The tag is the SLURM
      *        job id of the run (SLURM_JOB_ID) or, outside SLURM, the host name and process id of the primary
      *        rank: two jobs that write the same file at the same time use different temporary files (the last
      *        rename wins).  All ranks call it (the primary rank's tag is broadcast).
      */
   static std::string temporaryName(const std::string& filename);

     /**
      * @brief Gives the complete file @p tmpname its final name @p filename (std::rename, atomic: a reader sees the
      *        old file, if any, or the new one).  All ranks call it; they first wait for each other (an MPI
      *        barrier), then the primary rank renames, and the others wait for the outcome.
      *        No handler may hold either file open.  Stops the run if the rename fails.
      */
   static void commitTemporary(const std::string& tmpname, const std::string& filename);

     /**
      * @brief Creates the missing folders of the path of @p filename (like "mkdir -p").  All ranks call it; the
      *        primary rank creates them.  Stops the run if that fails.
      */
   static void makeParentFolders(const std::string& filename);

     /**
      * @brief Removes the file @p filename if it exists.  All ranks call it; the primary rank removes it.
      */
   static void removeFile(const std::string& filename);

     /**
      * @brief True if @p filename exists and is an HDF5 file that HDF5 can open; never stops the run (for a
      *        look at a file before deciding what to do with it).  All ranks call it; the primary rank looks,
      *        and broadcasts its answer.
      */
   static bool isHDF5File(const std::string& filename);

 private:

   std::string m_filename;        // the name of the open file
   int64_t m_file;                // the HDF5 file id (hid_t), on the ranks that do I/O; -1 otherwise
   Sharing m_sharing;
   bool m_open;                   // a file is open (on all ranks that called open)
   bool m_does_io;                // this rank accesses the file itself
   bool m_last_collective;        // see lastTransferWasCollective()

   bool object_exists(const std::string& path) const;
   void check_open(const char* what) const;
   void check_metadata_mode(const char* what) const;
   bool collective_parallel() const;
   [[noreturn]] void fail(const std::string& what) const;
   void check(int64_t status, const char* what) const;
   void transfer(bool write, const std::string& path, H5Number kind, const H5Block* block,
                 uint64_t begin, uint64_t end, void* data);
   int64_t open_object(const std::string& path) const;
   void write_attribute(const std::string& path, const std::string& name, int64_t filetype,
                        int64_t memtype, const std::vector<uint64_t>& dims, const void* data);

   HDF5Handler(const HDF5Handler&) = delete;
   HDF5Handler& operator=(const HDF5Handler&) = delete;
};


// **************************************************************************************
}
#endif
