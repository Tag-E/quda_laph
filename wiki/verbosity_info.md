**[Tier 1: Infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure)** · files: [`source/tier1_infrastructure/verbosity_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/verbosity_info.h), [`source/tier1_infrastructure/verbosity_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/verbosity_info.cc)

> **Origin:** upstream code by Colin Morningstar. This fork has only added comments to it ([details](#origin)).

The class `Verbosity` holds one of QUDA's four levels of output, read from a `<Verbosity>` tag of the input file. It
decides how much QUDA prints while it works (solver iterations, eigensolver and multigrid progress, autotuning); the
messages of quda_laph itself, printed with [`printLaph`](https://github.com/Tag-E/quda_laph/wiki/laph_stdio), do not
depend on it.

## Overview

QUDA keeps a global verbosity level, of the enum type `QudaVerbosity` (QUDA's `enum_quda.h`), which its functions
consult before printing. `Verbosity` is a thin wrapper around that value: it reads it from the input file under
human-readable names, compares it, and writes it back. The four levels:

| Text in the input file | Integer | QUDA level | Written back as |
| --- | --- | --- | --- |
| `none` | 0 or less | `QUDA_SILENT` | `none` |
| `low` | 1 | `QUDA_SUMMARIZE` | `low` |
| `medium` or `med` | 2 | `QUDA_VERBOSE` | `medium` |
| `high` or `full` | 3 or more | `QUDA_DEBUG_VERBOSE` | `high` |

The text is case-sensitive (`Low` is refused); blanks around it are ignored.

### Where the input file sets it

- **For the whole run:** a `<Verbosity>` child of the root tag `<QudaLaph>`. The main program reads it (`none` if
  absent) and passes it to QUDA with `setVerbosity` before QUDA starts. At `high`, the main program also prints the
  map of the MPI ranks onto the lattice.
- **For one task:** a `<Verbosity>` inside the `<Task>` of `SMEAR_QUARK_FIELD`, `LAPH_QUARK_PERAMBULATORS` or
  `LAPH_GENER_PERAMBULATORS` overrides the level for that task. The main program restores the level of the run
  after every task. The other tasks do not read this tag.
- **For the multigrid solver:** a `<Verbosity>` inside the `<MGPreconditioner>` of an `<InverterInfo>` with
  `GCR_MULTIGRID` sets the output of the multigrid preconditioner and of its setup. It accepts the same names, but it
  is read by different code (`xmlsetQLEnum` of [utils](https://github.com/Tag-E/quda_laph/wiki/utils), in
  [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info)), which turns it into a `Verbosity`.

The solvers receive the level through QUDA's `getVerbosity()`, which the Info classes copy into the `verbosity`
field of QUDA's parameter structures (in [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info) and
[laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info)).

## Classes and functions

Everything is in the namespace `LaphEnv`.

| Member | What it does |
| --- | --- |
| `Verbosity(XMLHandler& xml)` | Reads the unique `<Verbosity>` tag of the current node of `xml` or of its children, with [`xmlread`](https://github.com/Tag-E/quda_laph/wiki/xml_handler#reading-values): pass either the parent tag (e.g. the `<Task>`) or the `<Verbosity>` tag itself. |
| `Verbosity(const std::string& s)` | Sets the level from `none`, `low`, `med`, `medium`, `high` or `full`. |
| `Verbosity(int i)` | Sets the level from an integer, as in the table above. |
| `Verbosity()` | Sets `none`. The class can be copied and assigned. |
| `setToNone()`, `setToLow()`, `setToMedium()`, `setToHigh()`, `setToFull()`, `setByString(s)`, `setByInt(i)` | Change the level; each returns the object itself, so calls can be chained. |
| `getQudaValue()`, `operator()()` | Return the QUDA enum value, to pass to QUDA. |
| `isNone()`, `isLow()`, `isMedium()`, `isHigh()` | Test for one level. |
| `isLowOrHigher()`, `isMediumOrHigher()` | Test for a minimum level. |
| `operator==` | Compares two levels. |
| `output(XMLHandler& xml)` | Replaces the whole content of `xml` with `<Verbosity>level</Verbosity>`. |
| `str()` | Returns that XML as a string, e.g. `<Verbosity>medium</Verbosity>` followed by a newline. |
| `message()` | Returns e.g. `Verbosity set to low: SUMMARIZE`. |
| `bool xml_read_if(XMLHandler& xml, Verbosity& v)` | Free function. If the current node of `xml` or one of its children is a `<Verbosity>` tag, reads it into `v` and returns true; if there is none, returns false and leaves `v` unchanged. |

Errors:

- an invalid level (`Low`, `verbose`...) calls [`errorLaph`](https://github.com/Tag-E/quda_laph/wiki/laph_stdio):
  the program stops at once with the message `Invalid input string for verbosity`, without the number of the task;
- an empty tag (`<Verbosity/>`), a missing tag (for the XML constructor) and two `<Verbosity>` tags at the same level
  (for both the XML constructor and `xml_read_if`) throw an exception; the main program reports it and stops.

## Usage

Every task that accepts a `<Verbosity>` does the same, here in
[`source/tier6_tasks/task_smear_quark_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/task_smear_quark_field.cc):

```cpp
Verbosity task_verbosity(getVerbosity());     // start from QUDA's current level
if (xml_read_if(xmltask, task_verbosity)){    // <Verbosity> in the <Task>?
   setVerbosity(task_verbosity.getQudaValue());}
```

`getVerbosity` and `setVerbosity` are QUDA's functions; the QUDA enum returned by `getVerbosity()` converts to an
integer, so the first line uses the `Verbosity(int)` constructor.

## Notes

- `full` and `high` are the same level, and so are `med` and `medium`; the class always writes back `high` and
  `medium`.
- `QUDA_INVALID_VERBOSITY`, the fifth value of QUDA's enum, cannot be represented.
- The header includes QUDA's `quda.h` for the enum, so this tier-1 module needs QUDA's headers to compile.

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his (January 2025).
- **Changes in this fork: comments only.** The fork added the Doxygen docstrings and some one-line comments, in
  commit [4a54a36](https://github.com/Tag-E/quda_laph/commit/4a54a36); the move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines. The boxed
  banner comment is upstream's.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`verbosity_info.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/verbosity_info.h),
  [`verbosity_info.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/verbosity_info.cc).
