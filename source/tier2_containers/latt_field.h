#ifndef FIELD_CONTAINER_H
#define FIELD_CONTAINER_H

//include std library
#include <vector>
#include <cstddef>

//general namespace for Laph library
namespace LaphEnv {

// **************************************************************************
// *                                                                        *
// *  Class "LattField" is a simple container for a lattice field on the    *
// *  hosts (CPUs).  The type of lattice field is specified by the possible *
// *  values in the FieldSiteType enum.  Each type differs by how many      *
// *  complex values the field has at each site of the lattice.  The        *
// *  possibilities are                                                     *
// *                                                                        *
// *      Complex, ColorMatrix, ColorVector, ColorSpinVector, Unknown.      *
// *                                                                        *
// *  The global constants "FieldNspin" and "FieldNcolor" are also          *
// *  defined and initialized here. The precision of the floating point     *
// *  numbers in the field are taken from the QudaInfo::cpu_prec value.     *
// *                                                                        *
// *  The field itself is stored as a vector<char>.  The constructor sizes  *
// *  this array based on the FieldSiteType given and the precision of      *
// *  floating point numbers.  The "reset" member resizes the vector if     *
// *  necessary.  This class is mainly useful for file I/O of lattice       *
// *  fields and simple storage on the hosts.                               *
// *                                                                        *
// *  QDPXX format is assumed: data are ordered as follows:                 *
// *     ( site, spin, color ) with color index varying fastest.            *
// *  Data associated with a particular site are contiguous. Lattice sites  *
// *  are ordered in an even-odd checkerboard (even/odd sites have global   *
// *  coordinates x+y+z+t even/odd), with ordering (x,y,z,t) with t varying *
// *  most slowly for each parity; on each MPI rank, all even parity sites  *
// *  are ordered first, followed by the odd parity sites. Each SU3 color   *
// *  matrix is all 9 complex components row major; ColorSpinVector has     *
// *  the color index varying fastest.                                      *
// *                                                                        *
// **************************************************************************


//allowed types of lattice field
typedef enum FieldSiteType_s {
   Complex, 
   ColorMatrix, 
   ColorVector, 
   ColorSpinVector, 
   Unknown }  FieldSiteType;

  // global variables for field

const int FieldNspin=4;  //dimension of spin = 4
const int FieldNcolor=3; //dimension of color = 3


// ***********************************************************************


/** @brief CPU-side buffer for a lattice field of a given site type.
 *
 *  Owns a flat @c vector<char> holding the field data for all sites on this
 *  MPI rank, in QDPXX even-odd order (even-parity sites first, then odd;
 *  within each parity ordered (x,y,z,t) with t varying most slowly).  At each
 *  site, data are laid out as (spin, color) with color index varying fastest.
 *
 *  The site type (Complex, ColorVector, ColorMatrix, ColorSpinVector) fixes
 *  the number of complex values per site.  The floating-point precision is
 *  shared across all instances via @c cpu_prec_bytes, which @c QudaInfo sets
 *  at start-up to match the precision requested in the XML configuration
 *  (double by default).
 *
 *  Primarily used for file I/O and host-side field storage; GPU-side
 *  operations use QUDA's own field types.
 */
class LattField
{
   
   std::vector<char> m_data; //data for the fields
   
   FieldSiteType m_sitetype; //type of lattice field
   
   size_t m_site_elems;  // how many complex numbers at each site
   
   size_t m_site_bytes;  // number of bytes at each site

   static int cpu_prec_bytes;   // bytes per complex number; set by QudaInfo to match the configured precision

 //public methods and attributes
 public:

  // Constructors //

   LattField(FieldSiteType sitetype=Unknown);

         // caution with copy: memory usage
   LattField(const LattField& in) : m_data(in.m_data), m_sitetype(in.m_sitetype), 
                                    m_site_elems(in.m_site_elems),
                                    m_site_bytes(in.m_site_bytes){}
   
   LattField& operator=(const LattField& in)
    {m_data=in.m_data; m_sitetype=in.m_sitetype;
     m_site_elems=in.m_site_elems;
     m_site_bytes=in.m_site_bytes; return *this;}
                                                           
   // Getters //
         
   //get the number of bytes at each site
   size_t bytesPerSite() const
    {return m_site_bytes;}
   
   //get the number of complex numbers at each site
   size_t elemsPerSite() const
    {return m_site_elems;}

   //get bytes per complex number (precision-dependent)
   static size_t bytesPerWord()                  // bytes of complex
    {return cpu_prec_bytes;}

  //get the field type
   FieldSiteType getFieldSiteType() const
    {return m_sitetype;}

   //get a ref to the raw data stored in the field
   std::vector<char>& getDataRef() {return m_data;}

   //get a const ref to the raw data stored in the field
   const std::vector<char>& getDataConstRef() const {return m_data;}
   
   //get a const pointer to the raw data stored in the field
   const char* getDataConstPtr() const {return m_data.data();}
   
   //get a pointer to the raw data stored in the field
   char* getDataPtr() {return m_data.data();}
   
   //resize the vector with the data
   LattField& reset(FieldSiteType sitetype);
   
   //resize the vector with the data and sets the field type to unknown
   LattField& clear();

     // Next two routines are useful for testing/checks (slow though); gets
     // and puts data into the right location according to the lattice site "coord";
     // even/odd checkboard with x,y,z,t column major

  /** @brief Extract the raw bytes for a single lattice site; all ranks receive the result.
   *
   *  Locates the owning MPI rank and even-odd site index via
   *  LayoutInfo::getCommInfoFromLatticeCoords, copies @c m_site_bytes bytes into
   *  a buffer on the owning rank, then broadcasts the buffer to all ranks so that
   *  every rank returns the same filled vector on exit.
   *
   *  @note Slow — involves an MPI broadcast. Intended for testing and diagnostics only.
   *        Collective: every rank must call it, with the same coordinates.
   *
   *  @param latt_coord  Global (x,y,z,t) coordinates of the requested site.
   *  @return            Vector of @c bytesPerSite() bytes in QDPXX (spin,color) layout.
   */
   std::vector<char> getSiteData(const std::vector<int>& latt_coord) const;

   
  /** @brief Write raw bytes for a single lattice site on the owning rank.
   *
   *  Locates the owning MPI rank via LayoutInfo::getCommInfoFromLatticeCoords
   *  and copies @p siteData into the field buffer only on that rank.
   *  Non-owning ranks perform no write.
   *
   *  @note Slow — intended for testing and diagnostics only.
   *
   *  @param latt_coord  Global (x,y,z,t) coordinates of the target site.
   *  @param siteData    Raw bytes to write; must have size == @c bytesPerSite(),
   *                     otherwise throws std::runtime_error.
   */
   void putSiteData(const std::vector<int>& latt_coord, const std::vector<char>& siteData);

   //get precision in bytes
   static int get_cpu_prec_bytes() {return cpu_prec_bytes;}

//private methods and attributes
 private:
  
   //resize the vector with the data
   void do_resize();
   
   //computes number of site elements and stores it in m_site_elems
   void calc_site_elems();

// Private methods public in testing mode //

#ifdef TESTING
 public:
#endif

  /** @brief Negate all the values of the field on the last time slice of the
   *         global lattice, t = L_t − 1.
   *
   *  GaugeConfigurationHandler applies it to the temporal links U_t(x, L_t − 1)
   *  of the gauge field: the hopping term of the Dirac operator that crosses the
   *  time boundary then changes sign, which gives the quark fields anti-periodic
   *  boundary conditions in time, ψ(t + L_t) = −ψ(t).  It does not change the
   *  plaquette nor anything built on single time slices (LapH smearing).
   *
   *  Only the ranks of the last time slab (comm-grid t-coordinate equal to the
   *  number of partitions in t minus one) change their data, on their local
   *  t = N_t − 1; the others return at once.  The even-odd site index is computed
   *  using @c start_parity of the local (0,0,0,0) site and the QDPXX ordering.
   *  The precision (single or double) is taken from bytesPerWord(), the global
   *  host precision, so the field must have that precision.
   */
   void applyFermionTemporalAntiPeriodic();

   //resets the precision (prec should be either 'S' or 'D')
   LattField& reset_by_precision(FieldSiteType sitetype, char prec);

   //resets the storage space (used by IOHandlerFM)
   LattField& reset_by_bytes_per_site(int bytes_per_site);
   
   //converts from double to single precision
   void to_single_precision(std::vector<char>& buffer);
   
   //converts from single to double precision
   void to_double_precision(std::vector<char>& buffer);

   //converts to the host precision of QudaInfo (<CPUPrecision>), i.e. to bytesPerWord() bytes per complex number
   LattField& to_quda_precision();

   // Friend classes //

   friend class IOFMHandler;
   
   friend class GaugeCERNConfigReader;
   
   friend class GaugeSCIDACConfigReader;

   friend class QudaInfo;
   
   friend class GaugeConfigurationHandler;

   friend class GluonSmearingHandler;   // removes the fermion sign from the smeared temporal links (upstream 44aa7be)

   friend class HDF5Handler;   // reads a field in the precision of its HDF5 file, then converts it (as IOFMHandler)

};

// *************************************************************
}
#endif
