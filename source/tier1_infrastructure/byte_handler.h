#ifndef BYTEORDER_H
#define BYTEORDER_H

#include <vector>
#include <cstdio>

namespace LaphEnv {

// **************************************************
// *                                                *
// *   This class handles byte swapping to          *
// *   convert endian, and evaluating check sums.   *
// *                                                *
// *    1  = little-endian    (alpha, x86_64, ...)  *
// *    2  = big-endian       (sun, ibm, hp, ...)   *
// *                                                *
// **************************************************

/**
 * @brief Utilities for endian byte-swapping and CRC-32 checksum computation.
 *
 * Used by IOFMHandler (tier 3), for the checksums and the byte-order conversion of every
 * IOMap file, and by the gauge-configuration readers (tier 5), whose CERN files are
 * little-endian and SciDAC files big-endian.  No member returns the codes 1 and 2 of the
 * banner above: they come from a comment of QDP++, where these routines come from
 * (qdp_byteorder.cc and qdp_crc32.cc; the CRC-32 itself is zlib's).
 *
 * byte_swap() reverses whole words: a 16-byte word holding a std::complex<double> also has
 * its real and imaginary parts exchanged (pass size 8 and twice the count to keep them).
 * Copy construction and assignment are disabled.
 */
class ByteHandler
{
       // disable copying
    ByteHandler(const ByteHandler&);
    ByteHandler& operator=(const ByteHandler&);
    
 public:

    typedef unsigned int        n_uint32_t;
    typedef unsigned short int  n_uint16_t;    


    ByteHandler();

         // Is the native byte order big endian?
    bool big_endian();

         // Byte-swap an array of data each of size nmemb
    void byte_swap(void *ptr, size_t size, size_t nmemb);

         // Return a check sum given an input checksum and buffer data
    n_uint32_t get_checksum(n_uint32_t crc, const unsigned char *buf, size_t len);
 
    n_uint32_t get_checksum(n_uint32_t crc, const char *buf, size_t len);


 private:
 
    //precomputed CRC-32 lookup table (256 entries, one per possible byte value)
    std::vector<n_uint32_t> crc_table;

};

// *************************************************************
}
#endif
