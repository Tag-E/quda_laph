#ifndef FILE_LIST_INFO_H
#define FILE_LIST_INFO_H

//include local library
#include "tier1_infrastructure/xml_handler.h"

//general namespace for Laph library
namespace LaphEnv {


// ****************************************************************
// *                                                              *
// *  "FileListInfo" stores information about a list of files     *
// *  having a common stub and a numerical suffix from a minimum  *
// *  value to a maximum value.  A file mode is also stored       *
// *  which indicates whether files can be overwritten or not.    *
// *                                                              *
// *  Required XML input for setting the handler info:            *
// *                                                              *
// *   <FileListInfo>                                             *
// *      <FileNameStub>  ...  </FileNameStub>                    *
// *      <MaxFileNumber> ...  </MaxFileNumber> (default=0)       *
// *      <MinFileNumber> ...  </MinFileNumber> (default=0)       *
// *      <FileMode>      ...  </FileMode>   (optional)           *
// *   </FileListInfo>                                            *
// *                                                              *
// *  FileMode can be omitted (no overwrite) or can be set to     *
// *  "overwrite".                                                *
// *                                                              *
// *  The perambulator files (PerambulatorHandler) are HDF5       *
// *  files named after the stub, one per source time             *
// *  (LaphH5Layout::fileName): they do not use MinFileNumber     *
// *  and MaxFileNumber (the handler says so when they are        *
// *  given).                                                     *
// *                                                              *
// ****************************************************************


/** @brief The stub and the mode of the output files of a perambulator task.
 *
 *  The perambulator handlers write one HDF5 file per source time (or per pair of
 *  source and sink time), named by LaphH5Layout::fileName from the stub.  The
 *  overwrite flag allows the records already in the files to be computed and
 *  written again (overwrite mode) or forbids it (protect mode, the default).
 *  Configuration is parsed from a @c \<FileListInfo\> XML block; the class can
 *  also be constructed directly from its constituent parameters.
 *
 *  The suffix range (@c MinFileNumber, @c MaxFileNumber) numbered the earlier
 *  binary files @c stub.N: it is still read and stored, and ignored
 *  (isSuffixRangeGiven() lets the handlers say so).
 */
class FileListInfo
{

   std::string m_file_stub;            // stub of files to handle
   int m_max_file_number;              //maximum value for suffix
   int m_min_file_number;              //minimum value for suffix
   bool m_overwrite_mode;              //overwrite mode
   bool m_suffix_range_given;          //true if <MinFileNumber> or <MaxFileNumber> was in the XML input


 //public methods and attributes
 public:

   // Constructors, destructors and operator overloads //

   FileListInfo(const XMLHandler& xml_in);

   FileListInfo(const XMLHandler& xml_in, const std::string& outertag);

   FileListInfo(const std::string& stub, int min_suffix, int max_suffix,
                bool over_write=false);

   FileListInfo(const FileListInfo& fin);

   FileListInfo& operator=(const FileListInfo& fin);

   //set overwrite mode to true
   void setOverWrite() {m_overwrite_mode=true;}

   //set overwrite mode to false
   void setNoOverWrite() {m_overwrite_mode=false;}

   ~FileListInfo(){}


   // Getters  and other methods //

   //get file stub
   std::string getFileStub() const { return m_file_stub; }

   //get max file number (suffix)
   int getMaxFileNumber() const { return m_max_file_number; }
  
   //get min file number (suffix)
   int getMinFileNumber() const { return m_min_file_number; }

   //get overwrite mode
   bool isModeOverwrite() const { return m_overwrite_mode; }

   //true if the XML input had <MinFileNumber> or <MaxFileNumber>: the HDF5 perambulator files (one per source
   //time, named after the stub) do not use them, and the handlers say so when they are given
   bool isSuffixRangeGiven() const { return m_suffix_range_given; }

   bool operator==(const FileListInfo& rhs) const;



   //output file list info to xml file
   void output(XMLHandler& xmlout) const;

   //output file list info to string
   std::string str() const;

   //output file list info to string from xml output with indentation
   std::string output(int indent = 0) const;

 //private methods and attributes
 private:

   // Setters // 

   //set file list info from xml file
   void set_info(const XMLHandler& xml_in);

   //set file list info
   void set_info(const std::string& stub, int min_suffix, 
                 int max_suffix, bool over_write);

};


// ***************************************************************
}
#endif  
