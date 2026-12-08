// GPU (cuBLAS) contraction of the generalized perambulators: see gen_perambulator_gpu.h.
// Everything here is compiled only with -DGENPERAMB_CONTRACT=CUBLAS (USE_CUBLAS_CONTRACTION).

#ifdef USE_CUBLAS_CONTRACTION

//include local headers
#include "tier5_handlers/gen_perambulator_gpu.h"
#include "tier1_infrastructure/laph_stdio.h"    // errorLaph, make_strf, printLaph
#include "tier1_infrastructure/stop_watch.h"    // StopWatch: timing of the contraction parts

//include CUDA headers (host APIs only: no kernels are compiled here)
#include <cuda.h>          // CUDA driver API: cuCtxGetCurrent, cuCtxGetDevice, cuDeviceGetPCIBusId
#include <cuda_runtime.h>  // CUDA runtime API: cudaMalloc, cudaMemcpy, cudaSetDevice, ...
#include <cublas_v2.h>     // cuBLAS: cublasZgemm, cublasZdgmm

//include std headers
#include <algorithm>       // std::min, std::max
#include <cmath>           // std::floor

using namespace std;

typedef std::complex<double> dcmplx;

namespace LaphEnv {


// ****************************************************************************************
// *                                                                                      *
// *   Error checks                                                                       *
// *                                                                                      *
// ****************************************************************************************


    //  Aborts with a readable message if a CUDA runtime call failed.  Every CUDA runtime
    //  function returns a cudaError_t; cudaSuccess means it worked, and cudaGetErrorString
    //  turns any other value into a text such as "out of memory".

static void check_cuda(cudaError_t status, const char* what)
{
 if (status!=cudaSuccess){
    errorLaph(make_strf("GPU contraction of the generalized perambulators: %s failed: %s",
              what,cudaGetErrorString(status)));}
}


    //  Name of a cuBLAS status code.  (cublasGetStatusString exists only in recent cuBLAS
    //  versions, so the common codes are listed here.)

static const char* cublas_status_name(cublasStatus_t status)
{
 switch (status){
    case CUBLAS_STATUS_SUCCESS:          return "CUBLAS_STATUS_SUCCESS";
    case CUBLAS_STATUS_NOT_INITIALIZED:  return "CUBLAS_STATUS_NOT_INITIALIZED";
    case CUBLAS_STATUS_ALLOC_FAILED:     return "CUBLAS_STATUS_ALLOC_FAILED";
    case CUBLAS_STATUS_INVALID_VALUE:    return "CUBLAS_STATUS_INVALID_VALUE";
    case CUBLAS_STATUS_ARCH_MISMATCH:    return "CUBLAS_STATUS_ARCH_MISMATCH";
    case CUBLAS_STATUS_MAPPING_ERROR:    return "CUBLAS_STATUS_MAPPING_ERROR";
    case CUBLAS_STATUS_EXECUTION_FAILED: return "CUBLAS_STATUS_EXECUTION_FAILED";
    case CUBLAS_STATUS_INTERNAL_ERROR:   return "CUBLAS_STATUS_INTERNAL_ERROR";
    case CUBLAS_STATUS_NOT_SUPPORTED:    return "CUBLAS_STATUS_NOT_SUPPORTED";
    default:                             return "unknown cuBLAS status";}
}


    //  Aborts with a readable message if a cuBLAS call failed.

static void check_cublas(cublasStatus_t status, const char* what)
{
 if (status!=CUBLAS_STATUS_SUCCESS){
    errorLaph(make_strf("GPU contraction of the generalized perambulators: %s failed: %s (code %d)",
              what,cublas_status_name(status),int(status)));}
}


    //  Allocates `n` complex numbers of GPU memory.  On failure the message tells how much
    //  was requested and how much the GPU had free (cudaMemGetInfo), since the usual cause
    //  is that QUDA (gauge field, clover term, multigrid setup) already holds most of it.

static dcmplx* device_alloc(size_t n, const char* what)
{
 void* ptr=nullptr;
 cudaError_t status=cudaMalloc(&ptr,n*sizeof(dcmplx));   // cudaMalloc: allocate GPU memory
 if (status!=cudaSuccess){
    size_t freeb=0, totalb=0;
    cudaMemGetInfo(&freeb,&totalb);   // free and total memory of the current GPU (bytes)
    errorLaph(make_strf("GPU contraction of the generalized perambulators: cannot allocate %g GB for %s "
              "(%s); GPU memory free = %g GB of %g GB.  Use more GPUs (smaller local volume) or "
              "fewer insertion times per sink leg.",double(n*sizeof(dcmplx))/1.0e9,what,
              cudaGetErrorString(status),double(freeb)/1.0e9,double(totalb)/1.0e9));}
 return reinterpret_cast<dcmplx*>(ptr);
}


    //  Makes sure that the GPU buffer `buf` holds at least `n` complex numbers: if it is too
    //  small it is freed and allocated again with the new size (its old contents are lost,
    //  which is fine for work buffers).  `cap` is the current capacity.

static void ensure_capacity(dcmplx*& buf, size_t& cap, size_t n, const char* what)
{
 if (n<=cap) return;
 if (buf) cudaFree(buf);   // cudaFree: release GPU memory
 buf=nullptr; cap=0;
 buf=device_alloc(n,what);
 cap=n;
}


    //  cuBLAS uses its own complex type cuDoubleComplex (a struct of two doubles, real then
    //  imaginary), which has the same memory layout as std::complex<double>.  These casts only
    //  change the pointer type; no data are converted.

static inline cuDoubleComplex* cu(dcmplx* p)
{
 return reinterpret_cast<cuDoubleComplex*>(p);
}

static inline const cuDoubleComplex* cu(const dcmplx* p)
{
 return reinterpret_cast<const cuDoubleComplex*>(p);
}


// ****************************************************************************************
// *                                                                                      *
// *   Construction and GPU memory                                                        *
// *                                                                                      *
// ****************************************************************************************


//selects QUDA's GPU for this rank and creates the cuBLAS handle
GpuGenPerambContraction::GpuGenPerambContraction()
         : handle(nullptr), device(-1),
           Fdev(nullptr), Fcap(0), Falldev(nullptr), Fallcap(0), Ddev(nullptr), Dcap(0)
{
     // Which GPU?  In parallel runs QUDA picks the GPU of each rank itself (initQuda(-1)), so
     // this code does not know the ordinal.  The CUDA RUNTIME keeps the "current device" per
     // thread, but QUDA links the runtime statically, so this file may get its own copy of
     // the runtime whose current device is still the default 0.  The CUDA DRIVER (libcuda)
     // exists only once in the process, and QUDA's work made its context current on this
     // thread: cuCtxGetCurrent returns that context and cuCtxGetDevice its GPU.  The GPU is
     // then identified by its PCI bus id (a hardware address, e.g. "0000:41:00.0"), which
     // cudaDeviceGetByPCIBusId translates into the runtime's ordinal; this is independent of
     // how the driver and the runtime number the devices.
 CUcontext ctx=nullptr;
 CUdevice cudev=0;
 char busid[64];
 bool from_quda=false;
 if ((cuCtxGetCurrent(&ctx)==CUDA_SUCCESS)&&(ctx!=nullptr)
     &&(cuCtxGetDevice(&cudev)==CUDA_SUCCESS)
     &&(cuDeviceGetPCIBusId(busid,int(sizeof(busid)),cudev)==CUDA_SUCCESS)){
    check_cuda(cudaDeviceGetByPCIBusId(&device,busid),"cudaDeviceGetByPCIBusId");
    from_quda=true;}
 else{
       // no current context (QUDA has not touched the GPU on this thread): fall back to the
       // runtime's current device
    check_cuda(cudaGetDevice(&device),"cudaGetDevice");}
 check_cuda(cudaSetDevice(device),"cudaSetDevice");   // all following calls use this GPU

     // the GPU's name, for the log (cudaDeviceProp is a struct with the device's properties)
 cudaDeviceProp prop;
 check_cuda(cudaGetDeviceProperties(&prop,device),"cudaGetDeviceProperties");
 devName=prop.name;
 if (!from_quda){
    printLaph(make_strf("Warning: GPU contraction could not find QUDA's CUDA context; using device %d",device));}

     // cublasCreate initialises cuBLAS on the current GPU and returns a handle that all
     // cuBLAS calls take as their first argument.  By default cuBLAS reads the scalars
     // alpha, beta from HOST memory and uses the default CUDA stream, so its calls are
     // executed in order with cudaMemcpy.
 cublasHandle_t h=nullptr;
 check_cublas(cublasCreate(&h),"cublasCreate");
 handle=h;
}


//frees all GPU memory and destroys the cuBLAS handle (errors are ignored: a destructor must not abort)
GpuGenPerambContraction::~GpuGenPerambContraction()
{
 clearSinkLeg();           // the sink-leg slices and the phase tables
 if (Fdev) cudaFree(Fdev);
 if (Falldev) cudaFree(Falldev);
 if (Ddev) cudaFree(Ddev);
 if (handle) cublasDestroy(handle);
}


//frees the GPU copies of all sink-leg slices and of their phase tables
void GpuGenPerambContraction::clearSinkLeg()
{
 for (map<int,dcmplx*>::iterator it=sinkDev.begin();it!=sinkDev.end();++it){
    cudaFree(it->second);}
 sinkDev.clear(); sinkElems.clear();
     // The phase tables depend only on the slice, not on the sink leg, but they are freed
     // here too: the next sink leg may use other insertion times, and tables kept for slices
     // that are no longer contracted would only take GPU memory (which QUDA also needs).  So
     // the GPU holds the data of the current sink leg only, as setComputationSet prints.  A
     // table is rebuilt at the first contraction of its slice with the next sink leg
     // (setSlicePhases: O(3V N_q) host work and one copy, negligible next to the inversions).
 for (map<int,dcmplx*>::iterator it=phaseDev.begin();it!=phaseDev.end();++it){
    cudaFree(it->second);}
 phaseDev.clear(); phaseElems.clear();
}


//copies the sink-leg slice of global insertion time `tg` to the GPU
void GpuGenPerambContraction::uploadSinkSlice(int tg, const dcmplx* Bs, size_t nelem)
{
 map<int,dcmplx*>::iterator it=sinkDev.find(tg);
 if ((it!=sinkDev.end())&&(sinkElems[tg]!=nelem)){   // old copy of another size: replace it
    cudaFree(it->second);
    sinkDev.erase(it);
    sinkElems.erase(tg);}
 if (sinkDev.count(tg)==0){
    sinkDev[tg]=device_alloc(nelem,"a sink-leg slice");
    sinkElems[tg]=nelem;}
     // cudaMemcpy(destination, source, bytes, direction) copies between host and GPU memory.
     // From ordinary (pageable) host memory to the GPU it may return as soon as the data are
     // in a driver staging buffer, before they have arrived on the GPU: the host array can be
     // reused at once, and later GPU work is ordered after the copy, so the results are right
     // either way.  The synchronisation below waits until the copy has really finished, so
     // that the time measured by the caller is the full copy time.
 check_cuda(cudaMemcpy(sinkDev[tg],Bs,nelem*sizeof(dcmplx),cudaMemcpyHostToDevice),
            "cudaMemcpy of a sink-leg slice to the GPU");
 check_cuda(cudaDeviceSynchronize(),"cudaDeviceSynchronize after the sink-leg copy");
}


//builds the colour-expanded phase table of slice `tg` and copies it to the GPU
void GpuGenPerambContraction::setSlicePhases(int tg, const InsertionMomentumPhases& phases,
                                             const std::vector<int>& spatial_indices)
{
 const int nQ=phases.numMomenta();
 const size_t V=spatial_indices.size();             // sites of the local slice
 const size_t ncs=size_t(FieldNcolor)*V;            // rows of a spin column (3V)
     // host table: column iq holds, at row 3p+c, the phase exp(-i q_iq.x_p) of site p (the
     // same for the 3 colours c), so that cublasZdgmm can multiply a spin column row by row
 vector<dcmplx> table(ncs*size_t(nQ));
 vector<dcmplx> ph(V);
 for (int iq=0;iq<nQ;++iq){
    phases.slicePhases(iq,spatial_indices,ph.data());   // ph[p] = exp(-i q_iq.x_p)
    dcmplx* col=table.data()+size_t(iq)*ncs;
    for (size_t p=0;p<V;++p){
       for (int c=0;c<FieldNcolor;++c){
          col[size_t(FieldNcolor)*p+c]=ph[p];}}}

 map<int,dcmplx*>::iterator it=phaseDev.find(tg);
 if (it!=phaseDev.end()){        // replace an earlier table of this slice
    cudaFree(it->second);
    phaseDev.erase(it);
    phaseElems.erase(tg);}
 phaseDev[tg]=device_alloc(table.size(),"a phase table");
 phaseElems[tg]=table.size();
 check_cuda(cudaMemcpy(phaseDev[tg],table.data(),table.size()*sizeof(dcmplx),cudaMemcpyHostToDevice),
            "cudaMemcpy of a phase table to the GPU");
     // wait until the copy has finished (see uploadSinkSlice); `table` is freed on return,
     // which is safe anyway, since cudaMemcpy has already read it
 check_cuda(cudaDeviceSynchronize(),"cudaDeviceSynchronize after the phase-table copy");
}


//returns the GPU memory (bytes) held by the sink-leg slices and the phase tables
double GpuGenPerambContraction::residentBytes() const
{
 double bytes=0.0;
 for (map<int,size_t>::const_iterator it=sinkElems.begin();it!=sinkElems.end();++it){
    bytes+=double(it->second)*sizeof(dcmplx);}
 for (map<int,size_t>::const_iterator it=phaseElems.begin();it!=phaseElems.end();++it){
    bytes+=double(it->second)*sizeof(dcmplx);}
 return bytes;
}


//returns the GPU work-buffer memory (bytes) for chunks of nb solutions and nQc momenta
double GpuGenPerambContraction::workBytes(int V, int Na, int nb, int nQc)
{
 double ncs=double(FieldNcolor)*double(V);          // 3V
 double N=double(FieldNspin)*double(nb);            // 4nb columns per momentum
 double M=double(FieldNspin)*double(Na);            // 4Na rows of D
     // F, plus per momentum: one phase-multiplied copy of F and one block of D
 return sizeof(dcmplx)*(ncs*N + double(nQc)*(ncs*N + M*N));
}


//number of momenta per zgemm such that the GPU work buffers fit in maxbytes
int GpuGenPerambContraction::momentumChunk(int V, int Na, int nb, int nQ, size_t maxbytes)
{
 double perq=workBytes(V,Na,nb,1)-workBytes(V,Na,nb,0);   // bytes added by one more momentum
 double fixed=workBytes(V,Na,nb,0);                         // the copy of F itself
 double nfit=std::floor((double(maxbytes)-fixed)/perq);
 if (nfit<1.0) return 1;                     // at least one momentum per zgemm
 if (nfit>=double(nQ)) return nQ;            // all momenta in one zgemm
 return int(nfit);
}


// ****************************************************************************************
// *                                                                                      *
// *   Contraction                                                                        *
// *                                                                                      *
// ****************************************************************************************


//contracts one chunk of source-leg solutions with the sink leg on slice tg, for all momenta and G's
void GpuGenPerambContraction::contract(int tg, int Na, const dcmplx* Fs, int nb, int V,
                                       int nQ, int nQc, const std::vector<SpinMatrixEntries>& PG,
                                       dcmplx* out, ContractionTimers* timers)
{
 map<int,dcmplx*>::const_iterator bt=sinkDev.find(tg);
 map<int,dcmplx*>::const_iterator pt=phaseDev.find(tg);
 if ((bt==sinkDev.end())||(pt==phaseDev.end())){
    errorLaph(make_strf("GpuGenPerambContraction::contract: the sink leg or the phases of time %d are not on the GPU",tg));}
 const size_t ncs=size_t(FieldNcolor)*size_t(V);   // inner dimension 3V (sites and colours)
 const int M=FieldNspin*Na;                         // rows of D: (a, s') -> 4a+s'
 const int N=FieldNspin*nb;                         // columns of D per momentum: (b, s) -> 4b+s
 const size_t blk=size_t(Na)*size_t(nb);            // one output block (g, iq): Na x nb
 if ((sinkElems.at(tg)!=ncs*size_t(M))||(phaseElems.at(tg)!=ncs*size_t(nQ))){
    errorLaph("GpuGenPerambContraction::contract: sizes do not match the data on the GPU");}
 nQc=std::max(1,std::min(nQc,nQ));

 ensure_capacity(Fdev,Fcap,ncs*size_t(N),"the source-leg chunk");
 ensure_capacity(Falldev,Fallcap,ncs*size_t(N)*size_t(nQc),"the phase-multiplied source leg");
 ensure_capacity(Ddev,Dcap,size_t(M)*size_t(N)*size_t(nQc),"the spin-resolved products D");
 hostD.resize(size_t(M)*size_t(N)*size_t(nQc));

     // one StopWatch per part: each start()/stop() pair ADDS its interval to the total.  cuBLAS
     // calls only queue work on the GPU and return at once, and a copy from pageable host
     // memory to the GPU may return before it has finished (see uploadSinkSlice), so
     // cudaDeviceSynchronize (wait until the GPU has finished everything queued) is called
     // before a GPU part's watch is stopped.  (A copy from the GPU to pageable host memory
     // returns only when the data are on the host, so it needs no synchronisation.)
 StopWatch transferwatch, phasewatch, zgemmwatch, projwatch;
 transferwatch.reset(); phasewatch.reset(); zgemmwatch.reset(); projwatch.reset();
 double flops=0.0;

     // (1) the source-leg chunk to the GPU (the only per-chunk host -> GPU copy)
 transferwatch.start();
 check_cuda(cudaMemcpy(Fdev,Fs,ncs*size_t(N)*sizeof(dcmplx),cudaMemcpyHostToDevice),
            "cudaMemcpy of the source leg to the GPU");
 check_cuda(cudaDeviceSynchronize(),"cudaDeviceSynchronize after the source-leg copy");
 transferwatch.stop();

 const cuDoubleComplex zone=make_cuDoubleComplex(1.0,0.0);    // the scalars alpha = 1, beta = 0
 const cuDoubleComplex zzero=make_cuDoubleComplex(0.0,0.0);

 for (int q0=0;q0<nQ;q0+=nQc){
    const int nq=std::min(nQc,nQ-q0);      // momenta q0 .. q0+nq-1 in this zgemm

       // (2) phases: for each momentum, Fall_j = diag(phase_{q0+j}) F.
       //     cublasZdgmm(handle, side, m, n, A, lda, x, incx, C, ldc) computes C = diag(x) A
       //     for side = CUBLAS_SIDE_LEFT: row r of the m x n matrix A is multiplied by x[r].
       //     Here A = F, (3V) x (4nb), and x = column q0+j of the phase table, so that row
       //     3p+c (site p, colour c) is multiplied by exp(-i q.x_p).  The results are written
       //     side by side: Fall_j starts at column j*4nb of the (3V) x (4nb*nq) matrix Fall.
       //     (For q = 0 the phases are exactly 1, so no special case is needed.)
    phasewatch.start();
    for (int j=0;j<nq;++j){
       check_cublas(cublasZdgmm(handle,CUBLAS_SIDE_LEFT,int(ncs),N,
                                cu(Fdev),int(ncs),
                                cu(pt->second+size_t(q0+j)*ncs),1,
                                cu(Falldev+size_t(j)*ncs*size_t(N)),int(ncs)),
                    "cublasZdgmm (phase multiplication)");}
    check_cuda(cudaDeviceSynchronize(),"cudaDeviceSynchronize after the phases");
    phasewatch.stop();

       // (3) ONE matrix product for all nq momenta:
       //       D = B^dag Fall,   (4Na) x (4nb*nq), inner dimension 3V,
       //     cublasZgemm(handle, opA, opB, m, n, k, alpha, A, lda, B, ldb, beta, C, ldc) computes
       //     C = alpha op(A) op(B) + beta C, column-major, with op(A) = A^dag for CUBLAS_OP_C.
       //     Column j*4nb + 4b+s of D belongs to momentum q0+j, so D consists of nq consecutive
       //     (4Na) x (4nb) blocks, each laid out exactly like work_D of the host path.
    zgemmwatch.start();
    check_cublas(cublasZgemm(handle,CUBLAS_OP_C,CUBLAS_OP_N,M,N*nq,int(ncs),
                             &zone,cu(bt->second),int(ncs),
                             cu(Falldev),int(ncs),
                             &zzero,cu(Ddev),M),
                 "cublasZgemm (spin-resolved contraction)");
    check_cuda(cudaDeviceSynchronize(),"cudaDeviceSynchronize after the zgemm");
    zgemmwatch.stop();
    flops+=8.0*double(M)*double(N)*double(nq)*double(ncs);   // complex multiply-add = 8 real flops

       // (4) D back to the host
    transferwatch.start();
    check_cuda(cudaMemcpy(hostD.data(),Ddev,size_t(M)*size_t(N)*size_t(nq)*sizeof(dcmplx),
                          cudaMemcpyDeviceToHost),"cudaMemcpy of D to the host");
    transferwatch.stop();

       // (5) projection onto the spin matrices on the host: block (g, q0+j) of the output
       //     starts at out + (g*nQ + q0+j)*blk
    projwatch.start();
    projectSpinMatrices(hostD.data(),nq,Na,nb,PG,out+size_t(q0)*blk,blk,size_t(nQ)*blk);
    projwatch.stop();}

 if (timers){
    timers->transfer+=transferwatch.getTimeInSeconds();
    timers->phase+=phasewatch.getTimeInSeconds();
    timers->zgemm+=zgemmwatch.getTimeInSeconds();
    timers->project+=projwatch.getTimeInSeconds();
    timers->zgemm_flops+=flops;}
}


// ****************************************************************************************
}
#endif
