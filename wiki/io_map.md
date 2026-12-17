**[Tier 3: I/O infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure)** · files: [`source/tier3_io/io_map.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/io_map.h)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software. This fork has only
> added comments to it ([details](#origin)).

The class template `IOMap<K,V>` stores values of type `V` under keys of type `K` in one binary file: a `std::map`
kept on disk. `put(key, value)` adds a record to the file, `get(key, value)` reads one back, in any order. Every
binary file that quda_laph writes is an IOMap file; the page
[Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files) lists them and gives their format byte by
byte.

## Overview

### A file

An IOMap file is written through an [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler), which
gives it its first 33 bytes. After them come, in this order:

```text
byte 0          'L' or 'B': the byte order                       } written by IOFMHandler
bytes 1-32      the file ID, padded with blanks                  }
byte 33 on      the position of the map (8 bytes)
                'Y' or 'N': whether records and map carry a checksum
                the header: a string of any length (4-byte length, then the text)
                the records, one after the other: size (8 bytes) | value | [checksum]
                the map: number of records | size of a key | keys | positions | [checksum] | 'E'
```

All the positions stored in the file count from byte 33, the start of the data. The sizes are fixed: the code
checks at compile time that an `unsigned int` has 4 bytes, and a `size_t` and an `unsigned long long` (the type of
the positions) 8. The *header* is a string given
when the file is created; quda_laph writes there an XML document that describes the content (the gauge
configuration, the smearing, the file key, ...), which the [data handlers](https://github.com/Tag-E/quda_laph/wiki/data_io_handler)
compare with the parameters of the run. The records are written in the order of the calls to `put`; the *map*, the
index of their keys and positions, is kept in memory while the file is open and written after the last record.

### The life of a file

1. **Creation** (`openNew`, or `openUpdate` of a missing file): the 33 bytes, the position of the map set to 0, the
   checksum flag and the header are written.
2. **New records** (`put` of a key not yet in the file): each is written where the map would start, just after the
   last record; then the position of the map, at byte 33, is set to 0.
3. **Flush or close** (`flush`, `close`, the destructor): the map is written after the last record, and its
   position at byte 33. The file is now complete.
4. **Update** (`openUpdate` of an existing file): the map is read into memory; new records are written from the
   position of the old map on, over it, and the map is written again, at the new end, at the next flush or close.

So while records are being added, the file on disk has no valid map, and says so with a position 0. If the program
stops before the next flush or close (a crash, a job killed at its time limit), the file cannot be opened any more:
`IOMap error: IOMap file NAME corrupted from prior aborted execution`. **The whole file is lost, not only the records
added last**: the keys are stored only in the map, and the old map has been partly overwritten by the new records.
The test program described in [Origin](#origin) reproduced this. The perambulator handlers therefore flush their
files regularly during a run, after each source or batch of sources, and quda_laph checks the 8 bytes at byte 33 before it reuses a file of LapH eigenvalues
([Usage](#usage)).

### Keys

A key is a fixed number of 32-bit unsigned integers, its *words*; all the keys of a file have the same size. The
class `K` must provide:

| Member | Purpose |
| --- | --- |
| `bool operator<(const K&) const` | the order of the keys in the map (and in the file) |
| a copy constructor | the keys are stored in a `std::map` |
| `static int numints()` | the number of words of a key |
| `void copyTo(unsigned int* buf) const` | writes the words of the key into `buf` |
| `explicit K(const unsigned int* buf)` | builds a key from its words |
| `size_t numbytes() const` | the bytes of a key, 4 times `numints()` |

The function templates `multi_write(ioh, const std::vector<K>&)` and `multi_read(ioh, std::vector<K>&, n)` write
and read a list of keys as their words, through these members; the map is written and read with them, in one call.
The class `UIntKey`, a key of one word with an XML form `<Key><Value>n</Value></Key>`, is ready to use; quda_laph
uses it for the file of the smeared gauge field. The keys of the other files are defined by the handlers of tier 5
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#earlier-binary-files)).

### Values

A value can be of any type `V` for which the free functions `write(IOFMHandler&, const V&)`,
`read(IOFMHandler&, V&)` and `numbytes(IOFMHandler&, const V&)` exist: those of
[io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#what-can-be-written) cover the basic types,
`std::vector` of them, `Array`, `LattField` and `std::vector<LattField>` (but not `std::string`, see
[io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#notes)). The values of one file may have
different sizes. Each record starts with the size of its value, which `get` compares with the size of the value it
has read.

### Checksums

A file created with checksums (flag `Y`) has a CRC-32 checksum
([byte_handler](https://github.com/Tag-E/quda_laph/wiki/byte_handler)) of 4 bytes after every record and after the
map:

- the checksum of a record covers its 8-byte size and its value, as they are in the file;
- the checksum of the map covers the map from the number of records to the last position.

Records added later to such a file get their checksum too, whatever the open asks. When reading, the checksums are
checked only if the open asks for them and the file has them: a wrong record makes `get` fail with
`checksum mismatch`, a wrong map stops the program. The header is not covered. quda_laph creates all its files
without checksums.

### Overwriting a record

`put` of a key that is already in the file is refused, unless overwrites are allowed (an argument of `openNew` and
`openUpdate`, or `setAllowOverwrites()`), and even then only if the new value is not larger than the record on
file. The new value is written in place, with its own size: the record keeps its position, and its slot shrinks to
the new size, so that a later overwrite must fit the new size. A record cannot be erased; to drop records, copy the
others into a new file.

## Classes and functions

`IOMap`, `UIntKey` and the key helpers are in the namespace `LaphEnv`.

### Opening and closing

| Member | What it does |
| --- | --- |
| `IOMap(bool global_mode=true)` | An IOMap in global or local mode ([io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#global-and-local-mode)), with no file open. |
| `openReadOnly(filename, filetype_id, std::string& header, bool turn_on_checksum=false)` | Opens an existing file for reading, reads its map, and returns its header in `header`, on every rank. |
| `openReadOnly(filename, filetype_id, bool turn_on_checksum=false)` | The same, without reading the header. |
| `openNew(filename, filetype_id, const std::string& header, bool fail_if_exists=true, char endianness='N', bool turn_on_checksum=false, bool overwrites_allowed=false, int striping_factor=1, int striping_unit=0)` | Creates a new file with the given header. If the file exists, it is an error, or with `fail_if_exists` false the file is replaced. |
| `openUpdate(filename, filetype_id, std::string& header, char endianness='N', bool turn_on_checksum=false, bool overwrites_allowed=false, int striping_factor=1, int striping_unit=0)` | Opens an existing file for reading and writing, and returns its header in `header`; or, if the file does not exist, creates it with `header` as its header. |
| `flush()` | Writes the map and its position, if the file is new or records were added since the last flush; the file stays open. |
| `close()`, the destructor | The same, then closes the file and clears the map in memory. |

Opening an IOMap that already has a file open is an error. The meaning of `endianness`, `turn_on_checksum` and the
striping arguments is that of [io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#opening-and-closing).
An IOMap cannot be copied.

### Records

| Member | What it does |
| --- | --- |
| `void put(const K& key, const V& value)` | Writes a record ([The life of a file](#the-life-of-a-file), [Overwriting a record](#overwriting-a-record)). |
| `void get(const K& key, V& value)` | Reads the record of `key` into `value`. |
| `bool exist(const K& key)` | Whether `key` is in the map; no access to the file. |
| `unsigned int size()` | The number of records. |
| `getKeys(std::vector<K>&)`, `getKeys(std::set<K>&)` | All the keys, in the order of `operator<`. |

### Header and information

| Member | What it does |
| --- | --- |
| `std::string getHeader()` | Reads the header of the open file. In global mode only the primary rank receives it; the others get an empty string. |
| `bool peekHeader(std::string& header, filename, filetype_id)` | Reads the header of a file that is not open in this IOMap ([`peekString`](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#peeking-at-another-file)); false if it is not a file with that ID. Collective in global mode; every rank receives the header. |
| `getFileName()`, `isOpen()`, `isNewFile()`, `isGlobal()`, `isLocal()`, `isOverwriteOn()`, `areChecksumsInFile()`, `isFileLittleEndian()`, `isFileBigEndian()` | Information on the open file. |
| `setAllowOverwrites()`, `setDisallowOverwrites()` | Change whether `put` may overwrite. |
| `setMediumVerbosity()`, `setHighVerbosity()`, `setNoVerbosity()` | Messages on standard output, from the primary rank: the opening and closing of files (medium), and also the position of every `put` and `get` and the properties of the file (high). Off by default. |

### Errors

The errors of `put` and `get` print `IOMap error: ` and the reason (on the primary rank in global mode), then throw
the reason as a `std::string`:

| Function | Reason |
| --- | --- |
| `put` | `Write operation disallowed` (no file open, or open for reading only) |
| `put` | `key already in map and overwrites disallowed` |
| `put` | `can only overwrite record if new size is not larger` |
| `put` | `bad value write in IOMap` (the value took another number of bytes than `numbytes` said) |
| `get` | `Read failed: file not open or key not in file` |
| `get` | `value size mismatch`, `bad value read in IOMap` (the record does not hold a value of type `V`) |
| `get` | `checksum mismatch` |

All other errors, in the opening of a file and in its map, print `IOMap error: ` and the reason, then stop the
program (`errorLaph`). The [Notes](#notes) explain why the thrown string matters.

## Usage

Every file of quda_laph is read and written through the
[data handlers](https://github.com/Tag-E/quda_laph/wiki/data_io_handler), which hold one IOMap per open file. The
code of tier 5 also uses IOMap directly, to inspect an existing file of LapH eigenvalues before deciding whether to
write it, in
[`source/tier5_handlers/quark_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.cc).
An IOMap with no file open reads the header:

```cpp
 {IOMap<LevelKey,vector<double>> iom(true);
  is_eigvals_file=iom.peekHeader(headerxml,eigvals_file,laph_eigvals_file_id);}
```

and the 8 bytes at byte 33, read without IOMap, tell whether the file was completed:

```cpp
    std::ifstream in(filename.c_str(),std::ios::binary);
    char mapstart[8];
    if (in.seekg(33)&&in.read(mapstart,8)){          // false if the file is shorter
       for (int i=0;i<8;++i){
          if (mapstart[i]!=0) complete=true;}}}      // zero in either byte order means "no map"
```

## Notes

- **The errors of `put` and `get` are `std::string`s.** A `std::string` is not derived from `std::exception`, so
  `catch (const std::exception&)` does not catch it. The data handlers catch only `std::exception` around `put` and
  `get`, and so does the main program around each task: the string ends the program through `std::terminate`, which
  prints `terminate called after throwing an instance of 'std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char> >'`
  (with GCC's library), and the line `IOMap error: ...` printed before is the only explanation. See [data_io_handler](https://github.com/Tag-E/quda_laph/wiki/data_io_handler#notes) for
  the consequences.
- **A file being written is lost if the program stops** before the next flush or close
  ([The life of a file](#the-life-of-a-file)).
- **Limits when reading the map.** To catch a corrupted file, the map may hold at most 16777216 ($`{2^{24}}`$)
  records, and a key at most 1024 bytes. Writing has no limit, so a file with more records can be written but not
  read back. A file of generalized perambulators holds $`{4 \cdot n_T \cdot n_{\mathrm{ev}} \cdot 16}`$ records (sink
  spins, insertion times, source eigenvectors, Dirac matrices), which exceeds the limit for example with
  $`{n_{\mathrm{ev}} = 1024}`$ and more than 256 insertion times; with the usual source–sink separations it stays
  far below.
- **The map is held in memory** while a file is open, on every rank in global mode: one entry of a `std::map` per
  record.
- **The header carries no checksum**, and `getHeader()` gives it only to the primary rank in global mode; the
  opening functions give it to all ranks.
- **Upstream comments that the code has outgrown.**
  - The banner says that in global mode only the primary rank gets the header string; this holds for `getHeader()`,
    while `openReadOnly`, `openUpdate` and `peekHeader` send it to all ranks.
  - The banner says that `openNew` deletes an existing file; it does so only with `fail_if_exists` false, and
    the default is true.
  - The banner calls the checksum of a record "the checksum of the data"; it also covers the size of the record.
  - The banner lists as ready-made values `multi1d<T>`, `multi2d<T>`, `multi3d<T>`, `OLattice<T>` and
    `TimeSliceOf<OLattice<T>>`, types of QDP++ and of an earlier version (see [Origin](#origin)), which this code
    does not have; it writes the key comparison as `const K& K::operator<(const K& rhs)`, which should return
    `bool`; and a heading calls the class `IOFMMap`.
  - The member `outputContents` is declared but defined nowhere: a call would compile and then fail to link.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his, from July 2024 to June 2025, and so is the boxed banner, which names him.
- **Earlier code.** The class comes from the author's earlier LapH software, built on
  [Chroma](https://github.com/JeffersonLab/chroma) and [QDP++](https://github.com/usqcd-software/qdpxx): the first
  commit of upstream, [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), keeps a data
  handler of that version that includes `io_map.h`, and the banner still lists the QDP++ types. No code of other
  projects was found in the module.
- **Changes in this fork: comments only.** The fork added Doxygen docstrings, in commit
  [0320a96](https://github.com/Tag-E/quda_laph/commit/0320a96), and completed that of the class later (the
  constructor that keys need); the move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, the file is identical to that of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`io_map.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/io_map.h). A test program
  built on it in a serial build checked the layout of the files byte by byte, the checksums (against an independent
  CRC-32), the position of the map through `put`, `flush` and `close`, a file whose writing was interrupted, updates,
  overwrites, the errors and their type, the header functions, the limits (on files written for the purpose), and
  lattice fields as values; the files were also read with the Python reader of
  [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#earlier-binary-files).
