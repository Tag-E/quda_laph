**[Tier 1: Infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure)** · files: [`source/tier1_infrastructure/byte_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/byte_handler.h), [`source/tier1_infrastructure/byte_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/byte_handler.cc)

> **Origin:** upstream code by Colin Morningstar, built on routines of QDP++ and zlib. This fork has only added
> comments to it ([details](#origin)).

The class `ByteHandler` does two low-level jobs for binary files: it reverses the order of the bytes of numbers, to
read files written on a machine with the other byte order, and it computes CRC-32 checksums, to detect corrupted
data.

## Overview

A number of several bytes, say a 4-byte `int` or an 8-byte `double`, can be stored with its least significant byte
first (*little-endian*: x86-64 and the usual ARM processors) or with its most significant byte first
(*big-endian*: older IBM and Sun machines). Some file formats fix the order whatever the machine: CERN/CLS gauge
configurations are little-endian, SciDAC (LIME) files big-endian. A program that reads a file written in the other
order must reverse the bytes of every number. `big_endian()` tells the order of the machine, and `byte_swap()`
reverses the bytes of an array of numbers, in place.

A checksum is a short number computed from a block of data: if a single bit of the data changes, the checksum
changes. `get_checksum()` computes the standard CRC-32, the one of zlib, gzip, PNG and Ethernet (generator
polynomial `0x04C11DB7`, processed bit-reversed as `0xEDB88320`; initial value and final XOR `0xFFFFFFFF`). Its
values can therefore be reproduced with any CRC-32 tool, for example Python's `zlib.crc32`.

Two parts of the code use it:

- [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler) (tier 3), under every binary file of
  quda_laph ([io_map](https://github.com/Tag-E/quda_laph/wiki/io_map)): one `ByteHandler`, shared by all the files,
  computes the checksums of the data read and written and converts the byte order when a file's order differs from
  the machine's;
- [read_gauge_field](https://github.com/Tag-E/quda_laph/wiki/read_gauge_field) (tier 5): the readers of gauge
  configurations convert CERN files (little-endian) and SciDAC files (big-endian) to the order of the machine.

## Classes and functions

`ByteHandler`, in the namespace `LaphEnv`:

| Member | What it does |
| --- | --- |
| `ByteHandler()` | Fills the table of the CRC-32 (256 values). |
| `bool big_endian()` | True if the machine is big-endian. |
| `void byte_swap(void* ptr, size_t size, size_t nmemb)` | Reverses, in place, the bytes of each of the `nmemb` words of `size` bytes that start at `ptr`. Word sizes 1 (nothing to do), 2, 4, 8 and 16; any other size throws `std::invalid_argument("unsupported word size")`. |
| `n_uint32_t get_checksum(n_uint32_t crc, const unsigned char* buf, size_t len)` | Returns the CRC-32 of the `len` bytes at `buf`, continuing from the checksum `crc` (0 to start). |
| `n_uint32_t get_checksum(n_uint32_t crc, const char* buf, size_t len)` | The same, for `char` data. |
| `n_uint32_t`, `n_uint16_t` | Unsigned integers of 32 and 16 bits (`unsigned int`, `unsigned short`), the type of the checksums. |

The checksum of data that arrive in pieces is computed piece by piece:

```cpp
ByteHandler bh;
ByteHandler::n_uint32_t crc = 0;
crc = bh.get_checksum(crc, first_piece, n1);
crc = bh.get_checksum(crc, second_piece, n2);   // crc is now the CRC-32 of both pieces, one after the other
```

The CRC-32 of the nine characters `123456789` is `0xCBF43926`, the usual test value.

## Usage

From [`source/tier3_io/io_fm_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/io_fm_handler.cc),
which reads `nelements` numbers of `elementbytes` bytes each into `input`:

```cpp
readCommon(input, elementbytes*nelements);                // the bytes as they are in the file
if (checksum_on) checksum = m_bytehandler.get_checksum(checksum, input, elementbytes*nelements);
if (endian_convert) m_bytehandler.byte_swap(input, elementbytes, nelements);
```

The checksum is computed on the bytes as they are in the file, before any conversion. For a lattice field spread over
the MPI ranks it follows the order of the lattice sites: each rank continues the checksum handed over by the previous
one (see `commSendRecv` on the page [utils](https://github.com/Tag-E/quda_laph/wiki/utils)).

## Notes

- **A word of 16 bytes is reversed as a whole.** Reversing a `std::complex<double>` (two 8-byte numbers) as one
  16-byte word converts each part, but also exchanges the real and the imaginary part. To convert the two parts and
  keep their order, call `byte_swap` with the size of one part (8) and twice the number of complex numbers; the same
  holds for `std::complex<float>` (4 and 8 bytes). quda_laph swaps its own complex data as whole words, the same way
  when writing and when reading, so its files stay consistent with themselves. A file of complex numbers written
  by quda_laph in the non-native order would however show exchanged parts to another program. In practice the
  question does not arise: the data handlers of tier 3 ([data_io_handler](https://github.com/Tag-E/quda_laph/wiki/data_io_handler))
  write their files in little-endian order, and quda_laph runs on little-endian machines (x86-64, ARM), so no swap
  happens.
- **The numbers 1 and 2 of the header comment.** The boxed comment of the header lists `1 = little-endian` and
  `2 = big-endian`, codes that come from a comment of the QDP++ byte-order routine (see [Origin](#origin)). No
  function of this class returns them.
- A `ByteHandler` cannot be copied or assigned (the copy constructor and the assignment operator are private and
  never defined, the C++98 way of forbidding copies).

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his (July 2024 to January 2025).
- **Code from QDP++ and zlib.** The routines come from [QDP++](https://github.com/usqcd-software/qdpxx), the data
  parallel library of USQCD:
  - `big_endian()` and `byte_swap()` are the functions of the same names of
    [`lib/qdp_byteorder.cc`](https://github.com/usqcd-software/qdpxx/blob/master/lib/qdp_byteorder.cc). Their code
    and comments are the same, except that an unsupported word size throws an exception here, where QDP++ prints a
    message and exits.
  - `get_checksum()` is the function `crc32` of
    [`lib/qdp_crc32.cc`](https://github.com/usqcd-software/qdpxx/blob/master/lib/qdp_crc32.cc), with the same table
    and the same algorithm. That file was "taken from the GNU CVS distribution and modified for SciDAC use" by
    C. DeTar (2003). The CRC-32 code itself is that of [zlib](https://zlib.net), copyright © 1995–1996 Jean-loup
    Gailly and Mark Adler; its copyright notice and licence are kept at the top of `byte_handler.cc`.
  - quda_laph wraps the routines in a class, keeps the table in a member, and renames `crc32` to `get_checksum`.
- **Changes in this fork: comments only.** The fork added a Doxygen docstring and some one-line comments, in commit
  [2321df1](https://github.com/Tag-E/quda_laph/commit/2321df1), and corrected the docstring later; the move of the
  sources into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the path of the
  `#include` line.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`byte_handler.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/byte_handler.h),
  [`byte_handler.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/byte_handler.cc). The
  comparison with QDP++ was made against its `master` branch.
