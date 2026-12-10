#ifndef LAPH_STDIO_H
#define LAPH_STDIO_H


// import libraries cpp
#include <string>
#include <sstream>


// *********************************************************************
// *                                                                   *
// *  This file provides the functions                                 *
// *                                                                   *
// *      printLaph(const std::string& mesg)                           *
// *      errorLaph(const std::string& mesg, bool abort=true)          *
// *      make_str(const std::string& startmesg, ...)                  *
// *      make_strf(const std::string& format, ...)                    *
// *                                                                   *
// *********************************************************************

// *********************************************************************
// *                                                                   *
// *      printLaph(const std::string& mesg)                           *
// *                                                                   *
// *  This function prints a message to standard output only from      *
// *  the primary MPI rank.  An end-of-line character is inserted      *
// *  at the end of the message.  The user should use the              *
// *  make_str(...) or make_strf(...) to make the message.             *
// *  Typical usage:                                                   *
// *                                                                   *
// *      double x=5.6;                                                *
// *      printLaph(make_str("Value of x is ",x));                     *
// *                                                                   *
// *********************************************************************

// *********************************************************************
// *                                                                   *
// *      errorLaph(const std::string& mesg, bool abort=true)          *
// *                                                                   *
// *  This function prints a message to standard output from every     *
// *  MPI rank.  An end-of-line character is inserted at the end of    *
// *  the message.  The user should use the make_str(...) or           *
// *  make_strf(...) to make the message.  If "abort" is true, then    *
// *  the program aborts due to the error condition.                   *
// *  Typical usage:                                                   *
// *                                                                   *
// *      double x=-5.6;                                               *
// *      if (x<0.0){                                                  *
// *         errorLaph(make_str("Bad value of x is ",x),true);}        *
// *                                                                   *
// *********************************************************************

// *********************************************************************
// *                                                                   *
// *      make_str(mesg,t1,t2,....)                                    *
// *                                                                   *
// *  This routine returns a string formed by concatenating the        *
// *  strings associated with mesg, t1, t2, ... in order.  A           *
// *  stringstream is used.  The objects in t1, t2, ... have to have   *
// *  an operator<< defined.  For formatting the strings, io           *
// *  manipulators can be used.  Currently, there is a maximum of 8    *
// *  arguments after the original "mesg" string. A usage example      *
// *  would be                                                         *
// *                                                                   *
// *      string mesg("This is start of message k = ");                *
// *      int k=6;                                                     *
// *      float x=4.232;                                               *
// *      make_str(mesg,k," and x = ",std::setprecision(12),x);        *
// *                                                                   *
// *********************************************************************

// *********************************************************************
// *                                                                   *
// *      make_strf(fmt,t1,t2,...)                                     *
// *                                                                   *
// *  This routine returns a string using sprintf, except that t1,t2,..*
// *  can be C++ strings: they don't have to be null-terminanted       *
// *  C-style strings. This eliminates the annoying need to use        *
// *  .c_str() for strings. Currently, there is a maximum of 12        *
// *  arguments after the "fmt" string. In case you forget how to      *
// *  form the format string, reminders are below (end of line is "\n")*
// *  For complex number, you need to use the real and imaginary parts *
// *  separately as floats.                                            *
// *                                                                   *
// *  Each format specifier must have the form                         *
// *         %[flags][width][.precision]specifier                      *
// *  Specifier characters:                                            *
// *     %d or %i -> integer (signed or unsigned)                      *
// *     %u -> unsigned integer                                        *
// *     %f -> floating point                                          *
// *     %e -> scientific notation float                               *
// *     %g -> shortest of %f or %e                                    *
// *     %c -> character                                               *
// *     %s -> string                                                  *
// *  Flags:                                                           *
// *     -  left-justify (right is default)                            *
// *     +  print sign (prints + for positive)                         *
// *  Width:                                                           *
// *     minimum width of field in characters                          *
// *  Precision:                                                       *
// *     number of decimal places                                      *
// *                                                                   *
// *********************************************************************

// general namespace for Laph library
namespace LaphEnv {

     //  make a string from various components; useful for printing out
     //  informational messages or error messages


//                                                          //
// make_str declaration and overloads for 1 to 12 arguments //
//                                                          //

/** @brief Concatenates a leading string with up to 12 streamable values into a std::string.
 *
 *  Uses std::stringstream internally, so any type with operator<< defined is accepted
 *  (ints, doubles, std::string, IO manipulators such as std::setprecision, etc.).
 *  The base overload handles a single string argument; template overloads for 1–12
 *  additional arguments append each value in order.
 *
 *  @param startmesg  Leading string prepended to all other arguments.
 *  @param argN       Any streamable value (up to 12 additional arguments).
 *  @return           The concatenated std::string.
 */
std::string make_str(const std::string& mesg);

//overload of make_str for string + 1 argument
template <typename T1>
std::string make_str(const std::string& startmesg, const T1& arg1)
{
 std::stringstream sout;
 sout << startmesg << arg1;
 return sout.str();
}

//overload of make_str for string + 2 arguments
template <typename T1, typename T2>
std::string make_str(const std::string& startmesg, const T1& arg1, const T2& arg2)
{
 std::stringstream sout;
 sout << startmesg << arg1 << arg2;
 return sout.str();
}

//overload of make_str for string + 3 arguments
template <typename T1, typename T2, typename T3>
std::string make_str(const std::string& startmesg, const T1& arg1, const T2& arg2, const T3& arg3)
{
 std::stringstream sout;
 sout << startmesg << arg1 << arg2 << arg3;
 return sout.str();
}

//overload of make_str for string + 4 arguments
template <typename T1, typename T2, typename T3, typename T4>
std::string make_str(const std::string& startmesg, const T1& arg1, const T2& arg2, const T3& arg3,
                     const T4& arg4)
{
 std::stringstream sout;
 sout << startmesg << arg1 << arg2 << arg3 << arg4;
 return sout.str();
}

//overload of make_str for string + 5 arguments
template <typename T1, typename T2, typename T3, typename T4, typename T5>
std::string make_str(const std::string& startmesg, const T1& arg1, const T2& arg2, const T3& arg3,
                     const T4& arg4, const T5& arg5)
{
 std::stringstream sout;
 sout << startmesg << arg1 << arg2 << arg3 << arg4 << arg5;
 return sout.str();
}

//overload of make_str for string + 6 arguments
template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6>
std::string make_str(const std::string& startmesg, const T1& arg1, const T2& arg2, const T3& arg3,
                     const T4& arg4, const T5& arg5, const T6& arg6)
{
 std::stringstream sout;
 sout << startmesg << arg1 << arg2 << arg3 << arg4 << arg5 << arg6;
 return sout.str();
}

//overload of make_str for string + 7 arguments
template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7>
std::string make_str(const std::string& startmesg, const T1& arg1, const T2& arg2, const T3& arg3,
                     const T4& arg4, const T5& arg5, const T6& arg6, const T7& arg7)
{
 std::stringstream sout;
 sout << startmesg << arg1 << arg2 << arg3 << arg4 << arg5 << arg6 << arg7;
 return sout.str();
}


//overload of make_str for string + 8 arguments
template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7, typename T8>
std::string make_str(const std::string& startmesg, const T1& arg1, const T2& arg2, const T3& arg3,
                     const T4& arg4, const T5& arg5, const T6& arg6, const T7& arg7, const T8& arg8)
{
 std::stringstream sout;
 sout << startmesg << arg1 << arg2 << arg3 << arg4 << arg5 << arg6 << arg7 << arg8;
 return sout.str();
}

//overload of make_str for string + 9 arguments
template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7, typename T8,
          typename T9>
std::string make_str(const std::string& startmesg, const T1& arg1, const T2& arg2, const T3& arg3,
                     const T4& arg4, const T5& arg5, const T6& arg6, const T7& arg7, const T8& arg8,
                     const T9& arg9)
{
 std::stringstream sout;
 sout << startmesg << arg1 << arg2 << arg3 << arg4 << arg5 << arg6 << arg7 << arg8 << arg9;
 return sout.str();
}

//overload of make_str for string + 10 arguments
template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7, typename T8,
          typename T9, typename T10>
std::string make_str(const std::string& startmesg, const T1& arg1, const T2& arg2, const T3& arg3,
                     const T4& arg4, const T5& arg5, const T6& arg6, const T7& arg7, const T8& arg8,
                     const T9& arg9, const T10& arg10)
{
 std::stringstream sout;
 sout << startmesg << arg1 << arg2 << arg3 << arg4 << arg5 << arg6 << arg7 << arg8 << arg9 << arg10;
 return sout.str();
}

//overload of make_str for string + 11 arguments
template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7, typename T8,
          typename T9, typename T10, typename T11>
std::string make_str(const std::string& startmesg, const T1& arg1, const T2& arg2, const T3& arg3,
                     const T4& arg4, const T5& arg5, const T6& arg6, const T7& arg7, const T8& arg8,
                     const T9& arg9, const T10& arg10, const T11& arg11)
{
 std::stringstream sout;
 sout << startmesg << arg1 << arg2 << arg3 << arg4 << arg5 << arg6 << arg7 << arg8 << arg9 << arg10 << arg11;
 return sout.str();
}

//overload of make_str for string + 12 arguments
template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7, typename T8,
          typename T9, typename T10, typename T11, typename T12>
std::string make_str(const std::string& startmesg, const T1& arg1, const T2& arg2, const T3& arg3,
                     const T4& arg4, const T5& arg5, const T6& arg6, const T7& arg7, const T8& arg8,
                     const T9& arg9, const T10& arg10, const T11& arg11, const T12& arg12)
{
 std::stringstream sout;
 sout << startmesg << arg1 << arg2 << arg3 << arg4 << arg5 << arg6 << arg7 << arg8 << arg9 
      << arg10 << arg11 << arg12;
 return sout.str();
}

/** @brief Adapts C++ types to C-compatible types for use with sprintf inside make_strf.
 *
 *  sprintf is a C variadic function with no knowledge of std::string. These overloads
 *  act as a translation gateway: all primitive numeric and pointer types pass through
 *  unchanged (identity overloads), while std::string is converted via .c_str() to
 *  the null-terminated const char* that sprintf expects.
 *  Declared inline to avoid duplicate-symbol linker errors when this header
 *  is included across multiple translation units.
 */
//cpp to c type translation (.c_str() for string, identity for other types)
inline int to_c_str(int arg) { return arg; }

//cpp to c type translation (.c_str() for string, identity for other types)
inline uint to_c_str(uint arg) { return arg; }

//cpp to c type translation (.c_str() for string, identity for other types)
inline long to_c_str(long arg) { return arg; }

//cpp to c type translation (.c_str() for string, identity for other types)
inline unsigned long to_c_str(unsigned long arg) { return arg; }

//cpp to c type translation (.c_str() for string, identity for other types)
inline short to_c_str(short arg) { return arg; }

//cpp to c type translation (.c_str() for string, identity for other types)
inline unsigned short to_c_str(unsigned short arg) { return arg; }

//cpp to c type translation (.c_str() for string, identity for other types)
inline char to_c_str(char arg) { return arg; }

//cpp to c type translation (.c_str() for string, identity for other types)
inline bool to_c_str(bool arg) { return arg; }

//cpp to c type translation (.c_str() for string, identity for other types)
inline float to_c_str(float arg) { return arg; }

//cpp to c type translation (.c_str() for string, identity for other types)
inline double to_c_str(double arg) { return arg; }

//cpp to c type translation (.c_str() for string, identity for other types)
inline const char* to_c_str(const char* arg) { return arg; }

//cpp to c type translation (.c_str() for string, identity for other types)
inline const char* to_c_str(const std::string& arg)
{
 return arg.c_str();
}


/** @brief Converts a null-terminated char buffer to std::string with overflow detection.
 *
 *  Called by every make_strf overload after sprintf fills the buffer.
 *
 *  @param buffer       Null-terminated output buffer written by sprintf.
 *  @param checklength  Capacity of the buffer; throws if the resulting string
 *                      reaches this length, indicating a potential overflow.
 *  @return             Buffer contents as a std::string.
 *  @throws std::invalid_argument if result length >= checklength.
 */
std::string charstar_to_string(const char* buffer, int checklength);


//                                                           //
// make_strf declaration and overloads for 1 to 12 arguments //
//                                                           //

/** @brief sprintf-style string formatting that transparently accepts std::string arguments.
 *
 *  Wraps sprintf with a fixed 1024-byte output buffer. Each argument is passed through
 *  to_c_str() so std::string values are handled without explicit .c_str() calls at the
 *  call site. Overloads accept 1–8 typed arguments (the banner at the top of this file
 *  says 12, which is the limit of make_str instead).
 *
 *  The format is an ordinary run-time string, so nothing checks that its specifiers match
 *  the types of the arguments: a size_t printed with %d compiles, with an undefined result.
 *
 *  @param fmt   A printf-style format string (e.g. "config %04d timeslice %d residual %.6e").
 *  @param argN  Arguments matching the format specifiers in order (up to 8).
 *  @return      The formatted std::string.
 *  @throws std::invalid_argument if the formatted output has 1024 characters or more. The check
 *          runs after sprintf, which has then already written past the end of the buffer
 *          (undefined behaviour): use make_str() for anything that can be long.
 */
template <typename T1>
std::string make_strf(const std::string& fmt, const T1& arg1)
{
 const int bufsize=1024;
 char buffer[bufsize];
 sprintf(buffer,fmt.c_str(),to_c_str(arg1));
 return charstar_to_string(buffer,bufsize);
}

//function to get the sprintf of a string with 2 argument
template <typename T1, typename T2>
std::string make_strf(const std::string& fmt, const T1& arg1, const T2& arg2)
{
 const int bufsize=1024;
 char buffer[bufsize];
 sprintf(buffer,fmt.c_str(),to_c_str(arg1),to_c_str(arg2));
 return charstar_to_string(buffer,bufsize);
}

//function to get the sprintf of a string with 3 argument
template <typename T1, typename T2, typename T3>
std::string make_strf(const std::string& fmt, const T1& arg1, const T2& arg2, const T3& arg3)
{
 const int bufsize=1024;
 char buffer[bufsize];
 sprintf(buffer,fmt.c_str(),to_c_str(arg1),to_c_str(arg2),to_c_str(arg3));
 return charstar_to_string(buffer,bufsize);
}

//function to get the sprintf of a string with 4 arguments
template <typename T1, typename T2, typename T3, typename T4>
std::string make_strf(const std::string& fmt, const T1& arg1, const T2& arg2, const T3& arg3,
                      const T4& arg4)
{
 const int bufsize=1024;
 char buffer[bufsize];
 sprintf(buffer,fmt.c_str(),to_c_str(arg1),to_c_str(arg2),to_c_str(arg3),to_c_str(arg4));
 return charstar_to_string(buffer,bufsize);
}

//function to get the sprintf of a string with 5 argument
template <typename T1, typename T2, typename T3, typename T4, typename T5>
std::string make_strf(const std::string& fmt, const T1& arg1, const T2& arg2, const T3& arg3,
                      const T4& arg4, const T5& arg5)
{
 const int bufsize=1024;
 char buffer[bufsize];
 sprintf(buffer,fmt.c_str(),to_c_str(arg1),to_c_str(arg2),to_c_str(arg3),to_c_str(arg4),
         to_c_str(arg5));
 return charstar_to_string(buffer,bufsize);
}

//function to get the sprintf of a string with 6 argument
template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6>
std::string make_strf(const std::string& fmt, const T1& arg1, const T2& arg2, const T3& arg3,
                      const T4& arg4, const T5& arg5, const T6& arg6)
{
 const int bufsize=1024;
 char buffer[bufsize];
 sprintf(buffer,fmt.c_str(),to_c_str(arg1),to_c_str(arg2),to_c_str(arg3),to_c_str(arg4),
         to_c_str(arg5),to_c_str(arg6));
 return charstar_to_string(buffer,bufsize);
}

//function to get the sprintf of a string with 7 argument
template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6,
          typename T7>
std::string make_strf(const std::string& fmt, const T1& arg1, const T2& arg2, const T3& arg3,
                      const T4& arg4, const T5& arg5, const T6& arg6, const T7& arg7)
{
 const int bufsize=1024;
 char buffer[bufsize];
 sprintf(buffer,fmt.c_str(),to_c_str(arg1),to_c_str(arg2),to_c_str(arg3),to_c_str(arg4),
         to_c_str(arg5),to_c_str(arg6),to_c_str(arg7));
 return charstar_to_string(buffer,bufsize);
}

//function to get the sprintf of a string with 8 argument
template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6,
          typename T7, typename T8>
std::string make_strf(const std::string& fmt, const T1& arg1, const T2& arg2, const T3& arg3,
                      const T4& arg4, const T5& arg5, const T6& arg6, const T7& arg7,
                      const T8& arg8)
{
 const int bufsize=1024;
 char buffer[bufsize];
 sprintf(buffer,fmt.c_str(),to_c_str(arg1),to_c_str(arg2),to_c_str(arg3),to_c_str(arg4),
         to_c_str(arg5),to_c_str(arg6),to_c_str(arg7),to_c_str(arg8));
 return charstar_to_string(buffer,bufsize);
}


// *************************************************************


/** @brief Prints a message to stdout from MPI rank 0 only, appending a newline.
 *
 *  In parallel runs all ranks call this, but only the primary rank (rank 0)
 *  produces output, preventing duplicated log lines in multi-rank jobs.
 *
 *  @param mesg  Message to print; build it with make_str() or make_strf().
 */
void printLaph(const std::string& mesg);

/** @brief Prints an error message from every MPI rank and optionally aborts.
 *
 *  In ARCH_PARALLEL builds each rank prepends its rank number to distinguish
 *  simultaneous error messages. When @p abort is true, laph_abort() terminates
 *  all ranks (MPI_Abort in parallel builds, exit() in serial builds).
 *
 *  @param mesg   Error description to print.
 *  @param abort  If true (default), terminate the program after printing.
 */
void errorLaph(const std::string& mesg, bool abort=true);


// *************************************************************


} //end of namespace LaphEnv

#endif
