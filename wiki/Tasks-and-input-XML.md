*This page is still being written.* It will describe every task, the XML tags it reads, and their defaults. The
blocks of parameters that several tasks share are listed [below](#the-common-info-blocks).

The XML syntax that quda_laph accepts is stricter than standard XML: no attributes, no entities, and line breaks
inside a value are deleted rather than read as blanks. The rules are listed on the page
[xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler#the-xml-that-quda_laph-accepts).

The tag `<LatticeLayoutInfo>`, which gives the extents of the lattice, is described on the page
[layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#input), and `<QudaInfo>`, the precisions of the host
and of the GPU, on [quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info#input) (what the host precision
means for the fields: [latt_field](https://github.com/Tag-E/quda_laph/wiki/latt_field#precision)).

The tag `<FileListInfo>`, which names the files of the perambulators and of the generalized perambulators, is
described on the page [filelist_info](https://github.com/Tag-E/quda_laph/wiki/filelist_info#input), and the files
that each task writes on [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#the-files).

## Blocks read by the handlers of tier 5

Until the tasks are described here, these blocks are documented with the handlers that read them:

| Block or tag | Task | Read by | Page |
| --- | --- | --- | --- |
| `<ComputationSet>` | `LAPH_QUARK_PERAMBULATORS` | `PerambulatorHandler::setComputationSet` | [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#input) |
| `<ComputationSet>` | `LAPH_GENER_PERAMBULATORS` | `GenPerambulatorHandler::setComputationSet` | [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#input-1) |
| `<TestingMode>` and the selection tags | the two computing perambulator tasks | the task, then the handlers | [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#the-full-set-and-testing-mode) |
| `<CheckSet>` | `LAPH_CHECK_PERAMBULATORS` | `PerambulatorHandler::setChecks` | [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#check-and-merge) |
| `<PerambulatorFileListInfo>` | `LAPH_GENER_PERAMBULATORS` | the task | [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#the-ordinary-perambulators-computed-alongside) |
| `<LaphEigenvaluesFileName>` | `SMEAR_QUARK_FIELD` | the task, then `QuarkSmearingHandler` | [quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigenvalue-file-this-fork) |
| `<SmearedGaugeFileName>`, `<SmearedQuarkFileStub>` | the smearing and perambulator tasks | the task, then the handlers | [gluon_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/gluon_smearing_handler), [quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigenvector-files) |

## The common info blocks

Each block below is read by a class, of [tier 4](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata)
except `<LatticeLayoutInfo>` and `<FileListInfo>`, whose page lists the tags, the defaults, the checks and the error
messages in its section *Input*. Where a block must sit matters: most classes look only at the element they are given
and its children.

| Block | Read by | Where it must be | Tags, defaults, checks |
| --- | --- | --- | --- |
| `<LatticeLayoutInfo>` | the main program | a child of the root `<QudaLaph>`; required | [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#input) |
| `<QudaInfo>` | the main program | a child of the root; optional | [quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info#input) |
| `<GaugeConfigurationInfo>` | every task | a direct child of `<Task>` (smearing tasks) or of `<QuarkPerambulatorInfo>` (perambulator tasks) | [gauge_configuration_info](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info#input) |
| `<GluonStoutSmearingInfo>` | every task | the same | [field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info#input) |
| `<QuarkLaphSmearingInfo>` | `SMEAR_QUARK_FIELD` and the perambulator tasks | the same | [field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info#input) |
| `<LaphEigenSolverInfo>` | `SMEAR_QUARK_FIELD` | a direct child of `<Task>` | [laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info#input) |
| `<QuarkActionInfo>` | the perambulator tasks | anywhere inside `<QuarkPerambulatorInfo>`, once | [quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#input) |
| `<InverterInfo>` | `LAPH_QUARK_PERAMBULATORS`, `LAPH_GENER_PERAMBULATORS` | anywhere inside `<QuarkPerambulatorInfo>`, once | [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info#input) |
| `<FileListInfo>` | the perambulator tasks | inside `<QuarkPerambulatorInfo>`; in `LAPH_GENER_PERAMBULATORS`, one as a direct child (its own files) and one inside `<PerambulatorFileListInfo>` (the ordinary perambulators) | [filelist_info](https://github.com/Tag-E/quda_laph/wiki/filelist_info#input) |

The perambulator tasks are `LAPH_QUARK_PERAMBULATORS`, `LAPH_GENER_PERAMBULATORS`, `LAPH_CHECK_PERAMBULATORS` and
`LAPH_MERGE_PERAMBULATORS`. The blocks `<LaphNoiseInfo>` and `<LaphDilutionScheme>` of stochastic LapH have classes
([laph_noise_info](https://github.com/Tag-E/quda_laph/wiki/laph_noise_info),
[dilution_scheme_info](https://github.com/Tag-E/quda_laph/wiki/dilution_scheme_info)) but no task reads them.

Two rules hold for the blocks of tier 4: a required tag that is missing or given twice stops the task with
`seek unique of tag X failed: none or plural`, while an optional tag given twice is in most cases ignored without a
message (the exceptions are on the pages); and the reals that go into the headers of the output files should have at
most 12 significant digits ([Tier 4](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata#conventions)).
