#ifndef LAPH_UTILS_H
#define LAPH_UTILS_H

//include local headers
#include "tier1_infrastructure/xml_handler.h"

// general namespace for Laph library
namespace LaphEnv {


// *********************************************************

    //  Tests if file having name "file_name" exists on disk: works
    //  in global or local mode. 

//checks if "file_name" exists on disk: works in global or local mode.
/** @brief Tests whether @p file_name exists on disk.
 *  @param file_name Path to the file to check.
 *  @param global_mode If @c true (default), rank 0 performs the check and broadcasts
 *         the result so all ranks agree (a collective call: every rank must make it);
 *         if @c false, each rank checks independently.
 *  @return @c true if a file or folder of that name exists (readability is not tested).
 */
bool doesFileExist(const std::string& file_name, bool global_mode=true);

    //  Tests if file having name "file_name" exists: works
    //  in global or local mode. 

//checks if "file_name" exists on disk: works in global or local mode.
/** @brief Alias for doesFileExist(). */
bool fileExists(const std::string& file_name, bool global_mode=true);

  // Removes tabs and newline characters, then trims
  // leading and trailing blanks of the string.  If the
  // string starts with "_NOM", the string is cleared.

//return inputs string in a more tidy version
/** @brief Strips tabs and newlines from @p filename, trims surrounding whitespace,
 *  and returns an empty string if the result starts with @c "NOM_"
 *  (the legacy sentinel meaning "no file").
 */
std::string tidyNameOfFile(const std::string& filename);



// *********************************************************

   // Returns true if this rank is the primary one (rank 0), false otherwise;
   // always returns true if serial (non-parallel)

//returns true if the rank is 0 or architecture is serial, false otherwise
/** @brief Returns @c true on rank 0, or always @c true in serial builds. */
bool isPrimaryRank();



// *********************************************************

   // Sends a string from from rank "send_rank" to all other ranks

// Sends the string "stringData" from rank "send_rank" to all other ranks
/** @brief Broadcasts a string from @p send_rank to every other MPI rank (a collective call).
 *  @param[in,out] stringData String to broadcast; overwritten on all non-sending ranks.
 *  @param[in] send_rank Rank that owns the string to send (default 0).  The length and the
 *         characters are taken on rank 0 whatever @p send_rank is, so only 0 works.
 *  @note No-op in serial builds.
 */
void broadcastString(std::string& stringData, int send_rank=0);



// *********************************************************

    //  This does a logical "and" of all of the boolean variables "flag"
    //  on each rank, and returns the result to the primary rank.
    
/** @brief MPI_Allreduce of @p flag with MPI_LAND; returns the global AND to all ranks.
 *  In serial builds returns @p flag unchanged.
 */
bool globalAnd(const bool& flag);

    //  This returns the maximum value of "ival" on all ranks,
    //  and returns the result to the primary rank.
    
/** @brief MPI_Allreduce of @p uival with MPI_MAX; returns the global maximum to all ranks. */
uint globalMax(const uint& uival);

/** @brief MPI_Allreduce of @p rval with MPI_MAX; returns the global maximum to all ranks. */
float globalMax(const float& rval);

/** @brief MPI_Allreduce of @p rval with MPI_MAX; returns the global maximum to all ranks. */
double globalMax(const double& rval);

    //  This returns the minimum value of "ival" on all ranks,
    //  and returns the result to the primary rank.
    
/** @brief MPI_Allreduce of @p uival with MPI_MIN; returns the global minimum to all ranks. */
uint globalMin(const uint& uival);

     // Returns true if "ival" has the same value on all ranks; false otherwise.

/** @brief Returns @c true if @p ival is identical on every MPI rank.
 *  @note Uses a min-reduce of @c {-ival, ival} to detect disagreement without an all-gather.
 *  Always returns @c true in serial builds.
 */
bool isIntegerSameAllRanks(const int& ival);

     // Returns true if boolean "bval" has the same value on all ranks; false otherwise.

/** @brief Returns @c true if @p bval is identical on every MPI rank.
 *  @note Uses two MPI_LAND reductions (once for all-true, once for all-false).
 *  Always returns @c true in serial builds.
 */
bool isBooleanSameAllRanks(bool bval);



// *********************************************************

     // convert a vector of int to a vector of unsigned int

/** @brief Element-wise cast of @p ivector from @c int to @c uint. */
std::vector<uint> unsign(const std::vector<int>& ivector);



// *********************************************************

#ifdef ARCH_PARALLEL

    // Send from one mpi rank to another (blocking)

/** @brief Blocking point-to-point transfer of @p nbytes bytes from @p send_rank to @p recv_rank.
 *  @param buffer Memory to send (on @p send_rank) or receive into (on @p recv_rank).
 *  @param nbytes Number of bytes to transfer.
 *  @param send_rank MPI rank of the sender.
 *  @param recv_rank MPI rank of the receiver.
 *  @note A collective call: every rank must make it, not only the two concerned, since all
 *        ranks meet at a comm_barrier() after the exchange.  No-op if @p send_rank == @p recv_rank.
 *        @p nbytes is passed to MPI as an @c int, so at most 2 GiB are sent.
 */
void commSendRecv(void *buffer, size_t nbytes, int send_rank, int recv_rank);

/** @return Total number of MPI ranks, delegating to @c quda::comm_size(). */
size_t comm_size();  // number of MPI ranks

/**
 * @brief Broadcast from the root rank
 * @param[in,out] data The data to be read from on the root rank, and written to on all other ranks
 * @param[in] nbytes The size in bytes of data to be broadcast
 * @param[in] root The process that will be broadcasting
 */
void comm_broadcast(void *data, size_t nbytes, int root = 0);

/** @brief Multi-process barrier that applies to the present communicator */
void comm_barrier();

/** @return Rank id of this process */
int comm_rank();

/** @brief Returns the Cartesian grid coordinate of the current process along
 *  the given dimension, delegating to @c quda::commCoords().
 */
int commCoords(int);

#endif

/** @brief Releases GPU device resources via @c QudaInfo::clearDevice() then terminates via @c errorQuda(). */
void laph_abort();



// **********************************************************************

   //  Extracts the integer value from the child tag named "tagname"
   //  in the XMLhandler "xmlin", and saves it in "ivalues[index]",
   //  incrementing "index" afterwards. If "optional" is true,
   //  the "default_value" is stored if the child tag cannot be 
   //  found.  If not optional and the child tag cannot be found,
   //  an exception is thrown.

/** @brief Reads child XML tag @p tagname from @p xmlin, parses its content as @c int,
 *  stores the result at @c ivalues[index], then increments @p index.
 *  @param xmlin XML handler whose child tags are searched.
 *  @param tagname Name of the child tag whose text content is parsed.
 *  @param ivalues Flat parameter vector; the parsed @c int is placed at @c ivalues[index].
 *  @param index Cursor into @p ivalues; incremented on return.
 *  @param optional If @c true, @p default_value is stored, without any message, when the tag is
 *         absent, empty, present more than once, or its text cannot be parsed as @c int.
 *  @param default_value Value stored in those cases when @p optional is @c true.
 *  @throws @c std::invalid_argument, if @p optional is @c false, in those same cases.
 */
void xmlsetQLInt(XMLHandler& xmlin, const std::string& tagname,
                 std::vector<int>& ivalues, int& index,
                 bool optional=false, int default_value=0);

/** @brief Reads child XML tag @p tagname from @p xmlin, parses @c "true"/@c "false" as @c int (1/0),
 *  stores the result at @c ivalues[index], then increments @p index.
 *  @param xmlin XML handler whose child tags are searched.
 *  @param tagname Name of the child tag whose text must be @c "true" or @c "false".
 *  @param ivalues Flat parameter vector; 1 or 0 is placed at @c ivalues[index].
 *  @param index Cursor into @p ivalues; incremented on return.
 *  @param optional If @c true, @c int(@p default_value) is stored, without any message, when the tag
 *         is absent, empty, present more than once, or its text is neither @c "true" nor @c "false".
 *  @param default_value Bool default used in those cases when @p optional is @c true.
 *  @throws @c std::invalid_argument, if @p optional is @c false, in those same cases.
 */
void xmlsetQLBool(XMLHandler& xmlin, const std::string& tagname,
                  std::vector<int>& ivalues, int& index,
                  bool optional=false, bool default_value=false);

/** @brief Reads child XML tag @p tagname from @p xmlin, parses its content as @c double,
 *  stores the result at @c rvalues[index], then increments @p index.
 *  @param xmlin XML handler whose child tags are searched.
 *  @param tagname Name of the child tag whose text content is parsed.
 *  @param rvalues Flat parameter vector; the parsed @c double is placed at @c rvalues[index].
 *  @param index Cursor into @p rvalues; incremented on return.
 *  @param optional If @c true, @p default_value is stored, without any message, when the tag is
 *         absent, empty, present more than once, or its text cannot be parsed as @c double.
 *  @param default_value Value stored in those cases when @p optional is @c true.
 *  @throws @c std::invalid_argument, if @p optional is @c false, in those same cases.
 */
void xmlsetQLReal(XMLHandler& xmlin, const std::string& tagname,
                  std::vector<double>& rvalues, int& index,
                  bool optional=false, double default_value=0.0);

/** @brief Reads child XML tag @p tagname from @p xmlin, parses exactly @p nvalues
 *  whitespace-separated @c int values, stores them starting at @c ivalues[index],
 *  then increments @p index by @p nvalues.
 *  @param xmlin XML handler whose child tags are searched.
 *  @param tagname Name of the child tag whose text contains the integer list.
 *  @param ivalues Flat parameter vector; parsed values are written starting at @c ivalues[index].
 *  @param index Cursor into @p ivalues; incremented by @p nvalues on return.
 *  @param nvalues Exact number of integers expected in the tag's text content.
 *  @param optional If @c true, @p default_value is stored, without any message, when the tag is
 *         absent, empty, present more than once, or does not contain exactly @p nvalues integers.
 *  @param default_value Vector of @p nvalues defaults used in those cases when @p optional is @c true.
 *  @throws @c std::invalid_argument, if @p optional is @c false, in those same cases.
 */
void xmlsetQLIntVector(XMLHandler& xmlin, const std::string& tagname,
                       std::vector<int>& ivalues, int& index, int nvalues,
                       bool optional=false, const std::vector<int>& default_value={});

   //  Similar to the above routine, except the value is an enum.
   //  The actual value to be read must be a string, and the string
   //  must match one of the strings in "xmlchoices".  If no match
   //  found and not optional, an exception is thrown.  Note that
   //  the **index** in xmlchoices is saved, not the string itself.
   //  If optional and no tag found, the default index is saved.

/** @brief Reads child XML tag @p tagname from @p xmlin, matches its string content against
 *  @p xmlchoices, and stores the matching index at @c ivalues[index], then increments @p index.
 *  @param xmlin XML handler whose child tags are searched.
 *  @param tagname Name of the child tag whose text is matched against the allowed strings.
 *  @param xmlchoices Ordered list of valid string values; the matched position becomes the stored enum value.
 *  @param ivalues Flat parameter vector; the matched index is placed at @c ivalues[index].
 *  @param index Cursor into @p ivalues; incremented on return.
 *  @param optional If @c true, @p default_index is stored, without any message, when the tag is
 *         absent, empty or present more than once.
 *  @param default_index Index into @p xmlchoices used in those cases when @p optional is @c true.
 *  @throws @c std::invalid_argument if the text does not match any entry in @p xmlchoices (even
 *          when @p optional is @c true), and, if @p optional is @c false, in the cases above.
 */
void xmlsetQLEnum(XMLHandler& xmlin, const std::string& tagname,
                  const std::vector<std::string>& xmlchoices,
                  std::vector<int>& ivalues, int& index,
                  bool optional=false, int default_index=0);


   //  Outputs the integer value into "xmlout" using value stored in
   //  "ivalues[index]".  "index" is incremented afterwards.

/** @brief Serializes the @c int value @c ivalues[index] as text inside an XMLHandler with root @c tagname, increments @c index. */
XMLHandler xmloutputQLInt(const std::string& tagname, const std::vector<int>& ivalues, 
                          int& index);

/** @brief Serializes the @c bool value @c ivalues[index], converted to int, as text inside an XMLHandler with root @c tagname, increments @c index. */
XMLHandler xmloutputQLBool(const std::string& tagname, const std::vector<int>& ivalues, 
                           int& index);

/** @brief Serializes the @c double value @c rvalues[index] as text inside an XMLHandler with root @c tagname, increments @c index. */
XMLHandler xmloutputQLReal(const std::string& tagname, const std::vector<double>& rvalues, 
                           int& index);

/** @brief Serializes @c nvalues consecutive integers from @c ivalues as text inside an XMLHandler with root @c tagname, increments @c index. */
XMLHandler xmloutputQLIntVector(const std::string& tagname, const std::vector<int>& ivalues, 
                                int& index, int nvalues);

/** @brief Serializes an enum value, with mapping giving by @c xmlchoices, as text inside an XMLHandler with root @c tagname, increments @c index. */
XMLHandler xmloutputQLEnum(const std::string& tagname, const std::vector<std::string>& xmlchoices,
                           const std::vector<int>& ivalues, int& index);


   //  Outputs the integer value into "xmlout" using value stored in
   //  "ivalues[index]".  "index" is incremented afterwards.
   //  The "tagname" is not used but is informational.

/** @brief Extracts @c ivalues[index] as @c int, increments @c index; @c tagname is informational. */
int xmlputQLInt(const std::string& tagname, const std::vector<int>& ivalues, int& index);

/** @brief Extracts @c ivalues[index] as @c bool, increments @c index; @c tagname is informational. */
bool xmlputQLBool(const std::string& tagname, const std::vector<int>& ivalues, int& index);

/** @brief Extracts @c rvalues[index] as @c double, increments @c index; @c tagname is informational. */
double xmlputQLReal(const std::string& tagname, const std::vector<double>& rvalues, int& index);

/** @brief Extracts @c nvalues consecutive integers from @c ivalues[index] as @c int, increments @c index; @c tagname is informational. */
std::vector<int> xmlputQLIntVector(const std::string& tagname, const std::vector<int>& ivalues, 
                                   int& index, int nvalues);

/** @brief Uses @c ivalues[index] as a lookup key into @p quda_enums and returns the
 *  corresponding QUDA enum integer; increments @p index. @p tagname is informational only.
 */
int xmlputQLEnum(const std::string& tagname, const std::vector<int>& quda_enums, 
                 const std::vector<int>& ivalues, int& index);

   //  This routine looks for the tag "tagname" in the current children elements
   //  and returns the XML content descending under it, returning an XMLHandler with 
   //  "tagname" as the root; if "tagname" is not found, then an XMLHandler is returned
   //  with just the root tag of "tagname". 

/** @brief Returns an XMLHandler rooted at the child @c tagname of the current node if it exists once, or else a new
 *  document holding only an empty @c <tagname/>; never throws. */
XMLHandler getXML_nofail(XMLHandler xmlin, const std::string& tagname);

// *************************************************************************************
}
#endif
