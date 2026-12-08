//include local headers
#include "tier5_handlers/gen_perambulator_kernels.h"
#include "tier2_containers/layout_info.h"   // LayoutInfo: lattice extents, MPI layout, even-odd site order
#include "tier1_infrastructure/laph_stdio.h"    // errorLaph, make_strf
#include "tier1_infrastructure/stop_watch.h"    // StopWatch: timing of the contraction parts

//include std headers
#include <algorithm>       // std::sort, std::min, std::fill
#include <cmath>           // std::cos, std::sin

#ifdef ARCH_PARALLEL
#include <mpi.h>           // MPI_Allreduce in allreduceSumInPlace and minMaxOverRanks
#endif

#ifdef _OPENMP
#include <omp.h>           // omp_get_max_threads (the compiler defines _OPENMP when OpenMP is on)
#endif

    // host BLAS: cblas_zgemm (complex double matrix product)
#if defined(USE_GSL_CBLAS)
#include "gsl_cblas.h"
#elif defined(USE_OPENBLAS)
#include "cblas.h"
#endif

using namespace std;

typedef std::complex<double> dcmplx;
typedef std::complex<float>  fcmplx;

namespace LaphEnv {


// ****************************************************************************************
// *                                                                                      *
// *   Momenta of the current                                                             *
// *                                                                                      *
// ****************************************************************************************


//returns all integer momenta n with n^2 <= momsq_max, ordered by n^2 then lexicographically;
//aborts if momsq_max < 0 or if two momenta would be the same on the periodic lattice
std::vector<Momentum> insertionMomentumList(int momsq_max)
{
 if (momsq_max<0){
    errorLaph(make_strf("Invalid maximum insertion momentum squared %d: it must be >= 0",momsq_max));}

     // nmax = floor(sqrt(momsq_max)), computed with integers only (no rounding issue):
     // the largest n with n*n <= momsq_max, i.e. the largest possible momentum component
 int nmax=0;
 while ((nmax+1)*(nmax+1)<=momsq_max) ++nmax;

     // Aliasing: exp(-2 pi i n X / L) does not change if n -> n + L, so n_i and n_i - L_i
     // are the same momentum.  Two components in [-nmax, nmax] differ by L_i only if
     // 2*nmax >= L_i: forbid that, so that all momenta of the list are distinct.
     // LayoutInfo::getLattExtents() is the vector (Lx, Ly, Lz, Lt) of the global lattice.
 const vector<int>& extents=LayoutInfo::getLattExtents();
 if (extents.size()<3){
    errorLaph("insertionMomentumList: the lattice layout (LayoutInfo) is not initialised");}
 const char dirname[3]={'x','y','z'};
 for (int k=0;k<3;++k){
    if (2*nmax>=extents[k]){
       errorLaph(make_strf("Maximum insertion momentum squared %d is too large for the lattice: components up to "
                 "%d would alias (n and n-L give the same phase) in direction %c of extent %d; need 2*%d < %d",
                 momsq_max,nmax,dirname[k],extents[k],nmax,extents[k]));}}

     // all integer vectors in the cube [-nmax,nmax]^3 inside the sphere n^2 <= momsq_max
 vector<Momentum> moms;
 for (int nx=-nmax;nx<=nmax;++nx)
 for (int ny=-nmax;ny<=nmax;++ny)
 for (int nz=-nmax;nz<=nmax;++nz){
    if (nx*nx+ny*ny+nz*nz<=momsq_max){
       moms.push_back(Momentum(nx,ny,nz));}}

     // canonical order: increasing n^2, then the lexicographic order (x, then y, then z) of
     // Momentum::operator< (momenta.h).  std::sort takes a "less than" function, here a
     // lambda (an unnamed inline function); the order is total, so the result is unique.
 std::sort(moms.begin(),moms.end(),[](const Momentum& a, const Momentum& b){
              int a2=a.x*a.x+a.y*a.y+a.z*a.z;
              int b2=b.x*b.x+b.y*b.y+b.z*b.z;
              if (a2!=b2) return a2<b2;
              return a<b;});
 return moms;
}


// ****************************************************************************************
// *                                                                                      *
// *   Time-slice access                                                                  *
// *                                                                                      *
// ****************************************************************************************


    //  Even-odd layout of a local LattField: sites of parity p occupy the block
    //  [p*loc_npsites, (p+1)*loc_npsites), and within the local time slice tloc
    //  the sites of each parity are contiguous.  This returns the two contiguous
    //  ranges [start1,start1+n1) and [start2,start2+n2) of time slice tloc
    //  (same arithmetic as in make_source and getTimeSlicedInnerProducts).
    //  (Moved unchanged from perambulator_handler.cc, where it was "time_slice_site_ranges".)

//computes the two contiguous (one per parity) site ranges of the local time slice `tloc`
void timeSliceSiteRanges(int tloc, int& start1, int& n1, int& start2, int& n2)
{
 int loc_nsites=LayoutInfo::getRankLatticeNumSites();
 int loc_npsites=loc_nsites/2;
 int start_parity=LayoutInfo::getMyStartParity();
 int tstride=LayoutInfo::getRankLattExtents()[0]*LayoutInfo::getRankLattExtents()[1]
            *LayoutInfo::getRankLattExtents()[2];
 int parshift=loc_npsites*((start_parity+tloc)%2);
 start1=((tstride*tloc)/2) + parshift;
 int stop1=((1+tstride*(tloc+1))/2) + parshift;
 n1=stop1-start1;
 parshift=loc_npsites*((start_parity+1+tloc)%2);
 start2=((1+tstride*tloc)/2) + parshift;
 int stop2=((tstride*(tloc+1))/2) + parshift;
 n2=stop2-start2;
}


    //  Copies "nsites" consecutive sites of a ColorSpinVector field, beginning at storage
    //  site "start", to the extraction positions p0, p0+1, ... of a spin-split slice
    //  (column length ncs = 3V).  T is std::complex<double> or std::complex<float>: the
    //  template lets the same code read either precision (converted to double on output).

template <typename T>
static void copy_sites_spin_split(dcmplx* out, size_t ncs, const T* z, int start, int nsites, size_t p0)
{
 const int nsc=FieldNspin*FieldNcolor;     // 12 complex numbers per site, ordered [spin][color]
 for (int k=0;k<nsites;++k){
    const T* site=z+size_t(start+k)*nsc;    // the 12 numbers of this site
    size_t p=p0+size_t(k);                  // its position in the extraction order
    for (int s=0;s<FieldNspin;++s){
       dcmplx* o=out+size_t(s)*ncs+p*FieldNcolor;   // column s, rows 3p .. 3p+2
       for (int c=0;c<FieldNcolor;++c){
          o[c]=dcmplx(site[s*FieldNcolor+c].real(),site[s*FieldNcolor+c].imag());}}}
}


//copies the local time slice `tloc` of the color-spin `field` into `out`, spin-split, in double precision
void extractTimeSliceSpinSplit(dcmplx* out, const LattField& field, int tloc)
{
 if (int(field.elemsPerSite())!=FieldNspin*FieldNcolor){
    errorLaph("extractTimeSliceSpinSplit requires a ColorSpinVector field (12 complex numbers per site)");}
 int start1,n1,start2,n2;
 timeSliceSiteRanges(tloc,start1,n1,start2,n2);
 size_t V=size_t(n1)+size_t(n2);          // sites of the local slice
 size_t ncs=size_t(FieldNcolor)*V;        // length of one spin column (3V)
     // bytesPerWord() is the size of one complex number of the field: it tells the precision
 if (field.bytesPerWord()==sizeof(dcmplx)){
    const dcmplx* z=reinterpret_cast<const dcmplx*>(field.getDataConstPtr());
    copy_sites_spin_split(out,ncs,z,start1,n1,0);
    copy_sites_spin_split(out,ncs,z,start2,n2,size_t(n1));}
 else{
    const fcmplx* z=reinterpret_cast<const fcmplx*>(field.getDataConstPtr());
    copy_sites_spin_split(out,ncs,z,start1,n1,0);
    copy_sites_spin_split(out,ncs,z,start2,n2,size_t(n1));}
}


// ****************************************************************************************
// *                                                                                      *
// *   Momentum phases                                                                    *
// *                                                                                      *
// ****************************************************************************************


    //  Fills table[x] = exp(-2 pi i n G / L), G = offset + x the GLOBAL coordinate, for the
    //  "nloc" local coordinate values x of one direction.  n*G is reduced modulo L with
    //  integers first, so that the angle is in [0, 2 pi) and n = 0 gives exactly 1
    //  (same phase as makeMomentumPhaseField in field_ops.cc, which uses cos - i sin).

static void fill_direction_phases(dcmplx* table, int n, int nloc, int offset, int L)
{
 const double twopi=6.2831853071795864770;
 for (int x=0;x<nloc;++x){
    long long m=(static_cast<long long>(n)*static_cast<long long>(offset+x))%L;   // in (-L, L)
    if (m<0) m+=L;                                                                  // now in [0, L)
    double angle=twopi*double(m)/double(L);
    table[x]=dcmplx(std::cos(angle),-std::sin(angle));}
}


//builds the storage-position table and the per-direction phase tables of this rank
InsertionMomentumPhases::InsertionMomentumPhases(const std::vector<Momentum>& momenta)
          : moms(momenta)
{
 const vector<int>& rext=LayoutInfo::getRankLattExtents();   // local extents (x,y,z,t)
 const vector<int>& gext=LayoutInfo::getLattExtents();       // global extents
 const vector<int>& cc=LayoutInfo::getMyCommCoords();        // position of this rank in the rank grid
 locNx=rext[0]; locNy=rext[1]; locNz=rext[2];
 int nsites=LayoutInfo::getRankLatticeNumSites();

     // (1) Which site is stored at which even-odd position.  "lexico" holds, at the
     //     lexicographic position of each site, the site's own lexicographic index; the
     //     layout routine lexico_to_evenodd moves every entry (sizeof(int) bytes per site)
     //     to the even-odd storage position of its site, exactly as it does for the data
     //     of a field.  Afterwards eoToLexico[position] = lexicographic index of the site
     //     stored at that position.
 vector<int> lexico(nsites);
 for (int i=0;i<nsites;++i) lexico[i]=i;
 eoToLexico.assign(nsites,-1);
 LayoutInfo::lexico_to_evenodd(reinterpret_cast<char*>(eoToLexico.data()),
                               reinterpret_cast<const char*>(lexico.data()),int(sizeof(int)));

     // (2) per-direction phases of every momentum, for the global coordinates of this rank
 int nq=moms.size();
 ex.resize(size_t(nq)*locNx);
 ey.resize(size_t(nq)*locNy);
 ez.resize(size_t(nq)*locNz);
 for (int iq=0;iq<nq;++iq){
    fill_direction_phases(ex.data()+size_t(iq)*locNx,moms[iq].x,locNx,cc[0]*locNx,gext[0]);
    fill_direction_phases(ey.data()+size_t(iq)*locNy,moms[iq].y,locNy,cc[1]*locNy,gext[1]);
    fill_direction_phases(ez.data()+size_t(iq)*locNz,moms[iq].z,locNz,cc[2]*locNz,gext[2]);}
}


//returns the local spatial lexicographic index of the site at each extraction position of slice `tloc`
std::vector<int> InsertionMomentumPhases::sliceSpatialIndices(int tloc) const
{
 int start1,n1,start2,n2;
 timeSliceSiteRanges(tloc,start1,n1,start2,n2);   // the same ranges as extractTimeSliceSpinSplit
 int tstride=locNx*locNy*locNz;                    // sites per local time slice
 vector<int> sidx;
 sidx.reserve(size_t(n1)+size_t(n2));
 for (int k=0;k<n1;++k) sidx.push_back(eoToLexico[start1+k]);
 for (int k=0;k<n2;++k) sidx.push_back(eoToLexico[start2+k]);
     // lexicographic index = spatial index + tstride * t: check that every site really is on
     // slice tloc (a safeguard: it fails only if the layout routines ever disagree), then
     // keep the spatial part
 for (size_t p=0;p<sidx.size();++p){
    if (sidx[p]/tstride!=tloc){
       errorLaph("InsertionMomentumPhases::sliceSpatialIndices: inconsistent even-odd layout");}
    sidx[p]%=tstride;}
 return sidx;
}


//fills ph[p] = exp(-i q_iq . x_p) for the sites with the given spatial indices
void InsertionMomentumPhases::slicePhases(int iq, const std::vector<int>& spatial_indices, dcmplx* ph) const
{
 const dcmplx* px=ex.data()+size_t(iq)*locNx;
 const dcmplx* py=ey.data()+size_t(iq)*locNy;
 const dcmplx* pz=ez.data()+size_t(iq)*locNz;
 for (size_t p=0;p<spatial_indices.size();++p){
    int s=spatial_indices[p];         // s = x + locNx*(y + locNy*z)
    int x=s%locNx;
    int y=(s/locNx)%locNy;
    int z=s/(locNx*locNy);
    ph[p]=px[x]*py[y]*pz[z];}         // exp(-i(qx X + qy Y + qz Z)) factorises
}


// ****************************************************************************************
// *                                                                                      *
// *   Contraction                                                                        *
// *                                                                                      *
// ****************************************************************************************


//keeps the entries of the row-major 4x4 matrix `m` that are not exactly zero
SpinMatrixEntries::SpinMatrixEntries(const std::vector<std::complex<double>>& m)
{
 if (m.size()!=16){
    errorLaph("SpinMatrixEntries requires a 4x4 matrix (16 entries)");}
 for (int r=0;r<4;++r)
 for (int c=0;c<4;++c){
    if (m[4*r+c]!=dcmplx(0.0,0.0)){
       row.push_back(r); col.push_back(c); val.push_back(m[4*r+c]);}}
}


//projects nq spin-resolved blocks D onto the spin matrices PG (output blocks overwritten)
void projectSpinMatrices(const dcmplx* D, int nq, int Na, int nb,
                         const std::vector<SpinMatrixEntries>& PG,
                         dcmplx* out, size_t qstride, size_t gstride)
{
 const int nG=PG.size();
 const size_t M=size_t(FieldNspin)*size_t(Na);     // rows of each D block: (a, s') -> 4a+s'
 const size_t dblk=M*size_t(FieldNspin)*size_t(nb); // complex numbers of one D block
 const dcmplx zzero(0.0,0.0);
 const int ntasks=nq*nG;                            // one task = one output block (j, g)

     // "#pragma omp parallel for" splits the iterations of the next loop among the OpenMP
     // threads (if OpenMP is enabled at compile time; otherwise the pragma is ignored and the
     // loop runs serially).  Each task writes only its own output block, so no two threads
     // write the same memory, and D, PG are only read.  schedule(static): equal shares,
     // fixed in advance (all tasks cost the same).
#pragma omp parallel for schedule(static)
 for (int task=0;task<ntasks;++task){
    const int j=task/nG;                            // momentum block of D
    const int g=task%nG;                            // spin matrix
    const SpinMatrixEntries& E=PG[g];
    const dcmplx* Dj=D+size_t(j)*dblk;
    dcmplx* C=out+size_t(g)*gstride+size_t(j)*qstride;   // block (g, j), column-major Na x nb
    for (int b=0;b<nb;++b){
       dcmplx* Ccol=C+size_t(b)*Na;
       std::fill(Ccol,Ccol+Na,zzero);
       for (size_t e=0;e<E.val.size();++e){
          const dcmplx v=E.val[e];
             // D column 4b+s (s = E.col[e]), starting at row s' = E.row[e]; rows 4a+s'
          const dcmplx* Dc=Dj+M*size_t(FieldNspin*b+E.col[e])+size_t(E.row[e]);
          for (int a=0;a<Na;++a){
             Ccol[a]+=v*Dc[size_t(FieldNspin)*a];}}}}
}


//contracts the sink leg Bs with the source-leg batch Fs on one local slice, for all momenta and spin matrices
void contractTimeSliceAllMomenta(const dcmplx* Bs, int Na, const dcmplx* Fs, int nb, int V,
                                 const InsertionMomentumPhases& phases,
                                 const std::vector<int>& spatial_indices,
                                 const std::vector<SpinMatrixEntries>& PG,
                                 dcmplx* out,
                                 std::vector<dcmplx>& work_F,
                                 std::vector<dcmplx>& work_D,
                                 std::vector<dcmplx>& work_ph,
                                 ContractionTimers* timers)
{
 if (int(spatial_indices.size())!=V){
    errorLaph("contractTimeSliceAllMomenta: the spatial indices do not match the slice size");}
 const int nQ=phases.numMomenta();
 const size_t ncs=size_t(FieldNcolor)*size_t(V);  // length of one spin column (3V): inner dimension
 const int M=FieldNspin*Na;                        // rows of D: (a, s') -> 4a+s'
 const int N=FieldNspin*nb;                        // columns of D: (b, s) -> 4b+s
 const size_t blk=size_t(Na)*size_t(nb);           // one output block (g, iq): Na x nb
 const dcmplx zone(1.0,0.0);
 const dcmplx zzero(0.0,0.0);
 work_D.resize(size_t(M)*size_t(N));
 work_ph.resize(size_t(V));

     // one StopWatch per part: each start()/stop() pair ADDS its interval to the watch's
     // total, so a watch collects its part over all momenta and is read once at the end
 StopWatch phasewatch, zgemmwatch, projwatch;
 phasewatch.reset(); zgemmwatch.reset(); projwatch.reset();

 for (int iq=0;iq<nQ;++iq){

       // (1) source leg times the phase: Fq(x) = exp(-i q.x) F(x).  The phase multiplies
       //     the side that is NOT complex conjugated in B^dag F, so it enters as exp(-i q.x)
       //     itself.  For q = 0 the phase is exactly 1 and Fs is used directly.
    phasewatch.start();
    const dcmplx* Fuse=Fs;
    if (!phases.isZeroMomentum(iq)){
       work_F.resize(ncs*size_t(N));
       phases.slicePhases(iq,spatial_indices,work_ph.data());
          // the N columns are independent (each reads its own column of Fs and writes its
          // own column of work_F), so they are shared among the OpenMP threads
#pragma omp parallel for schedule(static)
       for (int col=0;col<N;++col){                        // each column = one spin of one solution
          const dcmplx* f=Fs+size_t(col)*ncs;
          dcmplx* w=work_F.data()+size_t(col)*ncs;
          for (int p=0;p<V;++p){                           // sites, in extraction order
             const dcmplx ph=work_ph[p];
             for (int c=0;c<FieldNcolor;++c){              // the phase is the same for the 3 colors
                w[FieldNcolor*p+c]=ph*f[FieldNcolor*p+c];}}}
       Fuse=work_F.data();}
    phasewatch.stop();

       // (2) spin-resolved contraction, ONE matrix product:
       //       D = Bs^dag Fq,  (4Na) x (4nb), inner dimension 3V (sites and colors),
       //       D[4a+s', 4b+s] = sum_{x,c} conj(B_a(x)_{s',c}) exp(-i q.x) F_b(x)_{s,c}.
       //     cblas_zgemm(order, transA, transB, M, N, K, alpha, A, lda, B, ldb, beta, C, ldc)
       //     computes C = alpha op(A) op(B) + beta C; here op(A) = A^dag (CblasConjTrans),
       //     all matrices column-major with leading dimension = column length.
    zgemmwatch.start();
    cblas_zgemm(CblasColMajor,CblasConjTrans,CblasNoTrans,M,N,int(ncs),
                (const void*)(&zone),(const void*)(Bs),int(ncs),
                (const void*)(Fuse),int(ncs),(const void*)(&zzero),
                (void*)(work_D.data()),M);
    zgemmwatch.stop();

       // (3) projection onto the spin matrices: C_g[a,b] = sum_{s',s} M_g[s',s] D[4a+s', 4b+s],
       //     using only the non-zero entries of M_g (4 for each of the 16 Dirac matrices);
       //     the block (g, iq) starts at out + (g*nQ + iq)*blk
    projwatch.start();
    projectSpinMatrices(work_D.data(),1,Na,nb,PG,out+size_t(iq)*blk,blk,size_t(nQ)*blk);
    projwatch.stop();}

 if (timers){
    timers->phase+=phasewatch.getTimeInSeconds();
    timers->zgemm+=zgemmwatch.getTimeInSeconds();
    timers->project+=projwatch.getTimeInSeconds();
       // a complex multiply-add is 8 real flops: 8*M*N*K per zgemm, one zgemm per momentum
    timers->zgemm_flops+=8.0*double(M)*double(N)*double(ncs)*double(nQ);}
}


//builds the record rec[iq*nev + n] = scale * eps_{a'} * C_iq[(a'-1)*nev + n, b] for sink spin `snkspin`
void assembleGenPerambRecord(const dcmplx* Cg, size_t qstride, int nQ, int nev,
                             int b, int snkspin, double scale, std::vector<dcmplx>& rec)
{
 if ((snkspin<1)||(snkspin>4)){
    errorLaph("assembleGenPerambRecord: invalid sink spin");}
     // gamma_5 = [[0,1],[1,0]] (Dirac-Pauli) swaps the spin pairs 1<->3 and 2<->4, and
     // gamma_4 = diag(1,1,-1,-1) gives the sign eps of the partner spin a'
 int partner=(snkspin<=2)?(snkspin+2):(snkspin-2);   // a'
 double eps=(partner<=2)?1.0:-1.0;                    // gamma_4 sign of a'
 const size_t Na=size_t(FieldNspin)*size_t(nev);      // sink-leg columns a = (s'-1)*nev + n
 rec.resize(size_t(nQ)*size_t(nev));
 for (int iq=0;iq<nQ;++iq){
    const dcmplx* C=Cg+size_t(iq)*qstride+size_t(b)*Na+size_t(partner-1)*size_t(nev);
    dcmplx* r=rec.data()+size_t(iq)*size_t(nev);
    for (int n=0;n<nev;++n){
       r[n]=(scale*eps)*C[n];}}
}


//sums `data` (n complex numbers) over all MPI ranks, in place, in pieces that fit an int count
void allreduceSumInPlace(dcmplx* data, size_t n)
{
#ifdef ARCH_PARALLEL
 const size_t maxpiece=size_t(1)<<28;     // complex numbers per MPI call: 2^29 doubles < 2^31
 for (size_t start=0;start<n;start+=maxpiece){
    size_t cnt=std::min(maxpiece,n-start);
       // a complex<double> is two doubles (real, imaginary), so it is summed as 2*cnt doubles
    int status=MPI_Allreduce(MPI_IN_PLACE,reinterpret_cast<double*>(data+start),2*int(cnt),
                             MPI_DOUBLE,MPI_SUM,MPI_COMM_WORLD);
    if (status!=MPI_SUCCESS){
       errorLaph("MPI_Allreduce failed in allreduceSumInPlace (generalized perambulator contraction)");}}
#else
 (void)data; (void)n;    // serial build: one rank, nothing to sum
#endif
}


//returns in vmin, vmax the minimum and maximum of `value` over all MPI ranks
void minMaxOverRanks(double value, double& vmin, double& vmax)
{
#ifdef ARCH_PARALLEL
     // MPI_Allreduce with MPI_MIN (MPI_MAX) gives every rank the smallest (largest) of the
     // values sent by all ranks
 int status1=MPI_Allreduce(&value,&vmin,1,MPI_DOUBLE,MPI_MIN,MPI_COMM_WORLD);
 int status2=MPI_Allreduce(&value,&vmax,1,MPI_DOUBLE,MPI_MAX,MPI_COMM_WORLD);
 if ((status1!=MPI_SUCCESS)||(status2!=MPI_SUCCESS)){
    errorLaph("MPI_Allreduce failed in minMaxOverRanks");}
#else
 vmin=value; vmax=value;  // serial build: one rank
#endif
}


//describes the host threading (OpenMP threads, and the OpenBLAS threads if known)
std::string hostThreadingInfo()
{
 string info;
#ifdef _OPENMP
 info=make_strf("OpenMP max threads per rank = %d",omp_get_max_threads());
#else
 info="OpenMP not enabled at compile time";
#endif
     // OPENBLAS_VERSION is defined by OpenBLAS's own cblas.h (via openblas_config.h); other
     // CBLAS libraries built with HOSTCBLAS=OPENBLAS (e.g. Cray libsci) do not define it and
     // do not have openblas_get_num_threads()
#if defined(USE_OPENBLAS) && defined(OPENBLAS_VERSION)
 info+=make_strf(", OpenBLAS threads = %d",openblas_get_num_threads());
#elif defined(USE_GSL_CBLAS)
 info+=", host CBLAS = GSL (single-threaded reference implementation)";
#else
 info+=", host CBLAS thread count unknown";
#endif
 return info;
}


// ****************************************************************************************
}
