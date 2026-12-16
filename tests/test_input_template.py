#!/usr/bin/env python3
"""Checks of examples/input_template.xml, the template of the input file of quda_laph.

The template is the file a user copies to write an input file of their own (wiki page Running, "The input file"). The
checks of the repository cannot run it (that needs QUDA and a GPU), so it could go stale without anyone noticing: a
task or a tag renamed in the code, a tag misspelt, or a real path pasted in. The tests below check, with the Python
standard library only:

  - that it is XML that quda_laph's own parser accepts (source/tier1_infrastructure/xml_handler.cc; wiki page
    xml_handler, "The XML that quda_laph accepts"): well formed, without attributes, entities, CDATA sections or a
    DOCTYPE, no "--" inside a comment, and the root <QudaLaph> with only the children that the main program reads;
  - that every task it runs is registered in the main program (the TaskMap of source/tier6_tasks/quda_laph.cc);
  - that every tag it names, also inside its comments (the optional tags are shown commented out), is a word of a
    string literal of the C++ sources: the code reads each tag by its name, so a renamed or misspelt tag is caught;
  - that every file name, stub and absolute path in it is a placeholder under /path/to/: the repository is public,
    and a real path (with a user name or a project code in it) must never get into the template.

The links to the wiki in its comments are checked by tests/test_wiki.py, like those of every file of the repository.
Whether the template runs was checked by hand, with the program built on a computer without GPU and QUDA replaced by
stand-ins, as for the examples of the wiki page Tasks-and-input-XML.

Usage (from the root of the repository):
    python3 -m unittest discover -s tests -v      # every check of tests/
    python3 tests/test_input_template.py          # this file only
"""

import re
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

# This file is tests/test_input_template.py, so the root of the repository is one level above its folder.
ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "source"
TEMPLATE = ROOT / "examples" / "input_template.xml"
MAIN_PROGRAM = SOURCE / "tier6_tasks" / "quda_laph.cc"  # registers the tasks in its TaskMap

# The children of the root <QudaLaph> that the main program reads; any other child stops the run with
# "Invalid XML input" (wiki page Running, "The input file").
ROOT_CHILDREN = {"LatticeLayoutInfo", "QudaInfo", "Verbosity", "EchoXML", "Task"}

# The tags whose value is a file name or the stub of a list of files (wiki page Tasks-and-input-XML, "File names").
FILE_TAGS = (
    "FileName", "FileNameStub", "SmearedGaugeFileName", "SmearedQuarkFileStub", "LaphEigenvaluesFileName",
    "LogFileStub",
)  # fmt: skip

# The only paths the template may name: placeholders that the user replaces.
PLACEHOLDER = "/path/to/"

# A comment, <!-- ... -->; group 1 is its text. DOTALL lets it span lines.
COMMENT_RE = re.compile(r"<!--(.*?)-->", re.DOTALL)

# A tag anywhere in the text, comments included: <Name>, </Name> or <EchoXML/>; group 1 is the name. "<!--" and
# "<?xml" do not match, since a name starts with a letter or "_".
TAG_RE = re.compile(r"</?([A-Za-z_][\w.\-]*)\s*/?>")

# The value of a file tag: <FileName>value</FileName>, also inside a comment. Group 1 is the tag, group 2 the value
# (blanks at both ends excluded, as quda_laph removes them).
FILE_VALUE_RE = re.compile(r"<(" + "|".join(FILE_TAGS) + r")>\s*([^<]*?)\s*</\1>")

# An absolute path: two or more "/name" parts. The look-behind skips the parts of an address such as
# https://github.com/Tag-E/quda_laph/wiki: "//github.com" follows ":" and "/Tag-E" follows a letter.
ABSOLUTE_PATH_RE = re.compile(r"(?<![\w.:/\-])(?:/[\w.\-]+){2,}/?")

# A registration of a task in the main program: TaskMap["SMEAR_GAUGE_FIELD"]=&doSmearGaugeField;
TASKMAP_RE = re.compile(r'TaskMap\[\s*"([A-Za-z_0-9]+)"\s*\]')

# A word of a string literal: what a tag name can be.
WORD_RE = re.compile(r"[A-Za-z_]\w*")


def _read(path: Path) -> str:
    """The text of a file. latin-1 maps every byte to a character, so no file can fail to decode."""
    return path.read_bytes().decode("latin-1")


def _string_literals(code: str) -> list:
    """The contents of the string literals of a C++ file, without those inside comments.

    A small scanner, character by character, with four states: code, a string literal "...", a character literal
    '...' and a comment (// to the end of the line, or /* ... */). It is needed because a regular expression alone
    cannot tell a quote inside a comment (as in the Doxygen docstrings, which often quote tags) from a real string,
    nor a // inside a string (as in "https://...") from a comment. The sources have no raw string literals R"(...)".
    The escapes of a literal (\\" and \\\\) are skipped, not decoded: only the words in it matter here.
    """
    literals = []
    i, n = 0, len(code)
    while i < n:
        c = code[i]
        if code.startswith("//", i):  # a line comment: skip to the end of the line
            end = code.find("\n", i)
            i = n if end < 0 else end + 1
        elif code.startswith("/*", i):  # a block comment: skip past its */
            end = code.find("*/", i + 2)
            i = n if end < 0 else end + 2
        elif c in "\"'":  # a string or character literal: collect it up to the closing quote that is not escaped
            j = i + 1
            while j < n and code[j] != c and code[j] != "\n":
                j += 2 if code[j] == "\\" else 1
            if c == '"':
                literals.append(code[i + 1 : j])
            i = j + 1
        else:
            i += 1
    return literals


def _source_words() -> set:
    """Every word that appears in a string literal of a .h or .cc file of source/ (outside the comments)."""
    words = set()
    for path in sorted(SOURCE.rglob("*")):
        if path.suffix in (".h", ".cc"):
            for literal in _string_literals(_read(path)):
                words.update(WORD_RE.findall(literal))
    return words


class InputTemplateTest(unittest.TestCase):
    """The template exists, is XML that quda_laph accepts, and names only real tasks, real tags and placeholders."""

    def setUp(self):
        """Read the template: its text (for the checks that include the comments) and its tree of elements."""
        self.assertTrue(TEMPLATE.is_file(), f"{TEMPLATE} is missing")
        self.text = _read(TEMPLATE)
        # ElementTree parses the text with expat, which refuses XML that is not well formed (an unclosed tag, "--"
        # inside a comment, ...); it drops the comments, so the tree holds only what quda_laph reads.
        self.root = ET.fromstring(self.text)

    def test_syntax_that_quda_laph_accepts(self):
        """No attribute, entity, CDATA section, DOCTYPE or "--" in a comment: quda_laph's parser refuses them."""
        for element in self.root.iter():
            with self.subTest(element=element.tag):
                self.assertEqual(element.attrib, {}, f"<{element.tag}> has attributes: quda_laph refuses them")
        self.assertNotIn("&", self.text, "an entity (&...;): quda_laph does not decode entities")
        self.assertNotIn("<![CDATA[", self.text, "a CDATA section: quda_laph refuses it")
        self.assertNotIn("<!DOCTYPE", self.text, "a DOCTYPE: quda_laph refuses it")
        for comment in COMMENT_RE.findall(self.text):
            self.assertNotIn("--", comment, f"'--' inside a comment: {comment.strip()[:60]!r}")

    def test_root_and_its_children(self):
        """The root is <QudaLaph>, with one <LatticeLayoutInfo>, only the children the main program reads, and no
        text between them (any other child, or a text, stops the run)."""
        self.assertEqual(self.root.tag, "QudaLaph", "the root must be <QudaLaph>")
        children = [child.tag for child in self.root]
        self.assertEqual(sorted(set(children) - ROOT_CHILDREN), [], "children of <QudaLaph> that stop the run")
        self.assertEqual(children.count("LatticeLayoutInfo"), 1, "<LatticeLayoutInfo> is required, once")
        self.assertIn("Task", children, "a template without a task")
        texts = [self.root.text] + [child.tail for child in self.root]
        self.assertEqual([t.strip() for t in texts if t and t.strip()], [], "text between the children of the root")

    def test_tasks_are_registered(self):
        """Every <Task> has one <Name>, a task registered in the TaskMap of the main program."""
        registered = set(TASKMAP_RE.findall(_read(MAIN_PROGRAM)))
        self.assertTrue(registered, f"no TaskMap[...] found in {MAIN_PROGRAM}")
        for number, task in enumerate(self.root.findall("Task"), start=1):
            names = [(name.text or "").strip() for name in task.findall("Name")]
            with self.subTest(task=number, names=names):
                self.assertEqual(len(names), 1, f"task {number} must have exactly one <Name>")
                self.assertIn(names[0], registered, f"task {number}: {names[0]} is not a task of quda_laph")

    def test_tags_are_named_by_the_code(self):
        """Every tag of the template, also those commented out, is a word of a string literal of the sources."""
        words = _source_words()
        tags = set(TAG_RE.findall(self.text))
        self.assertIn("QudaLaph", tags, "no tag found in the template")
        unknown = sorted(tags - words)
        self.assertEqual(unknown, [], "tags that no string literal of source/ names (renamed or misspelt?)")

    def test_paths_are_placeholders(self):
        """Every file name and stub, and every absolute path anywhere in the text (comments included), is a
        placeholder under /path/to/."""
        values = FILE_VALUE_RE.findall(self.text)
        self.assertTrue(values, "no file name found in the template")
        for tag, value in values:
            with self.subTest(tag=tag, value=value):
                self.assertTrue(value.startswith(PLACEHOLDER), f"<{tag}>{value}: use a placeholder {PLACEHOLDER}...")
        for path in ABSOLUTE_PATH_RE.findall(self.text):
            with self.subTest(path=path):
                self.assertTrue(path.startswith(PLACEHOLDER), f"{path}: use a placeholder {PLACEHOLDER}...")


if __name__ == "__main__":
    unittest.main()
