//include local library headers
#include "tier3_io/filelist_info.h"
#include "tier1_infrastructure/laph_stdio.h"
#include "tier1_infrastructure/utils.h"

//std namespace
using namespace std;

//general namespace for Laph library
namespace LaphEnv {

 // *************************************************************

// FileListInfo constructors //

FileListInfo::FileListInfo(const XMLHandler& xml_in)
   : m_suffix_range_given(false)
{
 XMLHandler xmlr(xml_in,"FileListInfo");
 set_info(xmlr);
}


FileListInfo::FileListInfo(const XMLHandler& xml_in, const string& outertag)
   : m_suffix_range_given(false)
{
 XMLHandler xmlq(xml_in,outertag);
 XMLHandler xmlr(xmlq,"FileListInfo");
 set_info(xmlr);
}


FileListInfo::FileListInfo(const std::string& stub, int min_suffix, 
                           int max_suffix, bool over_write)
   : m_suffix_range_given(false)
{
 try{set_info(stub,min_suffix,max_suffix,over_write);}
 catch(const std::exception& msg){
    errorLaph(make_strf("invalid FileListInfo construction\n %s",msg.what()));}
}

// FileListInfo other methods //

//set file list info from xml file
void FileListInfo::set_info(const XMLHandler& xmlin)
{
 XMLHandler xmlr(xmlin);
 string stub;
 xmlread(xmlr,"FileNameStub",stub,"FileListInfo");
 int min_suffix=0;
 if (xml_tag_count(xmlr,"MinFileNumber")==1)
    xmlread(xmlr,"MinFileNumber",min_suffix,"FileListInfo");
 int max_suffix=0;
 if (xml_tag_count(xmlr,"MaxFileNumber")==1)
    xmlread(xmlr,"MaxFileNumber",max_suffix,"FileListInfo");
 m_suffix_range_given=(xml_tag_count(xmlr,"MinFileNumber")>0)||(xml_tag_count(xmlr,"MaxFileNumber")>0);
 bool overwrite = false;  // protect mode
 if (xml_tag_count(xmlr,"FileMode")==1){
    string fmode;
    xmlread(xmlr,"FileMode",fmode,"FileListInfo");
    fmode=tidyString(fmode);
    if (fmode=="overwrite") overwrite=true;}
 try{set_info(stub,min_suffix,max_suffix,overwrite);}
 catch(const std::exception& msg){
    xmlreadfail(xmlr,"FileListInfo",msg.what());}
}


//set file list info
void FileListInfo::set_info(const std::string& stub, int min_suffix, 
                            int max_suffix, bool over_write)
{
 m_file_stub=tidyString(stub);
 if (m_file_stub.empty()){
    throw(std::invalid_argument("Blank file name in FileListInfo"));}
 m_max_file_number=max_suffix;
 m_overwrite_mode = over_write;  // protect mode
 m_min_file_number=min_suffix;
 if ((m_min_file_number>m_max_file_number)||(m_min_file_number<0)){
    throw(std::invalid_argument("minimum file number > maximum file number in FileListInfo"));}
} 


FileListInfo::FileListInfo(const FileListInfo& fin)
   : m_file_stub(fin.m_file_stub), 
     m_max_file_number(fin.m_max_file_number),
     m_min_file_number(fin.m_min_file_number),
     m_overwrite_mode(fin.m_overwrite_mode),
     m_suffix_range_given(fin.m_suffix_range_given) {}


FileListInfo& FileListInfo::operator=(const FileListInfo& fin)
{
 m_file_stub=fin.m_file_stub;
 m_max_file_number=fin.m_max_file_number;
 m_min_file_number=fin.m_min_file_number;
 m_overwrite_mode=fin.m_overwrite_mode;
 m_suffix_range_given=fin.m_suffix_range_given;
 return *this;
}


//get file name as stub.suffix
std::string FileListInfo::getFileName(int suffix) const
{
 stringstream fs;
 fs << m_file_stub << "." << suffix;
 return fs.str();
}

//get lowest suffix not yet used
int FileListInfo::getFirstAvailableSuffix(bool global_mode) const
{
 for (int suffix=m_min_file_number;suffix<=m_max_file_number;suffix++){
    string filename=getFileName(suffix);
    if (!fileExists(filename)) return suffix;}
 printLaph("no suffix numbers are available for writing\n ... increase maxFilenumber");
 throw(std::invalid_argument("error"));
}


bool FileListInfo::operator==(const FileListInfo& in) const
{
 return  ((m_file_stub==in.m_file_stub)           
        &&(m_max_file_number==in.m_max_file_number)
        &&(m_min_file_number==in.m_min_file_number));
}


//output file list info to xml file
void FileListInfo::output(XMLHandler& xmlout) const
{
 xmlout.set_root("FileListInfo");
 xmlout.put_child("FileNameStub",m_file_stub);
 xmlout.put_child("MinFileNumber",make_string(m_min_file_number));
 xmlout.put_child("MaxFileNumber",make_string(m_max_file_number));
 if (m_overwrite_mode) xmlout.put_child("FileMode","overwrite");
 else xmlout.put_child("FileMode","protect");
}

//output file list info to string
string FileListInfo::str() const
{
 XMLHandler xmlout;
 output(xmlout);
 return xmlout.str();
}

//output file list info to string from xml output with indentation
string FileListInfo::output(int indent) const
{
 XMLHandler xmlout;
 output(xmlout);
 return xmlout.output(indent);
}

// ***************************************************************
}

