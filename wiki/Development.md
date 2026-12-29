How to change quda_laph and these pages: the conventions of the code, the checks, the wiki, the commits, and the
porting of changes from upstream. The layout of the sources is described on the
[Home page](https://github.com/Tag-E/quda_laph/wiki#source-layout); the instructions for AI assistants, which follow
the same rules, are in the [`CLAUDE.md`](https://github.com/Tag-E/quda_laph/blob/HEAD/CLAUDE.md) of the repository.

## The code

### Where code goes

- **Tiers.** The sources are sorted into six folders by tier. A file may include headers of its own tier and of lower
  tiers, never of a higher one. A new file goes into the lowest tier whose headers are enough for it. The one known
  exception, `tier1_infrastructure/utils.cc` including `tier4_info/quda_info.h` for `laph_abort()`, is listed in
  `ALLOWED_UPWARD_INCLUDES` of `tests/test_layout.py`; add no other without a reason.
- **Includes** name the folder relative to `source/`, for example `#include "tier1_infrastructure/xml_handler.h"`.
  Only `source/` is on the include path; never add the tier folders to it, because QUDA's own `array.h` would then be
  confused with `source/tier2_containers/array.h`.
- **CMake.** `source/CMakeLists.txt` is the project (there is no top-level one;
  [Building](https://github.com/Tag-E/quda_laph/wiki/Building#building-with-cmake)). Its `target_sources` lists every
  `.cc` file with its folder: add new files there, and do not re-sort the list, whose order is the link order, which
  fixes the order in which the global objects are initialized.
- **A new task** needs its function, its declaration in `source/tier6_tasks/tasks.h`, a line in the table of the
  main program, its section on [Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML)
  ([tasks](https://github.com/Tag-E/quda_laph/wiki/tasks#usage)).
- **A new module** (a header and its `.cc` file) needs a wiki page named after it, a line on the page of its tier and
  in `_Sidebar.md` ([below](#the-wiki)).

### Conventions

- **Document everything.** Doxygen docstrings (`/** @brief ... */`) for classes and functions, and comments that say
  what each call does and why. The reader may know neither QUDA, MPI nor BLAS, nor the physics. Keep the existing
  style, including the boxed banner comments.
- **Use the code's own tools**: [`StopWatch`](https://github.com/Tag-E/quda_laph/wiki/stop_watch) for timing,
  [`printLaph`, `make_str`, `make_strf`, `errorLaph`](https://github.com/Tag-E/quda_laph/wiki/laph_stdio) for output
  and errors, [`XMLHandler`](https://github.com/Tag-E/quda_laph/wiki/xml_handler) and its functions for input. Look for
  how the code already does a thing before writing a helper.
- **Output and errors in parallel.** Every rank runs the same code: print with `printLaph` (primary rank only), stop
  with `errorLaph` (which ends all ranks). Collective calls (QUDA, file access, sums) must be made by every rank in the
  same order ([Tier 5](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers#collective-calls)).
- **Input.** Read optional tags so that a typo cannot go unnoticed where it matters (the way `<TestingMode>` and
  `<LaphEigenvaluesFileName>` refuse a repeated tag), and document every new tag on
  [Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML). Keep the template
  [`examples/input_template.xml`](https://github.com/Tag-E/quda_laph/blob/HEAD/examples/input_template.xml) in step
  with a renamed or new tag or task.
- **Upstream's comments** stay as they are; where they disagree with the code, the wiki page says so in its Notes.
  Comments written by this fork are corrected in the code, in a commit of their own.

## Checks

### The checks of the repository

The folder [`tests/`](https://github.com/Tag-E/quda_laph/tree/HEAD/tests) holds four Python files that need only the
standard library, and the [C++ unit tests](#the-c-unit-tests) of the code:

| File | Checks |
| --- | --- |
| `tests/test_layout.py` | `source/` holds only the tier folders; every file sits in one, with a unique name; every local include names its folder and an existing file; no include points to a higher tier; `source/CMakeLists.txt` lists every `.cc` file; the folders and file names of the C++ tests mirror the tiers |
| `tests/test_wiki.py` | every page is in the sidebar and has no title line; every module has its page and the page of its tier lists it; links to pages, sections and files resolve, with full addresses; paths named in the text exist; references to wiki pages in the code exist; formulas are written so that GitHub renders them |
| `tests/test_input_template.py` | the template of the input file, [`examples/input_template.xml`](https://github.com/Tag-E/quda_laph/blob/HEAD/examples/input_template.xml), is XML that quda_laph accepts; its tasks are registered, every tag it names (also in its comments) is named by a string of the sources, and every path in it is a placeholder `/path/to/...` |
| `tests/test_cmake.py` | the configure step of `source/CMakeLists.txt`, run against stand-ins for QUDA's CMake package and for HDF5's compiler wrapper: the compile flags and the link command, the defaults, the automatic choices and the error messages of [Building](https://github.com/Tag-E/quda_laph/wiki/Building#the-cmake-options); and the lines of the file that distillation_workspace reads ([below](#changes-that-concern-distillation_workspace)) |

`tests/test_cmake.py` needs CMake, a C and a C++ compiler, and `make`; it never compiles quda_laph. A computer without
QUDA usually has no CMake either: the development venv `.venv/` (ignored by git) provides it, set up once from
`requirements-dev.txt`, which pins the version. Run the checks from the root of the repository:

```sh
python3 -m venv .venv && .venv/bin/pip install -r requirements-dev.txt    # once
.venv/bin/python -m unittest discover -s tests -v
```

Without CMake, `python3 -m unittest discover -s tests -v` runs the other checks and skips the configure tests. The
workflow [`.github/workflows/checks.yml`](https://github.com/Tag-E/quda_laph/blob/HEAD/.github/workflows/checks.yml)
runs every check on GitHub after every push to the default branch and on every pull request, with the CMake of
GitHub's runner; there a missing CMake is a failure, not a skip (`QUDA_LAPH_REQUIRE_CMAKE=1`).

### The C++ unit tests

The folder [`tests/test_source_cpp/`](https://github.com/Tag-E/quda_laph/tree/HEAD/tests/test_source_cpp) holds test
programs that compile files of `source/` and check what they do. The job `cpp-tests` of the workflow
[`.github/workflows/checks.yml`](https://github.com/Tag-E/quda_laph/blob/HEAD/.github/workflows/checks.yml) builds and
runs them after every push to the default branch and on every pull request.

**How they are built.** The files of `source/` are compiled unchanged, as a serial build (`ARCH_SERIAL`) in C++20,
like the program; only QUDA is replaced, at its boundary. The test project,
[`tests/test_source_cpp/CMakeLists.txt`](https://github.com/Tag-E/quda_laph/blob/HEAD/tests/test_source_cpp/CMakeLists.txt),
is separate from the program's `source/CMakeLists.txt`, which it leaves untouched.

- QUDA's public C header `quda.h` is the real one, with `enum_quda.h` and `quda_constants.h`: the configure step
  downloads them from QUDA's repository at a fixed commit of its `develop` branch (`QUDA_HEADERS_COMMIT`), checked by
  their SHA256 checksums. That QUDA has no exponentiated clover term, so the tests build quda_laph as for upstream
  QUDA, without `HAVE_CLOVER_EXPONENTIAL` ([Building](https://github.com/Tag-E/quda_laph/wiki/Building#which-quda)).
- The rest of QUDA that the files include or call is replaced by stand-ins in `tests/test_source_cpp/support/`: the
  headers `util_quda.h`, `timer.h` (QUDA's host timer, behind `StopWatch`) and the `quda_define.h` that QUDA's build
  would write, in `support/quda_include/`; and the QUDA functions, in `support/quda_stand_in.cc`, which do no work but
  count their calls.
- QUDA's `errorQuda()` ends the program; its stand-in throws `quda_laph_test::Abort` instead (declared in
  `support/test_support.h`), so that a test can check that the code stops where it must: `errorLaph()` ends in
  `laph_abort()`, which calls `errorQuda()`. `Abort` does not derive from `std::exception`, so the code's own
  `catch (const std::exception&)` blocks let it pass, as they would the end of the program.
- The tests are written with [GoogleTest](https://github.com/google/googletest), a C++ test library (BSD-3-Clause),
  which the configure step downloads at a fixed release, checked by its SHA256 checksum. It is used by the tests
  only: the program is never linked with it. QUDA's own tests use it too.
- Everything is compiled with AddressSanitizer and UndefinedBehaviorSanitizer, and with the bounds checks of GCC's
  standard library (`_GLIBCXX_ASSERTIONS`): an access out of bounds, a use after free, a leak or an integer overflow
  fails the test, even when the values it checks come out right. The option `QUDA_LAPH_TEST_SANITIZERS=OFF` turns
  this off.

**Layout.** The tests of `source/<tier>/<module>.{h,cc}` are in `tests/test_source_cpp/<tier>/test_<module>.cc`, in a
folder named like the tier folder of `source/`; a tier's folder is created with its first test.
`tests/test_layout.py` checks the names. Every file `tier*/test_*.cc` is a test program of its own; CTest, CMake's
test runner, runs each of its tests (`TEST(Group, Name) { ... }`) in a process of its own, so the singletons of
quda_laph (`LayoutInfo`, `QudaInfo`, ...) start fresh in every test.

| File or folder | Content |
| --- | --- |
| `tests/test_source_cpp/CMakeLists.txt` | the test project: the downloads, the stand-ins, the files of `source/` under test, one program per test file |
| `tests/test_source_cpp/support/` | the stand-ins of QUDA, and `test_support.h`: `Abort`, the counts of the QUDA calls, `StdoutCapture` (collects what `printLaph` and `errorLaph` write) |
| `tests/test_source_cpp/tier1_infrastructure/` | the tests of `laph_stdio` and `xml_handler` |
| `tests/test_source_cpp/tier2_containers/` | the tests of `momenta` |
| `tests/test_source_cpp/tier5_handlers/` | the tests of `host_global` (the keys of the LapH eigenvectors) |

**What is built so far.** The files of `source/` compiled for the tests are listed in `QUDA_LAPH_SOURCES_UNDER_TEST`
of the CMakeLists.txt: all of tiers 1 and 2, `tier3_io/filelist_info.cc`, `tier4_info/quda_info.cc` (which
`laph_abort()` calls), and `tier4_info/gauge_configuration_info.cc` and `field_smearing_info.cc` (the keys of
`HostGlobal`, whose header `tier5_handlers/host_global.h` needs no file of its own). The others wait for what they
need: the HDF5 library (the HDF5 files of tier 3), stand-ins of more QUDA functions (the other Info classes of
tier 4), CBLAS, a toy QUDA solver and CUDA (the handlers of tier 5), all of these (tier 6).
Code that needs a GPU cannot run on GitHub's runners; MPI (a parallel build) is not tested yet.

**Running them.** From the root of the repository, with the CMake and CTest of the development venv (`.venv/`, set
up from `requirements-dev.txt`), a C++20 compiler and `make`:

```sh
.venv/bin/cmake -S tests/test_source_cpp -B build/tests                # configure (downloads, the first time)
.venv/bin/cmake --build build/tests --parallel "$(nproc)"             # build
.venv/bin/ctest --test-dir build/tests --output-on-failure            # run; -R <pattern> runs a selection
```

The first configure run needs a network connection; the downloads are kept in `build/tests`, which git ignores. A
failed check prints its file and line and both values; a sanitizer prints the kind of error and the call stack.

**Adding a test.** Write the tests of a module into `tests/test_source_cpp/<tier>/test_<module>.cc`, which includes
`<gtest/gtest.h>` and the headers of `source/` as the program does (`#include "tier1_infrastructure/xml_handler.h"`):

```cpp
TEST(Momentum, EqualityComparesAllComponents)
{
  EXPECT_EQ(LaphEnv::Momentum(1, 2, 3), LaphEnv::Momentum(1, 2, 3));   // EXPECT_EQ(a, b): a == b
  EXPECT_THROW(LaphEnv::errorLaph("bad input"), quda_laph_test::Abort); // the code stops the program
}
```

The build finds a new file by itself. If the module's `.cc` file is not yet in `QUDA_LAPH_SOURCES_UNDER_TEST`, add it
there; a link error "undefined reference to ..." then names a QUDA function that needs a stand-in in
`support/quda_stand_in.cc`, and a compile error a QUDA header or declaration that `support/quda_include/` lacks.

### The C++ code

quda_laph needs QUDA and a GPU, so the program itself is not compiled by the checks of the repository (the
[C++ unit tests](#the-c-unit-tests) compile only files of it, against stand-ins of QUDA). It is built and run on the
cluster with [distillation_workspace](https://github.com/Tag-E/distillation_workspace) (`build-quda-laph.sh` with
`GENPERAMB_CONTRACT=HOST` or `CUBLAS`), or by hand with CMake
([Building](https://github.com/Tag-E/quda_laph/wiki/Building)). A change of the code is finished only when it has
been built there and, if it changes what the program computes, run.

On a computer without QUDA's build, a changed file can still be type-checked against QUDA's headers:

```sh
g++ -std=c++20 -fsyntax-only -DARCH_SERIAL -DUSE_OPENBLAS -DHAVE_CLOVER_EXPONENTIAL -I<stub headers> -Isource -I<quda>/include source/<tier>/<file>.cc
```

The stub headers stand in for `mpi.h`, `cuda.h`, and a `quda.h` with the fields of the QUDA used on the cluster (such
as `clover_exponential`, hence `-DHAVE_CLOVER_EXPONENTIAL`, which CMake defines for such a QUDA; leave it out, with
QUDA's own `quda.h`, to check the build against upstream QUDA). C++20 is the standard of the build: QUDA's headers
need it. They still give errors under this command (the stand-ins lack CUDA's types), so compare the list of errors
before and after the change, rather than expecting none.

Small pieces of the code without QUDA (the XML parser, the layout, the lattice fields, the file layer) can be linked
into test programs on any computer. The behaviour described on these pages was checked that way, with the sources of
all tiers built serially and QUDA, CUDA and cuBLAS replaced by stand-ins written from their source or documentation.
Those first test programs are not part of the repository; the [C++ unit tests](#the-c-unit-tests) follow the same
approach, and are to take over their checks tier by tier.

### Changes that must not change the code

- **Comments only.** Compare each file with its previous version after removing the comments, with the include paths
  written the same way: `g++ -x c++ -fpreprocessed -dD -E -P` keeps everything but the comments. The outputs must be
  identical.
- **Moves and renames.** Run `g++ -E -P` on every `.cc` file before (an export of the previous commit, `git archive`)
  and after, with the same headers, and normalize the file names that `__FILE__` puts into the code (QUDA's error
  macros use it). The outputs must be identical.

## The wiki

The pages are the Markdown files of [`wiki/`](https://github.com/Tag-E/quda_laph/tree/HEAD/wiki). The workflow
[`.github/workflows/wiki.yml`](https://github.com/Tag-E/quda_laph/blob/HEAD/.github/workflows/wiki.yml) copies the
folder to the GitHub wiki at every push to the default branch that changes it. Edit `wiki/`, never the GitHub wiki:
the next push would overwrite the change.

- **Conventions** (listed on [Home](https://github.com/Tag-E/quda_laph/wiki#about-these-pages) and checked by
  `tests/test_wiki.py`): the file name is the page name; no `# Title` line; every page in `_Sidebar.md`; links as full
  addresses, `https://github.com/Tag-E/quda_laph/wiki/Page#section` for pages and
  `https://github.com/Tag-E/quda_laph/blob/HEAD/<path>` for files; inline math as `` $`{...}`$ `` and display math in
  ` ```math ` blocks outside lists and quotes.
- **What GitHub does not render**: a `|` inside a formula of a table row (it splits the cell), a formula in bold, a
  code span or formula broken over two lines. Check these by eye.
- **The plan of a module page**: a line saying where the code comes from; Overview, Classes and functions, Usage,
  Notes, Origin ([Home](https://github.com/Tag-E/quda_laph/wiki#how-these-pages-are-written)). The Origin credits the
  authors from the history of upstream, says what this fork changed, why, and how it was checked.
- **Keep the pages in step with the code.** A change of behaviour, of a file name or of a tier updates the matching
  pages in the same commit. The checks catch stale paths and missing pages, not stale prose.
- **The code cites a page** as `wiki/<Page>.md#section`, which can also be read in a clone without a browser.

## Commits

- **One kind of change per commit.** Moves, reformatting and changes of the code go into separate commits, so that
  `git log --follow` and `git blame` stay readable.
- **Messages**: a short title line, an empty line, then one line starting with `- ` per change.
- **The default branch, `gen-peramb`, is protected**: no force push, linear history.
- **No sensitive information.** The repository is public, and a pushed commit stays reachable from the whole fork
  network, even after it is deleted. Never write into code, comments, pages, test data or commit messages: home,
  scratch or project paths of a machine; user or account names, e-mail addresses, host names; project or budget
  codes, tokens, keys. Search the diff for them before pushing.

## Upstream

This fork's default branch is upstream's `develop` at commit
[`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b) plus the fork's work. The licence is
upstream's BSD 3-Clause licence, whose copyright line stays as it is.

- **Porting a change from upstream**: one upstream commit at a time, with `ported from upstream <sha>` in the message.
  Then the pages that describe the changed files, including their Origin sections, are updated.
- **Nothing goes back automatically.** This fork does not push to upstream. When opening a pull request in the fork,
  check its base: GitHub proposes upstream's repository by default. Problems found in upstream's code are listed in the
  Notes of the pages; whether and how to report them to upstream is the maintainer's decision.

## Removed tasks

Upstream's tasks `LAPH_CHECK_PERAMBULATORS` and `LAPH_MERGE_PERAMBULATORS` were removed in December 2026, with the code
that only they used: the modes `Check` and `Merge` of `PerambulatorHandler` (`setChecks`, `doChecks`, `mergeData`)
and `PerambulatorH5File::mergeFrom`. The last commit that has them is
[73138ba](https://github.com/Tag-E/quda_laph/commit/73138ba). Why:

- production runs two jobs per configuration, the eigenvectors and then all the perambulators
  ([Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#production-two-jobs-per-configuration)),
  and uses neither task;
- [distillation_workspace](https://github.com/Tag-E/distillation_workspace) checks the HDF5 files, and is the place
  to merge them, where the metadata of a run are also known;
- less code to keep in step with the files of this fork, whose format has diverged from upstream's.

`PerambulatorHandler`'s `Merge` mode was also the writer of the ordinary perambulators of `LAPH_GENER_PERAMBULATORS`:
it stays, renamed `Write`. Don't port the two tasks back from upstream: they read and write upstream's binary files.

## Changes that concern distillation_workspace

The scripts of [distillation_workspace](https://github.com/Tag-E/distillation_workspace) build quda_laph, write its
input files and read its output. A change of any of these breaks them:

- the build: the CMake options and their meanings, the location of `source/CMakeLists.txt`, and the two things its
  build script looks for in that file: the line `set(CMAKE_CXX_STANDARD 20)` and the word `GENPERAMB_CONTRACT`. It
  stops the build if either is missing, and changes nothing in the file. The line is written only once, as code: a
  copy in a comment would satisfy the search even if the setting changed. `tests/test_cmake.py` checks both, and the
  messages of the configure step that its wiki quotes. Before it runs CMake, the script also searches `source/` for
  the name of the attribute `default_ins_times` of the generalized perambulators
  ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#generalized-perambulators)), its sign of a new
  enough quda_laph, and the job generator searches the installed program for it. Renaming that attribute makes the
  workspace refuse every build. For the same reason as the line of the standard, the name occurs nowhere else under
  `source/`, not even in a comment;
- the input: task names, tags, defaults, checks;
- the output: file IDs, headers, file and record keys, the names of the datasets and attributes, the layout of the
  records, and three properties of the writers, on which the workspace's merge and cleanup of production data rely
  ([Merging production data](https://github.com/Tag-E/distillation_workspace/wiki/Merging-production-data)):
  - every write replaces the whole file: it is written under a temporary name `.<name>.tmp-<tag>` and then renamed
    ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#hdf5-files)), so that a reader that has the
    file open keeps reading one version of it;
  - every write sets the attributes `written_at`, `slurm_job_id` and `complete` (with `n_missing_records`) again: the
    workspace identifies one write of a file by `written_at` and `slurm_job_id`, and refuses to merge, or to delete,
    a file written again since it recorded it;
  - the main dataset always has its full size, with NaN for missing records: the size of a file does not show that it
    was written again, the attributes do.

Such a change goes together with the matching change of distillation_workspace, and the two are pushed together.

## The fork's design notes

Until December 2026, the main additions of this fork came with a design note at the root of the repository, a PDF
or a text file written with the change: the method, the code changes, the input and output, and the checks made on a
computer without GPU at the time. Their content is now on the pages below. Each note describes the code of its
commit, and later notes changed some of what earlier ones say: where they differ, the pages are right. The notes
can still be read from the history, for example at commit
[382dbad](https://github.com/Tag-E/quda_laph/commit/382dbad): `git show 382dbad:doc_gen_per.pdf > doc_gen_per.pdf`.

| Note | Commit | Its content is now on |
| --- | --- | --- |
| `doc_gen_per.pdf`: the generalized perambulators | [49eb768](https://github.com/Tag-E/quda_laph/commit/49eb768) | [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#genperambulatorhandler), [Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH#generalized-perambulators), [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files) |
| `doc_peramb_with_gen_per.pdf`: the ordinary perambulators computed alongside | [beacecc](https://github.com/Tag-E/quda_laph/commit/beacecc) | [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#the-ordinary-perambulators-computed-alongside), [Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH#checks) |
| `note_sink_leg_gamma5.txt`: why the sink leg is an ordinary solve | [4ec4f63](https://github.com/Tag-E/quda_laph/commit/4ec4f63) | [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#the-method), [Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH#generalized-perambulators) |
| `doc_full_range_defaults.pdf`: the full set by default, testing mode, the 16 matrices | [5a27c74](https://github.com/Tag-E/quda_laph/commit/5a27c74) | [Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#testing-mode), [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#dirac-matrices), [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#reading-the-hdf5-files) |
| `note_eigvec_reuse.txt`: reusing the eigenvectors, and proposals | [280f363](https://github.com/Tag-E/quda_laph/commit/280f363) | [Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#reusing-the-eigenvectors), [quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#notes), [Proposed improvements](https://github.com/Tag-E/quda_laph/wiki/Proposed-improvements#reusing-the-laph-eigenvectors) |
| `note_file_naming_multiple_runs.txt`: file names, and runs one after another or at the same time | [bf5e69b](https://github.com/Tag-E/quda_laph/commit/bf5e69b) | [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#repeated-and-concurrent-runs), [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#the-files) |
| `doc_laph_eigenvalues.pdf`: the eigenvalue file | [54bb727](https://github.com/Tag-E/quda_laph/commit/54bb727) | [quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigenvalue-file-this-fork), [task_smear_quark_field](https://github.com/Tag-E/quda_laph/wiki/task_smear_quark_field#the-eigenvalue-file-name), [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files) |
| `doc_gen_per_momentum.pdf`: the momenta of the current | [5bec64d](https://github.com/Tag-E/quda_laph/commit/5bec64d) | [gen_perambulator_kernels](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_kernels), [Distillation and LapH](https://github.com/Tag-E/quda_laph/wiki/Distillation-and-LapH#generalized-perambulators) |
| `doc_gen_per_gpu.pdf`: the contraction on the GPU | [305cc6c](https://github.com/Tag-E/quda_laph/commit/305cc6c), revised in [f8eecd2](https://github.com/Tag-E/quda_laph/commit/f8eecd2) | [gen_perambulator_gpu](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_gpu), [Building](https://github.com/Tag-E/quda_laph/wiki/Building#the-contraction-of-the-generalized-perambulators) |

The improvements that the notes proposed and that are not implemented are on
[Proposed improvements](https://github.com/Tag-E/quda_laph/wiki/Proposed-improvements). New design notes go into
these pages, on the page of the module or there, and not into files at the root of the repository.
