//import local header files
#include "tier1_infrastructure/laph_stdio.h"
#include "tier1_infrastructure/utils.h"


// general namespace for Laph library
namespace LaphEnv {


// *************************************************************

//function to cast a message to string
std::string make_str(const std::string& mesg)
{
 return mesg;
}

//function to cast chart* to string
std::string charstar_to_string(const char* buffer, int checklength)
{
 //cast char* to string
 std::string result(buffer);
 
 //check for buffer overflow
 if (int(result.length())>=checklength){
    throw(std::invalid_argument("Buffer overflow in make_strf"));}

 //return result
 return result;
}


// *************************************************************

//function for printing to stdout only from rank 0
void printLaph(const std::string& mesg)
{
 //if process with rank 0
 if (isPrimaryRank()){

   //print message to stdout
    std::cout << mesg <<std::endl;
    std::cout.flush();}

}

//function for printing on all rank and aborting the program
void errorLaph(const std::string& mesg, bool abort)
{

//if parallel architecture
#ifdef ARCH_PARALLEL
 std::string errmsg("Error from rank ");
 errmsg+=make_string(comm_rank());
 errmsg+=": "+mesg;

//if sequential architecture
#else
 std::string errmsg("Error: ");
 errmsg+=mesg;
#endif

 //print of error message
 std::cout << errmsg<<std::endl;

 //abort program if requested
 if (abort){
    laph_abort();}

}

// *************************************************************
}
