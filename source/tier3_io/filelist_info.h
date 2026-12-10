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
// ****************************************************************


/** @brief Describes a numbered list of files sharing a common filename stub.
 *
 *  Filenames take the form @c stub.N for integer @c N in
 *  [@c MinFileNumber, @c MaxFileNumber].  An optional overwrite flag
 *  is passed on to the data handlers (data_io_handler.h): it allows the
 *  records already in the files to be overwritten (overwrite mode) or
 *  forbids it (protect mode, the default).  Files are never erased.  Configuration is
 *  parsed from a @c \<FileListInfo\> XML block; the class can also be
 *  constructed directly from its constituent parameters.
 */
class FileListInfo
{

   std::string m_file_stub;            // stub of files to handle
   int m_max_file_number;              //maximum value for suffix
   int m_min_file_number;              //minimum value for suffix
   bool m_overwrite_mode;              //overwrite mode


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

   bool operator==(const FileListInfo& rhs) const;



   //get file name as stub.suffix
   std::string getFileName(int suffix) const;

   //get lowest suffix not yet used
   int getFirstAvailableSuffix(bool global_mode=true) const;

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
