*This page is still to be written.* It will describe every task, the XML tags it reads, and their defaults.

The XML syntax that quda_laph accepts is stricter than standard XML: no attributes, no entities, and line breaks inside a value are deleted rather than read as blanks. The rules are listed on the page [xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler#the-xml-that-quda_laph-accepts).

The tag `<LatticeLayoutInfo>`, which gives the extents of the lattice, is described on the page
[layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#input), and `<CPUPrecision>`, the precision of the
fields on the host, on [latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field#precision).

The tag `<FileListInfo>`, which names the files of the perambulators and of the generalized perambulators, is
described on the page [filelist_info](https://github.com/Tag-E/quda_laph/wiki/filelist_info#input), and the files
that each task writes on [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#the-files).
