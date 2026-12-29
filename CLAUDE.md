# CLAUDE.md

This file gives guidance to Claude Code (claude.ai/code) when working in this repository. The repository is
**public**: never write personal data into this file or into any other tracked file (see "Working rules", 6).

## What this repository is

quda_laph computes the quark building blocks of lattice QCD calculations with LapH-smeared quarks (distillation)
on GPUs, with the [QUDA](https://github.com/lattice/quda) library. It is a C++ program driven by an input XML file
that lists tasks.

This checkout is the public **fork** [Tag-E/quda_laph](https://github.com/Tag-E/quda_laph) of
[cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph) (BSD 3-Clause; upstream's
copyright line stays as it is). Its default branch `gen-peramb` is upstream's `develop` at `e74c74b` plus the fork's
work. The remotes are:

- `origin`, the fork;
- `upstream`, cosmon-collaboration, with pushing disabled;
- possibly `private`, an archived older repository.

The fork adds to upstream:

- `LAPH_GENER_PERAMBULATORS`: the generalized perambulators, computed with the ordinary ones and projected onto the
  momenta of the current; the contraction runs on the host or with cuBLAS (CMake option
  `GENPERAMB_CONTRACT=HOST|CUBLAS`);
- the LapH eigenvalues written to a file (`<LaphEigenvaluesFileName>`);
- all output in HDF5 (the layout of distillation_workspace's former conversion), written in parallel; upstream's
  binary IOMap modules removed;
- the exponential clover term;
- Doxygen docstrings and comments throughout;
- the tier layout and the wiki.

The tasks are registered in `source/tier6_tasks/quda_laph.cc` and declared in `source/tier6_tasks/tasks.h`:
`SMEAR_GAUGE_FIELD`, `SMEAR_QUARK_FIELD`, `LAPH_QUARK_PERAMBULATORS` and `LAPH_GENER_PERAMBULATORS`.

- Production runs two jobs per configuration: `SMEAR_GAUGE_FIELD` + `SMEAR_QUARK_FIELD` (eigenvectors and
  eigenvalues to file), then `LAPH_GENER_PERAMBULATORS` (generalized and ordinary perambulators, reading the
  eigenvector file).
- `LAPH_QUARK_PERAMBULATORS` stays, for cross-checks of the ordinary perambulators.
- Upstream's `LAPH_CHECK_PERAMBULATORS` and `LAPH_MERGE_PERAMBULATORS` were removed: distillation_workspace checks
  (and, if needed, merges) the HDF5 files. Don't port them back.

## Distillation in a nutshell

- **LapH smearing.** On each time slice t, the quark field is smeared with the projector V(t)V†(t) onto the
  N_ev lowest modes of the gauge-covariant three-dimensional Laplacian (Laplacian-Heaviside, "LapH").
  - The Laplacian is built from a stout-smeared gauge field (`SMEAR_GAUGE_FIELD`).
  - The eigenvectors V(t) are computed by a Lanczos solver through QUDA (`SMEAR_QUARK_FIELD`).
- **Perambulators.** The perambulator is τ(t',t) = V†(t') M⁻¹(t',t) V(t): the quark propagator M⁻¹ projected on
  the LapH subspace, a matrix in (eigenvector, spin) at each source and sink time.
  - It is computed by solving the Dirac equation (QUDA inverters) with sources V(t) ⊗ spin.
  - The computation gives τ γ₄, because the χ = ψ̄ γ₄ field operator is used. The HDF5 files store τ and J
    themselves (the γ₄ is removed when a record is stored).
  - The Dirac-Pauli γ basis is used throughout.
  - Hadron correlators are contracted later, outside this code.
- **Stochastic LapH.** This variant uses Z(N) noise in the LapH subspace, with dilution in time, spin and
  eigenvector. The classes exist (laph_noise, laph_noise_info, dilution_scheme_info, dilution_handler), but no task
  on this branch uses them.
- **Generalized perambulators** (this fork) insert a local Dirac matrix Γ, at time t and momentum q, between two
  quark lines: J_Γ(t_f,t,t_i;q) = Σ_{x∈t} e^{-iq·x} V†(t_f) M⁻¹(t_f;x,t) Γ M⁻¹(x,t;t_i) V(t_i).
  - Both legs are ordinary perambulator solves.
  - The contraction over x runs on the CPU or on the GPU.
  - The exact conventions are in the banner of `source/tier5_handlers/perambulator_handler.h`.
- References: M. Peardon et al., Phys. Rev. D 80, 054506 (2009) (distillation); C. Morningstar et al.,
  Phys. Rev. D 83, 114505 (2011) (stochastic LapH).

## Source layout: one folder per tier

The sources are sorted by tier, in dependency order. **A file may include headers of its own tier and of lower
tiers, never of a higher one.**

| Tier | Folder | Contents |
| --- | --- | --- |
| 1 | `source/tier1_infrastructure/` | laph_stdio, verbosity_info, stop_watch, byte_handler, utils, xml_handler |
| 2 | `source/tier2_containers/` | array, layout_info, latt_field, momenta, dir_path, multi_compare |
| 3 | `source/tier3_io/` | filelist_info, hdf5_handler, laph_h5_layout, perambulator_h5_file |
| 4 | `source/tier4_info/` | the Info classes: gauge configuration, smearing, eigenvectors, noise, quark action, dilution, inverter, QUDA |
| 5 | `source/tier5_handlers/` | the handlers: gauge field, smearing, noise, dilution, field_ops, perambulator_handler, gen_perambulator_kernels/gpu, host_global |
| 6 | `source/tier6_tasks/` | tasks.h, the task_*.cc files, quda_laph.cc (main) |

- Local includes name the folder, relative to `source/`, e.g. `#include "tier1_infrastructure/xml_handler.h"`.
  Only `source/` is on the include path. Never add the tier folders to it: QUDA has its own `array.h`, which its
  headers include as `<array.h>`, and the two would be confused.
- `source/CMakeLists.txt` is the CMake project root (there is no top-level one). Its `target_sources` lists every
  `.cc` file with its folder: add new files there. Don't re-sort the list: its order is the link order, which
  fixes the initialisation order of the global objects.
  - The file sets the standard with exactly `set(CMAKE_CXX_STANDARD 20)` (QUDA's headers need C++20).
    distillation_workspace's build script greps for that line and for the word `GENPERAMB_CONTRACT`, and stops if
    either is missing (it patches nothing): changing either is a build change (rule 7). Write the line only once, as
    code, never in a comment: a copy would satisfy the grep. `tests/test_cmake.py` checks both.
  - Only `QUDA_DIR` is required: `ARCH`, the GPU toolkit, the CBLAS library and HDF5 (parallel for `ARCH=PARALLEL`,
    found through its wrapper `h5pcc`/`h5cc` on the `PATH` or `HDF5_ROOT`) default to what QUDA's package and the
    search find. The meaning of every option must stay as it is (the workspace passes all of them but `HDF5_ROOT`).
- A new file goes into the lowest tier whose headers are enough for it.
  - The one known upward include is `tier1_infrastructure/utils.cc` including `tier4_info/quda_info.h`, for
    `laph_abort()`. It is listed in `ALLOWED_UPWARD_INCLUDES` of `tests/test_layout.py`.
  - Add no other exception without a reason.
- Each new module needs its wiki page (below).

## The wiki: where to look for what

The documentation is the [wiki](https://github.com/Tag-E/quda_laph/wiki). Its pages are the Markdown files of
`wiki/`; `.github/workflows/wiki.yml` publishes them on every push to `gen-peramb`. Edit `wiki/`, never the GitHub
wiki. Every module and tier has its page; where a page and the code disagree, the code is right: correct the page
(rule 8).

| Looking for… | Page |
| --- | --- |
| the overview, the tiers, the conventions of the pages | `wiki/Home.md` |
| requirements, CMake options, building on the cluster | `wiki/Building.md` |
| command line, MPI layout, input file structure | `wiki/Running.md` |
| the method (LapH, perambulators, stochastic LapH, generalized perambulators) | `wiki/Distillation-and-LapH.md` |
| each task and its XML tags and defaults | `wiki/Tasks-and-input-XML.md` |
| file formats (the HDF5 files, their datasets, attributes and headers) | `wiki/Output-files.md` |
| conventions, checks, porting from upstream | `wiki/Development.md` |
| improvements proposed but not implemented | `wiki/Proposed-improvements.md` |
| one tier | `wiki/Tier-<N>-<Name>.md`, e.g. `wiki/Tier-5-Physics-handlers.md` |
| one source file | the page named after the module, e.g. `wiki/perambulator_handler.md` (both .h and .cc) |

The conventions of the pages are listed on Home ("About these pages") and checked by `tests/test_wiki.py`:

- no `# Title` line, and every page in `_Sidebar.md`;
- full addresses in links, `https://github.com/Tag-E/quda_laph/wiki/Page#section`, and
  `https://github.com/Tag-E/quda_laph/blob/HEAD/<path>` for files;
- inline math written `` $`{...}`$ ``.

Code cites a page as `wiki/<Page>.md#section`. Design notes go into the wiki (the page of the module, or
`wiki/Proposed-improvements.md` for what is not implemented), never into files at the root. The design notes that
were kept at the root until December 2026 are listed in `wiki/Development.md` ("The fork's design notes").

## Build and checks

- There is no QUDA or CUDA build on a development machine. quda_laph is built and run on the cluster with
  [distillation_workspace](https://github.com/Tag-E/distillation_workspace) (`build-quda-laph.sh --repo-path
  <checkout>`, with `GENPERAMB_CONTRACT=HOST` or `CUBLAS`), or by hand with CMake (`wiki/Building.md`). Only the
  user can run it: ask them for builds and test runs, and say which ones a change needs.
- The repository checks run in CI (`.github/workflows/checks.yml`), in two jobs: the Python checks of `tests/`
  (standard library only) and the C++ unit tests of `tests/test_source_cpp/`.
  - `tests/test_cmake.py` also needs CMake: it configures `source/CMakeLists.txt` against a stand-in QUDA package
    and a stand-in HDF5 compiler wrapper (no compilation). Locally CMake comes from the venv `.venv/` (gitignored), set up once with
    `python3 -m venv .venv && .venv/bin/pip install -r requirements-dev.txt`.
  - Run everything with `.venv/bin/python -m unittest discover -s tests -v`. Without CMake, the configure tests are
    skipped; in CI, `QUDA_LAPH_REQUIRE_CMAKE=1` makes a missing CMake a failure.
  - A change of `source/CMakeLists.txt` also needs its test in `tests/test_cmake.py`, and the option table of
    `wiki/Building.md` updated.
  - `tests/test_input_template.py` checks the input template `examples/input_template.xml`: quda_laph's XML rules,
    registered tasks, tags named by the sources (also those commented out), and only `/path/to/` placeholder paths.
- The C++ unit tests (`tests/test_source_cpp/`; `wiki/Development.md`, "The C++ unit tests") compile files of
  `source/` unchanged, serially (`ARCH_SERIAL`), against stand-ins of QUDA, with GoogleTest, under ASan and UBSan.
  - Run them with `.venv/bin/cmake -S tests/test_source_cpp -B build/tests`, `.venv/bin/cmake --build build/tests
    --parallel "$(nproc)"` and `.venv/bin/ctest --test-dir build/tests --output-on-failure` (the first configure
    downloads GoogleTest and QUDA's `quda.h`, pinned by SHA256).
  - The tests of `source/<tier>/<module>.{h,cc}` go in `tests/test_source_cpp/<tier>/test_<module>.cc`
    (`tests/test_layout.py` checks the names). A `.cc` file of `source/` is compiled for the tests only once it is in
    `QUDA_LAPH_SOURCES_UNDER_TEST` of their CMakeLists.txt; the QUDA it needs goes into `tests/test_source_cpp/support/`
    as a stand-in. `errorQuda`'s stand-in throws `quda_laph_test::Abort`, so `errorLaph` can be tested.
  - Add tests for new or changed host code where it can run without a GPU, and check that they fail when the code is
    broken (inject the bug into a scratch copy of `source/`).
- Type-check a changed file without QUDA's build:
  `g++ -std=c++20 -fsyntax-only -DARCH_SERIAL -DUSE_OPENBLAS -DHAVE_CLOVER_EXPONENTIAL -I<stub-headers> -Isource -I<quda>/include source/<tier>/<file>.cc`.
  - The stub headers are local stand-ins: mpi.h, cuda.h, and a quda.h with the fields of the QUDA branch used on
    the cluster, such as `clover_exponential`.
  - `HAVE_CLOVER_EXPONENTIAL` is what CMake defines for a QUDA with that field (`source/CMakeLists.txt`). Without
    it, `quark_action_info.cc` builds against upstream QUDA and refuses `<ExponentialClover>` at run time: check
    both variants when touching that code.
  - QUDA's own headers already give errors under this command, so compare the error list before and after the
    change instead of expecting a clean compile.
  - Small QUDA-free pieces (layout_info, latt_field, xml_handler, momenta, laph_stdio) can be linked into host
    unit tests in a scratch folder. gen_perambulator_kernels also works, with a stand-in for QUDA's `timer.h`,
    which stop_watch.h includes.
- Pure moves and renames: show that nothing changed. Run `g++ -E -P` on every `.cc` file, before (a
  `git archive HEAD source` export) and after, with the same headers. Normalise the `__FILE__` path literals
  (QUDA's `errorQuda` embeds them). The outputs must be identical.

## Working rules (every session)

1. **Check the request before doing it.** Is it correct against the code, the physics and the maths? Does it make
   sense? Is it good practice in a professional project? If not, say so, and propose the alternative, before
   implementing anything. Do this in every session, also for requests that sound routine.
2. **Double-check the user's statements and every change.**
   - Verify assumptions in the code, not from memory.
   - Review the full diff, run the checks above and sanity-check the results.
   - State plainly what was tested and what could not be (e.g. anything that needs the cluster).
3. **Document everything.** Doxygen docstrings (`/** @brief ... */`) for classes and functions, and inline
   comments that explain what each call does and why. The reader may know neither QUDA, MPI nor BLAS, nor the
   physics. Keep the existing style, including the boxed banner comments.
4. **Use the code's own tools**: `StopWatch` for timing (never `std::chrono`), `printLaph`, `make_strf` and
   `errorLaph` for output and errors, `XMLHandler` for input. Grep for how the code already does a thing before
   writing a helper.
5. **Git.**
   - Never commit, push, tag, create repositories or rewrite history. Prepare the change and give the user a commit
     message: a short title line, an empty line, then one bullet (`-`) per update. Start the title with
     `IMPORTANT UPDATE:` only when the user flags the change as important.
   - Never add a `Co-Authored-By` line or any other trailer. How a message mentions AI assistance is the user's
     choice.
   - Never mix moves, reformatting and code changes in one commit (`git log --follow` and `git blame` must stay
     readable).
   - `gen-peramb` is protected: no force push, linear history.
   - Ask before `git fetch upstream`. Never push to upstream, and never open a pull request there: in a fork,
     GitHub proposes upstream as the base by default.
   - Port upstream fixes one commit at a time, and write `ported from upstream <sha>` in the message.
6. **No sensitive information: this repository is public.** A pushed commit stays reachable from the whole fork
   network, even after deletion.
   - Never write any of these into code, comments, docs, test data or commit messages:
     - home, scratch or project paths of any machine;
     - user and account names, e-mail addresses, host names;
     - project or budget codes, tokens, keys.
   - Grep the diff for them before handing a change over.
   - Local notes stay untracked: `ROADMAP_quda_laph.txt`, `HANDOFF_FOR_CLAUDE.txt` and any other `.pdf` or `.txt`
     file at the root are ignored by `.gitignore`.
7. **Changes that cross into distillation_workspace.** Some changes break the workspace's scripts: anything that
   changes how quda_laph is built, its input XML or its output. That means:
   - the build: CMake options, the location of `source/CMakeLists.txt` and the lines the workspace greps for in it,
     the C++ standard, and the attribute name `default_ins_times` (the workspace's sign of a new enough quda_laph,
     searched for in `source/` and in the program: never write it in a comment under `source/`);
   - the input XML: task names, tags, defaults, range checks;
   - the output: file IDs, headers, file and record keys, dataset and attribute names, record layout, and how a file
     is written (temporary name and rename; `written_at`, `slurm_job_id` and `complete` set at every write; datasets
     of full size), on which the workspace's merge relies (`wiki/Development.md`, "Changes that concern
     distillation_workspace").

   For such a change, look for a checkout of distillation_workspace next to this one (a sibling folder named
   `distillation_workspace*`). Leave there an untracked note `NOTE_quda_laph_<topic>.txt` at its root (its
   `.gitignore` ignores untracked files there), saying what has to change in the workspace and why. Tell the user.
   The two sides must be pushed together.
8. **Keep the wiki in step.** A change of behaviour, of a file name or of a tier updates the matching pages in the
   same commit. `tests/test_wiki.py` catches stale paths and missing pages, not stale prose. A change of a task's
   input (a task or tag renamed, added or removed, a new default) also updates the template
   `examples/input_template.xml`, the only sample input of the repository.
9. **Read the local notes first.** If `ROADMAP_quda_laph.txt` or `HANDOFF_FOR_CLAUDE.txt` exists in the root
   (untracked), read it at the start of a session.
