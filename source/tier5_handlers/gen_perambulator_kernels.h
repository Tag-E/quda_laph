#ifndef GEN_PERAMBULATOR_KERNELS_H
#define GEN_PERAMBULATOR_KERNELS_H

//include local headers
#include "tier2_containers/latt_field.h"   // LattField: host lattice fields (even-odd site order)
#include "tier2_containers/momenta.h"      // Momentum: integer three-momentum (units of 2 pi / L)

//include std headers
#include <complex>
#include <string>
#include <vector>


//general namespace for Laph library
namespace LaphEnv {


// **************************************************************************************
// *                                                                                    *
// *  Host kernels of the generalized perambulator contraction (GenPerambulatorHandler) *
// *                                                                                    *
// *  The generalized perambulator projected to the momentum q of the current is        *
// *                                                                                    *
// *    J_G(t_f,t,t_i;q) = sum_{x in slice t} exp(-i q.x)                               *
// *                         V^dag(t_f) M^{-1}(t_f;x,t) G M^{-1}(x,t;t_i) V(t_i)        *
// *                                                                                    *
// *  where x is the GLOBAL spatial coordinate of the insertion site (origin at the     *
// *  lattice site 0) and q = 2 pi (nx/Lx, ny/Ly, nz/Lz) with integers n.  In the       *
// *  two-sided method (see perambulator_handler.h) the sink leg B (4*nev solutions     *
// *  from t_f) and the source leg F (solutions from t_i) are combined on each          *
// *  insertion time slice as                                                           *
// *                                                                                    *
// *    C_{g,q}[a,b] = sum_x  B_a(x)^dag  exp(-i q.x)  (P G_g)  F_b(x)                  *
// *                                                                                    *
// *  (P = gamma_5 in the Dirac-Pauli basis, from gamma_5-hermiticity).  The routines   *
// *  here do this sum on the CPU of one MPI rank (its part of the slice); the caller   *
// *  sums over the ranks and writes the records.  They need no GPU (from QUDA only the *
// *  host timer, through StopWatch), so they can be tested on a machine without GPUs.  *
// *  The GPU version of the contraction is in gen_perambulator_gpu.h.                  *
// *                                                                                    *
// *  SPIN-RESOLVED CONTRACTION.  Write the spin index explicitly:                      *
// *                                                                                    *
// *    C_{g,q}[a,b] = sum_{s',s} (P G_g)[s',s] D_q[(a,s'),(b,s)],                      *
// *    D_q[(a,s'),(b,s)] = sum_x sum_color conj(B_a(x)_{s',c}) exp(-i q.x) F_b(x)_{s,c}.*
// *                                                                                    *
// *  D_q is ONE complex matrix product (zgemm) per (slice, momentum), with inner       *
// *  dimension 3V (V = sites in the local slice, 3 colors), instead of one zgemm of    *
// *  inner dimension 12V per (slice, momentum, G): 4 times fewer floating point        *
// *  operations for the 16 G's, and the large sink-leg matrix is read once instead of  *
// *  16 times.  The 16 G's then cost only a few operations per (a,b), since each P G_g *
// *  has 4 non-zero entries.  To make D_q a plain matrix product, the time slices are  *
// *  stored "spin-split" (see extractTimeSliceSpinSplit).                              *
// *                                                                                    *
// **************************************************************************************


/**
 * @brief Returns the momenta of the current: all integer n = (nx,ny,nz) with nx²+ny²+nz² ≤ @p momsq_max.
 *
 * Momenta are in units of 2π/L_i in direction i (lattice momentum q_i = 2π n_i / L_i).  Order (it
 * defines the momentum index iq stored in the generalized perambulator records): increasing n²,
 * then lexicographic in (nx, ny, nz) (Momentum::operator<).  Hence iq = 0 is always (0,0,0).
 * The list is symmetric under n → −n.  Numbers of momenta for momsq_max = 0,1,...,6:
 * 1, 7, 19, 27, 33, 57, 81.
 *
 * Aliasing check: on a periodic lattice n_i and n_i + L_i are the same momentum, so all momenta in
 * the list must be different modulo L_i.  This holds if and only if 2·nmax < L_i in every spatial
 * direction, with nmax = floor(sqrt(momsq_max)) the largest component.  The global extents are
 * taken from LayoutInfo, which must be initialised.
 *
 * @throws errorLaph if @p momsq_max < 0 or if two momenta of the list alias each other.
 */
std::vector<Momentum> insertionMomentumList(int momsq_max);


/**
 * @brief Site ranges of one local time slice in the even-odd site order of a LattField.
 *
 * Even-odd layout of a local LattField: sites of parity p occupy the block
 * [p*loc_npsites, (p+1)*loc_npsites), and within the local time slice @p tloc the sites of each
 * parity are contiguous.  Returns the two contiguous ranges [start1,start1+n1) and
 * [start2,start2+n2) of time slice @p tloc (in units of sites).  Same arithmetic as
 * PerambulatorHandler::make_source and getTimeSlicedInnerProducts (field_ops.cc).
 *
 * The EXTRACTION ORDER of a slice, used by all functions below, is: the n1 sites of the first
 * range, then the n2 sites of the second range.
 */
void timeSliceSiteRanges(int tloc, int& start1, int& n1, int& start2, int& n2);


/**
 * @brief Copies the local time slice @p tloc of a ColorSpinVector field, spin-split, into @p out.
 *
 * With V = number of local sites in one time slice and p = position of a site in the
 * extraction order (see timeSliceSiteRanges), the output is
 *
 *    out[ s*3V + p*3 + c ] = field(site p)[spin s][color c],   s = 0..3, c = 0..2,
 *
 * i.e. a column-major (3V) x 4 matrix whose column s holds spin component s of the whole slice.
 * Several fields stored one after the other (field j at out + j*12V) then form one column-major
 * (3V) x (4*nfields) matrix with column 4j+s, which is what the spin-resolved zgemm needs.
 * The data are converted to double precision if the field is in single precision.
 *
 * @param out    destination, room for 12*V complex numbers
 * @param field  a ColorSpinVector LattField (12 complex numbers per site)
 * @param tloc   local time slice index (0 .. local time extent − 1)
 *
 * @throws errorLaph if the field does not have 12 complex numbers per site.
 */
void extractTimeSliceSpinSplit(std::complex<double>* out, const LattField& field, int tloc);


/**
 * @brief Momentum phases exp(−i q·x) on the sites of a local time slice, in extraction order.
 *
 * The phase of momentum n at the site with GLOBAL coordinates (X,Y,Z) is
 *
 *    exp( −2πi ( nx X/Lx + ny Y/Ly + nz Z/Lz ) ),
 *
 * the same convention as makeMomentumPhaseField() in field_ops.cc.  It factorises into one
 * phase per direction, so the constructor stores, for every momentum, three small tables
 * (one entry per local coordinate value), and the phase of a site costs two complex products.
 *
 * Which site sits at which position of the extraction order is found "by construction": the
 * constructor runs LayoutInfo::lexico_to_evenodd (the routine that defines the even-odd layout,
 * also used by makeMomentumPhaseField) on an array that holds, for every local site, its own
 * lexicographic index.  The result tells, for every even-odd storage position, which site is
 * stored there; sliceSpatialIndices() then picks the positions of a time slice with
 * timeSliceSiteRanges(), exactly as extractTimeSliceSpinSplit() does.  So the phases and the
 * extracted fields always refer to the same sites, with no assumption on the parity layout.
 *
 * Memory: one int per local site (the storage-position table) plus 3 * N_q * (local extent)
 * complex numbers.
 */
class InsertionMomentumPhases
{
   std::vector<Momentum> moms;                  // the momenta, index iq
   std::vector<int> eoToLexico;                 // even-odd storage position -> local lexicographic site index
   std::vector<std::complex<double>> ex,ey,ez;  // per-direction phases: e.g. ex[iq*locNx + x]
   int locNx, locNy, locNz;                     // local spatial extents of this rank

 public:

   //builds the tables for the momenta `momenta` on the current LayoutInfo (this rank)
   explicit InsertionMomentumPhases(const std::vector<Momentum>& momenta);

   //returns the number of momenta
   int numMomenta() const {return int(moms.size());}

   //returns the momentum of index `iq`
   const Momentum& getMomentum(int iq) const {return moms.at(iq);}

   //returns true if momentum `iq` is (0,0,0) (all its phases are exactly 1)
   bool isZeroMomentum(int iq) const
    {return (moms.at(iq).x==0)&&(moms.at(iq).y==0)&&(moms.at(iq).z==0);}

   //returns, for each position p of the extraction order of local time slice `tloc`, the local
   //spatial lexicographic index  x + locNx*(y + locNy*z)  of the site stored there
   std::vector<int> sliceSpatialIndices(int tloc) const;

   //fills ph[p] = exp(-i q_iq . x_p) for the sites x_p of a slice, given its spatial indices
   //(from sliceSpatialIndices); `ph` must have room for spatial_indices.size() numbers
   void slicePhases(int iq, const std::vector<int>& spatial_indices, std::complex<double>* ph) const;
};


/**
 * @brief The non-zero entries of a 4x4 spin matrix (row, column, value).
 *
 * The 16 products γ1^i γ2^j γ3^k γ4^l (and P times them) have exactly one non-zero entry per row,
 * so the projection of the spin-resolved matrix D onto them costs 4 operations per G instead of 16.
 * Built from a row-major 4x4 matrix (16 complex numbers); exact zeros are dropped.
 */
struct SpinMatrixEntries
{
   std::vector<int> row, col;                  // spin indices 0..3 of each non-zero entry
   std::vector<std::complex<double>> val;      // its value

   SpinMatrixEntries() {}
   //keeps the entries of the row-major 4x4 matrix `m` (16 elements) that are not exactly zero
   explicit SpinMatrixEntries(const std::vector<std::complex<double>>& m);
};


/**
 * @brief Accumulated wall-clock times (seconds) and floating point work of the parts of the contraction.
 *
 * Filled by contractTimeSliceAllMomenta() (host path) and by GpuGenPerambContraction::contract()
 * (GPU path, gen_perambulator_gpu.h); every call ADDS to the fields, so one object can collect a
 * whole run.  The parts are
 *   - phase    : multiplication of the source leg by exp(-i q.x) (host loop, or cublasZdgmm on the GPU);
 *   - zgemm    : the spin-resolved matrix products D = B^dag (phase * F);
 *   - project  : the projection of D onto the spin matrices P*Gamma_g (always on the host);
 *   - transfer : host <-> GPU copies (GPU path only; 0 on the host): contract() adds the copies
 *                of the source leg and of D, GenPerambulatorHandler::computeSinkLeg() adds the
 *                upload of the sink-leg slices.
 * zgemm_flops counts the real floating point operations of the matrix products, 8*M*N*K per
 * complex product of an (M x K) and a (K x N) matrix, so zgemm_flops / zgemm is the achieved rate.
 */
struct ContractionTimers
{
   double phase=0.0, zgemm=0.0, project=0.0, transfer=0.0;
   double zgemm_flops=0.0;

   //adds the times and the flop count of `other` to this object
   void add(const ContractionTimers& other)
    {phase+=other.phase; zgemm+=other.zgemm; project+=other.project;
     transfer+=other.transfer; zgemm_flops+=other.zgemm_flops;}
};


/**
 * @brief Projects spin-resolved blocks D onto the spin matrices M_g (the last step of the contraction).
 *
 * @p D holds @p nq consecutive blocks, block j starting at D + j*(4Na)*(4nb); each block is the
 * column-major (4Na) x (4nb) matrix D[4a+s', 4b+s] of one momentum (see the banner comment).  For
 * every block j and every matrix g this computes
 *
 *    out[ g*gstride + j*qstride + b*Na + a ] = sum_{s',s} M_g[s',s] D_j[4a+s', 4b+s],
 *
 * i.e. one column-major Na x nb block per (g, j), using only the non-zero entries of M_g.  The
 * output blocks are OVERWRITTEN.  With OpenMP the (j, g) blocks are shared among the threads;
 * each block is written by exactly one thread.
 *
 * @param D        the nq spin-resolved blocks
 * @param nq       number of blocks (momenta) in D
 * @param Na       number of sink-leg solutions
 * @param nb       number of source-leg solutions
 * @param PG       the spin matrices M_g, as non-zero entries
 * @param out      start of the output block (g = 0, j = 0)
 * @param qstride  distance between the output blocks of consecutive momenta j (normally Na*nb)
 * @param gstride  distance between the output blocks of consecutive matrices g (normally nQ*Na*nb)
 */
void projectSpinMatrices(const std::complex<double>* D, int nq, int Na, int nb,
                         const std::vector<SpinMatrixEntries>& PG,
                         std::complex<double>* out, size_t qstride, size_t gstride);


/**
 * @brief Contracts the sink leg with a batch of source-leg solutions on one local time slice, for all momenta and G's.
 *
 * Inputs (both spin-split, see extractTimeSliceSpinSplit; V = sites of the local slice):
 *   - @p Bs : sink leg, column-major (3V) x (4*Na), column 4a+s' (solution a, spin s'),
 *   - @p Fs : source leg, column-major (3V) x (4*nb), column 4b+s.
 *
 * For every momentum iq and every matrix g, computes (summed over the sites of THIS rank only)
 *
 *   out[ (g*nQ + iq)*Na*nb + b*Na + a ] = sum_x B_a(x)^dag exp(-i q_iq.x) M_g F_b(x),
 *
 * where M_g = @p PG[g] (normally P*G_g), i.e. for each (g, iq) a column-major Na x nb block.
 * Per momentum: one phase multiplication of Fs (skipped for q = 0), ONE zgemm
 * D = Bs^dag (phase * Fs) of size (4Na) x (4nb) x (3V), and the projection
 * C_g[a,b] = sum_{s',s} M_g[s',s] D[4a+s', 4b+s] for all g (projectSpinMatrices()).  The output
 * blocks are OVERWRITTEN.  This is the HOST path (host CBLAS); the GPU path with the same result
 * is GpuGenPerambContraction (gen_perambulator_gpu.h).
 *
 * @param Bs               sink-leg slice (3V*4*Na complex numbers)
 * @param Na               number of sink-leg solutions (4*nev)
 * @param Fs               source-leg slices (3V*4*nb complex numbers)
 * @param nb               number of source-leg solutions in this batch
 * @param V                number of sites of the local time slice
 * @param phases           momentum phase tables of this rank
 * @param spatial_indices  sliceSpatialIndices(tloc) of this slice (V entries)
 * @param PG               the spin matrices M_g (nG of them), as non-zero entries
 * @param out              result, room for nG*nQ*Na*nb complex numbers
 * @param work_F           workspace (resized as needed): phase-multiplied source leg
 * @param work_D           workspace (resized as needed): the spin-resolved matrix D
 * @param work_ph          workspace (resized as needed): the phases of one momentum
 * @param timers           if not null, the times of the phase multiplication, the zgemm's and the
 *                         projection, and the zgemm flop count, are ADDED to it
 */
void contractTimeSliceAllMomenta(const std::complex<double>* Bs, int Na,
                                 const std::complex<double>* Fs, int nb, int V,
                                 const InsertionMomentumPhases& phases,
                                 const std::vector<int>& spatial_indices,
                                 const std::vector<SpinMatrixEntries>& PG,
                                 std::complex<double>* out,
                                 std::vector<std::complex<double>>& work_F,
                                 std::vector<std::complex<double>>& work_D,
                                 std::vector<std::complex<double>>& work_ph,
                                 ContractionTimers* timers=nullptr);


/**
 * @brief Builds one generalized perambulator record (all momenta) from the contracted sums.
 *
 * With the sink-leg column a = (s'−1)*nev + n (sink-leg source spin s', eigvec n) and the
 * gamma_5 partner a' of the sink spin a (a' = a+2 for a = 1,2 and a' = a−2 for a = 3,4,
 * eps_{a'} = +1 for a' = 1,2 and −1 for a' = 3,4), the record of sink spin @p snkspin is
 *
 *    rec[iq*nev + n] = scale * eps_{a'} * C_{iq}[(a'−1)*nev + n, b],    iq = 0..nQ−1,
 *
 * where C_{iq} is the block of momentum iq: C_{iq}[a,b] = @p Cg[ iq*qstride + b*(4*nev) + a ].
 * With scale = r² (r = QuarkActionInfo::getSolutionRescaleFactor()) this is
 * [J_G(t_f,t,t_i;q) gamma_4]_{snkspin, b}^{n k} (see perambulator_handler.h).
 *
 * @param Cg       pointer to the block (g, iq = 0) of one insertion time
 * @param qstride  distance between the blocks of consecutive momenta (= 4*nev*nb)
 * @param nQ       number of momenta
 * @param nev      number of LapH eigenvectors
 * @param b        source-leg column (solution) in the block
 * @param snkspin  sink spin 1..4
 * @param scale    overall factor (r²)
 * @param rec      output record, resized to nQ*nev
 */
void assembleGenPerambRecord(const std::complex<double>* Cg, size_t qstride, int nQ, int nev,
                             int b, int snkspin, double scale,
                             std::vector<std::complex<double>>& rec);


/**
 * @brief Sums a complex array over all MPI ranks, in place (no-op in a serial build).
 *
 * MPI counts are of type int, so the array is reduced in pieces of at most 2^28 complex numbers
 * (2^29 doubles), which avoids the int overflow of a single MPI_Allreduce on a large array.
 * Collective: every rank must call it with the same @p n.
 *
 * @throws errorLaph if an MPI_Allreduce fails.
 */
void allreduceSumInPlace(std::complex<double>* data, size_t n);


/**
 * @brief Minimum and maximum of one number over all MPI ranks (both equal to @p value in a serial build).
 *
 * Used for the timing report: the printed times are those of rank 0, while the min/max show how
 * evenly the work is spread.  The insertion time slices live only on the ranks that own them, so
 * a decomposition in the time direction can leave most ranks idle (they then wait in the MPI sum).
 * Collective: every rank must call it.
 */
void minMaxOverRanks(double value, double& vmin, double& vmax);


/**
 * @brief Describes the host threading: OpenMP threads and, if known, the OpenBLAS thread count.
 *
 * The host contraction runs cblas_zgemm; whether it uses one core or many is decided by the BLAS
 * library and its environment (OPENBLAS_NUM_THREADS, OMP_NUM_THREADS).  OpenBLAS can report its
 * thread count (openblas_get_num_threads); for GSL CBLAS (single-threaded reference code) and
 * other CBLAS libraries the count is not available.
 */
std::string hostThreadingInfo();


// **************************************************************************************
}
#endif
