**[Tier 3: I/O infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure)** · files: [`source/tier3_io/io_fm_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/io_fm_handler.h), [`source/tier3_io/io_fm_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/io_fm_handler.cc)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software. This fork has only
> added comments to it ([details](#origin)).

The class `IOFMHandler` reads and writes a binary file at any position, as a C++ file stream does, either on one
MPI rank or on all the ranks together. "FM" stands for "fstream or MPI-IO": a serial build uses `std::fstream`, a
parallel build MPI-IO, the file interface of MPI. It is the lowest layer of the file I/O of quda_laph:
[io_map](https://github.com/Tag-E/quda_laph/wiki/io_map) builds the files of quda_laph on it, and the rest of the
code reaches it only through IOMap.

## Overview

### The start of a file

Every file opened by an `IOFMHandler` starts with 33 bytes:

| Bytes | Content |
| --- | --- |
| 0 | `L` (little-endian) or `B` (big-endian): the byte order of the numbers in the file |
| 1 to 32 | the *file ID*: a string of at most 32 characters, padded with blanks |

The ID says what a file holds, for example `Laph--QuarkPeramb` for perambulators. When a file is created, the
handler writes the two; when an existing file is opened, it reads them and stops the program if the ID differs from
the one asked for (blanks at both ends do not count). Everything from byte 33 on is the *data*: the seeks and
`tell()` count from there, not from the start of the file.

Beyond these 33 bytes the handler imposes no structure: it writes values one after the other, wherever the caller
has put the file pointer. The layout of the files of quda_laph (header, records, index) is the work of
[io_map](https://github.com/Tag-E/quda_laph/wiki/io_map), and the page
[Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files) describes it byte by byte.

### What can be written

| Type | In the file |
| --- | --- |
| `char`, `bool`, `short`, `int`, `long`, `long long`, the unsigned versions of the last four, `float`, `double`, `std::complex<double>`, `std::complex<float>` | the bytes of the value, `sizeof` of the type; a complex number is its real part, then its imaginary part |
| `std::string` | its length, an `int` of 4 bytes, then its characters, without a final zero |
| `std::vector<T>`, with `T` one of the types of the first row | its length (`int`), then its elements |
| `Array<T>` ([array](https://github.com/Tag-E/quda_laph/wiki/array)) | the number of indices (`unsigned int`), then the extents as a `std::vector<unsigned int>` and the elements, first index fastest, as a `std::vector<T>`, each with its length |
| `LattField` ([latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field)) | six `unsigned int`: 4, $`{L_x}`$, $`{L_y}`$, $`{L_z}`$, $`{L_t}`$ and the bytes per site; then the sites of the whole lattice in lexicographic order, $`{x}`$ fastest, each with its data as in memory (color fastest, a complex number as real, then imaginary part) |
| `std::vector<LattField>` | the number of fields (`int`), then the fields one after the other |

The types of the first row are the *basic types*. A private class, `BasicType`, has one constructor for each of them,
and every function that reads or writes a value of type `T` constructs a `BasicType` from it, so that a value of
another type does not compile, unless it converts to a basic type ([Notes](#notes)). The code also requires an `int`
of 4 bytes (`static_assert`).

A lattice field is held in memory in the even-odd order of
[layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#site-orderings), only the sites of the rank. The
handler converts it to the lexicographic order of the global lattice before writing, and back after reading, so a
file does not depend on the number of ranks that wrote it. A field is written in its own precision, which is the
precision of the run ([latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field#precision)); a field is read
in the precision of the file, given by its bytes per site, then converted to the precision of the run. A file
written in single precision can therefore be read by a run in double precision, and the other way round.

### Global and local mode

The mode is chosen when the handler is constructed, and cannot change.

- **Global mode** (the default): there is a handler on every rank, all of them open the same file and call every
  operation together. A lattice field is read or written by all ranks at once, each rank its own sublattice. Any
  other value is taken to be the same on all ranks: only the primary rank (rank 0) writes it, and after a read the
  primary rank sends it to all the others.
- **Local mode**: the handler exists on one rank, which reads and writes alone, and nothing is sent to the other
  ranks. In a parallel build, lattice fields cannot be read or written in this mode. Ranks in local mode should use
  different files: two
  ranks writing the same file would leave it inconsistent.

In a serial build there is one rank, and the two modes behave the same. quda_laph uses the global mode for all its
files, except when the perambulator files are checked
([data_io_handler](https://github.com/Tag-E/quda_laph/wiki/data_io_handler#usage)).

### Byte order

A new file is written in the byte order asked for: `N` (native, the order of the machine: little-endian on x86-64 and
the usual ARM processors), `L` or `B`. An existing file is always read and extended in its own order. When the
order of the file differs from that of the machine, every number is reversed on the way, by
[byte_handler](https://github.com/Tag-E/quda_laph/wiki/byte_handler), in words of the size of its type. A complex
number is one word of 16 (or 8) bytes, so in a file of the other order its real and imaginary parts are also
exchanged ([byte_handler](https://github.com/Tag-E/quda_laph/wiki/byte_handler#notes)); quda_laph reads such a file
back correctly, but another program would not. In practice no conversion happens: the data handlers of tier 3 write
all files in little-endian order.

### Checksums

On request the handler keeps a running CRC-32 checksum
([byte_handler](https://github.com/Tag-E/quda_laph/wiki/byte_handler)) of the bytes it reads or writes, taken as
they are in the file. A seek, `resetChecksum()`, `turnOnChecksum()` (when the checksum was off) and every change
from reading to writing or back restart it from zero; between these, it accumulates. The handler writes no checksum
into a file: [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#checksums) does, if asked. For a lattice field
the checksum covers the six header words and the data in the order of the file. quda_laph never turns checksums on.

### The parallel build

In a parallel build (`ARCH_PARALLEL`) the handler works through MPI-IO. This part could not be run on the computer
where these pages were checked, which has no MPI; it is described from the code.

- A file is opened with `MPI_File_open` on `MPI_COMM_WORLD` in global mode, on `MPI_COMM_SELF` in local mode. For a
  new file, the `MPI_Info` of the call can carry the hints `striping_factor` and `striping_unit`, which ask a striped
  file system such as Lustre to spread the file over several storage targets; a value of 1 or less (0 or less for
  the unit) sets no hint.
- A value other than a lattice field: the primary rank reads or writes it with `MPI_File_read_at` or
  `MPI_File_write_at` at its own file position, sends the error code and, for a read, the value to all ranks; then
  every rank moves its own file pointer past the value.
- A lattice field: the handler holds an MPI datatype that describes the sublattice of the rank inside the global
  lattice (`MPI_Type_create_subarray`, in Fortran order so that $`{x}`$ runs fastest; class `DistArrayViewInfo`).
  A read or write installs it as the *file view* at the current position, calls the collective
  `MPI_File_read_all` or `MPI_File_write_all`, in which every rank transfers its part, and then restores the plain
  view of bytes, so that the seeks count in bytes again.
- Each rank has its own file pointer, and a seek moves only that of the calling rank. The ranks keep their pointers
  in step by calling every seek, read and write together: this is why, in global mode, every operation must be
  called by every rank.
- The checksum of a lattice field is the checksum of the field in the order of the file, spread over the ranks: the
  sites are visited in the global lexicographic order, in pieces of $`{L_x/P_x}`$ sites (one row of the sublattice),
  the rank that holds a piece extends the checksum, and it hands the checksum to the rank of the next piece
  (`commSendRecv`), with a barrier of all ranks after each piece.

## Classes and functions

`IOFMHandler` and `DistArrayViewInfo` are in the namespace `LaphEnv`. The header also defines, in the global
namespace, `cmplx` and `fcmplx` (`std::complex<double>` and `std::complex<float>`), and, in `LaphEnv`, `IOH_int`
(`size_t` in a serial build, `MPI_Offset` in a parallel one).

### Opening and closing

| Member | What it does |
| --- | --- |
| `explicit IOFMHandler(bool global=true)` | A handler in global or local mode, with no file open. |
| `IOFMHandler(filename, OpenMode mode=ReadOnly, filetype_id="", bool global=true, char endianness='N', bool turn_on_checksum=false, int striping_factor=1, int striping_unit=0)` | Constructs the handler and opens the file. A second version takes a `std::ios_base::openmode` instead of the `OpenMode` (see `open`). |
| `open(filename, OpenMode mode=ReadOnly, filetype_id="", char endianness='N', bool turn_on_checksum=false, int striping_factor=1, int striping_unit=0)` | Closes the file open in the handler, if any, then opens `filename` in the given mode (next table). |
| `open(filename, std::ios_base::openmode mode, ...)` | The same, with the modes of the standard library: `ios::in` alone is `ReadOnly`; `ios::in` with `ios::out` is `ReadWriteFailIfExists`, and with `ios::trunc` as well, `ReadWriteEraseIfExists`. |
| `openReadOnly(filename, filetype_id="", bool turn_on_checksum=false)` | `open` in `ReadOnly` mode. |
| `openNew(filename, bool fail_if_exists=true, filetype_id="", char endianness='N', bool turn_on_checksum=false, int striping_factor=1, int striping_unit=0)` | `open` in `ReadWriteFailIfExists` or, with `fail_if_exists` false, `ReadWriteEraseIfExists` mode. |
| `openUpdate(filename, filetype_id="", char endianness='N', bool turn_on_checksum=false, int striping_factor=1, int striping_unit=0)` | `open` in `ReadWriteUpdateIfExists` mode. |
| `close()` | Closes the file; does nothing if none is open. The destructor closes it too. |

| `OpenMode` | The file exists | The file does not exist |
| --- | --- | --- |
| `ReadOnly` | opened for reading | error |
| `ReadWriteFailIfExists` | error | created |
| `ReadWriteEraseIfExists` | deleted, then created | created |
| `ReadWriteUpdateIfExists` | opened for reading and writing | created |

An existing file must have the ID `filetype_id`, and keeps its own byte order whatever `endianness` asks. A new
file gets the ID, which must not be longer than 32 characters, and the byte order `endianness` (`N`, `L` or `B`).
After opening, the file pointer is at the start of the data. A handler cannot be copied.

### Information

| Member | Returns |
| --- | --- |
| `isOpen()`, `isNewFile()`, `isReadOnly()` | whether a file is open; whether it was created by the last `open`; whether it is open for reading only |
| `getFileName()` | the name of the open file |
| `isGlobal()`, `isLocal()` | the mode |
| `isFileLittleEndian()`, `isFileBigEndian()`, `isEndianConversionOn()` | the byte order of the file, and whether the numbers are reversed on the way |
| `isChecksumOn()` | whether the checksum is kept |
| `printFileID()` | prints the name and the ID of the open file on the primary rank (in global mode); collective, since it reads the ID |
| `printFileHints()` | prints the MPI-IO hints in use for the open file; a serial build prints that there are none |

### Moving in the file

| Member | Moves the file pointer to |
| --- | --- |
| `seekFromStart(off)`, `seekBegin(off)`, `seek(pos)` | `off` bytes after the start of the data |
| `seekFromCurr(off)`, `seekRelative(off)` | `off` bytes from the current position |
| `seekFromEnd(off)`, `seekEnd(off)` | `off` bytes from the end of the file: a negative `off` moves backwards |
| `rewind()` | the start of the data |

`tell()` and `currentPosition()` return the position, in bytes from the start of the data. The positions and
offsets are `pos_type` and `off_type`: the stream types `std::iostream::pos_type` and `off_type` in a serial build,
`MPI_Offset` in a parallel one. A negative offset built from `sizeof` must be converted first,
`IOFMHandler::off_type(sizeof(x))`, since `sizeof` is unsigned. A seek beyond the end of the file is allowed (a
write there extends the file). Every seek restarts the checksum.

### Checksums

| Member | What it does |
| --- | --- |
| `turnOnChecksum()` | Starts keeping the checksum, from zero; does nothing if it is already on. |
| `turnOffChecksum()` | Stops keeping it. |
| `resetChecksum()` | Sets it to zero. |
| `getChecksum()` | Returns it; an error if checksums are off. |

### Reading and writing

Each member reads or writes at the file pointer, then moves the pointer past the value.

| Member | What it reads or writes |
| --- | --- |
| `write(const T&)`, `read(T&)` | one value of a basic type |
| `multi_write(const T* p, int n)`, `multi_read(T* p, int n)` | `n` values of a basic type, without their number |
| `write(const std::vector<T>&)`, `read(std::vector<T>&)` | a vector; `read` resizes it to the length in the file, except for a length 0, which leaves the vector as it was |
| `write(const Array<T>&)`, `read(Array<T>&)` | an `Array`; a number of indices 0 leaves the `Array` as it was |
| `write(const std::string&)`, `read(std::string&, bool broadcast=true)` | a string; with `broadcast` false, in global mode only the primary rank receives it (the others keep their string) |
| `write(const LattField&)`, `read(LattField&)` | a lattice field; `read` sets the site type and converts the precision (see [Overview](#what-can-be-written)), and refuses a field whose extents differ from those of the lattice (`Invalid lattice read`) |
| `write(const std::vector<LattField>&)`, `read(std::vector<LattField>&)` | several lattice fields; a number 0 leaves the vector as it was |

The free functions `write(io, x)` and `read(io, x)`, for the same types, call these members: they are the form
that [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#values) calls for the values it stores.

### Sizes

`numbytes(x)`, for each type above, and the free function `numbytes(io, x)` return the number of bytes that `x`
takes in a file. The generic free template `numbytes(io, x)` calls `x.numbytes()`: this is how the keys of an IOMap
give their size.

For a lattice field, `numbytes` uses the precision of the last field read (the private member `lattcmplxbytes`,
the bytes of a complex number), not that of the run: after reading a field written in single precision in a
double-precision run, it gives the size of the field in the file, which is what IOMap compares with the size of the
record. `reset_lattcmplxbytes()` returns to the precision of the run; IOMap calls it after every read.

### Peeking at another file

`bool peekString(std::string& value, size_t position, const std::string& filename, const std::string& filetype_id="")`
opens `filename` with a `std::ifstream` of its own, checks its byte-order character and its ID, reads the string
(a length, then the characters) that starts `position` bytes after the start of its data, and closes it. It returns
false, with `value` empty, if the name is blank, the file cannot be opened or read, its first character is neither
`B` nor `L`, its ID differs, or the length is above 16777216. In global mode the primary rank reads the file and
sends the result to all ranks: a collective call. [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map) uses it
to read the header of a file without opening it ([Notes](#notes) give one side effect).

### DistArrayViewInfo

An internal helper, which the user of the handler never sees. In a parallel build it holds the MPI datatypes of the
file view of the sublattice of the rank ([The parallel build](#the-parallel-build)); in a serial build, only the
sizes. Each handler has one, made for the whole lattice when the handler is constructed; its bytes per site follow
each field read or written (`resetBytes`). Its other constructors, for arrays that MPI distributes over the ranks
(`MPI_Dims_create`) or with given numbers of ranks per direction, are not used.

## Usage

Only [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map) uses the class directly: each `IOMap` holds an
`IOFMHandler`. Here, in `IOMap::put`, a record is written: the file pointer is moved to the position of the record,
then its size and its value are written,

```cpp
 ioh.seekFromStart(static_cast<off_type>(start_write_pos));
 ioh.write(sz);
 write(ioh,val);
```

and here a new IOMap file gets its first values, right after the ID that `IOFMHandler` has written:

```cpp
    ioh.write(new_write_pos);  // placeholder for the map start
    ioh.write(cksum);
    write(ioh,header);
```

The classes `LattField` and `Array` of tier 2 name `IOFMHandler` as a friend: reading a field needs their private
members (the reset of a field to the precision of a file, the conversion of precision, the vectors of an `Array`).

## Notes

- **Every error stops the program.** The message is `IOFMHandler error with file NAME:` followed by the reason, for
  example `Failure during ReadOnly open: file does not exist`, then `errorLaph` ends the run. In a parallel build
  the primary rank (or, in local mode, the rank concerned) prints the message and the error string of MPI, and
  `errorLaph` reports the MPI error code. The callers need no error checks.
- **Create a handler after `LayoutInfo::init`.** The constructor sets up the view of the lattice from
  [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info); in a parallel build it builds the MPI
  datatypes there. All the handlers of quda_laph are created inside the tasks, after the set-up. They also hold MPI
  objects, and must be destroyed before `MPI_Finalize`.
- **Reading a length 0 leaves the target unchanged.** A vector, an `Array` or a vector of fields that was empty
  in the file does not empty the variable read into it. Read into a fresh or cleared variable.
- **Only optimized builds work.** `read`, `write` and `numbytes` of a `std::vector` construct the `BasicType` from
  its element `v[0]`, even when the vector is empty, which is undefined behaviour. An optimized build drops the
  access, since the value is never used. A build without optimization (`-O0`, as with
  `CMAKE_BUILD_TYPE=Debug`) stops at the first record that it reads into a vector, since the data handlers read
  every record into a new, empty object (in quda_laph: the perambulators read by the check and merge tasks), with
  an assertion of the C++ library (GCC 15 enables its assertions at `-O0`) or with a segmentation fault. The build
  scripts of [distillation_workspace](https://github.com/Tag-E/distillation_workspace) build in release mode.
- **Limits when reading.** To catch reads from a wrong position, a string or a vector may have at most 16777216
  ($`{2^{24}}`$) entries, an `Array` at most 128 indices, a vector of lattice fields at most 1024 fields, and a
  negative length is an error. Writing has no such limits: a longer vector can be written, but not read back. In a
  parallel build a value other than a lattice field is transferred in one MPI call, whose count is an `int`: it must
  stay below 2 GiB. The records of quda_laph are far below these limits.
- **The check of the basic types lets conversions through.** The constructors of `BasicType` accept anything that
  converts to a basic type: an `unsigned char`, an enumeration, a pointer (converted to `bool`), a string literal.
  `write` then writes the bytes of the value itself: `io.write("abc")` writes the four bytes of the literal, without
  a length, instead of a `std::string`, and a pointer writes its address. Write strings as `std::string`.
- **Seeks are checked only against the start of the file.** `seekFromStart(-10)` moves into the ID without an error,
  although the banner of the header says that seeking before the start of the data is an error; only a position
  before the first byte of the file is refused.
- **`peekString` changes the byte-order flag of the handler** (on the rank that reads the file) to that of the
  peeked file. Called on a handler that has a file of the other byte order open, it would spoil the reads of that
  file that follow. quda_laph always calls it on a handler with no file open, so this does not happen.
- **No `std::string` as an IOMap value.** The free function `numbytes(io, const std::string&)` is defined in the
  `.cc` file but declared in no header, and the member `numbytes(const std::string&)` is declared but defined
  nowhere: an `IOMap` whose value is a `std::string` does not compile. Strings appear only as the headers of the
  files. The two constructors of `DistArrayViewInfo` for a time slice and for a given major index are also declared
  but defined nowhere: a call would compile and then fail to link.
- **Upstream comments that the code has outgrown.**
  - A comment of the `.cc` file says that the sublattice is laid out lexicographically in the memory of the host,
    and reordered by QUDA on the GPU; the fields of quda_laph are in even-odd order on the host
    ([latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field#memory-layout)), and the handler converts them.
  - The comment above `seekFromStart` in the `.cc` file says that a positive offset from the end moves backwards,
    and counts from the start of the file; the header and the code agree that a negative offset moves backwards, and
    the positions count from the start of the data.
  - The banner of the header names the class `IOFMMap` (now `IOMap`) and gives an example with `multi1d<float>`, a
    type of QDP++; a comment of the `.cc` file names the class `BinaryFileHandler`. These are names of earlier
    versions (see [Origin](#origin)).
  - The `.cc` file defines `USE_COLLECTIVE_IO` at its top, so the alternative, non-collective code for lattice fields
    is never compiled.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his, from July 2024 to June 2025, and so is the boxed banner of the header, which names him.
- **Earlier code.** The class comes from the author's earlier LapH software, built on
  [Chroma](https://github.com/JeffersonLab/chroma) and [QDP++](https://github.com/usqcd-software/qdpxx): the first
  commit of upstream, [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), holds it as
  `testing/io_handler_fm.h` (class `IOHandlerFM`), which still uses QDP++'s names, and the comments keep traces of
  that version. No code of other projects was found in the module; the byte-order and CRC-32 routines that it calls
  are those of [byte_handler](https://github.com/Tag-E/quda_laph/wiki/byte_handler#origin), from QDP++ and zlib.
- **Changes in this fork: comments only.** The fork added Doxygen docstrings to the header, in commit
  [0320a96](https://github.com/Tag-E/quda_laph/commit/0320a96), and corrected that of `peekString` later; the `.cc`
  file has no comment of the fork. The move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`io_fm_handler.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/io_fm_handler.h),
  [`io_fm_handler.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/io_fm_handler.cc). A
  test program built on these files in a serial build checked the start of the files, the open modes, the encoding
  of every type, the order and the precision of lattice fields, the seeks, the checksums (against an independent
  CRC-32), big-endian files, `peekString`, the limits, and the reads into empty vectors at several levels of
  optimization. The MPI-IO code of the parallel build was only read.
