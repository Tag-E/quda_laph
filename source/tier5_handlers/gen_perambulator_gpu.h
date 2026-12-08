#ifndef GEN_PERAMBULATOR_GPU_H
#define GEN_PERAMBULATOR_GPU_H

// ****************************************************************************************
// *                                                                                      *
// *   GPU contraction of the generalized perambulators (cuBLAS)                          *
// *                                                                                      *
// *   Compiled only if USE_CUBLAS_CONTRACTION is defined, i.e. with the CMake option     *
// *   -DGENPERAMB_CONTRACT=CUBLAS (see source/CMakeLists.txt).  Otherwise this header    *
// *   is empty and the host path contractTimeSliceAllMomenta() is used.                  *
// *                                                                                      *
// *   The result is the same as that of contractTimeSliceAllMomenta()                    *
// *   (gen_perambulator_kernels.h, see the banner comment there for the formulas):       *
// *                                                                                      *
// *     out[(g*nQ + iq)*Na*nb + b*Na + a] = sum_x B_a(x)^dag exp(-i q_iq.x) M_g F_b(x).  *
// *                                                                                      *
// *   What changes is WHERE and in which grouping the work is done:                      *
// *                                                                                      *
// *   - The sink-leg slices B (the large (3V) x (4Na) matrices) are copied to the GPU    *
// *     ONCE per sink leg and stay there, instead of being read again for every          *
// *     momentum and every batch of source-leg solutions.                                *
// *   - The phases exp(-i q.x) of an insertion slice are copied to the GPU the first     *
// *     time the slice is contracted with the current sink leg, "colour-expanded": one   *
// *     number per row 3p+c of a spin column (the same phase for the 3 colours of site   *
// *     p).  They are freed together with the sink leg, so the GPU holds only the data   *
// *     of the current sink leg.                                                         *
// *   - For each batch of source-leg solutions F (spin-split, (3V) x (4nb)) only F is    *
// *     copied to the GPU.  There, for each momentum q, cublasZdgmm multiplies the rows  *
// *     of F by the phases:  F_q = diag(phase_q) F.  The matrices F_q of several momenta *
// *     are stored side by side, as one (3V) x (4nb * nQc) matrix.                       *
// *   - ONE cublasZgemm then computes D = B^dag [F_q1 F_q2 ...] for all nQc momenta at   *
// *     once: the momenta are folded into the column dimension, so B is read once and    *
// *     the matrix product is large enough to run near the GPU's peak speed.             *
// *   - D (nQc blocks of (4Na) x (4nb)) is copied back to the host, where it is          *
// *     projected onto the spin matrices M_g (projectSpinMatrices(), cheap).             *
// *                                                                                      *
// *   The number nQc of momenta per zgemm is chosen to keep the GPU work buffers below   *
// *   a memory budget (momentumChunk()).                                                 *
// *                                                                                      *
// *   cuBLAS is called from ordinary host C++ code (no CUDA kernels of our own, no       *
// *   nvcc).  Device pointers are kept as std::complex<double>* (the same memory layout  *
// *   as cuBLAS's cuDoubleComplex: real part, then imaginary part), but they point to    *
// *   GPU memory and must never be dereferenced on the host.                             *
// *                                                                                      *
// *   Which GPU: QUDA chooses the GPU of each MPI rank (initQuda(-1) in parallel runs).  *
// *   The constructor finds that GPU from the CUDA context QUDA made current on this     *
// *   thread, so that both use the same device (see the constructor in the .cc file).    *
// *                                                                                      *
// ****************************************************************************************

#ifdef USE_CUBLAS_CONTRACTION

//include local headers
#include "tier5_handlers/gen_perambulator_kernels.h"   // InsertionMomentumPhases, SpinMatrixEntries, ContractionTimers

//include std headers
#include <complex>
#include <map>
#include <string>
#include <vector>

    // Forward declaration of cuBLAS's handle type: cublas_api.h defines
    //   typedef struct cublasContext *cublasHandle_t;
    // Declaring the struct here (without its contents) lets this header store a handle without
    // including the CUDA headers, so that files including it need no CUDA include path.
struct cublasContext;


//general namespace for Laph library
namespace LaphEnv {


/**
 * @brief GPU (cuBLAS) version of the generalized perambulator contraction on the insertion slices of one rank.
 *
 * Usage (by GenPerambulatorHandler):
 *   - construct once per computeGenPerambulators() run (after QUDA has been initialised);
 *   - for each sink leg: clearSinkLeg() (frees the previous sink leg and its phase tables), then
 *     uploadSinkSlice() for every insertion slice of this rank;
 *   - setSlicePhases() once for every insertion slice after each clearSinkLeg() (hasSlicePhases()
 *     tells if it is done);
 *   - contract() for every (slice, chunk of source-leg solutions);
 *   - destroy at the end of the run, which frees all GPU memory (so that QUDA gets it back).
 *
 * Every CUDA or cuBLAS error aborts with errorLaph and the error text.
 */
class GpuGenPerambContraction
{
   cublasContext* handle;      // cuBLAS handle (a cublasHandle_t), bound to the GPU below
   int device;                 // CUDA device ordinal of this rank's GPU (the one QUDA uses)
   std::string devName;        // name of that GPU (for the log)

       // resident data, one GPU array per GLOBAL insertion time tg owned by this rank:
       //   sinkDev[tg]  : sink-leg slice, (3V) x (4Na) column-major, sinkElems[tg] numbers
       //   phaseDev[tg] : colour-expanded phases, (3V) x nQ column-major, phaseElems[tg] numbers
   std::map<int,std::complex<double>*> sinkDev, phaseDev;
   std::map<int,size_t> sinkElems, phaseElems;

       // GPU work buffers, enlarged when needed and reused (capacity in complex numbers)
   std::complex<double>* Fdev;    size_t Fcap;     // source leg of one chunk, (3V) x (4nb)
   std::complex<double>* Falldev; size_t Fallcap;  // phase-multiplied copies, (3V) x (4nb*nQc)
   std::complex<double>* Ddev;    size_t Dcap;     // result of the zgemm, (4Na) x (4nb*nQc)

   std::vector<std::complex<double>> hostD;        // D copied back to the host

       // no copies: the object owns GPU memory and a cuBLAS handle
   GpuGenPerambContraction(const GpuGenPerambContraction&) = delete;
   GpuGenPerambContraction& operator=(const GpuGenPerambContraction&) = delete;

 public:

   //selects QUDA's GPU for this rank and creates the cuBLAS handle
   GpuGenPerambContraction();

   //frees all GPU memory and destroys the cuBLAS handle
   ~GpuGenPerambContraction();

   //returns the CUDA device ordinal used
   int getDevice() const {return device;}

   //returns the name of the GPU used
   const std::string& getDeviceName() const {return devName;}

   //frees the GPU copies of all sink-leg slices and of their phase tables (the tables are
   //rebuilt by setSlicePhases() at the first contraction of each slice with the next sink leg)
   void clearSinkLeg();

   //copies the sink-leg slice of global insertion time `tg` (`nelem` complex numbers, the
   //spin-split (3V) x (4Na) matrix of GenPerambulatorHandler::sinkSlices) to the GPU,
   //replacing an earlier copy of that time; returns when the copy has finished
   void uploadSinkSlice(int tg, const std::complex<double>* Bs, size_t nelem);

   //returns true if the sink-leg slice of time `tg` is on the GPU
   bool hasSinkSlice(int tg) const {return sinkDev.count(tg)>0;}

   //builds the colour-expanded phase table of slice `tg` for all momenta of `phases`
   //(spatial_indices = phases.sliceSpatialIndices(local time of tg)) and copies it to the GPU
   void setSlicePhases(int tg, const InsertionMomentumPhases& phases,
                       const std::vector<int>& spatial_indices);

   //returns true if the phase table of slice `tg` is on the GPU
   bool hasSlicePhases(int tg) const {return phaseDev.count(tg)>0;}

   //returns the GPU memory (bytes) held by the sink-leg slices and the phase tables
   double residentBytes() const;

   /**
    * @brief Contracts one chunk of source-leg solutions with the sink leg on slice @p tg, for all momenta and G's.
    *
    * Same inputs and output as contractTimeSliceAllMomenta() (except that the sink leg and the
    * phases are the GPU copies made by uploadSinkSlice() and setSlicePhases() for @p tg):
    *
    *   out[ (g*nQ + iq)*Na*nb + b*Na + a ] = sum_x B_a(x)^dag exp(-i q_iq.x) M_g F_b(x).
    *
    * The momenta are processed in groups of @p nQc (one zgemm per group).
    *
    * @param tg      global insertion time (key of the GPU copies)
    * @param Na      number of sink-leg solutions (4*nev)
    * @param Fs      source-leg slices on the host, spin-split, (3V) x (4nb) column-major
    * @param nb      number of source-leg solutions in this chunk
    * @param V       number of sites of the local time slice
    * @param nQ      number of momenta (must match the phase table)
    * @param nQc     number of momenta per zgemm (from momentumChunk())
    * @param PG      the spin matrices M_g, as non-zero entries
    * @param out     result on the host, room for nG*nQ*Na*nb complex numbers (overwritten)
    * @param timers  if not null, the times of the parts and the zgemm flop count are ADDED to it
    */
   void contract(int tg, int Na, const std::complex<double>* Fs, int nb, int V,
                 int nQ, int nQc, const std::vector<SpinMatrixEntries>& PG,
                 std::complex<double>* out, ContractionTimers* timers);

   /**
    * @brief Number of momenta per zgemm such that the GPU work buffers fit in @p maxbytes.
    *
    * Per momentum the work buffers hold one phase-multiplied copy of the source leg, (3V) x (4nb),
    * and one block of D, (4Na) x (4nb), complex numbers.  Returns the largest count that fits, at
    * least 1 and at most @p nQ.
    */
   static int momentumChunk(int V, int Na, int nb, int nQ, size_t maxbytes);

   //returns the GPU work-buffer memory (bytes) for chunks of nb solutions and nQc momenta
   static double workBytes(int V, int Na, int nb, int nQc);
};


// **************************************************************************************
}
#endif
#endif
