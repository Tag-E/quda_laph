#ifndef VERBOSITY_INFO_H
#define VERBOSITY_INFO_H

//include local headers
#include "tier1_infrastructure/xml_handler.h"

//include quda headers
#include "quda.h"


// general namespace for Laph library
namespace LaphEnv {


// ****************************************************************
// *                                                              *
// *  "Verbosity" stores information about the requested level    *
// *  of output. The different levels are "none", "low",          *
// *  "med" or "medium", and "high" or "full".                    *
// *                                                              *
// *  Required XML input for setting the info:                    *
// *                                                              *
// *   <Verbosity>low</Verbosity>                                 *
// *                                                              *
// ****************************************************************

/**
 * @brief Wraps QUDA's verbosity enum with XML parsing and a human-friendly interface.
 *
 * Stores one of four levels — none, low, medium, high — as a @c QudaVerbosity_s value.
 * Can be constructed from an XML node (@c <Verbosity>low</Verbosity>), a string, or an
 * integer (0–3).  All setter methods return @c *this to allow chaining.
 */
class Verbosity
{

  //private class variable storing the verbosity level (as a quda enum value)
   QudaVerbosity_s level;

 //public methods and attributes
 public:

   // constructors //

   // construct from XML input file
   Verbosity(XMLHandler& xml_in)
   {set_info(xml_in);}
   
   // construct from string input (expects one of "none", "low", "medium" or "med", "high" or "full")
   Verbosity(const std::string& tagstring)
   {set_info(tagstring);}
   
   // construct from int input (expects 0 for none, 1 for low, 2 for medium, 3 or higher for high)
   Verbosity(int ivalue)
   {set_info(ivalue);}
   
   // default constructor, sets to "none"
   Verbosity() {level=QUDA_SILENT;}

   // copy constructor
   Verbosity(const Verbosity& vin) : level(vin.level) {}


   // setters //

   // assignment operator
   Verbosity& operator=(const Verbosity& vin)
   {level=vin.level; return *this;}
   
   // set verbosity level to none
   Verbosity& setToNone()
   {level=QUDA_SILENT; return *this;}

   // set verbosity level to low
   Verbosity& setToLow()
   {level=QUDA_SUMMARIZE; return *this;}

   // set verbosity level to medium
   Verbosity& setToMedium()
   {level=QUDA_VERBOSE; return *this;}

   // set verbosity level to full/high
   Verbosity& setToFull()
   {level=QUDA_DEBUG_VERBOSE; return *this;}
   
   // set verbosity level to full/high
   Verbosity& setToHigh()
   {level=QUDA_DEBUG_VERBOSE; return *this;}
   
       // set using "none", "low", "med", "medium", "high", "full"
   Verbosity& setByString(const std::string& invalue)
   {set_info(invalue); return *this;}

       // set using 0 (none), 1 (low), 2 (medium), 3 (high)
   Verbosity& setByInt(int ivalue)
   {set_info(ivalue); return *this;}


   //destructor
   ~Verbosity(){}


   // getters and other methods //

   // get the quda enum value for the verbosity level
   QudaVerbosity_s getQudaValue() const {return level;}
   
   // overload operator() to return the quda enum value for the verbosity level
   QudaVerbosity_s operator()() const {return level;}
   
   // return True if the verbosity level is "none"
   bool isNone() const {return (level==QUDA_SILENT);}

   // return True if the verbosity level is "low"
   bool isLow() const {return (level==QUDA_SUMMARIZE);}

   // return True if the verbosity level is "medium"
   bool isMedium() const {return (level==QUDA_VERBOSE);}

   // return True if the verbosity level is "high" / "full"
   bool isHigh() const {return (level==QUDA_DEBUG_VERBOSE);}

   // return True if the verbosity level is "low" or higher
   bool isLowOrHigher() const {return (level>=QUDA_SUMMARIZE);}

  // return True if the verbosity level is "medium" or higher
   bool isMediumOrHigher() const {return (level>=QUDA_VERBOSE);}

   // overload of equality operator (True if verbosity levels are the same)
   bool operator==(const Verbosity& rhs) const
   {return level==rhs.level;}

   /** @brief Serialises the verbosity level as a @c <Verbosity> XML node into @p xmlout. */
   void output(XMLHandler& xmlout) const;

   /** @brief Returns the verbosity level as an XML string, e.g. @c "<Verbosity>low</Verbosity>". */
   std::string str() const;

   /** @brief Returns a human-readable string describing the active level, e.g. @c "Verbosity set to low: SUMMARIZE". */
   std::string message() const;
   

 //private methods
 private:

   // setters //

   // set verbosity level from XML input
   void set_info(XMLHandler& xml_in);

   // set verbosity level from string input
   void set_info(const std::string& instr);

   // set verbosity level from int input
   void set_info(int ivalue);

};


/**
 * @brief Reads a @c <Verbosity> node from @p xmlin into @p v if present.
 * @return @c true if the tag was found and @p v was updated; @c false if the tag is absent.
 * @throws std::invalid_argument if the current node of @p xmlin and its children hold more
 *         than one @c <Verbosity> tag, or an empty one.
 */
bool xml_read_if(XMLHandler& xmlin, Verbosity& v);


// *************************************************************
}
#endif
