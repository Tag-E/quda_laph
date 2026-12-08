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
 * Used when reading binary gauge files that may have been written on a machine
 * with a different byte order (1 = little-endian, 2 = big-endian).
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
