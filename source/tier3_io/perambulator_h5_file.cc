#include "tier3_io/perambulator_h5_file.h"
#include "tier1_infrastructure/laph_stdio.h"    // printLaph, errorLaph, make_strf, make_str
#include "tier1_infrastructure/utils.h"         // fileExists, globalAnd, globalMax, comm_rank, comm_size

#include <algorithm>   // std::min
#include <cmath>       // std::isnan
#include <fstream>     // std::ifstream: /proc/meminfo
#include <limits>      // std::numeric_limits: quiet NaN
#include <sstream>     // std::istringstream
#include <utility>     // std::move

#ifdef ARCH_PARALLEL
#include <mpi.h>       // MPI_Allreduce, MPI_Comm_split_type: the reductions over the ranks
#endif

using namespace std;

namespace LaphEnv {


// *************************************************************************************************************
// *                                                                                                           *
// *   Helpers                                                                                                 *
// *                                                                                                           *
// *************************************************************************************************************

namespace {

  // The value of a missing entry: NaN + NaN i (a quiet NaN, numpy's np.nan).
const double nan_value=std::numeric_limits<double>::quiet_NaN();

  // The rank of this process and the number of ranks (0 and 1 in a serial build).  comm_rank and comm_size are
  // QUDA's (utils.h); the rows of the ranks only need to be distinct, not in any particular order.
uint64_t this_rank()
{
#ifdef ARCH_PARALLEL
 return uint64_t(comm_rank());
#else
 return 0;
#endif
}

uint64_t number_of_ranks()
{
#ifdef ARCH_PARALLEL
 return uint64_t(comm_size());
#else
 return 1;
#endif
}

  // True if a complex number is missing: NaN in its real or imaginary part.
inline bool is_missing(const complex<double>& z)
{
 return std::isnan(z.real())||std::isnan(z.imag());
}

  // Element-wise maximum of "v" over all ranks (MPI_Allreduce with MPI_MAX), in place.  In pieces of at most 2^30
  // bytes, since MPI counts are of type int.
void allreduce_max([[maybe_unused]] vector<unsigned char>& v)
{
#ifdef ARCH_PARALLEL
 const size_t piece=size_t(1)<<30;
 for (size_t start=0;start<v.size();start+=piece){
    int n=int(std::min(piece,v.size()-start));
    if (MPI_Allreduce(MPI_IN_PLACE,v.data()+start,n,MPI_UNSIGNED_CHAR,MPI_MAX,MPI_COMM_WORLD)!=MPI_SUCCESS){
       errorLaph("PerambulatorH5File: MPI_Allreduce of the table of missing records failed");}}
#endif
}

  // Sum of "n" 64-bit integers over all ranks, in place.
void allreduce_sum([[maybe_unused]] uint64_t* v, [[maybe_unused]] int n)
{
#ifdef ARCH_PARALLEL
 if (MPI_Allreduce(MPI_IN_PLACE,v,n,MPI_UINT64_T,MPI_SUM,MPI_COMM_WORLD)!=MPI_SUCCESS){
    errorLaph("PerambulatorH5File: MPI_Allreduce of counts failed");}
#endif
}

  // The memory available on this node for new allocations, in bytes, as the Linux kernel estimates it (the line
  // "MemAvailable:  <n> kB" of /proc/meminfo: free memory plus what can be reclaimed, e.g. file caches); -1 if
  // unknown (not Linux, or an old kernel).  It does not know the limits of a batch job (cgroups), so it can only
  // tell when an allocation will surely fail.
double memory_available()
{
 std::ifstream meminfo("/proc/meminfo");
 string line;
 while (std::getline(meminfo,line)){
    if (line.compare(0,13,"MemAvailable:")==0){
       std::istringstream fields(line.substr(13));
       double kb=-1.0;
       fields >> kb;
       return (kb>=0.0)?1024.0*kb:-1.0;}}
 return -1.0;
}

}


// *************************************************************************************************************
// *                                                                                                           *
// *   Construction                                                                                            *
// *                                                                                                           *
// *************************************************************************************************************

uint64_t PerambulatorH5File::bytesPerRank(uint64_t nrows, uint64_t ncols, uint64_t nranks)
{
    // the largest share of the rows [r*N/R, (r+1)*N/R) is ceil(N/R) rows
 uint64_t rows=(nranks>0)?((nrows+nranks-1)/nranks):nrows;
 return rows*ncols*uint64_t(sizeof(complex<double>));
}


PerambulatorH5File::PerambulatorH5File(const std::string& filename, const Layout& layout, MetadataWriter writer)
   : m_filename(filename), m_layout(layout), m_writer(std::move(writer)), m_nrows(1), m_ncols(1), m_ngroups(1),
     m_reclen(1), m_row_begin(0), m_row_end(0), m_modified(false)
{
    // the layout must describe a dataset of (generalized) perambulators with non-empty axes
 if ((layout.kind!=LaphH5Kind::Perambulators)&&(layout.kind!=LaphH5Kind::GenPerambulators)){
    errorLaph("PerambulatorH5File: only perambulators and generalized perambulators are held this way");}
 if (layout.rowDims.empty()||layout.colDims.empty()){
    errorLaph("PerambulatorH5File: the dataset needs row axes and column axes");}
 for (uint64_t d : layout.rowDims) if (d==0) errorLaph("PerambulatorH5File: a row axis of length 0");
 for (uint64_t d : layout.colDims) if (d==0) errorLaph("PerambulatorH5File: a column axis of length 0");
 const size_t nr=layout.rowDims.size();
 int previous=-1;
 for (int a : layout.recordAxes){
    if ((a<=previous)||(a>=int(nr))){
       errorLaph("PerambulatorH5File: the record axes must be increasing positions of row axes");}
    previous=a;}

    // stride[k] = rows between consecutive indices of row axis k (C order: the last axis runs fastest)
 vector<uint64_t> stride(nr,1);
 for (size_t k=nr-1;k>0;--k) stride[k-1]=stride[k]*layout.rowDims[k];
 m_nrows=stride[0]*layout.rowDims[0];
 for (uint64_t d : layout.colDims) m_ncols*=d;

    // the row axes are record axes (spanned by one record) or group axes (fixed for one record)
 m_is_record_axis.assign(nr,0);
 for (int a : layout.recordAxes) m_is_record_axis[a]=1;
 for (size_t k=0;k<nr;++k){
    if (m_is_record_axis[k]){
       m_reclen*=layout.rowDims[k];}
    else{
       m_group_dims.push_back(layout.rowDims[k]);
       m_group_strides.push_back(stride[k]);
       m_ngroups*=layout.rowDims[k];}}

    // the row of number v of a record, relative to the first row of its group: v is decomposed over the record
    // axes in C order (the last record axis fastest), e.g. v = i_q*Nev + n for the record axes (i_q, n)
 m_record_offsets.assign(m_reclen,0);
 for (uint64_t v=0;v<m_reclen;++v){
    uint64_t rest=v, offset=0;
    for (size_t j=layout.recordAxes.size();j-->0;){
       const int a=layout.recordAxes[j];
       offset+=(rest%layout.rowDims[a])*stride[a];
       rest/=layout.rowDims[a];}
    m_record_offsets[v]=offset;}

    // the rows of this rank: an even share of all rows
 const uint64_t nranks=number_of_ranks(), rank=this_rank();
 m_row_begin=(m_nrows*rank)/nranks;
 m_row_end=(m_nrows*(rank+1))/nranks;
 const uint64_t local_bytes=(m_row_end-m_row_begin)*m_ncols*uint64_t(sizeof(complex<double>));
 check_host_memory(local_bytes);

    // allocate and fill with NaN: every page is touched now, so a shortage of memory shows at once, before any
    // computation, not hours later
 try{
    m_data.assign((m_row_end-m_row_begin)*m_ncols,complex<double>(nan_value,nan_value));
    m_missing.assign(m_ngroups*m_ncols,1);}
 catch(const std::exception& xp){
    errorLaph(make_strf("PerambulatorH5File: cannot allocate %g GB for %s: %s",local_bytes/1.0e9,filename,
                        xp.what()));}
}


  // Stops the run if the rows of the ranks of one node need more memory than the node has available.  The ranks
  // of a node are those that share memory (MPI_Comm_split_type with MPI_COMM_TYPE_SHARED).
void PerambulatorH5File::check_host_memory(uint64_t local_bytes) const
{
 double node_bytes=double(local_bytes);
 int node_ranks=1, node_rank=0;     // the number of ranks of this node, and this rank's number among them
#ifdef ARCH_PARALLEL
 MPI_Comm node;
 if (MPI_Comm_split_type(MPI_COMM_WORLD,MPI_COMM_TYPE_SHARED,0,MPI_INFO_NULL,&node)!=MPI_SUCCESS){
    errorLaph("PerambulatorH5File: MPI_Comm_split_type failed");}
 double mine=node_bytes;
 MPI_Allreduce(&mine,&node_bytes,1,MPI_DOUBLE,MPI_SUM,node);
 MPI_Comm_size(node,&node_ranks);
 MPI_Comm_rank(node,&node_rank);
 MPI_Comm_free(&node);
#endif
 const double available=memory_available();
 printLaph(make_strf("%s: %.3g GB in memory per rank (%d ranks on the node of rank 0)",m_filename,
                     local_bytes/1.0e9,node_ranks));
 bool enough=(available<0.0)||(node_bytes<=available);
 if ((!enough)&&(node_rank==0)){
       // said once per node that lacks memory (by its first rank), without stopping yet, so that all ranks stop
       // together below
    errorLaph(make_strf("the %d ranks of this node need %g GB for the file %s, but only %g GB are available",
                        node_ranks,node_bytes/1.0e9,m_filename,available/1.0e9),false);}
 if (!globalAnd(enough)){
    errorLaph(make_str("not enough memory to hold the file ",m_filename," (see the messages above): use more "
                       "nodes or fewer ranks per node"));}
}


std::vector<uint64_t> PerambulatorH5File::datasetDims() const
{
 vector<uint64_t> dims(m_layout.rowDims);
 dims.insert(dims.end(),m_layout.colDims.begin(),m_layout.colDims.end());
 return dims;
}


// *************************************************************************************************************
// *                                                                                                           *
// *   Records                                                                                                 *
// *                                                                                                           *
// *************************************************************************************************************

  // The group of a row: its indices on the group axes, flattened in C order.
uint64_t PerambulatorH5File::group_of_row(uint64_t row) const
{
 uint64_t group=0, factor=1;
 for (size_t k=m_layout.rowDims.size();k-->0;){
    const uint64_t index=row%m_layout.rowDims[k];
    row/=m_layout.rowDims[k];
    if (!m_is_record_axis[k]){
       group+=index*factor;
       factor*=m_layout.rowDims[k];}}
 return group;
}


  // The first row of a group (all record axes at index 0).
uint64_t PerambulatorH5File::first_row_of_group(uint64_t group) const
{
 uint64_t row=0;
 for (size_t j=m_group_dims.size();j-->0;){
    row+=(group%m_group_dims[j])*m_group_strides[j];
    group/=m_group_dims[j];}
 return row;
}


void PerambulatorH5File::putRecord(uint64_t group, uint64_t column, const std::complex<double>* values,
                                   double factor)
{
 if ((group>=m_ngroups)||(column>=m_ncols)){
    errorLaph(make_strf("PerambulatorH5File::putRecord: record (%lu, %lu) outside the file %s",
                        (unsigned long)group,(unsigned long)column,m_filename));}
 const uint64_t first=first_row_of_group(group);
 bool missing=false;
 for (uint64_t v=0;v<m_reclen;++v){
    const complex<double> z=values[v]*factor;
    if (is_missing(z)) missing=true;
    const uint64_t row=first+m_record_offsets[v];
    if ((row>=m_row_begin)&&(row<m_row_end)){        // only the rows of this rank are kept here
       m_data[(row-m_row_begin)*m_ncols+column]=z;}}
 m_missing[group*m_ncols+column]=(missing)?1:0;
 m_modified=true;
}


bool PerambulatorH5File::isRecordMissing(uint64_t group, uint64_t column) const
{
 if ((group>=m_ngroups)||(column>=m_ncols)){
    errorLaph(make_strf("PerambulatorH5File::isRecordMissing: record (%lu, %lu) outside the file %s",
                        (unsigned long)group,(unsigned long)column,m_filename));}
 return m_missing[group*m_ncols+column]!=0;
}


uint64_t PerambulatorH5File::numMissingRecords() const
{
 uint64_t count=0;
 for (unsigned char m : m_missing) count+=(m!=0);
 return count;
}


  // Sets up the table of missing records from the numbers: each rank marks the records that have a NaN in its
  // rows, and the marks of all ranks are combined (maximum).  Collective.
void PerambulatorH5File::rebuild_missing()
{
 vector<unsigned char> missing(m_ngroups*m_ncols,0);
 for (uint64_t row=m_row_begin;row<m_row_end;++row){
    const complex<double>* numbers=m_data.data()+(row-m_row_begin)*m_ncols;
    unsigned char* marks=missing.data()+group_of_row(row)*m_ncols;
    for (uint64_t c=0;c<m_ncols;++c){
       if (is_missing(numbers[c])) marks[c]=1;}}
 allreduce_max(missing);
 m_missing.swap(missing);
}


// *************************************************************************************************************
// *                                                                                                           *
// *   Reading and writing                                                                                     *
// *                                                                                                           *
// *************************************************************************************************************

  // Reads or writes the rows of every rank, collectively: the rows [b, e) of a rank are the elements
  // [b*ncols, e*ncols) of the dataset (C order).  In pieces of at most 2^25 numbers (512 MiB) per rank, so that no
  // single MPI-IO call moves more than that; all ranks make the same number of calls (a rank whose rows are done
  // takes part with an empty range).
void PerambulatorH5File::transfer(HDF5Handler& h5, bool write)
{
 const string dset(LaphH5Layout::datasetName(m_layout.kind));
 const uint64_t begin=m_row_begin*m_ncols, end=m_row_end*m_ncols;
 const uint64_t piece=uint64_t(1)<<25;
 const uint64_t mypieces=(end-begin+piece-1)/piece;
 const uint64_t npieces=uint64_t(globalMax(double(mypieces)));   // exact: far below 2^53
 static complex<double> nothing;     // a valid address for the empty ranges (no number is transferred)
 for (uint64_t p=0;p<npieces;++p){
    const uint64_t b=std::min(begin+p*piece,end), e=std::min(begin+(p+1)*piece,end);
    complex<double>* data=(b<e)?(m_data.data()+(b-begin)):(&nothing);
    if (write) h5.writeFlatRange(dset,H5Number::Complex128,b,e,data);
    else h5.readFlatRange(dset,H5Number::Complex128,b,e,data);}
}


bool PerambulatorH5File::load(const FileChecker& checker)
{
 if (!fileExists(m_filename)) return false;          // the primary rank looks, all ranks get the answer
 if (!HDF5Handler::isHDF5File(m_filename)){
    errorLaph(make_str("the file ",m_filename," exists but is not an HDF5 file: move it away, or choose "
                       "another <FileNameStub>"));}
 const string dset(LaphH5Layout::datasetName(m_layout.kind));

    // the owner's checks (header), then the shape and type of the main dataset, on the primary rank (broadcast)
 {HDF5Handler h5(m_filename,HDF5Handler::Mode::ReadOnly,HDF5Handler::Sharing::Primary);
  checker(h5);
  if (!h5.hasObject(dset)){
     errorLaph(make_str("the file ",m_filename," has no dataset ",dset));}
  const vector<uint64_t> dims(h5.getDims(dset)), expected(datasetDims());
  if (dims!=expected){
     auto shape=[](const vector<uint64_t>& d){string s("(");
                   for (size_t k=0;k<d.size();++k) s+=((k>0)?", ":"")+make_string(d[k]);
                   return s+")";};
     errorLaph(make_str("the dataset ",dset," of the file ",m_filename," has the shape ",shape(dims),
                        ", but this computation needs ",shape(expected)));}
  if (h5.getNumber(dset)!=H5Number::Complex128){
     errorLaph(make_str("the dataset ",dset," of the file ",m_filename," does not hold complex doubles"));}}

    // every rank reads its rows
 {HDF5Handler h5(m_filename,HDF5Handler::Mode::ReadOnly,HDF5Handler::Sharing::Collective);
  transfer(h5,false);}
 rebuild_missing();
 m_modified=false;
 return true;
}


void PerambulatorH5File::write()
{
 const string tmp(HDF5Handler::temporaryName(m_filename));
 const string dset(LaphH5Layout::datasetName(m_layout.kind));
 HDF5Handler::makeParentFolders(m_filename);

    // (1) the primary rank creates the file under its temporary name: the owner's attributes and small datasets,
    //     the completeness attributes, and the main dataset, allocated but not yet written
 {HDF5Handler h5(tmp,HDF5Handler::Mode::Create,HDF5Handler::Sharing::Primary);
  m_writer(h5);
  LaphH5Layout::writeCompleteness(h5,numRecords(),numMissingRecords());
  h5.createDataset(dset,H5Number::Complex128,datasetDims());}

    // (2) all ranks write their rows together
 {HDF5Handler h5(tmp,HDF5Handler::Mode::ReadWrite,HDF5Handler::Sharing::Collective);
  transfer(h5,true);}

    // (3) the complete file replaces the previous one (atomic rename)
 HDF5Handler::commitTemporary(tmp,m_filename);
 m_modified=false;
}


PerambulatorH5File::MergeCounts PerambulatorH5File::mergeFrom(const PerambulatorH5File& other, bool overwrite)
{
 if ((other.datasetDims()!=datasetDims())||(other.m_layout.recordAxes!=m_layout.recordAxes)
    ||(other.m_row_begin!=m_row_begin)||(other.m_row_end!=m_row_end)){
    errorLaph(make_str("PerambulatorH5File::mergeFrom: ",other.m_filename," and ",m_filename,
                       " do not have the same layout"));}
 uint64_t counts[4]={0,0,0,0};     // added, identical, replaced, conflicts
 for (size_t i=0;i<m_data.size();++i){
    const complex<double>& theirs=other.m_data[i];
    if (is_missing(theirs)) continue;             // nothing to take
    complex<double>& ours=m_data[i];
    if (is_missing(ours)){ours=theirs; ++counts[0];}
    else if (ours==theirs) ++counts[1];
    else if (overwrite){ours=theirs; ++counts[2];}
    else ++counts[3];}
 allreduce_sum(counts,4);
 MergeCounts result;
 result.added=counts[0];
 result.identical=counts[1];
 result.replaced=counts[2];
 result.conflicts=counts[3];
    // the same decision on all ranks (the counts are global): rebuild_missing is collective
 if ((result.added>0)||(result.replaced>0)){
    m_modified=true;
    rebuild_missing();}
 return result;
}


// *************************************************************************************************************
}
