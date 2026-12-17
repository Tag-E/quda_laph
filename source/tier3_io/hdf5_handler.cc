#include "tier3_io/hdf5_handler.h"
#include "tier1_infrastructure/laph_stdio.h"    // printLaph, errorLaph, make_strf, make_str
#include "tier1_infrastructure/utils.h"         // isPrimaryRank, comm_broadcast, comm_barrier, broadcastString, comm_size
#include "tier2_containers/layout_info.h"       // the sublattice of this rank, even-odd <-> lexicographic order

    // HDF5's C library.  In a parallel build it must be a parallel HDF5 (built with MPI): then hdf5.h includes mpi.h
    // and declares the MPI-IO driver (H5Pset_fapl_mpio, H5Pset_dxpl_mpio), and H5pubconf.h defines H5_HAVE_PARALLEL.
    // CMake checks it (wiki/Building.md#hdf5); these lines stop a build that bypasses that check.
#include <hdf5.h>
#if defined(ARCH_PARALLEL) && !defined(H5_HAVE_PARALLEL)
#error "A parallel build (ARCH_PARALLEL) needs an HDF5 built with MPI (parallel HDF5): see wiki/Building.md#hdf5"
#endif
#if defined(ARCH_SERIAL) && defined(H5_HAVE_PARALLEL)
#error "A serial build (ARCH_SERIAL) needs a serial HDF5, not one built with MPI: see wiki/Building.md#hdf5"
#endif

#include <algorithm>
#include <bit>             // std::endian
#include <cstdio>          // stderr, std::rename
#include <cstdlib>         // std::abort
#include <cstring>         // std::memcpy
#include <filesystem>      // create_directories, remove
#include <system_error>
#include <unistd.h>        // gethostname, getpid: the tag of a temporary file name

using namespace std;

namespace LaphEnv {

    // The header keeps HDF5's ids as int64_t, so that it need not include hdf5.h (whose parallel version pulls in
    // mpi.h into every file that includes the header): hid_t is a 64-bit signed integer since HDF5 1.10.
static_assert(sizeof(hid_t)==sizeof(int64_t),"HDF5's hid_t must be a 64-bit integer (HDF5 1.10 or later)");

    // The numbers are written from memory without conversion into little-endian file types (as numpy's): the host
    // must be little-endian, as x86-64 and the ARM servers are.
static_assert(std::endian::native==std::endian::little,"quda_laph's HDF5 files assume a little-endian host");


// *************************************************************************************************************
// *                                                                                                           *
// *   Helpers: RAII owner of an HDF5 id, the HDF5 types of the numbers, broadcasts                           *
// *                                                                                                           *
// *************************************************************************************************************

namespace {

  /**
   * @brief Owner of one HDF5 id (a "hid_t"): calls its close function (H5Dclose, H5Sclose, ...) when it goes out of
   *        scope, also when errorLaph throws (in test programs).  Holds -1 for "no object".
   */
class H5Id
{
   hid_t m_id;
   herr_t (*m_close)(hid_t);
 public:
   H5Id() : m_id(-1), m_close(nullptr) {}
   H5Id(hid_t id, herr_t (*closer)(hid_t)) : m_id(id), m_close(closer) {}
   H5Id(H5Id&& other) noexcept : m_id(other.m_id), m_close(other.m_close) {other.m_id=-1;}
   H5Id& operator=(H5Id&& other) noexcept
    {if (this!=&other){reset(); m_id=other.m_id; m_close=other.m_close; other.m_id=-1;} return *this;}
   ~H5Id() {reset();}
   void reset() {if ((m_id>=0)&&(m_close)) m_close(m_id); m_id=-1;}
   hid_t get() const {return m_id;}
   bool valid() const {return m_id>=0;}
   H5Id(const H5Id&) = delete;
   H5Id& operator=(const H5Id&) = delete;
};


  // Switches off HDF5's automatic printing of its error stack, once: some calls are expected to fail (e.g. a test
  // whether an attribute exists), and the failures that matter are reported by HDF5Handler::fail, which prints the
  // stack itself.
void quiet_hdf5_errors()
{
 static bool done=false;
 if (!done){
    H5Eset_auto2(H5E_DEFAULT,nullptr,nullptr);
    done=true;}
}


  // A new copy of the file type of numbers "kind" (see H5Number): the caller owns it.  The complex types are
  // compounds {r, i} of two little-endian IEEE floats, as h5py writes numpy's complex numbers.
H5Id number_type(H5Number kind)
{
 if (kind==H5Number::Float64) return H5Id(H5Tcopy(H5T_IEEE_F64LE),H5Tclose);
 if (kind==H5Number::Int64) return H5Id(H5Tcopy(H5T_STD_I64LE),H5Tclose);
 bool dp=(kind==H5Number::Complex128);
 size_t realbytes=(dp)?8:4;
 H5Id t(H5Tcreate(H5T_COMPOUND,2*realbytes),H5Tclose);
 if (t.valid()){
    H5Tinsert(t.get(),"r",0,(dp)?H5T_IEEE_F64LE:H5T_IEEE_F32LE);
    H5Tinsert(t.get(),"i",realbytes,(dp)?H5T_IEEE_F64LE:H5T_IEEE_F32LE);}
 return t;
}


  // A variable-length UTF-8 string type, as h5py gives to a Python str (h5py.string_dtype()).
H5Id string_type()
{
 H5Id t(H5Tcopy(H5T_C_S1),H5Tclose);
 if (t.valid()){
    H5Tset_size(t.get(),H5T_VARIABLE);
    H5Tset_cset(t.get(),H5T_CSET_UTF8);}
 return t;
}


  // True if "t" is a little-endian IEEE float of "bytes" bytes.
bool is_le_float(hid_t t, size_t bytes)
{
 return (H5Tget_class(t)==H5T_FLOAT)&&(H5Tget_size(t)==bytes)&&(H5Tget_order(t)==H5T_ORDER_LE);
}


  // The H5Number of the HDF5 type "t", or false if it is none of them (another type, or big-endian numbers).
bool kind_of_type(hid_t t, H5Number& kind)
{
 H5T_class_t c=H5Tget_class(t);
 if (c==H5T_FLOAT){
    if (!is_le_float(t,8)) return false;
    kind=H5Number::Float64; return true;}
 if (c==H5T_INTEGER){
    if ((H5Tget_size(t)!=8)||(H5Tget_order(t)!=H5T_ORDER_LE)||(H5Tget_sign(t)!=H5T_SGN_2)) return false;
    kind=H5Number::Int64; return true;}
 if ((c==H5T_COMPOUND)&&(H5Tget_nmembers(t)==2)){
    size_t size=H5Tget_size(t);
    if ((size!=16)&&(size!=8)) return false;
    for (unsigned m=0;m<2;++m){
       char* name=H5Tget_member_name(t,m);
       bool namegood=(name!=nullptr)&&(string(name)==((m==0)?"r":"i"));
       H5free_memory(name);
       H5Id mt(H5Tget_member_type(t,m),H5Tclose);
       if ((!namegood)||(!mt.valid())||(!is_le_float(mt.get(),size/2))
          ||(H5Tget_member_offset(t,m)!=m*(size/2))) return false;}
    kind=(size==16)?H5Number::Complex128:H5Number::Complex64; return true;}
 return false;
}


  // Selects in "space" (of shape "dims", C order) the elements [begin,end) of its flattening, as a union of
  // rectangular blocks.  Each block covers a run of whole sub-arrays of one axis k: the axes before k fixed, axis k
  // a range of indices, the axes after k complete.  Going from the coarsest axis that "b" is aligned to, a range of
  // a d-axis array needs at most 2d-1 such blocks (a head that climbs to coarser axes, a tail that descends).  HDF5
  // maps the buffer onto a selection in increasing order of the file position, which for these blocks is the order
  // of the flat indices.  Returns the HDF5 status (negative on failure).
herr_t select_flat_range(hid_t space, const vector<hsize_t>& dims, uint64_t begin, uint64_t end)
{
 const size_t n=dims.size();
 vector<uint64_t> stride(n,1);                       // stride[k] = number of elements of one index of axis k
 for (size_t k=n-1;k>0;--k) stride[k-1]=stride[k]*dims[k];
 bool first=true;
 uint64_t b=begin;
 while (b<end){
    size_t k=0;
    while ((k<n-1)&&(((b%stride[k])!=0)||(b+stride[k]>end))) ++k;   // the coarsest axis "b" is aligned to
    uint64_t idx=(b/stride[k])%dims[k];
    uint64_t c=std::min<uint64_t>(dims[k]-idx,(end-b)/stride[k]);   // whole indices of axis k, without wrapping
    vector<hsize_t> off(n), cnt(n);
    for (size_t j=0;j<n;++j){
       if (j<k){off[j]=(b/stride[j])%dims[j]; cnt[j]=1;}
       else if (j==k){off[j]=idx; cnt[j]=c;}
       else {off[j]=0; cnt[j]=dims[j];}}
    herr_t status=H5Sselect_hyperslab(space,(first)?H5S_SELECT_SET:H5S_SELECT_OR,off.data(),nullptr,cnt.data(),nullptr);
    if (status<0) return status;
    first=false;
    b+=c*stride[k];}
 return 0;
}


  // In a parallel build, the same value on all ranks as on the primary rank (comm_broadcast is QUDA's broadcast).
template <typename T>
void broadcast_value([[maybe_unused]] T& value)
{
#ifdef ARCH_PARALLEL
 comm_broadcast(&value,sizeof(T),0);
#endif
}

void broadcast_u64_vector([[maybe_unused]] vector<uint64_t>& v)
{
#ifdef ARCH_PARALLEL
 uint64_t n=v.size();
 comm_broadcast(&n,sizeof(n),0);
 v.resize(n);
 if (n>0) comm_broadcast(v.data(),n*sizeof(uint64_t),0);
#endif
}

void broadcast_bytes([[maybe_unused]] void* data, [[maybe_unused]] size_t nbytes)
{
#ifdef ARCH_PARALLEL
 if (nbytes>0) comm_broadcast(data,nbytes,0);
#endif
}

bool parallel_with_several_ranks()
{
#ifdef ARCH_PARALLEL
 return comm_size()>1;
#else
 return false;
#endif
}

}   // end of the anonymous namespace



size_t h5NumberBytes(H5Number kind)
{
 return (kind==H5Number::Complex128)?16:8;
}

std::string h5NumberName(H5Number kind)
{
 switch (kind){
    case H5Number::Float64:    return "float64";
    case H5Number::Int64:      return "int64";
    case H5Number::Complex128: return "complex128";
    case H5Number::Complex64:  return "complex64";}
 return "?";
}

uint64_t H5Block::numElements() const
{
 uint64_t n=1;
 for (uint64_t c : count) n*=c;
 return n;
}


// *************************************************************************************************************
// *                                                                                                           *
// *   Opening and closing                                                                                     *
// *                                                                                                           *
// *************************************************************************************************************

HDF5Handler::HDF5Handler()
   : m_file(-1), m_sharing(Sharing::Primary), m_open(false), m_does_io(false), m_last_collective(false) {}


HDF5Handler::HDF5Handler(const std::string& filename, Mode mode, Sharing sharing)
   : m_file(-1), m_sharing(sharing), m_open(false), m_does_io(false), m_last_collective(false)
{
 open(filename,mode,sharing);
}


HDF5Handler::~HDF5Handler()
{
 close();
}


void HDF5Handler::open(const std::string& filename, Mode mode, Sharing sharing)
{
 close();
 quiet_hdf5_errors();
 m_filename=filename;
 m_sharing=sharing;
 m_open=true;
 m_does_io=(sharing!=Sharing::Primary)||isPrimaryRank();
 if (!m_does_io) return;

    // file access properties: the driver, the collective metadata, the alignment
 H5Id fapl(H5Pcreate(H5P_FILE_ACCESS),H5Pclose);
 check(fapl.get(),"create the file access properties");
#ifdef ARCH_PARALLEL
 if (sharing==Sharing::Collective){
       // all ranks open the file through MPI-IO; the structure of the file (its metadata) is read by one rank and
       // broadcast, and written collectively, instead of by every rank on its own
    check(H5Pset_fapl_mpio(fapl.get(),MPI_COMM_WORLD,MPI_INFO_NULL),"select the MPI-IO driver");
    check(H5Pset_all_coll_metadata_ops(fapl.get(),true),"set collective metadata reads");
    check(H5Pset_coll_metadata_write(fapl.get(),true),"set collective metadata writes");}
#endif
 if (mode!=Mode::ReadOnly){
       // objects of 1 MiB or more start on a 1 MiB boundary of the file (the block size of parallel file systems)
    check(H5Pset_alignment(fapl.get(),hsize_t(1)<<20,hsize_t(1)<<20),"set the alignment");}

#ifdef ARCH_PARALLEL
 if (sharing==Sharing::Collective){
       // Wait for all ranks before the file is opened: a Primary handler of the primary rank may just have
       // created or changed this file (e.g. step 1 of the writers: attributes and an empty dataset).  Without the
       // barrier, another rank could open the file while it is still being written, or before it exists.  The
       // collective open of MPI-IO synchronises the ranks in practice, but the MPI standard does not promise it.
    comm_barrier();}
#endif
 hid_t file=-1;
 if (mode==Mode::Create){
    file=H5Fcreate(filename.c_str(),H5F_ACC_TRUNC,H5P_DEFAULT,fapl.get());
    check(file,"create the file");}
 else{
    file=H5Fopen(filename.c_str(),(mode==Mode::ReadWrite)?H5F_ACC_RDWR:H5F_ACC_RDONLY,fapl.get());
    check(file,"open the file (does it exist, and is it an HDF5 file?)");}
 m_file=file;
}


void HDF5Handler::close()
{
    // a file open collectively in a parallel build (false in a serial build): its close ends with a barrier
 const bool sync=m_open&&collective_parallel();
 if (m_open&&m_does_io&&(m_file>=0)){
    herr_t status=H5Fclose(m_file);
    m_file=-1;
    check(status,"close the file");}
 if (sync){
       // Wait until every rank has closed the file, i.e. handed all its writes to the file system, before any
       // rank goes on: the primary rank may next open the file alone (a Primary handler, e.g. to write the
       // completeness attributes) or rename it (commitTemporary), and must then find the writes of all ranks.
       // The collective close of MPI-IO synchronises the ranks in practice, but the MPI standard does not
       // promise it.
    comm_barrier();}
 m_file=-1;
 m_open=false;
 m_does_io=false;
 m_filename.clear();
}


void HDF5Handler::flush()
{
 check_open("flush");
 if (!m_does_io) return;
 check(H5Fflush(m_file,H5F_SCOPE_GLOBAL),"flush the file");
}


// *************************************************************************************************************
// *                                                                                                           *
// *   Checks and errors                                                                                       *
// *                                                                                                           *
// *************************************************************************************************************

void HDF5Handler::fail(const std::string& what) const
{
 if (H5Eget_num(H5E_DEFAULT)>0){
    fprintf(stderr,"HDF5 error stack:\n");
    H5Eprint2(H5E_DEFAULT,stderr);}
 errorLaph(make_strf("HDF5 error with file %s: %s",m_filename,what));
 std::abort();   // not reached: errorLaph stops the run
}


void HDF5Handler::check(int64_t status, const char* what) const
{
 if (status<0) fail(make_strf("could not %s",what));
}


void HDF5Handler::check_open(const char* what) const
{
 if (!m_open){
    errorLaph(make_strf("HDF5Handler::%s: no file is open",what));}
}


  // Attributes, small datasets and strings are written by one process: in a Collective mode with several ranks,
  // parallel HDF5 would need every rank to write the same values, and it cannot write strings of variable length.
void HDF5Handler::check_metadata_mode(const char* what) const
{
 check_open(what);
 if ((m_sharing==Sharing::Collective)&&parallel_with_several_ranks()){
    fail(make_strf("%s is done by one rank: open the file in the Primary or Local mode for it",what));}
}


  // True for a transfer through MPI-IO by all ranks together.
bool HDF5Handler::collective_parallel() const
{
#ifdef ARCH_PARALLEL
 return m_sharing==Sharing::Collective;
#else
 return false;
#endif
}


  // Opens the object (dataset or group) at "path"; "/" is the root group.
int64_t HDF5Handler::open_object(const std::string& path) const
{
 hid_t obj=H5Oopen(m_file,path.c_str(),H5P_DEFAULT);
 if (obj<0) fail(make_strf("no object %s in the file",path));
 return obj;
}


// *************************************************************************************************************
// *                                                                                                           *
// *   Datasets                                                                                                *
// *                                                                                                           *
// *************************************************************************************************************

  // True if the file has an object at "path", on a rank that does I/O, without any communication (the writers of
  // the Primary mode use it on the primary rank alone, while the other ranks have returned already).
bool HDF5Handler::object_exists(const std::string& path) const
{
    // H5Lexists needs every group on the way to exist: test the path one component at a time
 bool found=true;
 size_t pos=(path.size()>0&&path[0]=='/')?1:0;
 while (found&&(pos<path.size())){
    size_t next=path.find('/',pos);
    string prefix=path.substr(0,(next==string::npos)?path.size():next);
    if (H5Lexists(m_file,prefix.c_str(),H5P_DEFAULT)<=0) found=false;
    pos=(next==string::npos)?path.size():next+1;}
 return found;
}


bool HDF5Handler::hasObject(const std::string& path)
{
 check_open("hasObject");
 bool found=(m_does_io)?object_exists(path):false;
 if (m_sharing==Sharing::Primary) broadcast_value(found);
 return found;
}


std::vector<uint64_t> HDF5Handler::getDims(const std::string& path)
{
 check_open("getDims");
 vector<uint64_t> dims;
 if (m_does_io){
    H5Id dset(H5Dopen2(m_file,path.c_str(),H5P_DEFAULT),H5Dclose);
    if (!dset.valid()) fail(make_strf("no dataset %s in the file",path));
    H5Id space(H5Dget_space(dset.get()),H5Sclose);
    check(space.get(),"get the shape of a dataset");
    int nd=H5Sget_simple_extent_ndims(space.get());
    check(nd,"get the number of axes of a dataset");
    vector<hsize_t> d(nd);
    if (nd>0) check(H5Sget_simple_extent_dims(space.get(),d.data(),nullptr),"get the shape of a dataset");
    dims.assign(d.begin(),d.end());}
 if (m_sharing==Sharing::Primary) broadcast_u64_vector(dims);
 return dims;
}


H5Number HDF5Handler::getNumber(const std::string& path)
{
 check_open("getNumber");
 int code=-1;
 if (m_does_io){
    H5Id dset(H5Dopen2(m_file,path.c_str(),H5P_DEFAULT),H5Dclose);
    if (!dset.valid()) fail(make_strf("no dataset %s in the file",path));
    H5Id t(H5Dget_type(dset.get()),H5Tclose);
    check(t.get(),"get the type of a dataset");
    H5Number kind;
    if (kind_of_type(t.get(),kind)) code=int(kind);}
 if (m_sharing==Sharing::Primary) broadcast_value(code);
 if (code<0) fail(make_strf("the dataset %s does not hold little-endian float64, int64, complex128 or complex64 numbers",path));
 return H5Number(code);
}


void HDF5Handler::createDataset(const std::string& path, H5Number kind, const std::vector<uint64_t>& dims)
{
 check_open("createDataset");
 if (!m_does_io) return;
 if (object_exists(path)) fail(make_strf("cannot create the dataset %s: it exists",path));
 vector<hsize_t> d(dims.begin(),dims.end());
 H5Id space(H5Screate_simple(int(d.size()),d.data(),nullptr),H5Sclose);
 check(space.get(),"create a dataspace");
 H5Id type=number_type(kind);
 check(type.get(),"create a number type");
    // contiguous (one block, C order), allocated now, never filled with a fill value
 H5Id dcpl(H5Pcreate(H5P_DATASET_CREATE),H5Pclose);
 check(dcpl.get(),"create the dataset properties");
 check(H5Pset_layout(dcpl.get(),H5D_CONTIGUOUS),"set the contiguous layout");
 check(H5Pset_alloc_time(dcpl.get(),H5D_ALLOC_TIME_EARLY),"set the early allocation");
 check(H5Pset_fill_time(dcpl.get(),H5D_FILL_TIME_NEVER),"switch off the fill values");
 H5Id lcpl(H5Pcreate(H5P_LINK_CREATE),H5Pclose);   // groups on the path are created if missing
 check(lcpl.get(),"create the link properties");
 check(H5Pset_create_intermediate_group(lcpl.get(),1),"set the creation of groups");
 H5Id dset(H5Dcreate2(m_file,path.c_str(),type.get(),space.get(),lcpl.get(),dcpl.get(),H5P_DEFAULT),H5Dclose);
 check(dset.get(),make_strf("create the dataset %s",path).c_str());
}


void HDF5Handler::writeSmallDataset(const std::string& path, H5Number kind, const std::vector<uint64_t>& dims,
                                    const void* data)
{
 check_metadata_mode("writeSmallDataset");
 if (!m_does_io) return;
 if (object_exists(path)) fail(make_strf("cannot create the dataset %s: it exists",path));
 vector<hsize_t> d(dims.begin(),dims.end());
 H5Id space(H5Screate_simple(int(d.size()),d.data(),nullptr),H5Sclose);
 check(space.get(),"create a dataspace");
 H5Id type=number_type(kind);
 check(type.get(),"create a number type");
 H5Id dset(H5Dcreate2(m_file,path.c_str(),type.get(),space.get(),H5P_DEFAULT,H5P_DEFAULT,H5P_DEFAULT),H5Dclose);
 check(dset.get(),make_strf("create the dataset %s",path).c_str());
 check(H5Dwrite(dset.get(),type.get(),H5S_ALL,H5S_ALL,H5P_DEFAULT,data),make_strf("write the dataset %s",path).c_str());
}


void HDF5Handler::writeStringDataset(const std::string& path, const std::vector<std::string>& values)
{
 check_metadata_mode("writeStringDataset");
 if (!m_does_io) return;
 if (object_exists(path)) fail(make_strf("cannot create the dataset %s: it exists",path));
 hsize_t n=values.size();
 H5Id space(H5Screate_simple(1,&n,nullptr),H5Sclose);
 check(space.get(),"create a dataspace");
 H5Id type=string_type();
 check(type.get(),"create a string type");
 H5Id dset(H5Dcreate2(m_file,path.c_str(),type.get(),space.get(),H5P_DEFAULT,H5P_DEFAULT,H5P_DEFAULT),H5Dclose);
 check(dset.get(),make_strf("create the dataset %s",path).c_str());
 vector<const char*> ptrs(n);
 for (size_t k=0;k<n;++k) ptrs[k]=values[k].c_str();
 if (n>0) check(H5Dwrite(dset.get(),type.get(),H5S_ALL,H5S_ALL,H5P_DEFAULT,ptrs.data()),
                make_strf("write the dataset %s",path).c_str());
}


void HDF5Handler::readSmallDataset(const std::string& path, H5Number kind, void* data)
{
 check_open("readSmallDataset");
 vector<uint64_t> dims=getDims(path);
 uint64_t n=1;
 for (uint64_t d : dims) n*=d;
 if (m_does_io){
    H5Id dset(H5Dopen2(m_file,path.c_str(),H5P_DEFAULT),H5Dclose);
    check(dset.get(),"open a dataset");
    H5Id type(H5Dget_type(dset.get()),H5Tclose);
    check(type.get(),"get the type of a dataset");
    H5Number filekind;
    if ((!kind_of_type(type.get(),filekind))||(filekind!=kind)){
       fail(make_strf("the dataset %s does not hold %s numbers",path,h5NumberName(kind)));}
    if (n>0) check(H5Dread(dset.get(),type.get(),H5S_ALL,H5S_ALL,H5P_DEFAULT,data),
                   make_strf("read the dataset %s",path).c_str());}
 if (m_sharing==Sharing::Primary) broadcast_bytes(data,n*h5NumberBytes(kind));
}


std::vector<std::string> HDF5Handler::readStringDataset(const std::string& path)
{
 check_open("readStringDataset");
 vector<string> values;
 if (m_does_io){
    H5Id dset(H5Dopen2(m_file,path.c_str(),H5P_DEFAULT),H5Dclose);
    if (!dset.valid()) fail(make_strf("no dataset %s in the file",path));
    H5Id ftype(H5Dget_type(dset.get()),H5Tclose);
    if ((!ftype.valid())||(H5Tget_class(ftype.get())!=H5T_STRING)){
       fail(make_strf("the dataset %s does not hold strings",path));}
    H5Id space(H5Dget_space(dset.get()),H5Sclose);
    hssize_t n=H5Sget_simple_extent_npoints(space.get());
    check(n,"get the size of a dataset");
    if (H5Tis_variable_str(ftype.get())>0){
          // variable-length strings: HDF5 allocates each string; they are freed after the copy
       H5Id mtype=string_type();
       vector<char*> ptrs(n,nullptr);
       if (n>0){
          check(H5Dread(dset.get(),mtype.get(),H5S_ALL,H5S_ALL,H5P_DEFAULT,ptrs.data()),"read strings");
          for (hssize_t k=0;k<n;++k) values.push_back((ptrs[k])?string(ptrs[k]):string());
#if H5_VERSION_GE(1,12,0)
          H5Treclaim(mtype.get(),space.get(),H5P_DEFAULT,ptrs.data());
#else
          H5Dvlen_reclaim(mtype.get(),space.get(),H5P_DEFAULT,ptrs.data());
#endif
          }}
    else{
          // fixed-length strings: one buffer of n strings of the type's size, without terminating zeros
       size_t len=H5Tget_size(ftype.get());
       vector<char> buf(n*len+1,'\0');
       if (n>0) check(H5Dread(dset.get(),ftype.get(),H5S_ALL,H5S_ALL,H5P_DEFAULT,buf.data()),"read strings");
       for (hssize_t k=0;k<n;++k){
          string s(buf.data()+k*len,len);
          values.push_back(s.substr(0,s.find('\0')));}}}
 if (m_sharing==Sharing::Primary){
    uint64_t n=values.size();
    broadcast_value(n);
    values.resize(n);
    for (auto& s : values) broadcastString(s);}
 return values;
}


  // The common code of the transfers of blocks and flat ranges.  "block" is null for the flat range [begin,end).
  // Opens the dataset, checks that it holds numbers "kind" and that the selection lies inside it, selects the
  // elements in the file (none if this rank has none: it still takes part in a collective transfer), and reads or
  // writes them from or to "data" with the dataset's own type in memory (no conversion).
void HDF5Handler::transfer(bool write, const std::string& path, H5Number kind, const H5Block* block,
                           uint64_t begin, uint64_t end, void* data)
{
 const char* what=(write)?"write":"read";
 check_open(what);
 m_last_collective=false;
 uint64_t n=(block)?block->numElements():((end>begin)?(end-begin):0);
 if (m_does_io){
    H5Id dset(H5Dopen2(m_file,path.c_str(),H5P_DEFAULT),H5Dclose);
    if (!dset.valid()) fail(make_strf("no dataset %s in the file",path));
    H5Id ftype(H5Dget_type(dset.get()),H5Tclose);
    check(ftype.get(),"get the type of a dataset");
    H5Number filekind;
    if ((!kind_of_type(ftype.get(),filekind))||(filekind!=kind)){
       fail(make_strf("the dataset %s does not hold %s numbers",path,h5NumberName(kind)));}
    H5Id fspace(H5Dget_space(dset.get()),H5Sclose);
    check(fspace.get(),"get the shape of a dataset");
    int nd=H5Sget_simple_extent_ndims(fspace.get());
    check(nd,"get the number of axes of a dataset");
    vector<hsize_t> dims(nd);
    if (nd>0) check(H5Sget_simple_extent_dims(fspace.get(),dims.data(),nullptr),"get the shape of a dataset");
    uint64_t total=1;
    for (hsize_t d : dims) total*=d;

       // the selection in the file
    if (block){
       if ((block->offset.size()!=size_t(nd))||(block->count.size()!=size_t(nd))){
          fail(make_strf("a block of %d axes for the dataset %s of %d axes",int(block->offset.size()),path,nd));}
       for (int k=0;k<nd;++k){
          if (block->offset[k]+block->count[k]>dims[k]){
             fail(make_strf("a block outside the dataset %s (axis %d)",path,k));}}}
    else if ((begin>end)||(end>total)){
       fail(make_strf("the range [%lu,%lu) is outside the dataset %s of %lu elements",
            (unsigned long)begin,(unsigned long)end,path,(unsigned long)total));}
    if (n==0){
       check(H5Sselect_none(fspace.get()),"select nothing");}
    else if (block){
       vector<hsize_t> off(block->offset.begin(),block->offset.end()), cnt(block->count.begin(),block->count.end());
       check(H5Sselect_hyperslab(fspace.get(),H5S_SELECT_SET,off.data(),nullptr,cnt.data(),nullptr),"select a block");}
    else{
       check(select_flat_range(fspace.get(),dims,begin,end),"select a range of elements");}

       // the buffer in memory: n numbers in a row (none: a dataspace of one element with nothing selected)
    hsize_t nmem=std::max<uint64_t>(n,1);
    H5Id mspace(H5Screate_simple(1,&nmem,nullptr),H5Sclose);
    check(mspace.get(),"create a dataspace");
    if (n==0) check(H5Sselect_none(mspace.get()),"select nothing");

       // the transfer: collective through MPI-IO, or by this process alone
    H5Id dxpl(H5Pcreate(H5P_DATASET_XFER),H5Pclose);
    check(dxpl.get(),"create the transfer properties");
#ifdef ARCH_PARALLEL
    if (collective_parallel()){
       check(H5Pset_dxpl_mpio(dxpl.get(),H5FD_MPIO_COLLECTIVE),"set the collective transfer");}
#endif
    herr_t status=(write)?H5Dwrite(dset.get(),ftype.get(),mspace.get(),fspace.get(),dxpl.get(),data)
                         :H5Dread(dset.get(),ftype.get(),mspace.get(),fspace.get(),dxpl.get(),data);
    check(status,make_strf("%s the dataset %s",what,path).c_str());

#ifdef ARCH_PARALLEL
    if (collective_parallel()){
          // Did MPI-IO really do it collectively?  HDF5 falls back to independent transfers (one access of the
          // file per rank and piece, much slower on a parallel file system) e.g. for a type conversion.  Said once
          // per handler, with HDF5's reasons (bit masks of H5D_mpio_no_collective_cause_t).
       H5D_mpio_actual_io_mode_t mode=H5D_MPIO_NO_COLLECTIVE;
       check(H5Pget_mpio_actual_io_mode(dxpl.get(),&mode),"get the transfer mode");
       m_last_collective=(mode!=H5D_MPIO_NO_COLLECTIVE);
       if (!m_last_collective){
          static bool warned=false;
          if (!warned){
             uint32_t local_cause=0, global_cause=0;
             H5Pget_mpio_no_collective_cause(dxpl.get(),&local_cause,&global_cause);
             printLaph(make_strf("WARNING: HDF5 wrote or read %s independently, not collectively (causes 0x%x); "
                                 "this is slower on a parallel file system",m_filename,(unsigned)global_cause));
             warned=true;}}}
#endif
    }
 if ((!write)&&(m_sharing==Sharing::Primary)) broadcast_bytes(data,n*h5NumberBytes(kind));
}


void HDF5Handler::writeBlock(const std::string& path, H5Number kind, const H5Block& block, const void* data)
{
 transfer(true,path,kind,&block,0,0,const_cast<void*>(data));
}

void HDF5Handler::readBlock(const std::string& path, H5Number kind, const H5Block& block, void* data)
{
 transfer(false,path,kind,&block,0,0,data);
}

void HDF5Handler::writeFlatRange(const std::string& path, H5Number kind, uint64_t begin, uint64_t end,
                                 const void* data)
{
 transfer(true,path,kind,nullptr,begin,end,const_cast<void*>(data));
}

void HDF5Handler::readFlatRange(const std::string& path, H5Number kind, uint64_t begin, uint64_t end, void* data)
{
 transfer(false,path,kind,nullptr,begin,end,data);
}


// *************************************************************************************************************
// *                                                                                                           *
// *   Lattice fields                                                                                          *
// *                                                                                                           *
// *************************************************************************************************************

namespace {

  // The block of this rank's sublattice in a dataset whose axes before the site axes are given by "axes" (see
  // writeLattField): a fixed index (count 1) for a non-negative entry, the global coordinates of the sublattice for
  // the lattice axes (comm coordinates times local extents, count the local extent), all of each site axis.  Since
  // the lattice axes come in the order t, z, y, x and the fixed axes have count 1, the C order of the block is the
  // lexicographic order of the sublattice (x fastest), then the site.  Stops the run (through "fail") if the axes
  // or the shape do not fit the lattice or the number of complex numbers per site.
template <typename Fail>
H5Block lattice_block(const vector<uint64_t>& dims, const vector<int64_t>& axes, size_t elems_per_site,
                      const string& path, Fail fail)
{
 const size_t L=axes.size();
 const vector<int>& N=LayoutInfo::getLattExtents();
 const vector<int>& n=LayoutInfo::getRankLattExtents();
 const vector<int>& c=LayoutInfo::getMyCommCoords();
 if (dims.size()<L) fail(make_strf("the dataset %s has fewer axes than given for a lattice field",path));
 uint64_t site=1;
 for (size_t k=L;k<dims.size();++k) site*=dims[k];
 if (site!=elems_per_site){
    fail(make_strf("the dataset %s holds %lu numbers per site, the field %lu",path,
                   (unsigned long)site,(unsigned long)elems_per_site));}
 H5Block b;
 int64_t next=HDF5Handler::AxisT;           // the lattice axis expected next: t, then z, y, x
 for (size_t k=0;k<L;++k){
    if (axes[k]>=0){
       if (uint64_t(axes[k])>=dims[k]) fail(make_strf("index %lu outside axis %d of the dataset %s",
                                                      (unsigned long)axes[k],int(k),path));
       b.offset.push_back(uint64_t(axes[k])); b.count.push_back(1);}
    else{
       if (axes[k]!=next) fail(make_strf("the lattice axes of the dataset %s are not given once each in the order t, z, y, x",path));
       int dir=int(-1-axes[k]);             // AxisT=-4 -> 3, AxisZ=-3 -> 2, AxisY=-2 -> 1, AxisX=-1 -> 0
       if (dims[k]!=uint64_t(N[dir])) fail(make_strf("the dataset %s does not have the lattice's extents",path));
       b.offset.push_back(uint64_t(c[dir])*uint64_t(n[dir]));
       b.count.push_back(uint64_t(n[dir]));
       ++next;}}
 if (next!=HDF5Handler::AxisX+1) fail(make_strf("the lattice axes of the dataset %s are not all given",path));
 for (size_t k=L;k<dims.size();++k){
    b.offset.push_back(0); b.count.push_back(dims[k]);}
 return b;
}

}   // end of the anonymous namespace


void HDF5Handler::writeLattField(const std::string& path, const std::vector<int64_t>& axes,
                                 const LattField& field)
{
 check_open("writeLattField");
 if ((m_sharing==Sharing::Primary)&&parallel_with_several_ranks()){
    fail("a lattice field is written by every rank (its sublattice): open the file Collective or Local");}
 size_t elems=field.elemsPerSite();
 size_t bps=field.bytesPerSite();
 if ((elems==0)||((bps!=16*elems)&&(bps!=8*elems))) fail("writeLattField: a field of unknown site type");
 H5Number kind=(bps==16*elems)?H5Number::Complex128:H5Number::Complex64;
 vector<uint64_t> dims=getDims(path);
 H5Block block=lattice_block(dims,axes,elems,path,[this](const string& m){fail(m);});
    // from the even-odd order of LattField to the lexicographic order of the sublattice (x fastest), which is the
    // C order of the block's axes (t, z, y, x, site...)
 vector<char> lex(size_t(LayoutInfo::getRankLatticeNumSites())*bps);
 LayoutInfo::evenodd_to_lexico(lex.data(),field.getDataConstPtr(),int(bps));
 transfer(true,path,kind,&block,0,0,lex.data());
}


void HDF5Handler::readLattField(const std::string& path, const std::vector<int64_t>& axes, LattField& field,
                                FieldSiteType sitetype)
{
 check_open("readLattField");
 if ((m_sharing==Sharing::Primary)&&parallel_with_several_ranks()){
    fail("a lattice field is read by every rank (its sublattice): open the file Collective or Local");}
 vector<uint64_t> dims=getDims(path);
 H5Number kind=getNumber(path);
 if ((kind!=H5Number::Complex128)&&(kind!=H5Number::Complex64)){
    fail(make_strf("the dataset %s does not hold complex numbers",path));}
 if (dims.size()<axes.size()) fail(make_strf("the dataset %s has fewer axes than given for a lattice field",path));
 uint64_t elems=1;
 for (size_t k=axes.size();k<dims.size();++k) elems*=dims[k];
 int bps=int(elems*h5NumberBytes(kind));
 field.reset_by_bytes_per_site(bps);      // the site type and precision of the file
 if (field.getFieldSiteType()!=sitetype){
    fail(make_strf("the dataset %s holds another kind of lattice field (%d numbers per site)",path,int(elems)));}
 H5Block block=lattice_block(dims,axes,size_t(elems),path,[this](const string& m){fail(m);});
 vector<char> lex(size_t(LayoutInfo::getRankLatticeNumSites())*size_t(bps));
 transfer(false,path,kind,&block,0,0,lex.data());
 LayoutInfo::lexico_to_evenodd(field.getDataPtr(),lex.data(),bps);
 field.to_quda_precision();               // to the host precision of the run, as the binary files were read
}


// *************************************************************************************************************
// *                                                                                                           *
// *   Attributes                                                                                              *
// *                                                                                                           *
// *************************************************************************************************************

  // Writes (replaces) the attribute "name" of the object at "path": file type "filetype", shape "dims" (scalar if
  // empty), the values at "data" in the memory type "memtype".
void HDF5Handler::write_attribute(const std::string& path, const std::string& name, int64_t filetype,
                                  int64_t memtype, const std::vector<uint64_t>& dims, const void* data)
{
 H5Id obj(open_object(path),H5Oclose);
 htri_t exists=H5Aexists(obj.get(),name.c_str());
 check(exists,"test whether an attribute exists");
 if (exists>0) check(H5Adelete(obj.get(),name.c_str()),make_strf("replace the attribute %s",name).c_str());
 vector<hsize_t> d(dims.begin(),dims.end());
 H5Id space((d.empty())?H5Screate(H5S_SCALAR):H5Screate_simple(int(d.size()),d.data(),nullptr),H5Sclose);
 check(space.get(),"create an attribute dataspace");
 H5Id attr(H5Acreate2(obj.get(),name.c_str(),filetype,space.get(),H5P_DEFAULT,H5P_DEFAULT),H5Aclose);
 check(attr.get(),make_strf("create the attribute %s",name).c_str());
 check(H5Awrite(attr.get(),memtype,data),make_strf("write the attribute %s",name).c_str());
}


void HDF5Handler::setStringAttribute(const std::string& path, const std::string& name, const std::string& value)
{
 check_metadata_mode("setStringAttribute");
 if (!m_does_io) return;
 H5Id type=string_type();
 const char* ptr=value.c_str();
 write_attribute(path,name,type.get(),type.get(),{},&ptr);
}

void HDF5Handler::setIntAttribute(const std::string& path, const std::string& name, int64_t value)
{
 check_metadata_mode("setIntAttribute");
 if (!m_does_io) return;
 write_attribute(path,name,H5T_STD_I64LE,H5T_NATIVE_INT64,{},&value);
}

void HDF5Handler::setRealAttribute(const std::string& path, const std::string& name, double value)
{
 check_metadata_mode("setRealAttribute");
 if (!m_does_io) return;
 write_attribute(path,name,H5T_IEEE_F64LE,H5T_NATIVE_DOUBLE,{},&value);
}

void HDF5Handler::setBoolAttribute(const std::string& path, const std::string& name, bool value)
{
 check_metadata_mode("setBoolAttribute");
 if (!m_does_io) return;
    // h5py's boolean: an enumeration on a little-endian 8-bit integer, with the members FALSE = 0 and TRUE = 1
 H5Id type(H5Tenum_create(H5T_STD_I8LE),H5Tclose);
 check(type.get(),"create the boolean type");
 int8_t f=0, t=1;
 check(H5Tenum_insert(type.get(),"FALSE",&f),"create the boolean type");
 check(H5Tenum_insert(type.get(),"TRUE",&t),"create the boolean type");
 int8_t v=(value)?1:0;
 write_attribute(path,name,type.get(),type.get(),{},&v);
}

void HDF5Handler::setIntArrayAttribute(const std::string& path, const std::string& name,
                                       const std::vector<int64_t>& values)
{
 check_metadata_mode("setIntArrayAttribute");
 if (!m_does_io) return;
 write_attribute(path,name,H5T_STD_I64LE,H5T_NATIVE_INT64,{values.size()},values.data());
}

void HDF5Handler::setStringArrayAttribute(const std::string& path, const std::string& name,
                                          const std::vector<std::string>& values)
{
 check_metadata_mode("setStringArrayAttribute");
 if (!m_does_io) return;
 H5Id type=string_type();
 vector<const char*> ptrs(values.size());
 for (size_t k=0;k<values.size();++k) ptrs[k]=values[k].c_str();
 write_attribute(path,name,type.get(),type.get(),{values.size()},ptrs.data());
}


bool HDF5Handler::hasAttribute(const std::string& path, const std::string& name)
{
 check_open("hasAttribute");
 bool found=false;
 if (m_does_io){
    H5Id obj(open_object(path),H5Oclose);
    htri_t exists=H5Aexists(obj.get(),name.c_str());
    check(exists,"test whether an attribute exists");
    found=(exists>0);}
 if (m_sharing==Sharing::Primary) broadcast_value(found);
 return found;
}


std::string HDF5Handler::getStringAttribute(const std::string& path, const std::string& name)
{
 check_open("getStringAttribute");
 string value;
 if (m_does_io){
    H5Id obj(open_object(path),H5Oclose);
    H5Id attr(H5Aopen(obj.get(),name.c_str(),H5P_DEFAULT),H5Aclose);
    if (!attr.valid()) fail(make_strf("no attribute %s of %s",name,path));
    H5Id ftype(H5Aget_type(attr.get()),H5Tclose);
    if ((!ftype.valid())||(H5Tget_class(ftype.get())!=H5T_STRING)) fail(make_strf("the attribute %s is not a string",name));
    if (H5Tis_variable_str(ftype.get())>0){
       H5Id mtype=string_type();
       char* ptr=nullptr;
       check(H5Aread(attr.get(),mtype.get(),&ptr),make_strf("read the attribute %s",name).c_str());
       value=(ptr)?string(ptr):string();
       H5free_memory(ptr);}
    else{
       size_t len=H5Tget_size(ftype.get());
       vector<char> buf(len+1,'\0');
       check(H5Aread(attr.get(),ftype.get(),buf.data()),make_strf("read the attribute %s",name).c_str());
       value=string(buf.data());}}
 if (m_sharing==Sharing::Primary) broadcastString(value);
 return value;
}


int64_t HDF5Handler::getIntAttribute(const std::string& path, const std::string& name)
{
 check_open("getIntAttribute");
 int64_t value=0;
 if (m_does_io){
    H5Id obj(open_object(path),H5Oclose);
    H5Id attr(H5Aopen(obj.get(),name.c_str(),H5P_DEFAULT),H5Aclose);
    if (!attr.valid()) fail(make_strf("no attribute %s of %s",name,path));
    H5Id ftype(H5Aget_type(attr.get()),H5Tclose);
    if ((!ftype.valid())||(H5Tget_class(ftype.get())!=H5T_INTEGER)) fail(make_strf("the attribute %s is not an integer",name));
    check(H5Aread(attr.get(),H5T_NATIVE_INT64,&value),make_strf("read the attribute %s",name).c_str());}
 if (m_sharing==Sharing::Primary) broadcast_value(value);
 return value;
}


bool HDF5Handler::getBoolAttribute(const std::string& path, const std::string& name)
{
 check_open("getBoolAttribute");
 int8_t value=0;
 if (m_does_io){
    H5Id obj(open_object(path),H5Oclose);
    H5Id attr(H5Aopen(obj.get(),name.c_str(),H5P_DEFAULT),H5Aclose);
    if (!attr.valid()) fail(make_strf("no attribute %s of %s",name,path));
    H5Id ftype(H5Aget_type(attr.get()),H5Tclose);
    H5T_class_t c=(ftype.valid())?H5Tget_class(ftype.get()):H5T_NO_CLASS;
    if ((c!=H5T_ENUM)&&(c!=H5T_INTEGER)) fail(make_strf("the attribute %s is not a boolean",name));
    bool nonzero=false;
    if (c==H5T_ENUM){
          // an enumeration (h5py's boolean: FALSE = 0, TRUE = 1 on an 8-bit integer) cannot be converted to an
          // integer by HDF5: it is read in its own type, and its bytes (the value of the base integer, little-
          // endian, as h5py writes it) tested for zero
       vector<unsigned char> raw(H5Tget_size(ftype.get()),0);
       check(H5Aread(attr.get(),ftype.get(),raw.data()),make_strf("read the attribute %s",name).c_str());
       for (unsigned char b : raw) nonzero=nonzero||(b!=0);}
    else{
       int64_t v=0;
       check(H5Aread(attr.get(),H5T_NATIVE_INT64,&v),make_strf("read the attribute %s",name).c_str());
       nonzero=(v!=0);}
    value=(nonzero)?1:0;}
 if (m_sharing==Sharing::Primary) broadcast_value(value);
 return value!=0;
}


// *************************************************************************************************************
// *                                                                                                           *
// *   Files                                                                                                   *
// *                                                                                                           *
// *************************************************************************************************************

std::string HDF5Handler::temporaryName(const std::string& filename)
{
    // the tag of this run: the SLURM job id, or host name and process id, taken on the primary rank
 string tag;
 if (isPrimaryRank()){
    const char* job=std::getenv("SLURM_JOB_ID");
    if ((job)&&(job[0]!='\0')) tag=job;
    else{
       char host[256]={0};
       gethostname(host,sizeof(host)-1);
       tag=string(host)+"-"+std::to_string(getpid());}}
#ifdef ARCH_PARALLEL
 broadcastString(tag);
#endif
 std::filesystem::path p(filename);
 return (p.parent_path()/("."+p.filename().string()+".tmp-"+tag)).string();
}


void HDF5Handler::commitTemporary(const std::string& tmpname, const std::string& filename)
{
#ifdef ARCH_PARALLEL
    // wait for all ranks before the rename: every rank must be done with the temporary file (the close of a
    // Collective handler already waits; this keeps the rename safe whatever the caller did before)
 comm_barrier();
#endif
 int status=0;
 if (isPrimaryRank()){
    status=std::rename(tmpname.c_str(),filename.c_str());}
 broadcast_value(status);
 if (status!=0){
    errorLaph(make_strf("could not rename the HDF5 file %s to %s",tmpname,filename));}
}


void HDF5Handler::makeParentFolders(const std::string& filename)
{
 int status=0;
 if (isPrimaryRank()){
    std::filesystem::path parent=std::filesystem::path(filename).parent_path();
    std::error_code ec;
    if (!parent.empty()) std::filesystem::create_directories(parent,ec);
    status=(ec)?1:0;}
 broadcast_value(status);
 if (status!=0){
    errorLaph(make_strf("could not create the folder of the file %s",filename));}
}


bool HDF5Handler::isHDF5File(const std::string& filename)
{
 int answer=0;
 if (isPrimaryRank()){
    quiet_hdf5_errors();
    std::error_code ec;
    if (std::filesystem::is_regular_file(filename,ec)){
          // H5Fis_accessible (HDF5 1.12 and later; H5Fis_hdf5 before) reads the file's signature: positive if
          // it is an HDF5 file that can be opened, zero if not, negative on an error (all mean "no" here)
#if H5_VERSION_GE(1,12,0)
       htri_t r=H5Fis_accessible(filename.c_str(),H5P_DEFAULT);
#else
       htri_t r=H5Fis_hdf5(filename.c_str());
#endif
       answer=(r>0)?1:0;}}
 broadcast_value(answer);
 return answer!=0;
}


void HDF5Handler::removeFile(const std::string& filename)
{
 if (isPrimaryRank()){
    std::error_code ec;
    std::filesystem::remove(filename,ec);}
#ifdef ARCH_PARALLEL
 comm_barrier();
#endif
}


// *************************************************************************************************************
}
