#ifndef READ_GAUGE_H
#define READ_GAUGE_H

//include local and std library
#include "tier2_containers/latt_field.h"
#include "tier4_info/gauge_configuration_info.h"
#include "tier1_infrastructure/byte_handler.h"
#include <cstring>
#include <cstdint>


//general namespace for Laph library
namespace LaphEnv {


// ********************************************************************************
// *                                                                              *
// *    An object of this class reads a 4-dimensional lattice SU3 gauge           *
// *    configuration from file and puts the field into "U".                      *
// *
// *    Currently supported format:
// *        CERN or CLS,   SCIDAC or SZINQIO
// *                                                                              *
// ********************************************************************************



/**
 * @brief Dispatcher that reads a 4D SU(3) gauge configuration from file
 *        into a vector of @c LattField objects.
 *
 * @details The file format is determined from the @c GaugeConfigurationInfo
 *          argument: CERN or CLS format is handled by @c GaugeCERNConfigReader;
 *          SCIDAC, SZINQIO, or USQCD format is handled by
 *          @c GaugeSCIDACConfigReader.  On success, @c gauge_xmlinfo is
 *          populated with the gauge configuration metadata.
 *
 *          Copy construction and assignment are deleted.
 */
class GaugeConfigReader
{

 //public methods and attributes
 public:

  // Constructors, destructors, operator overloads //
 
   GaugeConfigReader(){}
   
   GaugeConfigReader(const GaugeConfigReader& in) = delete;
   
   GaugeConfigReader& operator=(const GaugeConfigReader& in) = delete;
   
   ~GaugeConfigReader(){}
   
   //reads from file, assigns to "U", and extracts the gauge XML into "gauge_xmlinfo"
   bool read(std::vector<LattField>& U, XMLHandler& gauge_xmlinfo,
             const GaugeConfigurationInfo& ginfo);


};



// ********************************************************************************
// *                                                                              *
// *  An object of this class reads a 4-dimensional lattice SU3 gauge             *
// *  configuration in CERN format from a file named "cfg_file" and puts          *
// *  the field into "u".                                                         *
// *                                                                              *
// *  Details about CERN format:                                                  *
// *     - little endian, ints are 4 bytes, doubles are 8 bytes                   *
// *     - 4 ints NT,NX,NY,NZ                                                     *
// *     - 1 double for average plaquette                                         *
// *     - links as SU3 matrices (row major, double precision complex)            *
// *         in the following order:                                              *
// *            - the 8 links in directions +0,-0,...,+3,-3 at the first          *
// *              odd point, the second odd point, and so on.                     *
// *            - for the negative directions, this only refers to the            *
// *              starting sites, but does NOT refer to the direction of the      *
// *              parallel transport, so NO Hermitian conjugate is implied        *
// *            - direction 0 refers to time, 1 to x, 2 to y, and 3 to z          *
// *            - The order of the point (x0,x1,x2,x3) with                       *
// *               Cartesian coordinates in the range                             *
// *                 0<=x0<N0,...,0<=x3<N3 is determined by the index             *
// *                   ix=x3+N3*x2+N2*N3*x1+N1*N2*N3*x0,                          *
// *               where N0,N1,N2,N3 are the global lattice sizes                 *
// *  Note that N0,N1,N2,N3 must all be EVEN for format to work. In summary,      *
// *  the site ordering is (z,y,x,t) with left (z) fastest.                       *
// *                                                                              *
// *  QDP lexicographic ordering is assumed in "u".  The links in the x-direction *
// *  will be returned in u[0], the y-dir links in u[1], the z-dir links in u[2], *
// *  and the temporal links will be in u[3].  In each, the site ordering is      *
// *  (x,y,z,t) with x fastest varying.  At each site is an SU3 matrix in row     *
// *  major format.                                                               *
// *                                                                              *
// ********************************************************************************


/**
 * @brief Reads a 4D SU(3) gauge configuration in CERN/CLS format from file
 *        into a vector of @c LattField objects.
 *
 * @details The CERN format stores links in little-endian double precision.
 *          The file layout is: 4 ints (NT, NX, NY, NZ), 1 double (average
 *          plaquette), then link matrices ordered as (z fastest, y, x, t)
 *          over odd sites only, with 8 links per site covering both forward
 *          and backward directions.
 *
 *          After reading, the links are reordered from CERN site ordering
 *          into QDP lexicographic order (x fastest) and then into the
 *          even-odd checkerboard layout required by QUDA, at the precision
 *          set in @c QudaInfo.  The four directions are returned in
 *          @c u[0..3] for x, y, z, t respectively.
 *
 *          Two code paths are compiled conditionally: a serial path
 *          (@c ARCH_SERIAL) using @c std::ifstream, and a parallel path
 *          using MPI-IO with an indexed file view so each rank reads its
 *          own sublattice block directly.  Edge links belonging to a
 *          neighbouring rank are exchanged via @c MPI_Sendrecv before the
 *          final reordering step.
 *
 *          Copy construction and assignment are deleted.
 */
class GaugeCERNConfigReader
{

   ByteHandler BH;      //byte handler
   
   bool endian_convert; //true on a big-endian host: the (little-endian) file data must be byte-swapped

 //public methods and attributes
 public:

   // Constructors, destructors, operator overloads //
 
   GaugeCERNConfigReader();
   
   GaugeCERNConfigReader(const GaugeCERNConfigReader& in) = delete;
   
   GaugeCERNConfigReader& operator=(const GaugeCERNConfigReader& in) = delete;
   
   ~GaugeCERNConfigReader(){}
   
   //read a configuration in CERN format from "cfg_file" and puts it into "u"
   bool read(std::vector<LattField>& u, const std::string& cfg_file);


 //private methods and attributes
 private:

   //memcpy src into dest
   void su3_copy(double *dest, const double *src, int su3dble);

   //convert from lexicographic site order to even-odd checkerboard as needed by quda
   void lexico_to_evenodd(std::vector<LattField>& u);


#ifdef ARCH_SERIAL

   //from CERN format (z(fastest),y,x,t) odd to QDP lexicographic order (x(fastest),y,z,t)
   void cern_to_qdp_lexico(const double* cern, double* xl, double* yl, 
                           double* zl, double* tl, int NX, int NY, 
                           int NZ, int NT, int su3dble);
#else


   //from CERN format (z(fastest),y,x,t) odd to QDP lexicographic order (x(fastest),y,z,t)
   void local_cern_to_qdp_lexico(const double* cernlinks, 
                                 double* xl, double* yl, double* zl, double* tl,
                                 double* xsend, double* ysend, double* zsend, double* tsend,
                                 int locNX, int locNY, int locNZ, int locNT,                            
                                 bool start_parity, int su3dble);

   //from CERN format to QDP lexicographic order for the edge links
   void local_cern_to_qdp_lexico_edge(const double* xedge, const double* yedge, const double* zedge,
                                      const double* tedge, double* xl, double* yl, double* zl, double* tl,
                                      int locNX, int locNY, int locNZ, int locNT,                            
                                      bool start_parity, int su3dble);

   //initialize MPI-IO file view of a CERN config file
   void get_file_view(const std::vector<int>& global_sizes, const std::vector<int>& local_sizes,
                      const std::vector<int>& rank_coords, std::vector<int>& displacements,
                      std::vector<int>& lengths, int& start_parity);

#endif

   friend class GaugeSCIDACConfigReader;
};



//memcpy src into dest
inline void GaugeCERNConfigReader::su3_copy(double *dest, const double *src, int su3dble)
{
 std::memcpy(dest,src,su3dble*sizeof(double));
}



// ********************************************************************************
// *                                                                              *
// *  An object of this class reads a 4-dimensional lattice SU3 gauge             *
// *  configuration in SCIDAC/SZINQIO format from a file named "cfg_file"         *
// *  and puts the field into "u".                                                *      
// *                                                                              *
// *  Details about SZINQIO/SCIDAC format:                                        *       
// *     - big endian, ints are 4 bytes, floats are 4 bytes                       *
// *     - a sequence of 7 lime records with the following labels:                *
// *          scidac-private-file-xml                                             *
// *          scidac-file-xml                                                     *
// *          scidac-private-record-xml                                           *
// *          scidac-record-xml                                                   *
// *          ildg-format                                                         *
// *          ildg-binary-data                                                    *
// *          scidac-checksum                                                     *
// *     - the gauge configuration data resides in the record                     *
// *          labelled ildg-binary-data                                           *
// *     - all of the other records contain metadata in XML format                *
// *     - the record labelled ildg-format has the XML info                       *
// *          below which can be used as a check                                  *
// *            <ildgFormat>                                                      *
// *               <version>1.0</version>                                         *
// *               <field>su3gauge</field>                                        *
// *               <precision>32</precision>                                      *
// *               <lx>24</lx>                                                    *
// *               <ly>24</ly>                                                    *
// *               <lz>24</lz>                                                    *
// *               <lt>128</lt>                                                   *
// *            </ildgFormat>                                                     *
// *     - the gauge configuration data is ordered as follows:                    *
// *          (color_row, color_col, dir, x, y, z, t)                             *
// *          leftmost indices varying most rapidly                               *
// *     - a lime record has the following form:                                  *
// *          - header 144 bytes (4 bytes magic number, 2 bytes version number,   *
// *               8 bytes length of data record in bytes, 128 bytes              *
// *               record label or lime type as string)                           *
// *           - data record, whose length was given in the header, padded up     *
// *               to a multiple of 8 bytes                                       *
// *                                                                              *
// ********************************************************************************


/**
 * @brief Reads a 4D SU(3) gauge configuration in SCIDAC/SZINQIO/USQCD
 *        (ILDG/LIME) format from file into a vector of @c LattField objects.
 *
 * @details The SCIDAC format wraps the binary gauge data inside a sequence
 *          of seven LIME records.  Each record has a 144-byte header (32-bit
 *          magic number, 16-bit version, 64-bit data length, 128-byte label)
 *          followed by the data padded to a multiple of 8 bytes.  The gauge
 *          data resides in the @c ildg-binary-data record; the preceding
 *          @c ildg-format record carries XML metadata (lattice sizes and
 *          precision in bits) that is verified before reading the data.
 *
 *          Links are stored in big-endian order, indexed as
 *          (color_row, color_col, dir, x, y, z, t) with the leftmost index
 *          varying fastest, in either 32-bit or 64-bit floating point.
 *          After reading, links are reordered into even-odd checkerboard
 *          layout and converted to the QUDA precision via
 *          @c GaugeCERNConfigReader::lexico_to_evenodd.
 *
 *          As with @c GaugeCERNConfigReader, two code paths are compiled
 *          conditionally: a serial path using @c std::ifstream and a parallel
 *          path using MPI-IO with a subarray file view (@c MPI_Type_create_subarray).
 *
 *          Copy construction and assignment are deleted.
 */
class GaugeSCIDACConfigReader
{

   ByteHandler BH;       //byte handler
   
   bool endian_convert;  //true on a little-endian host: the (big-endian) file data must be byte-swapped

 //public methods and attributes
 public:
 
   // Constructors, destructors, operator overloads //
 
   GaugeSCIDACConfigReader();
   
   GaugeSCIDACConfigReader(const GaugeSCIDACConfigReader& in) = delete;
   
   GaugeSCIDACConfigReader& operator=(const GaugeSCIDACConfigReader& in) = delete;
   
   ~GaugeSCIDACConfigReader(){}
   
   //read a configuration in SCIDAC format from "cfg_file" and puts it into "u"
   bool read(std::vector<LattField>& u, const std::string& cfg_file);

 //private methods and attributes
 private:

   //extract the magic number, version number, record data length, and lime type from the 144 byte header
   void get_lime_record_header(const std::vector<char>& lime_record_header, 
                               uint32_t& lime_magic_number, uint16_t& lime_version, 
                               uint64_t& lime_record_data_length, 
                               std::string& lime_type);
   //put lime record info into xml
   void get_lime_record_xml(std::vector<char>& lime_record_info, 
                            XMLHandler& record_xml);

};


// *************************************************************************
}
#endif
