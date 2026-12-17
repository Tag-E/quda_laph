#!/usr/bin/env python3
"""Checks of the wiki pages in wiki/, of the other Markdown files of the repository, and of the links to them.

The folder wiki/ holds the pages of the GitHub wiki of this repository (https://github.com/Tag-E/quda_laph/wiki),
which .github/workflows/wiki.yml copies to the wiki, unchanged, at every push to the default branch that changes the
folder. Nothing reads these pages before people do, so the tests below catch the usual ways in which documentation
goes stale:

  - links to pages, sections or files that do not exist (any more), and pages missing from the sidebar;
  - paths of the repository named in the text that were moved or renamed (e.g. a source file moved to another tier);
  - source files without their wiki page, and pages of files that no longer exist;
  - references to wiki/<page>.md, or to a wiki page by its address, in the code and comments that point nowhere;
  - formulas that GitHub would show as raw LaTeX.

Conventions checked here (they are also described on the wiki's Home page, "About these pages"):

  - the file name is the page name: wiki/Output-files.md is the page "Output files". Home.md is the start page, and
    _Sidebar.md and _Footer.md are shown next to and under every page. A page has no "# Title" line, since the wiki
    shows the page name as the title;
  - every module of source/ (a header and its .cc file, if any) has a page named after it, e.g. wiki/hdf5_handler.md, which
    links to its files and to the page of its tier; the page of the tier lists it. The six tier pages are named
    Tier-<N>-<Name>.md;
  - links to wiki pages are full addresses, https://github.com/Tag-E/quda_laph/wiki/Page-Name#section (GitHub
    documents only those for Markdown wikis), and so are links to files of the repository
    (https://github.com/Tag-E/quda_laph/blob/HEAD/<path>; HEAD is the default branch, whatever its name) and to
    sections of the README (https://github.com/Tag-E/quda_laph#section). A link that is only #section points into
    the same page;
  - "[[" is written only in code: in a wiki, [[Name]] is a link to the page "Name";
  - inline math is written $`{...}`$ (braced) and display math in ```math blocks, outside lists and quotes.

The README and the other Markdown files of the repository (CLAUDE.md, the files of .github/) are checked too. They
live in the repository itself, so they may link to its files with relative paths, but they link to the
documentation by the addresses of the wiki pages.

This file is a trimmed port of tests/test_wiki.py of distillation_workspace (https://github.com/Tag-E/distillation_workspace),
which follows the same conventions; the checks of the command-line options of its scripts are left out, and the
checks of the modules are new. Only Python's standard library is used (Python 3.9 or later).

Usage (from the root of the repository):
    python3 -m unittest discover -s tests -v      # every check of tests/
    python3 tests/test_wiki.py                    # this file only
"""

import re
import subprocess
import unittest
from pathlib import Path

# ---------------------------------------------------------------------------
# The files that are checked
# ---------------------------------------------------------------------------

# This file is tests/test_wiki.py, so the root of the repository is one level above its folder.
ROOT = Path(__file__).resolve().parents[1]
WIKI = ROOT / "wiki"
SOURCE = ROOT / "source"
HOME = WIKI / "Home.md"  # the start page of the wiki
SIDEBAR = WIKI / "_Sidebar.md"  # shown next to every page
FOOTER = WIKI / "_Footer.md"  # shown under every page
README = ROOT / "README.md"  # the README of the repository, which links to the pages of the wiki

# The repository on GitHub, its wiki, and the "branch" that links to files of the repository point to: HEAD is the
# default branch, so the links stay valid if the default branch (today gen-peramb) is ever renamed.
REPO_URL = "https://github.com/Tag-E/quda_laph"
WIKI_URL = REPO_URL + "/wiki"
BRANCH = "HEAD"

# Every file of wiki/, and the pages among them by page name (the file name without .md, Home included).
# _Sidebar.md and _Footer.md are not pages: GitHub shows them next to and under every page.
WIKI_FILES = sorted(WIKI.glob("*.md"))
PAGES = {path.stem: path for path in WIKI_FILES if not path.name.startswith("_")}
# The other Markdown files that people read on GitHub: those at the root (README.md, CLAUDE.md) and in .github/.
OTHER_DOCUMENTS = sorted(ROOT.glob("*.md")) + sorted((ROOT / ".github").rglob("*.md"))
# Every Markdown file whose links, paths and formulas are checked.
DOCUMENTS = WIKI_FILES + OTHER_DOCUMENTS

# A link to the wiki: the bare address is Home; the page name, a trailing "/" and the #section are optional.
WIKI_LINK = re.compile(re.escape(WIKI_URL) + r"(?:/([\w\-]+))?/?(?:#([\w\-]+))?")
# A link to a file or folder of the repository on its branch, with an optional #section or #L10 line anchor.
REPO_FILE_LINK = re.compile(re.escape(REPO_URL) + r"/(?:blob|tree)/" + BRANCH + r"(?:/([^#]+))?(?:#(.+))?")
# A link to the front page of the repository (which shows the README), with an optional #section of the README.
README_LINK = re.compile(re.escape(REPO_URL) + r"/?(?:#([\w\-]+))?")
# Any link to a file or folder of this repository, on any branch or commit: used to refuse branches other than HEAD.
ANY_REPO_FILE_LINK = re.compile(re.escape(REPO_URL) + r"/(?:blob|tree)/([^/#]+)")

# Top-level folders and files of the repository. An inline-code word that starts with one of them, e.g.
# `source/tier3_io/hdf5_handler.h` or `tests/test_layout.py`, is a path relative to the root and must exist.
PATH_PREFIXES = (
    "source/", "wiki/", "tests/", "examples/", ".github/", "README.md", "LICENSE", "CLAUDE.md", ".gitignore",
    "requirements-dev.txt",
)  # fmt: skip

# Path components that only exist after a build (e.g. a CMake build folder): paths through them are not checked.
GENERATED_PARTS = {"build", "install", "__pycache__"}

# Characters that mark a placeholder rather than a real path: <name>, {cfg}, *.h, …, $VAR.
PLACEHOLDER_CHARS = set("<>{}*…$")

# A tier folder of source/ (tier3_io) and a tier page of the wiki (Tier-3-IO-infrastructure): group 1 is the number.
TIER_FOLDER_RE = re.compile(r"^tier([1-6])_[a-z]+$")
TIER_PAGE_RE = re.compile(r"^Tier-([1-6])-[\w\-]+$")
# The page of a module has the module's name: lower case, digits and "_" (the general pages start with a capital).
MODULE_PAGE_RE = re.compile(r"^[a-z0-9_]+$")


# ---------------------------------------------------------------------------
# Reading Markdown
# ---------------------------------------------------------------------------

# A fenced code block: an opening ``` (with an optional language) at the start of a line, possibly indented (in
# a list) or quoted (">"), its content, and the closing ```.
_FENCED_BLOCK = re.compile(r"^[ \t>]*```(\w*)[ \t]*\n(.*?)^[ \t>]*```[ \t]*$", re.DOTALL | re.MULTILINE)

# An inline code span: a run of backticks, the content, and the same number of backticks, not followed by one
# more. `code` and ``code with a ` inside`` both count.
_INLINE_CODE = re.compile(r"(?<!`)(`+)(?!`)(.+?)(?<!`)\1(?!`)")


def _prose(markdown: str) -> str:
    """*markdown* without its fenced code blocks, whose lines (e.g. shell comments "# ...") are not headings.

    Every removed block is replaced by as many empty lines as it had, so that line numbers stay the same.
    """
    return _FENCED_BLOCK.sub(lambda match: "\n" * match.group(0).count("\n"), markdown)


def _without_inline_code(text: str) -> str:
    """*text* without its inline code spans, in which "[x](y)" is code, not a link."""
    return _INLINE_CODE.sub("", text)


def _without_code_spans(text: str) -> str:
    """*text* without its inline code spans, but with its formulas $`...`$ kept.

    A code span such as `$VAR` contains a backtick followed by "$", which would otherwise be taken for the end of a
    formula by the checks of the math delimiters.
    """

    def keep_formulas(match):
        before = match.string[match.start() - 1] if match.start() > 0 else ""
        after = match.string[match.end()] if match.end() < len(match.string) else ""
        return match.group(0) if before == "$" and after == "$" else ""

    return _INLINE_CODE.sub(keep_formulas, text)


def _inline_code(text: str) -> list:
    """The contents of the inline code spans of *text*, stripped, without the formulas $`...`$.

    A formula is written like code with a "$" on each side; its content is LaTeX, not code.
    """
    spans = []
    for match in _INLINE_CODE.finditer(text):
        before = text[match.start() - 1] if match.start() > 0 else ""
        after = text[match.end()] if match.end() < len(text) else ""
        if before == "$" and after == "$":
            continue
        spans.append(match.group(2).strip())
    return spans


def _slug(heading: str) -> str:
    """The anchor GitHub gives to a heading: "## The C++20 patch" has the anchor "the-c20-patch".

    GitHub lowercases the text, drops every character that is not a letter, a digit, a space, "-" or "_" (so
    backticks, dots, commas, "+", ... disappear), and replaces each space with "-".
    """
    text = re.sub(r"[^\w\- ]", "", heading.strip().lower())
    return text.replace(" ", "-")


def _anchors(markdown: str) -> set:
    """The anchors of all headings of a Markdown page.

    A repeated heading gets "-1", "-2", ... appended to its anchor, as on GitHub.
    """
    anchors, seen = set(), {}
    for heading in re.findall(r"^#{1,6}[ \t]+(.+?)[ \t#]*$", _prose(markdown), re.MULTILINE):
        slug = _slug(heading)
        anchors.add(slug if slug not in seen else f"{slug}-{seen[slug]}")
        seen[slug] = seen.get(slug, 0) + 1
    return anchors


def _links(markdown: str) -> list:
    """The targets of the Markdown links and images of a page, as (line number, target) pairs.

    Links in code (fenced blocks and inline code) are not links, so they are left out.
    """
    links = []
    for number, line in enumerate(_prose(markdown).split("\n"), start=1):
        for target in re.findall(r"\]\(\s*([^)\s]+)[^)]*\)", _without_inline_code(line)):
            links.append((number, target))
    return links


def _is_external(target: str) -> bool:
    """Whether a link target is a web address (or an e-mail address) rather than a relative path."""
    return target.startswith(("https://", "http://", "mailto:"))


def _read(path: Path) -> str:
    """The text of a file, read as UTF-8 (the pages use characters such as "…" and "·")."""
    return path.read_text(encoding="utf-8")


# ---------------------------------------------------------------------------
# Structure of the wiki
# ---------------------------------------------------------------------------


class StructureTest(unittest.TestCase):
    """The start page, the sidebar and the footer exist, page names are valid, and the sidebar lists every page."""

    def test_special_files_exist(self):
        """wiki/ has Home.md (the start page), _Sidebar.md and _Footer.md."""
        for path in (HOME, SIDEBAR, FOOTER):
            with self.subTest(file=path.name):
                self.assertTrue(path.is_file(), f"wiki/{path.name} is missing")

    def test_pages_have_no_title_line(self):
        """No file of wiki/ starts with a "# Title" line: the wiki shows the page name (the file name) as the title."""
        for path in WIKI_FILES:
            with self.subTest(file=path.name):
                self.assertFalse(_read(path).startswith("# "), f"wiki/{path.name}: drop the '# Title' line")

    def test_page_names_are_valid(self):
        """Page names are made of letters, digits, "_" and "-", and differ in more than capitals.

        The page name is the file name, which is also the end of the page's address. The wiki does not distinguish
        capitals, so Output-files.md and output-files.md would be the same page.
        """
        seen = {}
        for name in PAGES:
            with self.subTest(page=name):
                self.assertRegex(name, r"^[\w\-]+$", f"wiki/{name}.md: use only letters, digits, '_' and '-'")
                self.assertNotIn(
                    name.lower(), seen, f"wiki/{name}.md: the same page as wiki/{seen.get(name.lower())}.md"
                )
                seen[name.lower()] = name

    def test_sidebar_lists_every_page(self):
        """Every page can be reached from the sidebar, which is shown next to every page."""
        linked = set()
        for _, target in _links(_read(SIDEBAR)):
            match = WIKI_LINK.fullmatch(target)
            if match:
                linked.add(match.group(1) or "Home")  # the bare address of the wiki is Home
        missing = sorted(set(PAGES) - linked)
        self.assertFalse(missing, f"pages missing from wiki/_Sidebar.md: {missing}")


# ---------------------------------------------------------------------------
# The pages of the source code: one per tier and one per module
# ---------------------------------------------------------------------------


def _modules() -> dict:
    """The modules of source/, as {module name: (tier number, [paths of its files relative to the root])}.

    A module is a header and its implementation file with the same name, or a file alone (array.h, quda_laph.cc).
    """
    modules = {}
    for path in sorted(SOURCE.glob("tier*/*")):
        match = TIER_FOLDER_RE.match(path.parent.name)
        if not match or path.suffix not in (".h", ".cc"):
            continue  # not a source file of a tier folder (tests/test_layout.py checks that there are none)
        tier, files = modules.setdefault(path.stem, (int(match.group(1)), []))
        files.append(path.relative_to(ROOT).as_posix())
    return modules


def _tier_pages() -> dict:
    """The tier pages of the wiki, as {tier number: page name}, e.g. {3: "Tier-3-IO-infrastructure"}."""
    pages = {}
    for name in PAGES:
        match = TIER_PAGE_RE.match(name)
        if match:
            pages.setdefault(int(match.group(1)), []).append(name)
    return {tier: names[0] if len(names) == 1 else names for tier, names in pages.items()}


def _link_targets(path: Path) -> set:
    """The targets of the links of a page, without their #section."""
    return {target.partition("#")[0] for _, target in _links(_read(path))}


class SourcePagesTest(unittest.TestCase):
    """The wiki follows the layout of source/: a page per tier, and a page per module, linked both ways."""

    def test_one_page_per_tier(self):
        """There is exactly one page Tier-<N>-<Name> for each tier 1-6."""
        pages = _tier_pages()
        self.assertEqual(sorted(pages), [1, 2, 3, 4, 5, 6], "there must be a page Tier-<N>-<Name> per tier 1-6")
        for tier, name in pages.items():
            with self.subTest(tier=tier):
                self.assertIsInstance(name, str, f"tier {tier} has several pages: {name}")

    def test_every_module_has_its_page(self):
        """Each module has a page named after it, which links to every file of the module and to its tier page."""
        tier_pages = _tier_pages()
        for module, (tier, files) in _modules().items():
            with self.subTest(module=module):
                # assertTrue(x in y), not assertIn: the latter would print the whole collection in its message.
                self.assertTrue(module in PAGES, f"wiki/{module}.md is missing (the page of {', '.join(files)})")
                targets = _link_targets(PAGES[module])
                for file in files:
                    self.assertTrue(f"{REPO_URL}/blob/{BRANCH}/{file}" in targets, f"wiki/{module}.md: link to {file}")
                self.assertTrue(f"{WIKI_URL}/{tier_pages.get(tier)}" in targets, f"wiki/{module}.md: link to its tier")

    def test_tier_pages_list_their_modules(self):
        """The page of each tier links to the page of every module of that tier."""
        tier_pages = _tier_pages()
        for module, (tier, _) in _modules().items():
            page = tier_pages.get(tier)
            with self.subTest(module=module, tier=tier):
                self.assertTrue(f"{WIKI_URL}/{module}" in _link_targets(PAGES[page]), f"wiki/{page}.md: list {module}")

    def test_no_page_of_a_missing_module(self):
        """A page with a module's name (lower case, e.g. wiki/hdf5_handler.md) belongs to a module that exists.

        When a file is renamed or removed, its page must be renamed or removed too.
        """
        for name in PAGES:
            if MODULE_PAGE_RE.match(name):
                with self.subTest(page=name):
                    self.assertTrue(name in _modules(), f"wiki/{name}.md: no module {name} in source/")


# ---------------------------------------------------------------------------
# Links
# ---------------------------------------------------------------------------


def _target_file(target: str):
    """The file of the repository that the address *target* points to, with its #section ("" if none), or None.

    A wiki page (WIKI_LINK) is its file in wiki/; a file or folder on the branch (REPO_FILE_LINK) is that path; the
    front page of the repository (README_LINK) is the README. Any other address (another site, another repository,
    or a page of GitHub such as .../issues) gives None: it is not followed.
    """
    match = WIKI_LINK.fullmatch(target)
    if match:
        return WIKI / f"{match.group(1) or 'Home'}.md", match.group(2) or ""
    match = REPO_FILE_LINK.fullmatch(target)
    if match:
        return ROOT / (match.group(1) or ""), match.group(2) or ""
    match = README_LINK.fullmatch(target)
    if match:
        return README, match.group(1) or ""
    return None


class LinksTest(unittest.TestCase):
    """Every link points to something that exists, in the form the conventions ask for."""

    def _check_file_and_section(self, where: str, path: Path, anchor: str) -> None:
        """Assert that *path* exists inside the repository, and that *anchor* (if any) is one of its sections.

        A Markdown file's anchor must be one of its headings; any other file's anchor a line, #L10 or #L10-L20.
        """
        resolved = path.resolve()  # resolve() removes ".." and follows symbolic links
        self.assertTrue(resolved == ROOT or ROOT in resolved.parents, f"{where}: {path} is outside the repository")
        relative = resolved.relative_to(ROOT)
        self.assertTrue(resolved.exists(), f"{where}: {relative} does not exist")
        if anchor and resolved.suffix == ".md":
            self.assertIn(anchor, _anchors(_read(resolved)), f"{where}: {relative} has no section #{anchor}")
        elif anchor:
            self.assertRegex(anchor, r"^L\d+(-L\d+)?$", f"{where}: odd anchor #{anchor}")

    def test_links_resolve(self):
        """Every link to the wiki, to the repository or within the repository points to an existing page or file.

        Its #section must also exist. Links to other sites are not followed. A relative link (only allowed outside
        wiki/) is resolved from the folder of the file that contains it.
        """
        for path in DOCUMENTS:
            markdown = _read(path)
            name = path.relative_to(ROOT)
            for number, target in _links(markdown):
                where = f"{name}:{number}"
                with self.subTest(file=str(name), line=number, target=target):
                    file_part, _, anchor = target.partition("#")
                    if not file_part:  # a section of the same page
                        self.assertIn(anchor, _anchors(markdown), f"{where}: no section #{anchor}")
                    elif _is_external(target):
                        found = _target_file(target)
                        if found:
                            self._check_file_and_section(where, *found)
                    else:
                        self._check_file_and_section(where, path.parent / file_part, anchor)

    def test_file_links_use_head(self):
        """Links to files of the repository use the branch name HEAD (the default branch), not a branch name.

        A link to .../blob/gen-peramb/... would break if the default branch were renamed, and a link to another
        branch would not be checked by test_links_resolve. A link to a commit (a hexadecimal SHA) is a deliberate
        pointer to an old version, and is allowed.
        """
        for path in DOCUMENTS:
            for number, target in _links(_read(path)):
                match = ANY_REPO_FILE_LINK.match(target)
                if match:
                    with self.subTest(file=str(path.relative_to(ROOT)), line=number, target=target):
                        self.assertTrue(
                            match.group(1) == BRANCH or re.fullmatch(r"[0-9a-f]{7,40}", match.group(1)),
                            f"{path.relative_to(ROOT)}:{number}: write /blob/{BRANCH}/ (or a commit SHA)",
                        )

    def test_wiki_pages_use_full_addresses(self):
        """In wiki/, every link is a full address, or a #section of the same page.

        The wiki is a separate git repository, in which a relative path such as ../README.md would point nowhere,
        and a bare page name such as Output-files would depend on the address of the page it is written on.
        """
        for path in WIKI_FILES:
            for number, target in _links(_read(path)):
                with self.subTest(file=path.name, line=number, target=target):
                    self.assertTrue(
                        _is_external(target) or target.startswith("#"),
                        f"wiki/{path.name}:{number}: write the full address instead of {target!r}",
                    )

    def test_no_wiki_link_syntax_outside_code(self):
        """In wiki/, "[[" is written only in code: GitHub's wiki reads [[Name]] in the text as a link to a page."""
        for path in WIKI_FILES:
            for number, line in enumerate(_prose(_read(path)).split("\n"), start=1):
                with self.subTest(file=path.name, line=number):
                    self.assertNotIn(
                        "[[", _without_inline_code(line), f"wiki/{path.name}:{number}: write [[...]] in `code`"
                    )

    def test_other_documents_link_to_the_wiki(self):
        """The README and the other Markdown files link to the documentation by the addresses of the wiki pages.

        A relative link to wiki/<Page>.md would show the raw file in the repository, without the sidebar, and its
        links would leave the version of the repository being read. The folder wiki/ itself may be linked, as the
        source of the pages.
        """
        for path in OTHER_DOCUMENTS:
            for number, target in _links(_read(path)):
                file_part = target.partition("#")[0]
                if _is_external(target) or not file_part:
                    continue
                resolved = (path.parent / file_part).resolve()
                with self.subTest(file=str(path.relative_to(ROOT)), line=number, target=target):
                    self.assertFalse(
                        resolved.parent == WIKI and resolved.suffix == ".md",
                        f"{path.relative_to(ROOT)}:{number}: link the page by its address, {WIKI_URL}/{resolved.stem}",
                    )

    def test_code_references_to_the_wiki_exist(self):
        """Every wiki/<page>.md (and #section), and every address of a wiki page, named in a file of the repository
        exists.

        Docstrings, comments and messages of the code point readers to the documentation, e.g.
        "see wiki/Output-files.md#file-ids"; the workflows give the address of the wiki. Markdown files are left out
        (their links are checked above), and so is this test file.
        """
        # A path wiki/<page>.md that is not part of a longer path (the look-behind) or of a wiki address.
        reference = re.compile(r"(?<![\w/.\-])wiki/([\w\-]+\.md)(?:#([\w\-]+))?")
        for path in _tracked_files():
            if path.suffix == ".md" or path == Path(__file__).resolve():
                continue
            for number, line in enumerate(path.read_bytes().decode("latin-1").split("\n"), start=1):
                where = f"{path.relative_to(ROOT)}:{number}"
                found = [(WIKI / page, anchor) for page, anchor in reference.findall(line)]
                found += [(WIKI / f"{page or 'Home'}.md", anchor) for page, anchor in WIKI_LINK.findall(line)]
                for page, anchor in found:
                    with self.subTest(where=where, page=page.name):
                        self.assertTrue(page.is_file(), f"{where}: wiki/{page.name} does not exist")
                        if anchor:
                            self.assertIn(
                                anchor, _anchors(_read(page)), f"{where}: wiki/{page.name} has no section #{anchor}"
                            )


def _tracked_files() -> list:
    """The text files of the repository: those under version control, and the new ones git does not ignore.

    git ls-files --cached lists the files under version control, and --others --exclude-standard the files that are
    not yet but would be (not ignored by .gitignore), so a new page or source file is checked before its first
    commit. Without git (e.g. a copy of the files), fall back to every file on disk outside .git.
    """
    suffixes = {".h", ".cc", ".py", ".sh", ".yaml", ".yml", ".md", ".txt", ".xml", ".cff", ".toml", ".ini"}
    try:
        command = ["git", "-C", str(ROOT), "ls-files", "--cached", "--others", "--exclude-standard"]
        out = subprocess.run(command, capture_output=True, text=True, check=True)
        paths = [ROOT / line for line in out.stdout.splitlines()]
    except (subprocess.CalledProcessError, FileNotFoundError):
        paths = [p for p in ROOT.rglob("*") if ".git" not in p.relative_to(ROOT).parts]
    return [p for p in paths if p.is_file() and (p.suffix in suffixes or p.name in (".gitignore", "CMakeLists.txt"))]


# ---------------------------------------------------------------------------
# Paths named in the text
# ---------------------------------------------------------------------------


def _path_words(span: str) -> list:
    """The words of an inline code span that are paths of the repository, e.g. `source/tier3_io/hdf5_handler.h`.

    A word counts if it starts with one of PATH_PREFIXES. Trailing punctuation is dropped, and words with a
    placeholder (<name>, {cfg}, *, …) are skipped.
    """
    words = []
    for word in span.split():
        word = word.rstrip(".,;:)")
        if word.startswith("./"):
            word = word[2:]
        if word.startswith(PATH_PREFIXES) and not PLACEHOLDER_CHARS & set(word):
            words.append(word)
    return words


class PathsTest(unittest.TestCase):
    """Paths of the repository named in the documentation exist."""

    def test_paths_exist(self):
        """Every path of the repository written in inline code exists (paths inside a build folder excepted).

        This catches, for example, a page that still names a source file in its old folder after a move.
        """
        for path in DOCUMENTS:
            for span in _inline_code(_prose(_read(path))):
                for word in _path_words(span):
                    if GENERATED_PARTS & set(Path(word).parts):
                        continue
                    with self.subTest(file=path.name, path=word):
                        self.assertTrue((ROOT / word).exists(), f"{path.name}: `{word}` does not exist")


# ---------------------------------------------------------------------------
# Formulas (the same rules as for the wikis of h4lat and distillation_workspace)
# ---------------------------------------------------------------------------

# Macros that GitHub's math renderer refuses: it then shows "The following macros are not allowed: ..." instead of
# the formula. GitHub does not publish its list; \operatorname is confirmed (write \mathrm{Tr}), the others are
# reported as refused or unsupported by other projects. \slashed is not a MathJax macro at all.
GITHUB_BLOCKED_MACROS = {
    "operatorname", "DeclareMathOperator", "newcommand", "renewcommand", "def", "href", "bm", "boldsymbol",
    "label", "ref", "eqref", "verb", "intertext", "mathds", "colorbox", "fcolorbox", "definecolor", "slashed",
    "require",
}  # fmt: skip


def _formulas(markdown: str) -> list:
    """The formulas of a page, as (line number, TeX, display) triples.

    Display formulas are the ```math blocks (the line number is that of the opening fence); inline formulas are
    the $`...`$ spans outside the fenced code blocks.
    """
    formulas, fence, start, block = [], None, 0, []
    for number, line in enumerate(markdown.split("\n"), start=1):
        opening = re.match(r"^[ \t>]*```(\w*)[ \t]*$", line)
        if fence is None and opening:
            fence, start, block = opening.group(1), number, []
        elif fence is not None and re.match(r"^[ \t>]*```[ \t]*$", line):
            if fence == "math":
                formulas.append((start, "\n".join(block), True))
            fence = None
        elif fence is not None:
            block.append(line)
        else:
            formulas += [(number, tex, False) for tex in re.findall(r"\$`(.+?)`\$", _without_code_spans(line))]
    return formulas


def _is_one_group(tex: str) -> bool:
    """Whether *tex* is a single {...} group, from its first to its last character (\\{ and \\} are not braces)."""
    depth = 0
    for i, char in enumerate(tex):
        if char not in "{}" or (i > 0 and tex[i - 1] == "\\"):
            continue
        depth += 1 if char == "{" else -1
        if depth == 0 and i < len(tex) - 1:
            return False  # the first group closes before the end, e.g. {a} + {b}
    return tex.startswith("{") and depth == 0


class FormulasTest(unittest.TestCase):
    """Formulas are written so that GitHub renders them, in the repository and in a wiki."""

    def test_delimiters_are_balanced(self):
        """Every fenced block is closed, and every inline formula $`...`$ opens and closes on one line.

        An unclosed delimiter raises no error on GitHub: the page just shows the raw LaTeX.
        """
        for path in DOCUMENTS:
            markdown = _read(path)
            with self.subTest(file=path.name):
                fences = re.findall(r"^[ \t>]*```", markdown, re.MULTILINE)
                self.assertEqual(len(fences) % 2, 0, f"{path.name}: a fenced block is not closed")
                for line in _prose(markdown).split("\n"):
                    text = _without_code_spans(line)
                    self.assertEqual(text.count("$`"), text.count("`$"), f"{path.name}: $`...`$ split: {line[:60]!r}")

    def test_no_macros_that_github_refuses(self):
        """No formula uses a macro of GITHUB_BLOCKED_MACROS."""
        for path in DOCUMENTS:
            for number, tex, _ in _formulas(_read(path)):
                blocked = set(re.findall(r"\\([A-Za-z]+)", tex)) & GITHUB_BLOCKED_MACROS
                with self.subTest(file=path.name, line=number):
                    self.assertFalse(blocked, f"{path.name}:{number}: GitHub refuses {sorted(blocked)} in {tex!r}")

    def test_inline_math_is_braced(self):
        """Every inline formula is one braced group, $`{...}`$, so that it is never split over two lines.

        GitHub renders math with MathJax, which lets the browser break an inline formula at its top-level
        operators (=, +, ...) when the line is full, e.g. in a narrow table cell; a braced group cannot be broken.
        """
        for path in DOCUMENTS:
            for number, tex, display in _formulas(_read(path)):
                if not display:
                    with self.subTest(file=path.name, line=number):
                        self.assertTrue(_is_one_group(tex), f"{path.name}:{number}: write $`{{{tex}}}`$")

    def test_math_is_placed_where_github_renders_it(self):
        """No ```math block in a list or a quote, no formula in bold text, no "|" in a formula of a table row."""
        for path in DOCUMENTS:
            for number, line in enumerate(_read(path).split("\n"), start=1):
                with self.subTest(file=path.name, line=number):
                    self.assertIsNone(
                        re.match(r"^([ \t]+|[ \t]*>[ \t>]*)```math", line), f"{path.name}:{number}: math in a list"
                    )
                    for bold in re.findall(r"\*\*(.+?)\*\*", line):
                        self.assertNotIn("$`", bold, f"{path.name}:{number}: formula in bold text")
                    if line.lstrip().startswith("|"):
                        for tex in re.findall(r"\$`(.+?)`\$", _without_code_spans(line)):
                            self.assertNotIn("|", tex, f"{path.name}:{number}: '|' in a formula of a table")


if __name__ == "__main__":
    unittest.main()
