**[Tier 3: I/O infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure)** · files: [`source/tier3_io/data_io_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/data_io_handler.h)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software. This fork has only
> added comments to it ([details](#origin)).

Four class templates through which the handlers of tier 5 store their results and read them back. A *put* handler
writes records, a *get* handler reads them, either in a single file (`SF`) or in a numbered list of files (`MF`,
multi-file). On top of [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map) they check the header of every file
against the current run, choose the file from a *file key*, and keep the records they have read in memory.

## Overview

| Class | Does | Files | Used by quda_laph for |
| --- | --- | --- | --- |
| `DataPutHandlerMF<H,F,R,D>` | writes | `stub.N`, from a [FileListInfo](https://github.com/Tag-E/quda_laph/wiki/filelist_info) | perambulators, generalized perambulators, LapH eigenvectors |
| `DataGetHandlerMF<H,F,R,D>` | reads | the same | perambulators (checks, merges), LapH eigenvectors |
| `DataPutHandlerSF<H,R,D>` | writes | one file | the smeared gauge field, the LapH eigenvalues |
| `DataGetHandlerSF<H,R,D>` | reads | one file | the smeared gauge field |

Each derives from an abstract base class (`DataPutHandlerBaseMF`, ...) that declares its public interface; no code
uses the base classes themselves. The file IDs, headers and keys of the files of quda_laph are listed on
[Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files).

### The template parameters

- **`H`, the handler** that owns the data, a class of tier 5. It writes and checks the headers of the files:

  | Kind | Writes the header of a new file | Checks the header of an existing file |
  | --- | --- | --- |
  | `MF` | `void writeHeader(XMLHandler& xml, const F& fkey, int suffix)` | `bool checkHeader(XMLHandler& xml, int suffix)` |
  | `SF` | `void writeHeader(XMLHandler& xml)` | `bool checkHeader(XMLHandler& xml)` |

  The handlers of tier 5 keep these members private and name the data handlers as friends.
- **`F`, the file key** (`MF` only), which tells which file a record belongs to: a constructor `F(XMLHandler&)` that
  reads it from the header of a file, `void output(XMLHandler&) const` that writes it, and the operators `<` and
  `==`.
- **`R`, the record key** inside a file: a key of [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#keys),
  with also `void output(XMLHandler&) const`, used in the error messages.
- **`D`, the data** of a record: a value of [io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#values), with a
  default constructor.

### File keys and suffixes

The files of a multi-file handler are `stub.N`, for `N` between the minimum and the maximum of the FileListInfo.
The number `N`, the *suffix*, says nothing about the content: the file key of a file is written in its header, inside
the element `header_tag`. When a handler is constructed, it reads the header of every `stub.N` that exists (only the
header, with [`peekHeader`](https://github.com/Tag-E/quda_laph/wiki/io_map#header-and-information)), checks it with
`H::checkHeader`, takes the file key from it, and builds a map from file keys to suffixes. A file with another ID is
skipped; a header that fails the check, or two files with the same file key, stop the program. A put handler gives
a file key that is not yet in the map a new file, with the lowest free suffix
([`getFirstAvailableSuffix`](https://github.com/Tag-E/quda_laph/wiki/filelist_info#classes-and-functions)), whose
header it writes with `H::writeHeader`.

So runs made one after the other with the same file stub add their files to the same list, without overwriting or
skipping each other. Two jobs that write to the same stub at the same time could pick the same suffix: a put handler
checks, just before it creates a file, that nobody else has created it, and otherwise stops with
`file collision: another process has created a file during execution of this program`. The check does not catch
two jobs that look before either has created the file: both then write the same file, without a message.
Concurrent jobs must use different stubs
([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#repeated-and-concurrent-runs)).
The maximum of the FileListInfo must leave room for all the files.

### Opening, caching and closing

- **`DataGetHandlerMF`** opens a file the first time a record of it is asked for, and keeps it open (one IOMap per
  file, with its map in memory). `getData` reads a record into a new `D` and keeps it in a cache, from which later
  calls are served: the reference it returns stays valid until `removeData` or `clearData` frees the record.
  `clearData` frees all the records and closes the files.
- **`DataGetHandlerSF`** opens its file in the constructor; it caches records in the same way.
- **`DataPutHandlerMF`** writes into a *current file*: `open(fkey)` makes the file of `fkey` current, opening it for
  update, or creating it; `putData(rkey, data)` writes into the current file, and `putData(fkey, rkey, data)` does
  both. The files stay open until `close`, `closeAll` or the destructor, which write their maps; `flush` writes the
  map of a file and keeps it open ([io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#the-life-of-a-file)).
- **`DataPutHandlerSF`** opens its file for update, or creates it, in the constructor, and closes it in the
  destructor.

The put handlers never erase a file, and write new files in little-endian order. Whether a record already on file
may be overwritten is the *overwrite mode*: `<FileMode>overwrite</FileMode>` in the FileListInfo for `MF`, the
argument `overwrite` for `SF`. Even then, the new data must not be larger
([io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#overwriting-a-record)).

## Classes and functions

The four classes are in the namespace `LaphEnv`. In the tables, `fkey` is an `F`, `rkey` an `R` and `data` a `D`.
None of the classes can be copied.

### DataGetHandlerMF

| Member | What it does |
| --- | --- |
| `DataGetHandlerMF(H& handler, const FileListInfo& files, const std::string& filetype_id, const std::string& header_tag, bool global_mode=true, bool use_checksums=false)` | Reads the headers of the existing files and builds the map of file keys ([above](#file-keys-and-suffixes)); no file stays open. |
| `const D& getData(fkey, rkey)` | The record, from the cache or else from the file (which is opened if needed). An unknown file key stops the program; for a missing record see [Notes](#notes). |
| `bool queryData(fkey, rkey)` | Whether the record is in the cache or in the file; opens the file if needed. |
| `bool queryFile(fkey)` | Whether a file of this key was found. |
| `removeData(fkey, rkey)`, `removeData(fkey)` | Frees a record, or all the records of a file, from the cache. |
| `clearData()` | Frees all the records and closes all the files; the map of file keys stays. The destructor calls it. |
| `closeAll()` | Closes all the files but keeps the cache ([Notes](#notes)). |
| `std::set<F> getFileKeys()`, `std::map<int,F> getSuffixMap()` | The file keys found, alone or with their suffixes. |
| `std::set<R> getKeys(fkey)` | The record keys of a file; opens it if needed. |
| `getFileMap(XMLHandler&)`, `outputKeys(XMLHandler&)` | XML listings of the file keys with their suffixes, and of all the records of all the files. |
| `getFileListInfo()`, `isGlobal()`, `isLocal()` | The file list and the mode. |

### DataPutHandlerMF

| Member | What it does |
| --- | --- |
| `DataPutHandlerMF(H& handler, const FileListInfo& files, const std::string& filetype_id, const std::string& header_tag, bool global_mode=true, bool use_checksums=false, int striping_factor=1, int striping_unit=0)` | Reads the headers of the existing files as the get handler does; no file stays open. The striping hints apply to the new files ([io_fm_handler](https://github.com/Tag-E/quda_laph/wiki/io_fm_handler#the-parallel-build)). |
| `open(fkey)` | Makes the file of `fkey` current; opens it for update, or creates it. The file that was current stays open. |
| `putData(rkey, data)` | Writes a record into the current file. An error if there is none. |
| `putData(fkey, rkey, data)` | `open(fkey)`, then `putData(rkey, data)`. |
| `queryData(fkey, rkey)`, `queryData(rkey)` | Whether a record is in the file of `fkey`, or in the current file; opens the file if needed. False if there is no file of that key. |
| `bool queryFile(fkey)` | Whether there is a file of this key. |
| `flush()`, `flush(fkey)`, `flushAll()` | Writes the map of the current file, of the file of `fkey`, or of every open file. |
| `close()`, `close(fkey)`, `closeAll()` | Closes the current file, the file of `fkey`, or all the files. The destructor closes all of them. |
| `setOverWrite()`, `setNoOverWrite()` | Change the overwrite mode of the handler's copy of the FileListInfo; it applies to the files opened afterwards. |
| `merge(const FileListInfo& infiles, header_tag)`, `merge(const std::vector<FileListInfo>& infiles, header_tag)` | Copy every record of other file lists into this one. Not used by quda_laph ([Notes](#notes)). |
| `getFileKeys()`, `getSuffixMap()`, `getFileMap(XMLHandler&)`, `getFileListInfo()`, `isGlobal()`, `isLocal()` | As for the get handler. |

### DataGetHandlerSF

| Member | What it does |
| --- | --- |
| `DataGetHandlerSF(H& handler, const std::string& file_name, const std::string& filetype_id, bool global_mode=true, bool use_checksums=false)` | Opens the file for reading and checks its header with `H::checkHeader`; a problem stops the program. |
| `const D& getData(rkey)` | The record, from the cache or else from the file. |
| `bool queryData(rkey)` | Whether the record is in the file. |
| `removeData(rkey)`, `clearData()` | Free one record, or all, from the cache; the file stays open. |
| `std::set<R> getKeys()`, `outputKeys(XMLHandler&)` | The record keys of the file, as a set or as XML. |
| `getFileName()`, `isGlobal()`, `isLocal()` | The file and the mode. |

### DataPutHandlerSF

| Member | What it does |
| --- | --- |
| `DataPutHandlerSF(H& handler, const std::string& file_name, const std::string& filetype_id, bool overwrite=false, bool global_mode=true, bool use_checksums=false, int striping_factor=1, int striping_unit=0)` | Opens the file for update and checks its header with `H::checkHeader`, or creates it with the header of `H::writeHeader`. A header that fails the check stops the program. |
| `putData(rkey, data)` | Writes a record. |
| `flush()` | Writes the map; the file stays open. |
| `bool queryData(rkey)` | Whether the record is in the file. |
| `getFileName()`, `isGlobal()`, `isLocal()` | The file and the mode. |

## Usage

The perambulator handler of tier 5,
[`source/tier5_handlers/perambulator_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.cc),
creates a put handler when it computes or merges, and a get handler when it reads or checks; the check runs in local
mode, in which every rank reads the files by itself:

```cpp
    if ((mode==Compute)||(mode==Merge)){
       DHputPtr=new DataPutHandlerMF<PerambulatorHandler,FileKey,RecordKey,DataType>(
                       *this,*fPtr,"Laph--QuarkPeramb","PerambulatorHandlerDataFile");}
    if ((mode==ReadOnly)||(mode==Check)){
       bool globalmode=(mode==ReadOnly); 
       DHgetPtr=new DataGetHandlerMF<PerambulatorHandler,FileKey,RecordKey,DataType>(
                    *this,*fPtr,"Laph--QuarkPeramb","PerambulatorHandlerDataFile",globalmode);}}
```

When it computes, it asks `queryData` for every record before computing it, so that a run started again after an
interruption skips what is already on file, and it flushes the files regularly, after each source or batch of
sources. Merging other file lists
into its own is a loop over their file keys and records:

```cpp
 DataGetHandlerMF<PerambulatorHandler,FileKey,RecordKey,DataType> DHget(
           *this,input_files,"Laph--QuarkPeramb","PerambulatorHandlerDataFile");
 set<FileKey> fkeys(DHget.getFileKeys());
 for (set<FileKey>::iterator it=fkeys.begin();it!=fkeys.end();++it){
    DHputPtr->open(*it);
    set<RecordKey> rkeys(DHget.getKeys(*it));
    for (set<RecordKey>::iterator rt=rkeys.begin();rt!=rkeys.end();++rt){
        const DataType& buff=DHget.getData(*it,*rt);
        DHputPtr->putData(*rt,buff);
        DHget.removeData(*it,*rt);}}
```

The LapH eigenvectors are written one file per eigenvector, in
[`source/tier5_handlers/quark_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.cc);
the level `k` of the eigenvector is both the file key and the record key; writing a header requires it to equal
the suffix of the file, and so does the check of a header when the eigenvectors are read:

```cpp
    FileListInfo writeFiles(smearedQuarkFileStub+"_level",0,nEigvecs-1);
    DataPutHandlerMF<QuarkSmearingHandler,LevelKey,LevelKey,
          LattField> DHput(*this,writeFiles,"Laph--SmearedQuarkLevelFile",
                           "LaphEigenvectors",true,false);
//                          striping_factor,striping_unit);
    for (int k=0;k<nEigvecs;k++){
       DHput.open(LevelKey(k)); // open file, write header
       DHput.putData(LevelKey(k),laphEigvecs[k]);
       DHput.close();     // finalize current file
```

They are read back record by record, each copied and then freed from the cache:

```cpp
       theLaphEigvecs[eigpair_num]=DH.getData(key,key);  // does a copy
       printLaph(make_strf("read LapH eigvec level %d",eigpair_num));
       DH.removeData(key,key);}}
```

The smeared gauge field is a single record, of key `UIntKey(0)` and value `std::vector<LattField>` (the four
directions), in
[`source/tier5_handlers/gluon_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gluon_smearing_handler.cc):

```cpp
    DataPutHandlerSF<GluonSmearingHandler,UIntKey,vector<LattField>> 
               dhput(*this,h_filename,"Laph--SmearedGaugeField4D");
    UIntKey dummykey(0);
    dhput.putData(dummykey,the_smeared_config);
```

The file of LapH eigenvalues is written with a `DataPutHandlerSF` too, one record per level.

## Notes

- **A missing record, or a record that may not be overwritten, ends the program through an uncaught exception.**
  `IOMap::get` and `IOMap::put` report these errors by throwing a `std::string`
  ([io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#notes)), while `getData` and `putData` catch only
  `std::exception`, so their own error messages (`could not find requested record`,
  `could not insert requested record`) are never printed. The string goes up to the main program, which does not
  catch it either: the run ends through `std::terminate`, after the line `IOMap error: Read failed: file not open or key not in file` (or
  `key already in map and overwrites disallowed`). Moreover, `getData` puts the new, empty record into the cache
  before reading it, and leaves it there: a caller that catches the string and asks again receives an empty record
  without error. The code of quda_laph avoids these cases: it asks `queryData` before computing and before checking
  records, and the handlers that write the smeared fields skip the computation when their files exist. The merge of
  perambulators does not ask: merging records that are already in the output, in protect mode, ends the run this
  way. The test program
  described in [Origin](#origin) reproduced these behaviours.
- **`DataGetHandlerSF::getData` frees a record twice** if a `std::exception` (for example `std::bad_alloc`) comes out
  of `IOMap::get`: it deletes the record, then its error function `fail` empties the cache, which still holds the
  same pointer. This is seen in the code only; IOMap's own errors are not `std::exception`s.
- **After `closeAll()`, a get handler reads only its cache.** `closeAll` closes the IOMaps but keeps them, so the
  files are not opened again: `getData` of a record that is not cached fails (`Read failed`), and `queryData`
  returns false for it. Use `clearData()` to close the files and keep the handler usable; quda_laph does not call
  `closeAll`.
- **The cache keeps every record read** until `removeData` or `clearData`. The merge of perambulators and the
  reader of the LapH eigenvectors free each record right after copying it, but the check of perambulators
  (`LAPH_CHECK_PERAMBULATORS`) never does: every rank keeps all the records it has checked until the end of the task,
  $`{16 \, L_t N_{\mathrm{ev}}^2}`$ complex numbers per source time for the full set (3.2 GB for $`{L_t = 192}`$
  and $`{N_{\mathrm{ev}} = 256}`$).
- **Local mode is only for reading.** Creating a file goes through
  [`FileListInfo::getFirstAvailableSuffix`](https://github.com/Tag-E/quda_laph/wiki/filelist_info#notes) and
  `doesFileExist`, both collective calls whatever the mode: a put handler in local mode that creates a file on one
  rank of a parallel run would wait forever. The get handlers work in local mode (the check of perambulators).
- **An interrupted file is found late.** The constructors read only the headers, so a file whose writing was
  interrupted ([io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#the-life-of-a-file)) stops the program when
  it is first opened, with `corrupted from prior aborted execution`.
- **`merge` is not used.** `PerambulatorHandler::mergeData` has its own loop ([Usage](#usage)). Of the two versions,
  the first says in a comment that it is meant for serial code only; the second, written to slow down the searches
  of the directories after a file system lock-up, prints a message with an invalid format (`%\n`), and both pass
  `size_t` values to `%d` formats of `make_strf`.
- **Upstream comments that the code has outgrown.** The banner calls the class of the lower layer `IOHandler` (now
  `IOFMHandler`); its examples use `DIH.openFile(fkey)` (now `open`), `DRH.remove(fkey, rkey)` (now `removeData`)
  and a `getKeys()` that returns a list of pairs (now `getKeys(fkey)`, which returns a `std::set<R>`); the comment
  above `putData(fkey, rkey, data)` also names `openFile`. The banner writes the key comparison as
  `const K& K::operator<(const K& rhs)`, which should return `bool`.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his, from July 2024 to June 2025, and so are the banner and the comments that describe the classes.
- **Earlier code.** The classes come from the author's earlier LapH software, built on
  [Chroma](https://github.com/JeffersonLab/chroma) and [QDP++](https://github.com/usqcd-software/qdpxx): the first
  commit of upstream, [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), keeps two earlier
  versions of the file, `testing/data_io_handler.h.LAPH`, in the namespace `Chroma::LaphEnv` and printing through
  QDP++, and `testing/data_io_handler.h.LASTLAPH`. The comment about a Lustre lock-up on Ranger, a supercomputer of
  the Texas Advanced Computing Center, comes from that time. No code of other projects was found in the module.
- **Changes in this fork: comments only.** The fork added Doxygen docstrings and some inline comments, in commit
  [5f507dd](https://github.com/Tag-E/quda_laph/commit/5f507dd), whose message says that the docstrings were
  generated with AI (Claude); they were corrected later (the errors of `getData` and `putData`, `closeAll`, the
  striping hints). The move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, the file is identical to that of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`data_io_handler.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/data_io_handler.h). A
  test program with a small handler of its own, built on the file in a serial build, checked the suffixes, the
  headers, the cache, `closeAll`, the overwrite modes, and the errors and their type; the parallel code paths were
  only read.
