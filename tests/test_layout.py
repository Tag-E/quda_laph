#!/usr/bin/env python3
"""Checks of the layout of source/: one folder per tier, and no include that points to a higher tier.

The C++ sources of quda_laph are sorted into six folders, one per "tier" (see the wiki page Home, "Source layout"):

    source/tier1_infrastructure/   output, timing, bytes, utilities, XML parsing
    source/tier2_containers/       data containers and lattice geometry
    source/tier3_io/               input/output infrastructure
    source/tier4_info/             physics metadata: the Info classes read from the input XML
    source/tier5_handlers/         physics handlers: the computations
    source/tier6_tasks/            the tasks and the main program

The rule that makes the order meaningful: a file may include headers of its own tier and of lower tiers, never of a
higher one. A reader can then learn the code tier by tier, and a change in a tier can only affect the tiers above it.

The local includes name the folder of the header, relative to source/ (#include "tier1_infrastructure/xml_handler.h"),
and only source/ is on the include path (source/CMakeLists.txt). The tier folders themselves must NOT be on the
include path: QUDA has a header array.h of its own, which its headers include as <array.h>, and either QUDA would then
pick up tier2_containers/array.h or quda_laph would pick up QUDA's, depending on the order of the paths.

The tests below check:
  - that source/ holds only CMakeLists.txt and the six tier folders, and every source file sits directly in one of
    them (the wiki has one page per file name, so the names must also be unique);
  - that every include of a local header names its folder and an existing file (a bare "array.h" would be found in
    QUDA's include folder, see above);
  - that no include points to a higher tier, except the known exceptions listed in ALLOWED_UPWARD_INCLUDES;
  - that the .cc files under source/ and those listed in source/CMakeLists.txt are the same;
  - that the C++ tests in tests/test_source_cpp/ mirror the tiers: their folders are named like the tier folders of
    source/, and the tests of source/<tier>/<module>.{h,cc} are in tests/test_source_cpp/<tier>/test_<module>.cc.
    Its CMakeLists.txt builds every file tier*/test_*.cc it finds, so a misnamed test file would silently never run.

Only the Python standard library is used (Python 3.9 or later). Run from the repository root:

    python3 -m unittest discover -s tests -v      # all the checks of tests/
    python3 tests/test_layout.py                  # only these
"""

import re
import unittest
from pathlib import Path

# The repository root is the parent of tests/, whatever the current directory is.
REPO = Path(__file__).resolve().parent.parent
SOURCE = REPO / "source"
# The C++ tests: their CMake project, the stand-ins of QUDA in support/, and one folder per tested tier.
CPP_TESTS = REPO / "tests" / "test_source_cpp"
# What tests/test_source_cpp/ holds besides the tier folders.
CPP_TESTS_OTHER_ENTRIES = {"CMakeLists.txt", "support"}
# A test file: "test_", the name of the tested module (a .h/.cc pair of source/), ".cc"; group 1 is the module.
CPP_TEST_FILE_RE = re.compile(r"^test_([a-z0-9_]+)\.cc$")

# A tier folder: "tier", its number 1-6, an underscore and a lower-case name, e.g. tier3_io.
TIER_FOLDER_RE = re.compile(r"^tier([1-6])_[a-z]+$")

# An include directive: group 1 is the delimiter (" or <), group 2 the file named between the delimiters. MULTILINE
# makes ^ match at the start of every line; leading blanks and blanks after # are allowed, as the preprocessor does.
INCLUDE_RE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*([<"])([^>"]+)[>"]', re.MULTILINE)

# Includes that point to a higher tier but are accepted for now, each with the reason. The test fails if an
# exception is no longer needed, so that this list stays accurate. Both paths are relative to source/.
ALLOWED_UPWARD_INCLUDES = {
    ("tier1_infrastructure/utils.cc", "tier4_info/quda_info.h"): (
        "laph_abort() calls QudaInfo::clearDevice() to free the GPU memory before it aborts. Only the .cc file "
        "includes the tier-4 header, so the tier-1 header utils.h still depends on nothing above it."
    ),
}


def _read(path: Path) -> str:
    """The text of a source file. latin-1 maps every byte to a character, so no file can fail to decode."""
    return path.read_bytes().decode("latin-1")


def _tier_folders() -> dict:
    """The tier folders of source/, as {tier number: folder name}, e.g. {1: "tier1_infrastructure", ...}."""
    folders = {}
    for entry in SOURCE.iterdir():
        match = TIER_FOLDER_RE.match(entry.name)
        if entry.is_dir() and match:
            folders[int(match.group(1))] = entry.name
    return folders


def _tier_of(relative_path: str) -> int:
    """The tier number of a path relative to source/, e.g. 3 for "tier3_io/hdf5_handler.h"."""
    return int(TIER_FOLDER_RE.match(relative_path.split("/")[0]).group(1))


def _source_files() -> list:
    """Every file below source/ except CMakeLists.txt, as paths relative to source/ with "/" separators."""
    return sorted(
        path.relative_to(SOURCE).as_posix()
        for path in SOURCE.rglob("*")
        if path.is_file() and path.relative_to(SOURCE).as_posix() != "CMakeLists.txt"
    )


def _includes(relative_path: str) -> list:
    """The include directives of a source file, as (line number, delimiter, included name) triples."""
    text = _read(SOURCE / relative_path)
    result = []
    for match in INCLUDE_RE.finditer(text):
        # The line number is one more than the number of newlines before the match. A match can start with the
        # newline that ends the previous line only if [ \t]* matched nothing, which it never does across lines.
        line = text.count("\n", 0, match.start()) + 1
        result.append((line, match.group(1), match.group(2).strip()))
    return result


class LayoutTest(unittest.TestCase):
    """The tier folders, the includes between them, and the source list of CMakeLists.txt."""

    def test_source_holds_only_the_tier_folders(self):
        """source/ holds CMakeLists.txt and exactly one folder for each tier 1-6, nothing else."""
        self.assertEqual(sorted(_tier_folders()), [1, 2, 3, 4, 5, 6], "there must be one folder per tier 1-6")
        allowed = {"CMakeLists.txt", *_tier_folders().values()}
        unexpected = sorted(entry.name for entry in SOURCE.iterdir() if entry.name not in allowed)
        self.assertEqual(unexpected, [], "source/ may only hold CMakeLists.txt and the tier folders")

    def test_every_file_sits_directly_in_a_tier_folder(self):
        """Every source file is a .h or .cc file directly inside a tier folder (no subfolders)."""
        for path in _source_files():
            parts = path.split("/")
            with self.subTest(path=path):
                self.assertEqual(len(parts), 2, "a source file must sit directly in a tier folder")
                self.assertRegex(parts[0], TIER_FOLDER_RE, "a source file must sit in a tier folder")
                self.assertRegex(parts[1], r"^[a-z0-9_]+\.(h|cc)$", "source files are .h or .cc, in lower case")

    def test_file_names_are_unique(self):
        """No two source files have the same name: the wiki has one page per file name (module)."""
        names = [path.split("/")[-1] for path in _source_files()]
        duplicates = sorted({name for name in names if names.count(name) > 1})
        self.assertEqual(duplicates, [], "file names must be unique across the tier folders")

    def test_local_includes_name_their_folder(self):
        """An include of a local header is written "tierN_x/name.h" and names an existing file.

        A bare #include "array.h" would only work from the header's own folder, and from any other folder the compiler
        would look in QUDA's include folder, where a different array.h exists. An include with <...> of a local header
        name is refused for the same reason: it would always find QUDA's file first.
        """
        local_names = {path.split("/")[-1]: path for path in _source_files()}
        for path in _source_files():
            for line, delimiter, name in _includes(path):
                with self.subTest(file=path, line=line, include=name):
                    if delimiter == "<":
                        # assertFalse, not assertNotIn: the latter would print the whole table of local files.
                        self.assertFalse(name in local_names, f'write #include "{local_names.get(name)}" (quotes)')
                    elif "/" in name:
                        # A qualified include: it must name an existing file of a tier folder.
                        self.assertIn(name, _source_files(), "the included file does not exist")
                    else:
                        # A bare name: allowed only for external headers (quda.h, cblas.h, timer.h, ...).
                        self.assertFalse(
                            name in local_names, f'write #include "{local_names.get(name)}" (with the folder)'
                        )

    def test_no_include_points_to_a_higher_tier(self):
        """A file includes headers of its own tier and of lower tiers only, apart from ALLOWED_UPWARD_INCLUDES."""
        found_exceptions = set()
        for path in _source_files():
            for line, delimiter, name in _includes(path):
                if delimiter != '"' or not TIER_FOLDER_RE.match(name.split("/")[0]):
                    continue  # an external header: no tier
                if _tier_of(name) <= _tier_of(path):
                    continue  # same tier or a lower one: fine
                if (path, name) in ALLOWED_UPWARD_INCLUDES:
                    found_exceptions.add((path, name))
                    continue
                with self.subTest(file=path, line=line, include=name):
                    self.fail(
                        f"tier {_tier_of(path)} file includes a tier {_tier_of(name)} header: move code to the "
                        "right tier, or add the include to ALLOWED_UPWARD_INCLUDES with the reason"
                    )
        # An exception that no longer occurs must be removed, so that the list says what the code really does.
        stale = sorted(set(ALLOWED_UPWARD_INCLUDES) - found_exceptions)
        self.assertEqual(stale, [], "these ALLOWED_UPWARD_INCLUDES no longer occur: remove them")

    def test_cmake_lists_every_source_file(self):
        """The target_sources list of source/CMakeLists.txt names exactly the .cc files under source/.

        CMake stops with "Cannot find source file" when a listed file is missing, but a .cc file that is NOT listed
        is silently left out of the build (and the link then fails, or worse, an old symbol is missed). Both are
        caught here, without a QUDA installation.
        """
        cmake = (SOURCE / "CMakeLists.txt").read_text(encoding="utf-8")
        # Drop the comments first: a # at the start of a line or after a blank starts a comment that runs to the end
        # of the line (the file has no # inside quoted strings). The comments may contain parentheses, which would
        # end the block below too early.
        cmake = re.sub(r"(^|[ \t])#[^\n]*", r"\1", cmake, flags=re.MULTILINE)
        # The block target_sources(quda_laph PRIVATE ... ): DOTALL lets . match newlines, and the non-greedy .*?
        # stops at the first closing parenthesis, which ends the call (no file name contains one).
        block = re.search(r"target_sources\(\s*quda_laph\s+PRIVATE(.*?)\)", cmake, re.DOTALL)
        self.assertIsNotNone(block, "no target_sources(quda_laph PRIVATE ...) call in source/CMakeLists.txt")
        listed = block.group(1).split()  # the file names, one per word
        self.assertEqual(len(listed), len(set(listed)), "a file is listed twice in target_sources")
        on_disk = [path for path in _source_files() if path.endswith(".cc")]
        self.assertEqual(sorted(listed), on_disk, "target_sources and the .cc files under source/ differ")


class CppTestLayoutTest(unittest.TestCase):
    """The folders and file names of the C++ tests, tests/test_source_cpp/, which mirror the tiers of source/."""

    def test_folders_are_tier_folders(self):
        """tests/test_source_cpp/ holds CMakeLists.txt, support/ and folders named exactly like tier folders of source/.

        A test folder tier1_infrastructure/ holds the tests of source/tier1_infrastructure/. A folder is created with
        the first test of its tier, so not every tier needs one.
        """
        allowed = CPP_TESTS_OTHER_ENTRIES | set(_tier_folders().values())
        unexpected = sorted(entry.name for entry in CPP_TESTS.iterdir() if entry.name not in allowed)
        self.assertEqual(
            unexpected, [], "tests/test_source_cpp/ may only hold CMakeLists.txt, support/ and tier folders"
        )
        for name in CPP_TESTS_OTHER_ENTRIES:
            with self.subTest(entry=name):
                self.assertTrue((CPP_TESTS / name).exists(), f"tests/test_source_cpp/{name} is missing")

    def test_test_files_name_a_module_of_their_tier(self):
        """Every file of a test tier folder is test_<module>.cc, for a module <module>.h/.cc of that tier of source/.

        The CMakeLists.txt of the tests builds every file tier*/test_*.cc: a file named otherwise would never run, and
        a test of a module in the wrong folder would hide where its tests are.
        """
        for folder in sorted(CPP_TESTS.iterdir()):
            if folder.name not in _tier_folders().values():
                continue  # CMakeLists.txt, support/, or a misnamed folder (test_folders_are_tier_folders)
            # The modules of this tier: the names of its .h and .cc files without the suffix (e.g. xml_handler).
            modules = {path.stem for path in (SOURCE / folder.name).iterdir()}
            for path in sorted(folder.iterdir()):
                with self.subTest(file=f"{folder.name}/{path.name}"):
                    self.assertTrue(path.is_file(), "a test folder holds test files only, no subfolders")
                    match = CPP_TEST_FILE_RE.match(path.name)
                    self.assertIsNotNone(match, "a test file is named test_<module>.cc")
                    self.assertIn(
                        match.group(1), modules, f"source/{folder.name}/ has no module {match.group(1)} (.h or .cc)"
                    )


if __name__ == "__main__":
    unittest.main()
