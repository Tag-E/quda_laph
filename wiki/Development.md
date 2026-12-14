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
- **CMake.** `source/CMakeLists.txt` is the project (there is no top-level one). Its `target_sources` lists every `.cc`
  file with its folder: add new files there, and do not re-sort the list, whose order is the link order, which fixes
  the order in which the global objects are initialized.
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
  [Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML).
- **Upstream's comments** stay as they are; where they disagree with the code, the wiki page says so in its Notes.
  Comments written by this fork are corrected in the code, in a commit of their own.

## Checks

### The checks of the repository

The folder [`tests/`](https://github.com/Tag-E/quda_laph/tree/HEAD/tests) holds two Python files that need only the
standard library:

| File | Checks |
| --- | --- |
| `tests/test_layout.py` | `source/` holds only the tier folders; every file sits in one, with a unique name; every local include names its folder and an existing file; no include points to a higher tier; `source/CMakeLists.txt` lists every `.cc` file |
| `tests/test_wiki.py` | every page is in the sidebar and has no title line; every module has its page and the page of its tier lists it; links to pages, sections and files resolve, with full addresses; paths named in the text exist; references to wiki pages in the code exist; formulas are written so that GitHub renders them |

Run them from the root of the repository:

```sh
python3 -m unittest discover -s tests -v
```

The workflow [`.github/workflows/checks.yml`](https://github.com/Tag-E/quda_laph/blob/HEAD/.github/workflows/checks.yml)
runs them on GitHub after every push to the default branch and on every pull request.

### The C++ code

quda_laph needs QUDA and a GPU, so it is not compiled by the checks of the repository. It is built and run on the
cluster with [distillation_workspace](https://github.com/Tag-E/distillation_workspace) (`build-quda-laph.sh` with
`GENPERAMB_CONTRACT=HOST` or `CUBLAS`, [Building](https://github.com/Tag-E/quda_laph/wiki/Building)). A change of the
code is finished only when it has been built there and, if it changes what the program computes, run.

On a computer without QUDA's build, a changed file can still be type-checked against QUDA's headers:

```sh
g++ -std=c++17 -fsyntax-only -DARCH_SERIAL -DUSE_OPENBLAS -I<stub headers> -Isource -I<quda>/include source/<tier>/<file>.cc
```

The stub headers stand in for `mpi.h`, `cuda.h`, and a `quda.h` with the fields of the QUDA used on the cluster (such
as `clover_exponential`). QUDA's own headers already give errors under this command, so compare the list of errors
before and after the change, rather than expecting none.

Small pieces of the code without QUDA (the XML parser, the layout, the lattice fields, the file layer) can be linked
into test programs on any computer. The behaviour described on these pages was checked that way, with the sources of
all tiers built serially and QUDA, CUDA and cuBLAS replaced by stand-ins written from their source or documentation;
those test programs are not part of the repository.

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

## Changes that concern distillation_workspace

The scripts of [distillation_workspace](https://github.com/Tag-E/distillation_workspace) build quda_laph, write its
input files and read its output. A change of any of these breaks them:

- the build: the CMake options, the location of `source/CMakeLists.txt` and the lines that its build script edits
  (the C++ standard; it also looks for `GENPERAMB_CONTRACT`);
- the input: task names, tags, defaults, checks;
- the output: file IDs, headers, file and record keys, the layout of the records.

Such a change goes together with the matching change of distillation_workspace, and the two are pushed together.
