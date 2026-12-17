**[Tier 3: I/O infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure)** · files: [`source/tier3_io/filelist_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/filelist_info.h), [`source/tier3_io/filelist_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier3_io/filelist_info.cc)

> **Origin:** upstream code by Colin Morningstar, carried over from his earlier LapH software. This fork has added
> comments to it, and a flag for the HDF5 perambulator files ([details](#origin)).

The class `FileListInfo` describes a numbered list of files, `stub.min` to `stub.max`, and whether the records
already in them may be overwritten. It is read from the tag `<FileListInfo>` of a task, and the multi-file
[data handlers](https://github.com/Tag-E/quda_laph/wiki/data_io_handler) take from it the files they read and
write: the generalized perambulators are written into such lists. The perambulators use only its stub and its mode:
their HDF5 files are named after the stub, one per source time
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#the-files)), and `<MinFileNumber>` and
`<MaxFileNumber>` are ignored for them, with a notice in the log.

## Overview

### Input

```xml
<FileListInfo>
   <FileNameStub>/path/to/quark_perambs</FileNameStub>
   <MinFileNumber>0</MinFileNumber>
   <MaxFileNumber>255</MaxFileNumber>
   <FileMode>overwrite</FileMode>
</FileListInfo>
```

| Tag | Meaning | If absent |
| --- | --- | --- |
| `<FileNameStub>` | the name of the files without their number; the blanks at both ends are removed | an error |
| `<MinFileNumber>` | the lowest number, at least 0 | 0 |
| `<MaxFileNumber>` | the highest number, at least the lowest | 0 |
| `<FileMode>` | `overwrite` allows the records already in the files to be overwritten; any other text means *protect* | protect |

The files are `stub.min`, `stub.min+1`, ..., `stub.max`: the stub, a dot and the number. The data handlers read
those of them that exist, and create the new files they need with the lowest free numbers
([data_io_handler](https://github.com/Tag-E/quda_laph/wiki/data_io_handler#file-keys-and-suffixes)). The number of a
file says nothing about its content: the content is written in its header.

### How many files

A data handler writes one file per *file key*: one per source time and source spin for the perambulators, one per
source time, sink time and source spin for the generalized perambulators. The range from `MinFileNumber` to
`MaxFileNumber` must leave room for all the files of all the runs that write into the same list; when it is full,
the run stops with `no suffix numbers are available for writing ... increase maxFilenumber`. With the defaults the
range holds a single file, `stub.0`.

### Overwrite mode

The mode is passed on to the data handlers. In protect mode, a record that is already in a file cannot be written
again; in overwrite mode it can, provided the new data are not larger
([io_map](https://github.com/Tag-E/quda_laph/wiki/io_map#overwriting-a-record)). The perambulator handlers also
use it to decide what to compute: in protect mode they skip what is already on file, so that an interrupted run
can be started again with the same input; in overwrite mode they compute everything again. Files are never
erased.

## Classes and functions

`FileListInfo` is in the namespace `LaphEnv`.

| Member | What it does |
| --- | --- |
| `FileListInfo(const XMLHandler& xml)` | Reads the unique `<FileListInfo>` found anywhere in the tree of `xml`, from its root down (the root included). |
| `FileListInfo(const XMLHandler& xml, const std::string& outertag)` | Reads the unique `<FileListInfo>` inside the element `<outertag>`, which must be the root of `xml` or one of its children. |
| `FileListInfo(const std::string& stub, int min_suffix, int max_suffix, bool over_write=false)` | From values. Invalid values stop the program (`invalid FileListInfo construction`). |
| copy constructor, `operator=` | Copy all the values. |
| `getFileStub()`, `getMinFileNumber()`, `getMaxFileNumber()`, `isModeOverwrite()` | The values. |
| `isSuffixRangeGiven()` | Whether the XML input had `<MinFileNumber>` or `<MaxFileNumber>` (this fork): the perambulator handler then says that it ignores them. False for a list made from values. |
| `setOverWrite()`, `setNoOverWrite()` | Change the mode. |
| `std::string getFileName(int suffix)` | `stub.suffix`. |
| `int getFirstAvailableSuffix(bool global_mode=true)` | The lowest number from `min` to `max` for which no file `stub.N` exists. If there is none, prints `no suffix numbers are available for writing ... increase maxFilenumber` and throws `std::invalid_argument("error")`. A collective call ([Notes](#notes)). |
| `operator==` | Compares the stub and the two numbers, not the mode. |
| `output(XMLHandler&)`, `str()`, `output(int indent=0)` | The XML of the input, with `<FileMode>` always written (`overwrite` or `protect`); `str()` on one line. |

An invalid input read from XML throws an exception, which the main program reports as `Error on Task N: ...`.

## Usage

The task of the perambulators,
[`source/tier6_tasks/task_quark_perambulators.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_quark_perambulators.cc),
reads its file list from the block of the task:

```cpp
 FileListInfo files(xmlr);
```

The task of the generalized perambulators has two lists in one block: its own files, and inside
`<PerambulatorFileListInfo>` those of the ordinary perambulators that it computes on the way. Since the
one-argument constructor would find both, the task picks the first one among the direct children only:

```cpp
 if (xml_tag_count(xmlr,"FileListInfo")!=1){
    errorLaph("Must have one <FileListInfo> (generalized perambulator files) directly inside <QuarkPerambulatorInfo>");}
 XMLHandler xmlgenfiles(xmlr,"FileListInfo",true);
 FileListInfo files(xmlgenfiles);
 ...
 FileListInfo peramb_files(xmlr,"PerambulatorFileListInfo");
```

## Notes

- **`MaxFileNumber` defaults to 0**: without it, a list holds one file only, and the second file key stops the run.
- **Only `overwrite` turns the overwrite mode on**, after the blanks at both ends are removed: `Overwrite` or a typo
  means protect, without a warning.
- **A tag given twice is ignored.** `<MinFileNumber>`, `<MaxFileNumber>` and `<FileMode>` are read only if they
  appear exactly once; given twice, they silently take their default. (Two `<FileNameStub>` are an error.)
- **Some messages are not those of the class.** A blank `<FileNameStub>` gives the message `err` of the XML reader
  ([xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler#reading-values)), not
  `Blank file name in FileListInfo`; a negative `<MinFileNumber>` is reported as
  `minimum file number > maximum file number`.
- **`getFirstAvailableSuffix` is always collective.** It ignores its argument `global_mode` and calls `fileExists`
  in global mode, where the primary rank looks and sends the answer to all ranks
  ([utils](https://github.com/Tag-E/quda_laph/wiki/utils#files)): every rank must call it. It only tests whether a
  file of that name exists, of any kind.
- **The one-argument constructor searches deep.** With two `<FileListInfo>` anywhere below the node it is given, it
  fails; this is why the task of the generalized perambulators selects its block first ([Usage](#usage)). The
  difference between the two searches is that of the two subtree constructors of
  [xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler#the-two-subtree-constructors).
- **Upstream comment.** The banner says that the mode tells "whether files can be overwritten"; it concerns the
  records in the files, which are never erased.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his, from July 2024 to April 2025, and so is the boxed banner of the header.
- **Earlier code.** The class comes from the author's earlier LapH software: the version of the data handlers built
  on Chroma and QDP++, kept in the first commit of upstream,
  [9ca649c](https://github.com/cosmon-collaboration/quda_laph/commit/9ca649c), already includes `filelist_info.h`.
  No code of other projects was found in the module.
- **Changes in this fork.** The fork added a Doxygen docstring and one-line comments, in commit
  [cc2b2d5](https://github.com/Tag-E/quda_laph/commit/cc2b2d5), and corrected the docstring later (the mode concerns
  records, not files); the move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines. With the
  HDF5 perambulator files (December 2026) it added `isSuffixRangeGiven()` and a paragraph of the banner.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`filelist_info.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/filelist_info.h),
  [`filelist_info.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/filelist_info.cc). The
  reading of the XML, the defaults, the errors, the names, the free numbers and the output were checked with a test
  program built on these files.
