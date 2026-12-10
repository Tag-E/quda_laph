#ifndef LAYOUT_INFO_H
#define LAYOUT_INFO_H

//include local headers
#include "tier1_infrastructure/xml_handler.h"

//include std libraries
#include <map>


//general namespace for Laph library
namespace LaphEnv {


// *******************************************************************
// *                                                                 *
// *   Class "LayoutInfo" is a singleton which stores and makes      *
// *   available information about the lattice and how the fields    *
// *   are laid out the lattice on the hosts (cpus).  The init(...)  *
// *   member should be called near the beginning of program         *
// *   execution, but after MPI and Quda communications have been    *
// *   initialized. A 4 dimensional lattice is assumed (make the 4th *
// *   dimension have size 1 to use a 3 dimensional lattice). QDP    *
// *   even/odd checkerboard format is used. The lattice is divided  *
// *   up on the MPI ranks in the same way on each rank.  The number *
// *   of lattice sites on each MPI rank is the same.  The lattice   *
// *   size in each direction must be divisible by the MPI partition *
// *   size in each direction.                                       *
// *                                                                 *
// *   The input XML should have the following form:                 *
// *                                                                 *
// *       <LatticeLayoutInfo>                                       *
// *          <XYZTExtents>24 24 24 48</XYZTExtents>                 *
// *       </LatticeLayoutInfo>                                      *
// *                                                                 *
// *   The tag <XYZTExtents> tells quda_laph the size of the lattice *
// *   in the x,y,z,t directions, in that order.                     *
// *                                                                 *
// *   This class can assist with getting and putting the data on    *
// *   a particular site into the lattice appropriately.             *
// *                                                                 *
// *   In order to accommodate red/black checkerboarding for an      *
// *   efficient solve of the Dirac equation, the number of sites    *
// *   on each MPI rank must be even. Lattice sites are ordered as   *
// *   even-odd checkerboard (even/odd sites have global coordinates *
// *   x+y+z+t even/odd), with ordering (x,y,z,t) with t varying     *
// *   most slowly for each parity. All even parity sites are        *
// *   ordered first, then the odd parity sites.  "start_parity" is  *
// *   the parity of the local (0,0,0,0) site on the global lattice. *
// *                                                                 *
// *   NOTE: currently, QUDA does not support local sublattices      *
// *   that have an odd size in any direction.  This class checks    *
// *   for this.  It is hoped that this restriction will be          *
// *   removed in a future version of QUDA, according to Kate.       *
// *                                                                 *
// *   The "comm_map" stores information about which MPI rank stores *
// *   which part of the lattice. All ranks have this information.   *
// *   Each comm_coords is encoded to a linear index which is used   *
// *   as the key in the map.                                        *
// *                                                                 *
// *******************************************************************

// *******************************************************************
// *                                                                 *
// *   If the number of sites on each MPI rank is even, then half    *
// *   of the sites on each MPI rank have even parity (x+y+z+t even),*
// *   and the other half have odd parity (x+y+z+t odd).             *
// *                                                                 *
// *   Simple "proof":  If the number of sites on each MPI rank is   *
// *   even, this means at least ONE of the local extents is even.   *
// *   Let Ne denote the extent of one of the even-extent directions,*
// *   and let b refer to a coordinate in this direction.  Then Ne/2 *
// *   of the b coordinate values in this direction are even, and    *
// *   Ne/2 are odd.  For EACH value set of the other 3 coordinates, *
// *   there is always half one parity, and half the other. Adding   *
// *   up for all values of the other 3 coordinates does not change  *
// *   this, getting (Ne/2)*Nother odd and (Ne/2)*Nother odd, where  *
// *   Nother is the product of the other 3 local extents.           *
// *                                                                 *
// *******************************************************************


/** @brief Singleton holding lattice geometry and MPI decomposition data.
 *
 *  Call init() once after MPI and QUDA communications are ready.
 *  Exposes global lattice extents, per-rank sublattice dimensions, this rank's
 *  communicator coordinates, and utilities to convert between lexicographic and
 *  QUDA even-odd (red/black) site orderings.
 */
class LayoutInfo
{

  LayoutInfo();   // All constructors private

  ~LayoutInfo();  // Private destructor

  static std::vector<int> latt_extents;        //extent of the lattice in the format X,Y,Z,T

  static std::vector<int> num_partitions;      //number of partitions 
  
  static std::vector<int> rank_latt_extents;   //the lattice extent on each MPI rank (= global extent / num_partitions)
  
  static std::vector<int> my_comm_coords;      //coordinates of the communicator
  
  static int my_rank;                          //rank
 
  static int latt_nsites;                      //number of lattice sites

  static int rank_latt_nsites;                 //number of sites on this rank
  
  static int num_ranks;                        //number of ranks
  
  static std::map<int,int> comm_map;           //communication map
  
  static int my_start_parity;                  //parity, on the global lattice, of this rank's local site (0,0,0,0)


 //public methods and attributes
 public:

  // constructors and operator overloads //

  LayoutInfo(const LayoutInfo &in) = delete;           // no copy constructor

  LayoutInfo(LayoutInfo &in) = delete;                 // no copy constructor

  LayoutInfo& operator=(const LayoutInfo &in) = delete; // not assignable

  LayoutInfo& operator=(LayoutInfo &in) = delete;       // not assignable
    
     
  /** @brief Initialize the singleton from XML and MPI partition data.
   *
   *  Must be called exactly once, after MPI and QUDA communications are up.
   *  Reads the lattice extents from @p xml_in, validates the partition
   *  structure against the actual MPI rank count, enforces QUDA's requirement
   *  that every per-rank extent is even and at least 4, builds the comm_map,
   *  and computes the start parity of this rank's local (0,0,0,0) site, which
   *  is always 0 since every per-rank extent is even.  In a parallel build it
   *  is a collective call (an MPI_Allreduce builds the comm_map).
   *
   *  @param xml_in      XML node containing @c \<XYZTExtents\>Lx Ly Lz Lt\</XYZTExtents\>
   *                     as a child of its current node.
   *  @param npartitions MPI grid dimensions (length 4, matching XYZT order).
   *                     An empty vector means 1 1 1 1 (a single rank).
   *  @param echo        If true, print layout information to stdout; in a parallel
   *                     build, the two tags added to the printed XML (partitions and
   *                     per-rank extents) are also added to the document of @p xml_in.
   *  @throws std::runtime_error if called more than once, if the extents are
   *          not four integers >= 1, or if the partitions are not four integers
   *          >= 1 whose product is the number of MPI ranks; xmlread throws if
   *          the tag is missing, empty or not a list of integers.  The main
   *          program reports any of these only as "Problem reading contents of
   *          <LatticeLayoutInfo>".
   *  If an extent is not divisible by its number of partitions, or a per-rank
   *  extent is odd or smaller than 4, errorLaph is called instead: the program
   *  stops with a message that names the problem.  See wiki/layout_info.md.
   */
  static void init(const XMLHandler& xml_in, const std::vector<int> npartitions, bool echo=true);

  // getters //

  //get the lattice extent as a vector of int (X,Y,Z,T)
  static const std::vector<int>& getLattExtents()
   {return latt_extents;}

  //get number of partitions
  static const std::vector<int>& getCommNumPartitions()
   {return num_partitions;}

  //get the lattice extents on each MPI rank
  static const std::vector<int>& getRankLattExtents()
   {return rank_latt_extents;}

  //get coordinates of communicator
  static const std::vector<int>& getMyCommCoords() 
   {return my_comm_coords;}

  //get current rank
  static const int& getMyRank()
   {return my_rank;}

  //get total number of lattice sites
  static const int& getLatticeNumSites()
   {return latt_nsites;}

  //get total number of lattice sites on this MPI rank
  static const int& getRankLatticeNumSites()
   {return rank_latt_nsites;}

  //get total number of ranks
  static const int& getNumRanks()
   {return num_ranks;}
  
  //get value of starting parity
  static const int& getMyStartParity()
   {return my_start_parity;}

  static const int Ndim; //number of dimensions: always 4 (X,Y,Z,T)

  //get communication coordinates from lattice coordinates
  static std::vector<int> getCommCoordsFromLatticeCoords(const std::vector<int>& latt_coords);  

  //get rank of process from lattice coordinates
  static int getRankFromLatticeCoords(const std::vector<int>& latt_coords);
  
  /** @brief Given global lattice coordinates, return the owning rank and the
   *         site's linear index within that rank in QUDA even-odd order.
   *
   *  @param latt_coords          Global (x,y,z,t) coordinates of the site.
   *  @param rank                 Output: MPI rank that owns this site.
   *  @param rank_site_linear_index Output: flat index of the site on that rank,
   *                              counted in even-odd (red/black) order —
   *                              even-parity sites first (indices 0 … N/2-1),
   *                              odd-parity sites second (indices N/2 … N-1),
   *                              where N = getRankLatticeNumSites().
   */
  static void getCommInfoFromLatticeCoords(const std::vector<int>& latt_coords,
                                           int& rank, int& rank_site_linear_index);

  //get rank from lexicographic index
  static int getRankFromLexicoLinearIndex(int lexico_lin_index);

  //get rank number from communication coordinates
  static int getRankFromCommCoords(const std::vector<int>& comm_coords);

    // The input lattice quantity in "src" is assumed to be in lexicographic site order,
    // then "dest" is output in even-odd site order.

  //reorder src from lexicographic to even-odd site ordering into dest
  static void lexico_to_evenodd(char* dest, const char* src, int sitebytes);

    // The input lattice quantity in "src" is assumed to be in even-odd site order,
    // then "dest" is output in  lexicographic site order.

  //reorder src from even-odd to lexicographic site ordering into dest
  static void evenodd_to_lexico(char* dest, const char* src, int sitebytes);

  //print the communication map to stdout
  static void print_comm_map();

//if the architecture is parallel
#if defined(ARCH_PARALLEL)
    // This routine uses MPI_Get_processor_name to determine how the MPI ranks
    // have been distributed among the processor nodes.  A single char is returned:  
    // 'B' for block (consecutive ranks on the same node, until node is filled), 
    // 'C' for cyclic (consecutive ranks on consecutive nodes in a round-robin 
    // fashion), 'O' for other.

  /** @brief Detect how MPI ranks are distributed across physical nodes.
   *
   *  Collects processor names via MPI_Get_processor_name and classifies the
   *  rank-to-node assignment pattern; rank 0 decides and broadcasts the result,
   *  so this is a collective call.  The result selects the rank map that the
   *  main program passes to QUDA's initCommsGridQuda: x fastest for 'B', t
   *  fastest for 'C', QUDA's default (also t fastest) for 'O'.  The aim is that
   *  the ranks of one node hold sublattices that differ only in space (the same
   *  time slices), so that the work done time slice by time slice (the LapH
   *  eigenvectors) can use fast peer-to-peer communication within the node, and
   *  so that a bug of QUDA's split-grid communicator, triggered by different
   *  time slices on one node (see the README), is avoided.  Whether the aim is
   *  reached also depends on the partitions: see wiki/layout_info.md.
   *
   *  @return @c 'B' — block: consecutive ranks fill one node before moving to
   *                   the next (ranks 0…k on node 0, k+1…2k on node 1, …).
   *          @c 'C' — cyclic: consecutive ranks go to consecutive nodes in
   *                   round-robin (rank 0→node 0, rank 1→node 1, …).
   *          @c 'O' — other pattern (neither block nor cyclic).
   */
  static char getMPIRankDistributionOnNodes();

  //get the rank from coordinates in the case the t component varies fastest
  static int lex_rank_from_commcoord_t_fastest(const int *comm_coord, void *partitions);

  //get the rank from coordinates in the case the x component varies fastest
  static int lex_rank_from_commcoord_x_fastest(const int *comm_coord, void *partitions);

#endif

 //private methods and attributes
 private:

  //set up the communication map
  static void set_up_comm_map();
  
  //get the rank from the communication coordinates
  static int get_rank_from_comm_coords(const std::vector<int>& comm_coords);

  //obtain rank coordinates from lattice coordinates
  static void get_comm_ranksite_coords(const std::vector<int>& latt_coords,
               std::vector<int>& comm_coords, std::vector<int>& rank_site_coords);
  
  //encode comm_coords to a linear integer key used as the comm_map key
  static int rank_encode(const std::vector<int>& comm_coords);

  //get linear index from local (rank specific) coordinates
  static int get_linear_index(int start_parity, int x, int y, int z, int t, 
                              int Nx, int Ny, int Nz, int loc_nsites);

  //get index in lexicographic order
  static int linearSiteIndex_lexico(const std::vector<int>& loc_coords, 
                                    const std::vector<int>& loc_extents);

  //get index in evenodd order
  static int linearSiteIndex_evenodd(const std::vector<int>& loc_coords, 
                                     const std::vector<int>& loc_extents,
                                     int loc_nsites, int start_parity);
  
//if parallel architecture
#if defined(ARCH_PARALLEL)
  //returns true if names matches the expected block/cyclic pattern
  static bool check_pattern(const std::vector<std::string>& names,
                            int nblocks, int blocksize, int ndistinctinblock,
                            int ndistinctall);
#endif

};


// *************************************************************************
}
#endif
