**[Tier 1: Infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-1-Infrastructure)** · files: [`source/tier1_infrastructure/xml_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/xml_handler.h), [`source/tier1_infrastructure/xml_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier1_infrastructure/xml_handler.cc)

> **Origin:** upstream code by Colin Morningstar. This fork has only added comments to it ([details](#origin)).

The XML parser and writer of quda_laph. It reads the input file and, through the Info classes, every tag of it; it
writes the XML headers of the output files and the echo of the input. It is a small, self-contained implementation,
not a general XML library: it accepts a subset of XML, described in the first section below, which is what anyone
who writes an input file needs to know.

## Overview

The module defines two classes and a set of free functions. Unlike the rest of the code, they are in the global
namespace, not in `LaphEnv`.

- An `XMLDoc` holds a document as a tree of nodes, in the manner of the W3C Document Object Model (DOM). A node is
  either an *element*, with a tag name and child nodes, or a *text* node. The text of an element is a child node of
  its own: in `<Year>2005</Year>` the element `Year` has one child, the text node `2005`.
- An `XMLHandler` is a cursor on a document, like the position in a file: the *current node*. Its members move the
  cursor (`seek_...`), read the node under it (`get_...`) and add nodes next to it (`put_...`). A handler also has a
  *root*, the node from which its searches start, which can be a node inside the document: the handler then sees
  only that subtree. Several handlers can share one document, so copying a handler is cheap.
- The free functions read typed values (`xmlread` and its variants), check the structure of the input
  (`xml_tag_count`, `xml_tag_assert`), convert between strings and numbers, and compare two documents.

## The XML that quda_laph accepts

- **One root element.** Only blanks and comments may surround it. The root of the input file is `<QudaLaph>`.
- **An optional declaration**, `<?xml version="1.0" encoding="UTF-8"?>`, only at the very first character of the
  document. The version must be `1.0`; the encoding, if given, `UTF-8`, `UTF-16` or `ISO-8859-1`; `standalone`, if
  given, `yes` or `no`; in this order.
- **Tag names** are case-sensitive. They start with a letter or `_`, continue with letters, digits, `_`, `-`, `.`
  or `!`, and must not start with `xml` in any mix of capitals (`<XMLFile>` is refused).
- **No attributes.** `<Tag key="value">` is refused: the information goes into child tags. (The author's view,
  quoted from the header: "Attributes are superfluous, in my opinion.")
- **Comments**, `<!-- ... -->`, may stand anywhere outside a tag and may contain tags, so a block of the input can
  be commented out. They must not contain `--`.
- **Not supported:** CDATA sections, `DOCTYPE`, processing instructions other than the declaration, and entity
  references: `&lt;` stays the four characters `&lt;`. The characters `<` and `>` cannot appear in a text.
- **Empty elements:** `<Tag/>`, `<Tag></Tag>` and `<Tag>   </Tag>` are the same element, without text. Flags such as
  `<EchoXML/>` are written this way; reading a value from such a tag fails.
- **Line breaks, tabs and carriage returns inside a text are deleted, not replaced by a blank.** The blanks at both
  ends of a text are removed too. Moreover, a document read from a file has its lines joined without the line break.
  A list of values written over two lines therefore needs blanks at the start of the second line:

  ```xml
  <InsertionTimes>2 4 6
  8 10</InsertionTimes>
  ```

  reads as `2 4 68 10`, while

  ```xml
  <InsertionTimes>2 4 6
     8 10</InsertionTimes>
  ```

  reads as `2 4 6 8 10`. Never separate values with a tab alone.
- **Mixed content**, text and elements side by side in one element, is accepted, but a value can be read only from
  an element whose whole content is one text.

A document that breaks these rules is a fatal error: the program stops with the message
`Serious XML document error: fatal  Invalid XML`, which does not say where the error is. A standard checker such as
`xmllint --noout input.xml` (from libxml2) gives the line of a syntax error; it accepts standard XML, though, so the
rules above (no attributes, no entities, line breaks in values) must still be checked by eye.

## Classes and functions

### Creating a handler

| Constructor or member | What it does |
| --- | --- |
| `XMLHandler()` | An empty handler, with no document. |
| `XMLHandler(const std::string& tag, const std::string& text="")` | A new document with one root element, `<tag>text</tag>` (the text trimmed). An invalid tag name is a fatal error. |
| `set(tag, text)`, `set_root(tag, text)` | The same, for an existing handler (its previous document is released). |
| `set_from_string(const std::string& xml)` | Parses `xml` into a new document. Invalid XML is a fatal error. |
| `set_from_file(const std::string& name)` | Rank 0 reads the file and sends its content to all ranks, then each rank parses it. Collective. If the file cannot be opened, prints `XML document file error: ...` and leaves the handler empty (`fail()` true): the caller must check. Invalid XML is a fatal error. |
| `XMLHandler(const XMLHandler& h, copymode mode=subtree_pointer)`, `set(h, mode)` | A handler on the same document, or on a copy of it; see the table below. |
| `operator=` | Shares the document of the right-hand side, with its root and current node (like `pointer`). |
| `XMLHandler(const XMLHandler& h, "Tag")`, `XMLHandler(const XMLHandler& h, std::string tag, bool seek_to_child_only=true)` | A handler on the same document, rooted at the unique element `<Tag>`. **Where it is searched depends on the type of the argument**: see [below](#the-two-subtree-constructors). Throws if the tag is absent or not unique. |
| `clear()` | Releases the document (deleted with its last handler). |

The copy modes:

| `mode` | Root of the new handler | Current node | Data |
| --- | --- | --- | --- |
| `subtree_pointer` (default) | the current node of `h` | the same | shared with `h` |
| `subtree_copy` | the current node of `h` | the same | a new, deep copy of that subtree |
| `pointer` | the root of `h` | the current node of `h` | shared with `h` |
| `copy` | the root of `h` | that root | a new, deep copy of the whole document |

A new handler takes the exception setting of `h`. Changes made through a handler that shares its data are seen by
all the others.

#### The two subtree constructors

`XMLHandler sub(h, "Tag")` and `XMLHandler sub(h, std::string("Tag"))` look alike but search different parts of the
document. A string literal such as `"Tag"` is a `const char*`, and C++ picks the overload that takes exactly that
type:

| Call | Overload | Searches for `<Tag>` in |
| --- | --- | --- |
| `XMLHandler sub(h, "Tag")` | `const char*` | the root of `h` and all its descendants |
| `XMLHandler sub(h, tagname)` (a `std::string`) | `std::string`, third argument `true` | the root of `h` and its children only |
| `XMLHandler sub(h, tagname, false)` | `std::string` | the root of `h` and all its descendants |

Most calls in the code pass a literal, such as `XMLHandler xmlg(xml_in, "GaugeConfigurationInfo")` in the Info
classes, and therefore search deep: the tag may sit anywhere below, but must be unique there. Both overloads start
from the *root* of `h`, not from its current node.

### Moving the cursor

When a seek fails, the cursor points nowhere (`fail()` true), and an exception is thrown if the handler's exceptions
are on (see [below](#exceptions)). The searches by tag name skip text nodes.

| Member | Moves the cursor to | Searches | Fails if |
| --- | --- | --- | --- |
| `seek_root()` | the root of the handler | | there is no document |
| `seek_first_child()` | the first child of the current node (element or text) | | it has no child |
| `seek_next_sibling()` | the next node at the same level | | at the root, or at the last node |
| `seek_parent()` | the parent of the current node | | at the root |
| `seek_next_node()` | the next node in document order (children first, then siblings, then up) | | at the end of the root's subtree |
| `seek_next(tag)` | the next element `<tag>` in document order | from the current node | there is none |
| `seek_child(tag)` | the unique element `<tag>` | the children of the current node | none or several |
| `seek_unique(tag)` | the unique element `<tag>` | the root and all its descendants | none or several |
| `seek_unique_to_child(tag)` | the unique element `<tag>` | the root and its children | none or several |
| `seek_unique_child(tag)` | the unique element `<tag>` | the children of the root | none or several |

### Finding and counting

| Member | Returns | Searches |
| --- | --- | --- |
| `find(tag)`, `find(list of tags)` | a `std::list` of handlers, one rooted at each matching element | the root and all its descendants |
| `count(tag)` | the number of elements `<tag>` | the root and all its descendants |
| `find_among_children(tag)`, `find_among_children(list)` | as `find` | the children of the current node |
| `count_among_children(tag)` | as `count` | the children of the current node |
| `count_to_among_children(tag)` | as `count` | the current node and its children |
| `query_unique_to_among_children(tag)` | true if there is one, false if none; throws if several | the current node and its children |
| `count_children()` | the number of children, text nodes included | the current node |

### Reading the current node

| Member | Returns |
| --- | --- |
| `good()`, `fail()`, `empty()` | whether the cursor points to a node; whether there is no document |
| `get_node_name()` | the tag name of an element, `#text` for a text node |
| `get_tag_name()` | the tag name of an element |
| `get_node_value()` | the text of a text node |
| `get_text_content()` | the text of a *simple* element, one whose only child is a text node |
| `is_text_valued()`, `is_simple_element()`, `is_empty_tag()` | the kind of node |

Where a `get_...` member has nothing to return (no node, or not the right kind), it returns an empty string if the
exceptions are off, and throws `std::invalid_argument("err")` if they are on.

### Building and editing

| Member | What it does |
| --- | --- |
| `put_child(const XMLHandler& h)`, `put_child(tag)`, `put_child(tag, text)`, `put_child_text_node(text)` | Appends a node as the last child of the current node; the cursor does not move. `put_child(h)` copies the whole tree of `h` from its root. |
| `put_sibling(...)`, the same four forms | Inserts a node right after the current node, and moves the cursor to it. Fails at the root. |
| `set_text_content(text)` | Changes the text of the current node, which must be a text node. |
| `rename_tag(name)` | Renames the current element. |
| `erase_current_element()`, `erase_text_node()` | Removes the current node and its subtree; the cursor moves to the parent. |

Texts are trimmed as in parsing; an empty text gives an element without text. A failure throws
`std::invalid_argument` **and detaches the handler from its document** (`clear()`), whatever the exception setting.

### Writing out

| Member | Gives |
| --- | --- |
| `output(int indent=0)` | The document from the root, one element per line, indented by three blanks per level (simple elements on one line), preceded by the declaration if there is one. A negative `indent` writes everything on one line. `operator<<` writes `output()`. |
| `str()` | The document on one line, followed by a newline: the form stored in file headers. |
| `output_current(int indent=0)` | As `output`, from the current node. |

### Exceptions

A handler created from a tag name, from a string, from a file or empty has its exceptions *off*: a failed seek just
leaves it in the `fail()` state. `set_exceptions_on()`, `set_exceptions_off()`, `set_exceptions(bool)` and
`get_exceptions()` change and read the setting. `xmlread` and its variants (next section) turn the exceptions on
for the time of their own search, so they always report a missing tag; `xml_child_assert` does not (see
[Checking the structure](#checking-the-structure)).

### Reading values

These free functions read the text of a tag and convert it to the type of `val`:

| Function | Looks for `<tag>` in | Tag absent | Several tags | Value invalid or empty |
| --- | --- | --- | --- | --- |
| `xmlread(xml, tag, val)`, `xmlread(xml, tag, val, callingClass)` | the current node of `xml` and its children | throws | throws | throws |
| `xmlreadif(xml, tag, val)`, `xmlreadif(xml, tag, val, callingClass)` | the same | returns false | returns false | throws |
| `xmlread_deep(xml, tag, val, callingClass)` | the current node and all its descendants | throws | throws | throws |
| `xmlreadif_deep(xml, tag, val)`, `xmlreadif_deep(xml, tag, val, callingClass)` | despite its name, the current node and its children, like `xmlreadif` | returns false | returns false | throws |

`xmlreadif` is the way to read an optional tag: the variable keeps its default if the tag is absent, but a tag that
is present must be valid. The argument `callingClass` does not appear in any message.

The types of `val`: `std::string` (the text, trimmed), `int`, `unsigned int`, `short`, `unsigned short`, `long`,
`unsigned long`, `float`, `double`, `bool` (only `true` or `false`), `std::complex<double>` (written `(1.5,-2)`, or
`3` for a real number), and `std::vector` of the integer, real and `bool` types, the values separated by blanks. A
number followed by other characters (`12a`) is refused. An empty element throws an exception whose message is only
`err`: the main program then reports `Error on Task N: err`.

### Checking the structure

| Function | What it does |
| --- | --- |
| `xml_tag_count(xml, tag)` | The number of elements `<tag>` in the current node of `xml` and its children (the same as `xml_tag_count_to_among_children`). `xml_tag_count_deep` counts in the root and all its descendants, `xml_tag_count_among_children` in the children of the current node. |
| `xml_tag_assert(xml, tag)`, `xml_tag_assert(xml, tag, infoname)` | Throws (through `xmlreadfail`) unless there is exactly one `<tag>` in the current node and its children; then moves the cursor of `xml` to it, searching from the root, where it must be unique too. |
| `xml_child_assert(xml, tag, infoname)`, `xml_child_assert(xml, tag)` | Moves the cursor to the unique child `<tag>` of the current node. It reports an error only if the exceptions of `xml` are on; otherwise it leaves `xml` in the `fail()` state. |
| `xml_root_assert(xml, tag)`, `xml_root_assert(xml, tag, infoname)` | Throws unless the root of `xml` is `<tag>`. |
| `xml_either_tag_assert(xml, tag1, tag2)` | Moves the cursor to the unique `<tag1>`, or else to the unique `<tag2>`; throws if neither. |
| `xmlreadfail(xml, infoname, message)` | Throws `std::invalid_argument` with `message`, then `*****ERROR**** infoname constructor failed on XML content:` and the XML of the current node. The Info classes use it to report invalid input. |
| `assertEqual(a, b, callingClass)` | Calls `a.checkEqual(b)`; if that throws, prints the message on standard error and calls `exit(1)`. |

### Conversions and string tidying

| Function | What it does |
| --- | --- |
| `extract_from_string(s, val)` | Converts the string `s` as `xmlread` does (same types); throws `std::runtime_error` if it cannot (`Error: Failed to convert string: ...`). |
| `make_string(x)` | Writes a number with 12 significant digits, a `bool` as `true` or `false`, a complex number as `(re,im)`, a vector as its elements separated by blanks. |
| `scientific_to_string(x)` | Writes a `float` or a `double` in scientific notation, with 10 or 18 digits after the decimal point. |
| `int_to_string(i)` | Writes an integer. |
| `tidyString(s)` | Removes tabs, newlines and carriage returns, then the blanks at both ends. |
| `tidyFileName(s)` | `tidyString`, then keeps only the part after the last `/`. |
| `tidyName(s)` | Removes the blanks at both ends; returns an empty string if a character is not a letter, a digit, `_`, `.`, `/`, `(`, `)` or `-`. |

`make_string` loses digits beyond the twelfth: a parameter written into an XML header and read back can differ from
the original in the last digits.

### Comparing documents

`xmlContentIsEqual(doc1, doc2, tol=1e-6)` (for two strings or two handlers),
`XMLHandler::IsEqualContent(other, tol=1e-4)` and `headerMatch(doc1, doc2, tol=1e-6)` (identical strings, or else
`xmlContentIsEqual`) compare the content of two documents, not their text:

- the order of the children of an element does not matter;
- texts are compared token by token (tokens are separated by blanks): two integers must be equal; two other numbers
  are converted to single precision and are equal if $`{|a-b| \le \mathrm{tol} \cdot |a+b|/2}`$, so `1` and `1.0` are
  equal; other tokens must be identical.

## Usage

The main program, [`source/tier6_tasks/quda_laph.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier6_tasks/quda_laph.cc),
reads the input file and walks through the children of the root:

```cpp
XMLHandler xml_in;
xml_in.set_from_file(inputxmlfile);
if (xml_in.fail()){
   errorLaph("  Unable to read/parse XML content in input file ... exiting...");}
if (xml_in.get_node_name()!="QudaLaph"){
   errorLaph("  Root tag of input XML must be named \"QudaLaph\" ... exiting...");}
...
xml_in.seek_first_child();
while (xml_in.good()){
   if (xml_in.get_node_name()=="Task") ntasks++;
   ...
   xml_in.seek_next_sibling();}
```

An Info class reads its tags, here `GaugeConfigurationInfo` in
[`source/tier4_info/gauge_configuration_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/gauge_configuration_info.cc):

```cpp
xml_tag_assert(xml_in, "GaugeConfigurationInfo");          // exactly one, or an exception
XMLHandler xmlg(xml_in, "GaugeConfigurationInfo");         // a handler rooted at that tag
xmlread(xmlg, "EnsembleName", ensemble_name, "GaugeConfigurationInfo");    // required
mc_chain_num = 0;                                                          // the default...
xmlreadif(xmlg, "MarkovChainNumber", mc_chain_num, "GaugeConfigurationInfo");  // ...unless given
```

and writes them back, for the headers of the files it produces:

```cpp
xmlout.set_root("GaugeConfigurationInfo");
xmlout.put_child("EnsembleName", ensemble_name);
xmlout.put_child("ConfigNumber", make_string(config_num));
```

The I/O classes of tier 3 store `str()` of such a handler in the header of every file, and parse it back with
`set_from_string` when the file is read.

## Notes

- **Searches start from different nodes.** `seek_unique...`, `find`, `count` and the subtree constructors start
  from the *root* of the handler; `seek_child`, the `..._among_children` members, `count_children`, `xmlread` and
  `xml_tag_count` from its *current node*. In a handler just created the two are the same node, which is the usual
  case in the code.
- **Check `good()` before copying.** Copying a handler whose cursor points nowhere (after a failed seek with the
  exceptions off) dereferences a null pointer and crashes the program.
- **Errors say little.** Invalid XML gives `Invalid XML`, without a line number; an empty tag read as a value gives
  `err`. With `<EchoXML/>` in the input, the main program prints the XML of each task before running it, which
  shows where it stopped; then look for an empty tag in that task.
- **Simplicity before speed.** Every search walks through the tree, and a copy in `subtree_copy` or `copy` mode
  copies every node. This is fast enough for input files and file headers, the only documents the code handles.
- **Unused or missing functions.** `xml_cerr` is declared in the header but defined nowhere: a call would compile
  and then fail to link. Not used by the rest of the code: `xmlread_deep`, `xmlreadif_deep`, `xml_tag_count_deep`,
  `xml_tag_count_among_children`, `xml_root_assert`, `xml_either_tag_assert`, `assertEqual`,
  `xmlContentIsEqual`, `headerMatch`, `tidyName` and `scientific_to_string`; the headers of the files are compared
  through the `checkEqual` members of the Info classes instead. `assertEqual` would end only the rank that calls it
  (`exit(1)`), not the whole parallel job.
- **Upstream comments that the code has outgrown.** The boxed banner of the header shows a constructor
  `XMLHandler xmlh5(xmlh2,false,true)` and a function `xmlreadchild`, neither of which exists any more. The comment
  above `tidyName` in the `.cc` file allows a backslash, while the code allows `/`, `(`, `)` and `-`. The name
  `xmlreadif_deep` dates from before January 2025, when upstream made the searches shallow by default (commit
  [3dbf5bd](https://github.com/cosmon-collaboration/quda_laph/commit/3dbf5bd)).

## Origin

- **Author.** Colin Morningstar wrote this module for
  [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph). All its upstream commits are
  his, from July 2024 to April 2025. The two boxed banners of the header, an introduction to XML and to the
  handler, are his as well.
- **Changes in this fork: comments only.** The fork added the Doxygen docstrings and some one-line comments, in
  commit [5f0dd5d](https://github.com/Tag-E/quda_laph/commit/5f0dd5d) (whose message says that the docstrings were
  generated with AI), and corrected some of them later; the move of the sources into tier folders,
  [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the paths of the `#include` lines.
- **How this was checked.** With the comments removed (`g++ -fpreprocessed -E`) and the include paths written the
  same way, both files are identical to those of upstream's `develop` branch at commit
  [`e74c74b`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b), on which this fork is based:
  [`xml_handler.h`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/xml_handler.h),
  [`xml_handler.cc`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/source/xml_handler.cc). The
  behaviour described on this page, from the accepted syntax to the search scopes, was checked with a test program
  built on these two files.
