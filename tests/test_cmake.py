#!/usr/bin/env python3
"""Checks of the CMake build: source/CMakeLists.txt configured against a stand-in QUDA package.

quda_laph needs QUDA, a GPU toolkit and MPI to be compiled, which a development machine and GitHub's runners do not
have. The build system itself can still be checked: CMake's "configure" step (cmake -S source -B <build folder>)
only reads source/CMakeLists.txt, finds the packages and libraries, checks the options and writes the build files;
it compiles nothing of quda_laph. The tests below run that step against a stand-in for an installed QUDA, written to
a temporary folder:

  - include/quda.h, a tiny header that declares QudaInvertParam, with or without the field clover_exponential of the
    exponentiated clover term (the build compiles a test program against it to find out);
  - lib/cmake/QUDA/QUDAConfig.cmake, the "CMake package" of QUDA: the file that a real QUDA install provides to tell
    the projects that use it how QUDA was built. The stand-in sets the same variables as the real one (QUDA_MPI,
    QUDA_QMP, QUDA_TARGET_CUDA, ...) and creates the targets that the real one makes CMake create (MPI::MPI_CXX,
    CUDA::cublas, ...). Each of these targets carries a made-up compile definition (STUB_MPI_CXX, STUB_CUBLAS), so
    that the compile commands show whether quda_laph is linked with it;
  - empty files standing for a CBLAS library and its header;
  - a stand-in for an installed HDF5: its compiler wrapper (bin/h5pcc for a parallel HDF5, bin/h5cc for a serial
    one), a small shell script that answers CMake's module FindHDF5 as the real wrapper does ("-show": the compile
    line with HDF5's folders; "-showconfig": the version and whether HDF5 was built with MPI), an empty header and an
    empty library file.

From the build files CMake writes, the tests read the compile command of every source file (compile_commands.json)
and the link command (CMakeFiles/quda_laph.dir/link.txt, written by the "Unix Makefiles" generator), and check the
flags, the defaults, the automatic choices and the error messages described on the wiki page Building
(wiki/Building.md#the-cmake-options).

A second group of tests needs no CMake: it pins what the build scripts of distillation_workspace read in
source/CMakeLists.txt (wiki/Development.md#changes-that-concern-distillation_workspace).

CMake is looked for next to the Python that runs the tests (the development venv .venv/, set up from
requirements-dev.txt), then on the PATH; a C and a C++ compiler must be installed too. Without CMake the
configure tests are skipped, unless the environment variable QUDA_LAPH_REQUIRE_CMAKE is 1 (as in the workflow
.github/workflows/checks.yml): then they fail, so that a missing CMake cannot go unnoticed. Only Python's standard
library is used (Python 3.9 or later).

Usage (from the root of the repository):
    .venv/bin/python -m unittest discover -s tests -v      # every check of tests/, with the venv's CMake
    .venv/bin/python tests/test_cmake.py                   # this file only
"""

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

# ---------------------------------------------------------------------------
# The files that are checked, and the tools
# ---------------------------------------------------------------------------

# This file is tests/test_cmake.py, so the root of the repository is one level above its folder.
ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "source"  # the CMake project: source/CMakeLists.txt
CMAKELISTS = SOURCE / "CMakeLists.txt"


def _find_cmake():
    """The cmake executable: the one next to this Python (a venv's bin/ folder) if there is one, else the PATH's.

    A venv's bin/ folder is on the PATH only while the venv is "activated"; running .venv/bin/python directly does not
    put it there, so the folder of sys.executable is looked at first.
    """
    next_to_python = Path(sys.executable).parent / "cmake"
    if next_to_python.is_file() and os.access(next_to_python, os.X_OK):
        return str(next_to_python)
    return shutil.which("cmake")


CMAKE = _find_cmake()
# Set to 1 by the workflow of GitHub: a missing CMake is then a failure, not a reason to skip.
REQUIRE_CMAKE = os.environ.get("QUDA_LAPH_REQUIRE_CMAKE") == "1"

# The programs that the configure step runs, given to CMake by their full paths (see ISOLATED_SEARCH below): the
# build tool of the "Unix Makefiles" generator and the C and C++ compilers (the project enables both languages).
TOOLS = {"CMAKE_MAKE_PROGRAM": shutil.which("make"), "CMAKE_C_COMPILER": shutil.which("cc"),
         "CMAKE_CXX_COMPILER": shutil.which("c++")}  # fmt: skip

# The messages that distillation_workspace's wiki quotes from the configure step (its page Building-quda_laph).
WORKSPACE_QUOTED_MESSAGES = (
    "generalized perambulator contraction on the GPU with cuBLAS",
    "generalized perambulator contraction on the host with CBLAS",
)


def _flat(text: str) -> str:
    """*text* with every run of blanks and line breaks replaced by one space.

    CMake wraps the text of its error messages into lines of about 80 characters, so a message is searched for in
    the flattened output.
    """
    return " ".join(text.split())


# ---------------------------------------------------------------------------
# The stand-ins: QUDA, a CBLAS library, a GPU toolkit, HDF5
# ---------------------------------------------------------------------------


def _on_off(flag: bool) -> str:
    """The CMake spelling of a boolean, as QUDA's package writes it: ON or OFF."""
    return "ON" if flag else "OFF"


def write_quda(prefix: Path, *, mpi=True, qmp=False, target="CUDA", cuda_toolkit=True, rocm=None,
               exponential_clover=True) -> Path:
    """Write a stand-in for a QUDA install into *prefix* (created), and return *prefix*.

    exponential_clover: whether QudaInvertParam has the field clover_exponential, as in the QUDA fork that implements
    the exponentiated clover term (True, the maintainer's QUDA) or not, as in upstream QUDA (False).

    mpi, qmp: how QUDA was built (QUDA_MPI, QUDA_QMP). With mpi, the package creates MPI::MPI_CXX, as the real one
    does through find_dependency(MPI).
    target: "CUDA" or "HIP" (QUDA_TARGET_CUDA, QUDA_TARGET_HIP). A CUDA package creates the CUDA:: targets that
    quda_laph links for the GPU contraction; with cuda_toolkit, it also sets the variables of the CUDA toolkit that
    the real package finds (CUDAToolkit_FOUND, ...), pointing to the folders cuda/include and cuda/lib64 of *prefix*.
    rocm: for a HIP package, the ROCm folder the package sets as ROCM_PATH (none if None).
    """
    (prefix / "include").mkdir(parents=True)
    field = " int clover_exponential;" if exponential_clover else ""
    (prefix / "include" / "quda.h").write_text(
        f"typedef struct QudaInvertParam_s {{ double kappa;{field} }} QudaInvertParam;\n", encoding="utf-8"
    )
    lines = [
        f"set(QUDA_MPI {_on_off(mpi)})",
        f"set(QUDA_QMP {_on_off(qmp)})",
        "set(QUDA_OPENMP ON)",
        f"set(QUDA_TARGET_CUDA {_on_off(target == 'CUDA')})",
        f"set(QUDA_TARGET_HIP {_on_off(target == 'HIP')})",
    ]
    if mpi:
        # An INTERFACE IMPORTED target is a library made elsewhere with nothing to link; its made-up definition marks
        # in the compile commands that quda_laph is linked with it.
        lines += [
            "add_library(MPI::MPI_CXX INTERFACE IMPORTED)",
            "set_target_properties(MPI::MPI_CXX PROPERTIES INTERFACE_COMPILE_DEFINITIONS STUB_MPI_CXX)",
        ]
    if target == "CUDA":
        for name in ("cublas", "cudart_static", "cuda_driver"):
            lines.append(f"add_library(CUDA::{name} INTERFACE IMPORTED)")
        lines.append("set_target_properties(CUDA::cublas PROPERTIES INTERFACE_COMPILE_DEFINITIONS STUB_CUBLAS)")
        if cuda_toolkit:
            (prefix / "cuda" / "include").mkdir(parents=True)
            (prefix / "cuda" / "lib64").mkdir(parents=True)
            lines += [
                "set(CUDAToolkit_FOUND TRUE)",
                f'set(CUDAToolkit_INCLUDE_DIRS "{prefix / "cuda" / "include"}")',
                f'set(CUDAToolkit_LIBRARY_DIR "{prefix / "cuda" / "lib64"}")',
            ]
    if target == "HIP" and rocm is not None:
        lines.append(f'set(ROCM_PATH "{rocm}")')
    package = prefix / "lib" / "cmake" / "QUDA"
    package.mkdir(parents=True)
    (package / "QUDAConfig.cmake").write_text("\n".join(lines) + "\n", encoding="utf-8")
    return prefix


def write_blas(prefix: Path, library: str, header_folder: str, header: str) -> Path:
    """Write a stand-in CBLAS install into *prefix*: an empty lib/<library> and include/<header_folder>/<header>.

    find_library and find_path only look for the names, so empty files are enough. Returns *prefix*.
    """
    (prefix / "lib").mkdir(parents=True)
    (prefix / "lib" / library).touch()
    folder = prefix / "include" / header_folder
    folder.mkdir(parents=True)
    (folder / header).touch()
    return prefix


def write_hdf5(prefix: Path, *, parallel=True, version="1.14.6") -> Path:
    """Write a stand-in for an HDF5 install into *prefix* (created), and return *prefix*.

    CMake's FindHDF5 finds an HDF5 through its compiler wrapper, the program h5pcc (parallel HDF5) or h5cc (serial),
    which it looks for in HDF5_ROOT, in the bin/ folders of CMAKE_PREFIX_PATH or on the PATH. It runs the wrapper three
    times: on a test program (which must "compile"), with -show (the compile line, from which it takes the -D, -I, -L
    and -l words) and with -showconfig (the lines "HDF5 Version: ..." and "Parallel HDF5: yes/no"). The stand-in is a
    shell script that prints what the real wrapper prints, pointing to the include/ and lib/ folders of *prefix*,
    which hold an empty hdf5.h and an empty libhdf5.so (find_library only looks for the name). The made-up macro
    STUB_HDF5 on the compile line shows in the compile commands that quda_laph got HDF5's flags.
    """
    for folder in ("bin", "include", "lib"):
        (prefix / folder).mkdir(parents=True)
    (prefix / "include" / "hdf5.h").touch()
    (prefix / "lib" / "libhdf5.so").touch()
    wrapper = prefix / "bin" / ("h5pcc" if parallel else "h5cc")
    wrapper.write_text(
        "#!/bin/sh\n"
        "# stand-in for HDF5's compiler wrapper (tests/test_cmake.py)\n"
        'case "$1" in\n'
        f"  -showconfig) printf 'HDF5 Version: {version}\\nParallel HDF5: {'yes' if parallel else 'no'}\\n' ;;\n"
        f"  -show) echo 'cc -DSTUB_HDF5 -I{prefix / 'include'} -L{prefix / 'lib'} -lhdf5' ;;\n"
        "esac\n"
        "exit 0\n",
        encoding="utf-8",
    )
    wrapper.chmod(0o755)
    return prefix


# Restrict the searches of find_library and find_path to CMAKE_PREFIX_PATH (given on the command line): the system
# folders and the environment of the machine running the tests are left out, so that a BLAS library installed there
# can neither be found instead of the stand-in nor make the "not found" test fail by accident. These switches also
# restrict the search for programs, which is why the compilers and make are given by their full paths (TOOLS).
ISOLATED_SEARCH = (
    "-DCMAKE_FIND_USE_CMAKE_SYSTEM_PATH=OFF",
    "-DCMAKE_FIND_USE_SYSTEM_ENVIRONMENT_PATH=OFF",
    "-DCMAKE_FIND_USE_CMAKE_ENVIRONMENT_PATH=OFF",
    "-DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF",
)


# ---------------------------------------------------------------------------
# What distillation_workspace reads in source/CMakeLists.txt (no CMake needed)
# ---------------------------------------------------------------------------


class WorkspaceContractTest(unittest.TestCase):
    """The text that the build script of distillation_workspace (quda-laph-build/build-quda-laph.sh) looks for.

    The script greps the project's CMakeLists.txt for the line set(CMAKE_CXX_STANDARD 20) and for the word
    GENPERAMB_CONTRACT, and stops the build if either is missing; it changes nothing in the file, and always passes
    -DGENPERAMB_CONTRACT. Its wiki quotes two messages of the configure step.
    """

    def setUp(self):
        self.text = CMAKELISTS.read_text(encoding="utf-8")

    def test_cxx_standard_line(self):
        """The file sets the standard once, with exactly set(CMAKE_CXX_STANDARD 20), and to no other value.

        The workspace's script stops the build without that line. A copy of it in a comment would satisfy the
        script's grep even if the setting itself changed, so the line occurs only once. A second set() would override
        the first, so no line sets the standard to anything else: the regular expression finds every set() of
        CMAKE_CXX_STANDARD at the start of a line (comment lines start with "#"), with the command name in any case,
        as CMake accepts it.
        """
        self.assertEqual(
            self.text.count("set(CMAKE_CXX_STANDARD 20)"), 1,
            "the line must occur once, as code: a copy in a comment would satisfy the workspace's grep",
        )
        values = re.findall(r"^[ \t]*(?i:set)\([ \t]*CMAKE_CXX_STANDARD[ \t]+([^ \t)]+)", self.text, re.MULTILINE)
        self.assertEqual(values, ["20"], "the file must set CMAKE_CXX_STANDARD once, to 20")

    def test_genperamb_option_is_named(self):
        """The word GENPERAMB_CONTRACT is in the file: the workspace's script stops the build without it."""
        self.assertIn("GENPERAMB_CONTRACT", self.text)

    def test_quoted_messages(self):
        """The messages that the workspace's wiki quotes are still printed, word for word."""
        for message in WORKSPACE_QUOTED_MESSAGES:
            with self.subTest(message=message):
                self.assertIn(message, self.text)


# ---------------------------------------------------------------------------
# The configure step
# ---------------------------------------------------------------------------


class ConfigureTest(unittest.TestCase):
    """source/CMakeLists.txt configured against the stand-ins: flags, defaults, automatic choices, errors."""

    @classmethod
    def setUpClass(cls):
        missing = [name for name, path in (("cmake", CMAKE), *TOOLS.items()) if path is None]
        if missing:
            if REQUIRE_CMAKE:
                raise AssertionError(f"not found: {missing}, and QUDA_LAPH_REQUIRE_CMAKE=1 requires them")
            raise unittest.SkipTest(f"not found: {missing} (CMake: set up .venv from requirements-dev.txt)")

    def setUp(self):
        # Every test gets a fresh temporary folder for its stand-ins and its build folders, removed afterwards.
        self._temporary = tempfile.TemporaryDirectory(prefix="quda_laph_cmake_")
        self.tmp = Path(self._temporary.name)
        self.addCleanup(self._temporary.cleanup)

    # -- helpers --------------------------------------------------------------------------------------------------

    def configure(self, *options, build="build", path=None):
        """Run the configure step on source/ into the folder *build* of the temporary folder, with the -D *options*.

        Returns (succeeded, the output of CMake with stdout and stderr together, the build folder). The generator is
        "Unix Makefiles", which writes the link command to a file the tests can read, and the compile commands are
        exported to compile_commands.json. The tools of TOOLS are given first, so an option can still override them.
        *path*: a folder put in front of the PATH of CMake's environment, as an environment module does with the bin/
        folder of the library it loads (used for the compiler wrapper of the HDF5 stand-in).
        """
        build_folder = self.tmp / build
        tools = [f"-D{name}={path}" for name, path in TOOLS.items()]
        command = [CMAKE, "-S", str(SOURCE), "-B", str(build_folder), "-G", "Unix Makefiles",
                   "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON", *tools, *options]  # fmt: skip
        environment = None
        if path is not None:
            environment = dict(os.environ, PATH=f"{path}{os.pathsep}{os.environ.get('PATH', '')}")
        result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=environment)
        return result.returncode == 0, result.stdout, build_folder

    def configure_ok(self, *options, build="build", path=None):
        """configure(), which must succeed; returns (output, compile commands as {file name: command}, link command)."""
        ok, output, folder = self.configure(*options, build=build, path=path)
        self.assertTrue(ok, f"the configure step failed:\n{output}")
        entries = json.loads((folder / "compile_commands.json").read_text(encoding="utf-8"))
        commands = {Path(entry["file"]).name: entry["command"] for entry in entries}
        link = (folder / "CMakeFiles" / "quda_laph.dir" / "link.txt").read_text(encoding="utf-8")
        return output, commands, link

    def configure_fails(self, message, *options, build="build", path=None):
        """configure(), which must fail with *message* in its output (blanks and line breaks normalized)."""
        ok, output, _ = self.configure(*options, build=build, path=path)
        self.assertFalse(ok, f"the configure step should have failed:\n{output}")
        self.assertIn(message, _flat(output))

    def assert_every_command(self, commands, *flags, absent=()):
        """Every compile command has each of *flags* (as a separate word) and none of *absent*."""
        self.assertEqual(len(commands), len(list(SOURCE.glob("tier*/*.cc"))), "one command per .cc file")
        for name, command in commands.items():
            words = command.split()
            for flag in flags:
                self.assertIn(flag, words, f"{name}: {flag} missing in {command}")
            for flag in absent:
                self.assertNotIn(flag, words, f"{name}: {flag} should not be in {command}")

    def assert_links_hdf5(self, link, prefix):
        """The link command *link* links the libhdf5 of the HDF5 stand-in in *prefix*.

        CMake gives a library file by its full path, except one without an ELF "soname", such as the empty file of the
        stand-in: that one it links as -L<its folder> -lhdf5. Either form is accepted.
        """
        words = link.split()
        library = prefix / "lib" / "libhdf5.so"
        by_name = "-lhdf5" in words and f"-L{library.parent}" in words
        self.assertTrue(str(library) in words or by_name, f"{library} is not linked: {link}")

    def default_setup(self, **quda_options):
        """A stand-in QUDA (with *quda_options*) and a FlexiBLAS-like CBLAS; returns their two install folders.

        Also writes the stand-in HDF5 that fits that QUDA (self.hdf5: parallel for a QUDA with MPI, else serial).
        """
        quda = write_quda(self.tmp / "quda", **quda_options)
        blas = write_blas(self.tmp / "blas", "libflexiblas.so", "flexiblas", "cblas.h")
        self.hdf5 = write_hdf5(self.tmp / "hdf5", parallel=quda_options.get("mpi", True))
        return quda, blas

    def prefix_path(self, *folders):
        """The option -DCMAKE_PREFIX_PATH with *folders* and the stand-in HDF5 (self.hdf5), where CMake looks for
        the CBLAS library and for HDF5's compiler wrapper (in bin/)."""
        return "-DCMAKE_PREFIX_PATH=" + ";".join(str(folder) for folder in (*folders, self.hdf5))

    # -- builds that succeed --------------------------------------------------------------------------------------

    def test_workspace_flags(self):
        """The command of distillation_workspace (every option given) for an MPI build with the GPU contraction.

        The workspace passes no option for HDF5: its HDF5 module puts the compiler wrapper h5pcc on the PATH.
        """
        quda, blas = self.default_setup()
        cuda = quda / "cuda"
        _, commands, link = self.configure_ok(
            f"-DCMAKE_INSTALL_PREFIX={self.tmp / 'install'}", "-DCMAKE_CXX_STANDARD=20", "-DHOSTCBLAS=OPENBLAS",
            f"-DQUDA_DIR={quda}", f"-DGPUTOOLKIT_DIR={cuda}", "-DCMAKE_BUILD_TYPE=RELEASE", "-DARCH=PARALLEL",
            f"-DCBLAS_LIB={blas / 'lib' / 'libflexiblas.so'}", f"-DCBLAS_INC={blas / 'include'}",
            "-DGENPERAMB_CONTRACT=CUBLAS", path=self.hdf5 / "bin",
        )  # fmt: skip
        self.assert_every_command(
            commands,
            "-std=gnu++20", "-O3",  # C++20 with GNU extensions; the optimization of the RELEASE build type
            "-DARCH_PARALLEL", "-DMPI_COMMS", "-DMULTI_GPU", "-DUSE_OPENBLAS", "-DUSE_CUBLAS_CONTRACTION",
            f"-I{quda / 'include'}", f"-I{cuda / 'include'}", f"-I{SOURCE}", str(blas / "include"),
            "-DSTUB_MPI_CXX", "-DSTUB_CUBLAS",  # linked with MPI::MPI_CXX and CUDA::cublas
            "-DHAVE_CLOVER_EXPONENTIAL",  # the stand-in QUDA has the exponentiated clover term
            "-DSTUB_HDF5", f"-I{self.hdf5 / 'include'}",  # HDF5's flags, from its compiler wrapper
        )  # fmt: skip
        link_words = link.split()
        for word in (str(blas / "lib" / "libflexiblas.so"), "-lquda", f"-L{quda / 'lib'}", f"-L{cuda / 'lib64'}"):
            self.assertIn(word, link_words, f"{word} missing in the link command {link}")
        self.assert_links_hdf5(link, self.hdf5)

    def test_minimal_call(self):
        """Only QUDA_DIR (and where to look for BLAS): ARCH, the build type, BLAS and the GPU toolkit are found."""
        quda, blas = self.default_setup()
        output, commands, link = self.configure_ok(f"-DQUDA_DIR={quda}", self.prefix_path(blas),
                                                   *ISOLATED_SEARCH)  # fmt: skip
        self.assert_every_command(
            commands, "-std=gnu++20", "-O3", "-DARCH_PARALLEL", "-DMPI_COMMS", "-DMULTI_GPU", "-DUSE_OPENBLAS",
            "-DSTUB_MPI_CXX", f"-I{quda / 'cuda' / 'include'}", str(blas / "include" / "flexiblas"),
            "-DSTUB_HDF5", f"-I{self.hdf5 / 'include'}",
            absent=("-DUSE_CUBLAS_CONTRACTION", "-DSTUB_CUBLAS"),
        )  # fmt: skip
        self.assertIn(str(blas / "lib" / "libflexiblas.so"), link.split())
        self.assert_links_hdf5(link, self.hdf5)
        flat = _flat(output)
        for line in (
            "quda_laph configuration:",
            "ARCH : PARALLEL (from QUDA, built with MPI)",
            "GENPERAMB_CONTRACT : HOST",
            "build type : Release",
            "C++ standard : C++20",
            "from the CUDA toolkit found by QUDA's package",
            "exponential clover : yes (QUDA's QudaInvertParam has clover_exponential)",
            "HDF5 : 1.14.6, parallel",
            WORKSPACE_QUOTED_MESSAGES[1],
        ):  # fmt: skip
            self.assertIn(line, flat)

    def test_reconfigure(self):
        """A second configure step in the same build folder works, and the cache keeps the given QUDA_DIR.

        The CMakeLists.txt replaces QUDA_DIR, for find_package(QUDA), by the folder of QUDA's package file, as a
        normal variable that must not overwrite the user's value in the cache.
        """
        quda, blas = self.default_setup()
        options = (f"-DQUDA_DIR={quda}", self.prefix_path(blas), *ISOLATED_SEARCH)
        self.configure_ok(*options)
        ok, output, folder = self.configure(build="build")  # no options: everything comes from the cache
        self.assertTrue(ok, f"the second configure step failed:\n{output}")
        self.assertIn(f"QUDA_DIR:PATH={quda}\n", (folder / "CMakeCache.txt").read_text(encoding="utf-8"))

    def test_quda_dir_may_be_the_package_folder(self):
        """QUDA_DIR may also be the folder of QUDA's package file, lib/cmake/QUDA (CMake's usual meaning)."""
        quda, blas = self.default_setup()
        _, commands, _ = self.configure_ok(f"-DQUDA_DIR={quda / 'lib' / 'cmake' / 'QUDA'}",
                                           self.prefix_path(blas), *ISOLATED_SEARCH)  # fmt: skip
        self.assert_every_command(commands, f"-I{quda / 'include'}")

    def test_quda_without_exponential_clover(self):
        """A QUDA without clover_exponential (upstream QUDA) is accepted, without the macro HAVE_CLOVER_EXPONENTIAL."""
        quda = write_quda(self.tmp / "quda", exponential_clover=False)
        blas = write_blas(self.tmp / "blas", "libflexiblas.so", "flexiblas", "cblas.h")
        self.hdf5 = write_hdf5(self.tmp / "hdf5")
        output, commands, _ = self.configure_ok(f"-DQUDA_DIR={quda}", self.prefix_path(blas),
                                                *ISOLATED_SEARCH)  # fmt: skip
        self.assert_every_command(commands, "-DUSE_OPENBLAS", absent=("-DHAVE_CLOVER_EXPONENTIAL",))
        self.assertIn("exponential clover : no (QUDA's QudaInvertParam has no clover_exponential", _flat(output))

    def test_exponential_clover_follows_quda_dir(self):
        """Changing QUDA_DIR in an existing build folder tests the new QUDA again (CMake would cache the result)."""
        with_field = write_quda(self.tmp / "quda_fork")
        without_field = write_quda(self.tmp / "quda_upstream", exponential_clover=False)
        blas = write_blas(self.tmp / "blas", "libflexiblas.so", "flexiblas", "cblas.h")
        self.hdf5 = write_hdf5(self.tmp / "hdf5")
        common = (self.prefix_path(blas), *ISOLATED_SEARCH)
        _, commands, _ = self.configure_ok(f"-DQUDA_DIR={with_field}", *common)
        self.assert_every_command(commands, "-DHAVE_CLOVER_EXPONENTIAL")
        _, commands, _ = self.configure_ok(f"-DQUDA_DIR={without_field}", *common)  # the same build folder
        self.assert_every_command(commands, f"-I{without_field / 'include'}", absent=("-DHAVE_CLOVER_EXPONENTIAL",))

    def test_serial_quda(self):
        """A QUDA without MPI gives a serial build, without MPI's macros and target."""
        quda, blas = self.default_setup(mpi=False)
        output, commands, _ = self.configure_ok(f"-DQUDA_DIR={quda}", self.prefix_path(blas),
                                                *ISOLATED_SEARCH)  # fmt: skip
        self.assert_every_command(commands, "-DARCH_SERIAL",
                                  absent=("-DARCH_PARALLEL", "-DMPI_COMMS", "-DMULTI_GPU", "-DSTUB_MPI_CXX"))
        self.assertIn("ARCH : SERIAL (from QUDA, built without MPI)", _flat(output))
        self.assertIn("HDF5 : 1.14.6, serial", _flat(output))
        self.assert_every_command(commands, "-DSTUB_HDF5", f"-I{self.hdf5 / 'include'}")

    def test_gsl_cblas(self):
        """HOSTCBLAS=GSLCBLAS finds GSL's library and the folder of gsl_cblas.h (include/gsl)."""
        quda = write_quda(self.tmp / "quda")
        gsl = write_blas(self.tmp / "gsl", "libgslcblas.so", "gsl", "gsl_cblas.h")
        self.hdf5 = write_hdf5(self.tmp / "hdf5")
        _, commands, link = self.configure_ok(f"-DQUDA_DIR={quda}", "-DHOSTCBLAS=GSLCBLAS",
                                              self.prefix_path(gsl), *ISOLATED_SEARCH)  # fmt: skip
        self.assert_every_command(commands, "-DUSE_GSL_CBLAS", str(gsl / "include" / "gsl"), absent=("-DUSE_OPENBLAS",))
        self.assertIn(str(gsl / "lib" / "libgslcblas.so"), link.split())

    def test_hip_quda(self):
        """A HIP build of QUDA: the GPU toolkit is ROCm (ROCM_PATH of QUDA's package), and the contraction HOST."""
        rocm = self.tmp / "rocm"
        quda = write_quda(self.tmp / "quda", target="HIP", rocm=rocm)
        blas = write_blas(self.tmp / "blas", "libopenblas.so", "openblas", "cblas.h")
        self.hdf5 = write_hdf5(self.tmp / "hdf5")
        _, commands, link = self.configure_ok(f"-DQUDA_DIR={quda}", self.prefix_path(blas),
                                              *ISOLATED_SEARCH)  # fmt: skip
        self.assert_every_command(commands, f"-I{rocm / 'include'}", absent=("-DUSE_CUBLAS_CONTRACTION",))
        self.assertIn(f"-L{rocm / 'lib'}", link.split())

    def test_hdf5_root_chooses_the_installation(self):
        """HDF5_ROOT takes the HDF5 installation it names, even if another one is in CMAKE_PREFIX_PATH."""
        quda, blas = self.default_setup()
        other = write_hdf5(self.tmp / "hdf5_other", version="1.14.5")
        output, commands, link = self.configure_ok(f"-DQUDA_DIR={quda}", self.prefix_path(blas),
                                                   f"-DHDF5_ROOT={other}", *ISOLATED_SEARCH)  # fmt: skip
        self.assert_every_command(commands, f"-I{other / 'include'}", absent=(f"-I{self.hdf5 / 'include'}",))
        self.assert_links_hdf5(link, other)
        self.assertNotIn(f"-L{self.hdf5 / 'lib'}", link.split())
        self.assertIn("HDF5 : 1.14.5, parallel", _flat(output))

    def test_wrapper_follows_arch(self):
        """With both wrappers in one folder (h5pcc of a parallel HDF5, h5cc of a serial one), a parallel build takes
        h5pcc and a serial build h5cc (HDF5_PREFER_PARALLEL; FindHDF5 tries the names folder by folder)."""
        for mpi, kind in ((True, "parallel"), (False, "serial")):
            with self.subTest(kind=kind):
                quda = write_quda(self.tmp / f"quda_{kind}", mpi=mpi)
                blas = write_blas(self.tmp / f"blas_{kind}", "libflexiblas.so", "flexiblas", "cblas.h")
                both = self.tmp / f"hdf5_both_{kind}"
                serial = write_hdf5(both / "serial", parallel=False)
                self.hdf5 = write_hdf5(both / "parallel", parallel=True)
                (serial / "bin" / "h5cc").rename(self.hdf5 / "bin" / "h5cc")  # now next to h5pcc
                output, _, _ = self.configure_ok(f"-DQUDA_DIR={quda}", self.prefix_path(blas), *ISOLATED_SEARCH,
                                                 build=f"build_{kind}")  # fmt: skip
                self.assertIn(f"HDF5 : 1.14.6, {kind}", _flat(output))

    # -- configurations that are refused --------------------------------------------------------------------------

    def test_hdf5_not_found(self):
        """Without an HDF5 where CMake looks, the configure step stops and says how to give one."""
        quda, blas = self.default_setup()
        self.configure_fails("No HDF5 library (version 1.10 or later) found", f"-DQUDA_DIR={quda}",
                             f"-DCMAKE_PREFIX_PATH={blas}", *ISOLATED_SEARCH)  # fmt: skip

    def test_hdf5_too_old(self):
        """An HDF5 older than 1.10 counts as not found."""
        quda, blas = self.default_setup()
        self.hdf5 = write_hdf5(self.tmp / "hdf5_old", version="1.8.22")
        self.configure_fails("No HDF5 library (version 1.10 or later) found", f"-DQUDA_DIR={quda}",
                             self.prefix_path(blas), *ISOLATED_SEARCH)  # fmt: skip

    def test_parallel_needs_parallel_hdf5(self):
        """A parallel build with a serial HDF5 (only h5cc) is refused: it writes its files through MPI-IO."""
        quda, blas = self.default_setup()
        self.hdf5 = write_hdf5(self.tmp / "hdf5_serial", parallel=False)
        self.configure_fails("ARCH=PARALLEL needs an HDF5 built with MPI (parallel HDF5, compiler wrapper h5pcc)",
                             f"-DQUDA_DIR={quda}", self.prefix_path(blas), *ISOLATED_SEARCH)  # fmt: skip

    def test_serial_needs_serial_hdf5(self):
        """A serial build with a parallel HDF5 (only h5pcc) is refused: HDF5's header would need mpi.h."""
        quda, blas = self.default_setup(mpi=False)
        self.hdf5 = write_hdf5(self.tmp / "hdf5_parallel", parallel=True)
        self.configure_fails("ARCH=SERIAL needs a serial HDF5 (compiler wrapper h5cc)", f"-DQUDA_DIR={quda}",
                             self.prefix_path(blas), *ISOLATED_SEARCH)  # fmt: skip


    def test_missing_quda_dir(self):
        """Without QUDA_DIR the configure step stops and says how to give it."""
        self.configure_fails("QUDA_DIR must be set: -DQUDA_DIR=<the install folder of QUDA>")

    def test_quda_dir_not_an_install(self):
        """A QUDA_DIR without QUDA's package file (e.g. QUDA's source folder) is refused."""
        (self.tmp / "not_quda").mkdir()
        self.configure_fails("is not an installed QUDA", f"-DQUDA_DIR={self.tmp / 'not_quda'}")

    def test_parallel_needs_mpi_quda(self):
        """ARCH=PARALLEL with a QUDA built without MPI is refused."""
        quda, blas = self.default_setup(mpi=False)
        self.configure_fails("ARCH=PARALLEL needs a QUDA built with MPI (QUDA_MPI=ON)", f"-DQUDA_DIR={quda}",
                             "-DARCH=PARALLEL", self.prefix_path(blas), *ISOLATED_SEARCH)  # fmt: skip

    def test_serial_needs_quda_without_mpi(self):
        """ARCH=SERIAL with a QUDA built with MPI is refused."""
        quda, blas = self.default_setup()
        self.configure_fails("ARCH=SERIAL needs a QUDA built without MPI or QMP", f"-DQUDA_DIR={quda}",
                             "-DARCH=SERIAL", self.prefix_path(blas), *ISOLATED_SEARCH)  # fmt: skip

    def test_qmp_quda_is_refused(self):
        """A QUDA built with QMP (not MPI) gives the default SERIAL, which such a QUDA refuses at run time."""
        quda, blas = self.default_setup(mpi=False, qmp=True)
        self.configure_fails("ARCH=SERIAL needs a QUDA built without MPI or QMP", f"-DQUDA_DIR={quda}",
                             self.prefix_path(blas), *ISOLATED_SEARCH)  # fmt: skip

    def test_invalid_values(self):
        """Values other than the documented ones stop the configure step (CMake compares them case-sensitively)."""
        quda, blas = self.default_setup()
        common = (f"-DQUDA_DIR={quda}", self.prefix_path(blas), *ISOLATED_SEARCH)
        for number, (option, message) in enumerate((
            ("-DARCH=MPI", "ARCH must be PARALLEL or SERIAL"),
            ("-DHOSTCBLAS=MKL", "Must define HOSTCBLAS to be GSLCBLAS or OPENBLAS"),
            ("-DGENPERAMB_CONTRACT=cublas", "GENPERAMB_CONTRACT must be HOST or CUBLAS"),
        )):
            with self.subTest(option=option):
                # A build folder of its own: the cache of a shared one would keep the wrong value of the case before.
                self.configure_fails(message, option, *common, build=f"build{number}")

    def test_blas_not_found(self):
        """Without a CBLAS library where CMake looks, the configure step stops and says how to give one."""
        quda = write_quda(self.tmp / "quda")
        self.configure_fails("No CBLAS library for HOSTCBLAS=OPENBLAS found", f"-DQUDA_DIR={quda}",
                             f"-DCMAKE_PREFIX_PATH={self.tmp / 'nothing'}", *ISOLATED_SEARCH)  # fmt: skip

    def test_cublas_needs_cuda_quda(self):
        """GENPERAMB_CONTRACT=CUBLAS with a HIP build of QUDA is refused."""
        quda = write_quda(self.tmp / "quda", target="HIP", rocm=self.tmp / "rocm")
        blas = write_blas(self.tmp / "blas", "libopenblas.so", "openblas", "cblas.h")
        self.hdf5 = write_hdf5(self.tmp / "hdf5")
        self.configure_fails("GENPERAMB_CONTRACT=CUBLAS needs a CUDA build of QUDA", f"-DQUDA_DIR={quda}",
                             "-DGENPERAMB_CONTRACT=CUBLAS", self.prefix_path(blas),
                             *ISOLATED_SEARCH)  # fmt: skip

    def test_gpu_toolkit_not_found(self):
        """If QUDA's package found no GPU toolkit and GPUTOOLKIT_DIR is not given, the configure step stops."""
        quda, blas = self.default_setup(cuda_toolkit=False)
        self.configure_fails("GPUTOOLKIT_DIR must be set", f"-DQUDA_DIR={quda}", self.prefix_path(blas),
                             *ISOLATED_SEARCH)  # fmt: skip


if __name__ == "__main__":
    unittest.main()
