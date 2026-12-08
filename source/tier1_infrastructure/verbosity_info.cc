// include local headers
#include "tier1_infrastructure/verbosity_info.h"
#include "tier1_infrastructure/laph_stdio.h"

//std namespace
using namespace std;

// general namespace for Laph library
namespace LaphEnv {

 // *************************************************************


// private setters for Verbosity class //

// set verbosity level from XML input
void Verbosity::set_info(XMLHandler& xmlin)
{

 //read verbosity string from XML file
 string tagvalue;
 xmlread(xmlin,"Verbosity",tagvalue,"QudaLaph");

 //set verbosity level from string
 set_info(tagvalue);

}

// set verbosity level from string input
void Verbosity::set_info(const std::string& tagvalue)
{
 //maps strings to QUDA enum values
 if (tagvalue=="none"){
    level=QUDA_SILENT;}
 else if (tagvalue=="low"){
    level=QUDA_SUMMARIZE;}
 else if ((tagvalue=="medium")||(tagvalue=="med")){
    level=QUDA_VERBOSE;}
 else if ((tagvalue=="high")||(tagvalue=="full")){
    level=QUDA_DEBUG_VERBOSE;}
 else{
    errorLaph("Invalid input string for verbosity");}
}

// set verbosity level from int input
void Verbosity::set_info(int ivalue)
{
 //maps ints to QUDA enum values
 if (ivalue<=0){
    level=QUDA_SILENT;}
 else if (ivalue==1){
    level=QUDA_SUMMARIZE;}
 else if (ivalue==2){
    level=QUDA_VERBOSE;}
 else{
    level=QUDA_DEBUG_VERBOSE;}
}

// method to write verbosity level to XML output
void Verbosity::output(XMLHandler& xmlout) const
{

 //maps QUDA enum values to strings
 string value;
 if (level==QUDA_SILENT) value="none";
 else if (level==QUDA_SUMMARIZE) value="low";
 else if (level==QUDA_VERBOSE) value="medium";
 else value="high";
 
 //write string value for "Verbosity" in XML file
 xmlout.set_root("Verbosity",value);

}

// return string with verbosity level in XML format
std::string Verbosity::str() const
{
 //sets the Verbosity tag in the XML file using the output() method
 XMLHandler xmlout;
 output(xmlout);

 //returns the string representation of the XML file
 return xmlout.str();

}

// return string message with info about the verbosity level
std::string Verbosity::message() const
{
 //maps QUDA enum value to message string to be displayed as output
 if (level==QUDA_SILENT){
    return string("Verbosity set to none: SILENT");}
 else if (level==QUDA_SUMMARIZE){
    return string("Verbosity set to low: SUMMARIZE");}
 else if (level==QUDA_VERBOSE){
    return string("Verbosity set to medium: VERBOSE");}
 else{
    return string("Verbosity set to high: DEBUG_VERBOSE");}
}

   // Optionally reads if present.  Return true if read, false otherwise
   
// returns True if verbosity info is read from XLM input, False if not present
bool xml_read_if(XMLHandler& xmlin, Verbosity& v)
{
 // if the "Verbosity" tag is in the XML file, read it, set it and return True
 if (xml_tag_count(xmlin,"Verbosity")>=1){
    Verbosity vv(xmlin);
    v=vv;
    return true;}

 // if the "Verbosity" tag is not present return False
 return false;

}

// ***************************************************************
}

