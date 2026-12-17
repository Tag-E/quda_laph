The input file of quda_laph lists the tasks to run, in order, with their parameters. This page describes every task:
what it does, an example input, and every tag it reads, with its place, its default, the accepted values and the
errors. The structure of the file around the tasks (`<QudaLaph>`, `<LatticeLayoutInfo>`, `<QudaInfo>`,
`<Verbosity>`, `<EchoXML/>`) and the command line are on [Running](https://github.com/Tag-E/quda_laph/wiki/Running);
the files the tasks write on [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files).

| Task | What it does | Needs | Writes |
| --- | --- | --- | --- |
| [`SMEAR_GAUGE_FIELD`](#smear_gauge_field) | stout-smears the gauge field | the gauge configuration | the smeared field: memory, optionally a file |
| [`SMEAR_QUARK_FIELD`](#smear_quark_field) | computes the LapH eigenvectors | the smeared field (memory or file) | the eigenvectors: memory, optionally files; the eigenvalues, optionally (this fork) |
| [`LAPH_QUARK_PERAMBULATORS`](#laph_quark_perambulators) | computes the perambulators | the eigenvectors (memory or files) | perambulator files |
| [`LAPH_GENER_PERAMBULATORS`](#laph_gener_perambulators) | computes the generalized perambulators (this fork) | the eigenvectors (memory or files) | generalized and ordinary perambulator files |
| [`LAPH_CHECK_PERAMBULATORS`](#laph_check_perambulators) | checks perambulator files | the files | check logs |
| [`LAPH_MERGE_PERAMBULATORS`](#laph_merge_perambulators) | merges perambulator file lists | the files | perambulator files |

The code of the tasks is described on the pages of [tier 6](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver),
the computations on those of [tier 5](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers). The examples of
this page were run, with smaller extents and file paths of a test folder, through the program built on a computer
without GPU, with QUDA replaced by stand-ins ([Tier 6](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver#origin)).
The four tasks that compute are also in one file, a template of a whole job to copy and fill in:
[`examples/input_template.xml`](https://github.com/Tag-E/quda_laph/blob/HEAD/examples/input_template.xml)
([Running](https://github.com/Tag-E/quda_laph/wiki/Running#the-input-file)).

## How the tasks read their input

The XML syntax that quda_laph accepts is stricter than standard XML: no attributes, no entities, and line breaks
inside a value are deleted rather than read as blanks
([xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler#the-xml-that-quda_laph-accepts)). Tag names and
values are case-sensitive; the exceptions are `<TestingMode>` and the few spellings of yes that `<UseMultiSrcInverter>`
accepts (any other value, even `true`, means no). Comments, `<!-- ... -->`, may stand anywhere, also around whole tasks.

**Where a tag must be.** Each tag is looked for in a given part of the input, which the tables below state:

| Wording in the tables | Meaning | Example |
| --- | --- | --- |
| a direct child of `<Task>` | one level below `<Task>`; deeper, it is not seen | `<Verbosity>`, `<TestingMode>`, the flags of the task |
| a direct child of `<QuarkPerambulatorInfo>` | one level below that block | `<SmearedQuarkFileStub>`, `<ExtraSolutionChecks/>` |
| anywhere inside `<X>`, exactly once | at any depth, and only once in the whole block | `<QuarkActionInfo>` in `<QuarkPerambulatorInfo>` |

A tag in the wrong place is in most cases ignored without a message: a flag has no effect, an optional file name is
not used. The required blocks that are searched at any depth give, if missing or repeated,
`seek unique of tag X failed: none or plural`.

**Flags count by their presence.** `<PrintEigenvalues/>`, `<ExtraSolutionChecks/>`, `<PrintCoefficients/>`,
`<ReportGflops/>`, `<VerboseOutput/>`, `<UpperSpinComponentsOnly/>` and `<CheckSolution/>` are on when the tag is
there, whatever it contains: `<ExtraSolutionChecks>no</ExtraSolutionChecks>` switches the checks on. Leave the tag out
to switch a flag off. `<TestingMode>` is the exception: it reads `true` or `false`
([below](#testing-mode)).

**Repeated and empty tags.** An optional tag read with `xmlreadif` (the file names, `<LogFileStub>`) is used only if it
appears exactly once: given twice, it is ignored without a message, so that, for example, no file is written. Some
tags refuse repetition with a message of their own; the tables say which. A value tag with no text (`<X/>`, `<X></X>`)
stops the run with the message `Error on Task N: err`, which does not name the tag: look for an empty tag in task N.

**Errors stop the run**, not only the task: the tasks after it do not run, and the exit status is 1
([Running](https://github.com/Tag-E/quda_laph/wiki/Running#errors-and-exit-status)). The messages quoted below appear
after `Error: ` (serial build) or `Error from rank R: ` (parallel build), and those that the main program catches after
`Error on Task N: `.

### File names

The blanks at both ends of every file name and stub are removed. For `<SmearedGaugeFileName>`,
`<SmearedQuarkFileStub>` and `<LaphEigenvaluesFileName>`, a name that starts with `NOM_` also counts as no name (a
convention kept from earlier versions: [utils](https://github.com/Tag-E/quda_laph/wiki/utils#files)); the
`<FileNameStub>` of a file list and `<LogFileStub>` are used as written. Relative names are relative to the working directory
of the run. No task overwrites a file of the smeared field or of the eigenvectors: an existing file makes the task
skip its work. The perambulators are HDF5 files, one per source time, named after the `<FileNameStub>`: the stub
with `{tsrc}` replaced by the source time, or with `_tsrc<t>` appended, and `.h5`
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#the-files)); `<MinFileNumber>` and
`<MaxFileNumber>` are ignored for them, with a notice. The generalized perambulator files are lists `stub.N`,
described on [filelist_info](https://github.com/Tag-E/quda_laph/wiki/filelist_info#input).

### Testing mode

By default the computing perambulator tasks compute the full set: all source eigenvectors and, for the generalized
perambulators, all insertion times between source and sink and all 16 Dirac matrices. A subset needs
`<TestingMode>true</TestingMode>`, a direct child of `<Task>`:

| Value | Effect |
| --- | --- |
| absent, `false`, `no`, `n`, `0` | off: selection tags are accepted only if they select the full set |
| `true`, `yes`, `y`, `1`, or empty (`<TestingMode/>`) | on: subsets allowed; a banner `TESTING MODE is ON` in the log |
| anything else, or the tag twice, or with child elements | an error: `LAPH_QUARK_PERAMBULATORS: invalid value 'off' in <TestingMode>: use true or false`, `... more than one <TestingMode> tag`, `... <TestingMode> must contain true or false` |

The value is case-insensitive. A `<TestingMode>` placed elsewhere (in `<ComputationSet>`, in
`<QuarkPerambulatorInfo>`) is not the flag. The selection rules are on
[perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#the-full-set-and-testing-mode).

## Sequences of tasks

The tasks of a run share what they keep in memory: the smeared field, the eigenvectors and the gauge field, in the
host memory ([HostGlobal](https://github.com/Tag-E/quda_laph/wiki/host_global)) and on the GPU. Each task takes its
inputs from memory first and from files second.

### One job for one configuration

The usual input computes everything for one gauge configuration in one run:

```xml
<QudaLaph>
   <LatticeLayoutInfo> ... </LatticeLayoutInfo>
   <QudaInfo> ... </QudaInfo>
   <Task> <Name>SMEAR_GAUGE_FIELD</Name> ... </Task>
   <Task> <Name>SMEAR_QUARK_FIELD</Name> ... <SmearedQuarkFileStub>S</SmearedQuarkFileStub> ... </Task>
   <Task> <Name>LAPH_GENER_PERAMBULATORS</Name>
      <QuarkPerambulatorInfo> ... <SmearedQuarkFileStub>S</SmearedQuarkFileStub> ... </QuarkPerambulatorInfo>
      ...
   </Task>
</QudaLaph>
```

The perambulator task finds the eigenvectors in memory. Giving it the same stub `S` costs nothing and makes the same
input work again in a later job ([below](#reusing-the-eigenvectors)). Put the configuration number into `S`: the
eigenvector file is read back without checking its configuration
([quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#notes)).

### Reusing the eigenvectors

Run the same input again (a later source time, or after a job was stopped by its time limit): `SMEAR_GAUGE_FIELD`
smears again (cheap), `SMEAR_QUARK_FIELD` finds the file of `S` and skips the eigensolve, and the perambulator task
reads the eigenvectors from the file of its stub. Without the stub in the perambulator task, it stops with
`Could not load the LapH eigenvectors--computation cannot continue`. The file gets its name only when it is complete: a
job killed while writing it leaves a hidden temporary file `.S.h5.tmp-<job id>`, which can be removed, and the next
run computes the eigenvectors again.

### Restarting and adding source times

Perambulator records already on file are not computed again (unless the file list is in overwrite mode): a stopped
run is completed by running the same input again, and new source times are added by appending `<Computation>` blocks.
A perambulator file holds what was computed up to its last checkpoint (after each source spin) and is always
readable. A binary file of generalized perambulators that was being written when a job was killed is incomplete and
stops the next run; remove it
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#complete-and-incomplete-files)). Jobs running at
the same time must not compute the same source time into the same file, and must not share the stub of generalized
perambulators: give each its own, and merge the ordinary perambulators afterwards with `LAPH_MERGE_PERAMBULATORS`
([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#repeated-and-concurrent-runs)).

### One configuration per run

**Do not put two gauge configurations into one run.** The GPU holds one gauge field, and a task loads the gauge field
only if none is there. A host test with QUDA replaced by stand-ins ran the job above for configuration 1 followed by
the same tasks for configuration 2:

- `SMEAR_GAUGE_FIELD` of configuration 2 found the field of configuration 1 still on the GPU (the perambulator task
  leaves it there) and smeared it;
- `SMEAR_QUARK_FIELD` of configuration 2 therefore computed its eigenvectors from the smeared field of configuration 1;
- the perambulator task of configuration 2 loaded configuration 2 (the eigensolve had freed the GPU), and combined its
  propagator with those eigenvectors.

Nothing in the log warns about it. Two perambulator tasks on two configurations, one after the other, solve both on
the first configuration's field. Run one configuration per job.

### Other sequences that fail

- **Two `SMEAR_QUARK_FIELD` in one run** on the same configuration: the second stops in QUDA's eigensolver, because
  the first freed the gauge field on the GPU (unless a task in between loaded it again, or the second skips the
  eigensolve because its files exist); it also needs `<SmearedGaugeFileName>`, since the first removed the smeared
  field from memory
  ([task_smear_quark_field](https://github.com/Tag-E/quda_laph/wiki/task_smear_quark_field#notes)). Compute all the
  eigenvectors a run needs in one task.
- **`SMEAR_QUARK_FIELD` without its smeared field**: the smeared field leaves memory after the eigensolve, and is not
  put there when `SMEAR_GAUGE_FIELD` finds its file already written. `SMEAR_QUARK_FIELD` then needs the same
  `<SmearedGaugeFileName>`, or stops with `Unable to get the smeared gauge field: cannot continue`.

## SMEAR_GAUGE_FIELD

Stout-smears the spatial links of the gauge configuration with QUDA, keeps the result in memory and, with
`<SmearedGaugeFileName>`, writes it to a file. Code:
[task_smear_gauge_field](https://github.com/Tag-E/quda_laph/wiki/task_smear_gauge_field).

```xml
<QudaLaph>
   <LatticeLayoutInfo>
      <XYZTExtents>24 24 24 48</XYZTExtents>
   </LatticeLayoutInfo>
   <Task>
      <Name>SMEAR_GAUGE_FIELD</Name>
      <GaugeConfigurationInfo>
         <EnsembleName>CLS_A653</EnsembleName>
         <FileFormat>CERN</FileFormat>
         <ConfigType>WilsonImproved</ConfigType>
         <FileName>/path/to/cfgs/A653r000n1</FileName>
         <ConfigNumber>1</ConfigNumber>
      </GaugeConfigurationInfo>
      <GluonStoutSmearingInfo>
         <LinkIterations>20</LinkIterations>
         <LinkStapleWeight>0.1</LinkStapleWeight>
      </GluonStoutSmearingInfo>
      <SmearedGaugeFileName>/path/to/out/smeared_gauge_n1</SmearedGaugeFileName>
   </Task>
</QudaLaph>
```

| Tag | Where | If absent | Values and checks |
| --- | --- | --- | --- |
| `<GaugeConfigurationInfo>` | a direct child of `<Task>` | an error: `Bad XML input: Expected one <GaugeConfigurationInfo> tag` | [gauge_configuration_info](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info#input) |
| `<GluonStoutSmearingInfo>` | a direct child of `<Task>` | an error: `Bad XML input to GluonSmearingInfo` | [field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info#input) |
| `<SmearedGaugeFileName>` | a direct child of `<Task>` | no file | a file name: an HDF5 file, `.h5` appended if missing. If the file exists, the task does nothing (`already exists`); if the smeared field is already in memory (an earlier task), it computes nothing and writes no file. Missing folders are created. Given twice: ignored |
| `<RemoveUnsmearedGaugeField/>` | anywhere in `<Task>` | the unsmeared gauge field stays on the GPU and in memory | a flag (its content is not read): after the smearing, the unsmeared gauge field is removed from the GPU and from memory, to free both; a later task that needs it (the eigensolver of `SMEAR_QUARK_FIELD`, the perambulator tasks) reads it again from its file. Nothing is removed when the task does nothing (see above) |

Output: the smeared field in memory (for `SMEAR_QUARK_FIELD`) and the HDF5 file, dataset `gauge`
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#smeared-gauge-field)). A `<Verbosity>` is not read
by this task.

## SMEAR_QUARK_FIELD

Computes the $`{N_\mathrm{ev}}`$ LapH eigenvectors of every time slice with QUDA's three-dimensional Lanczos solver,
keeps them in memory and, with `<SmearedQuarkFileStub>`, writes them to files; with `<LaphEigenvaluesFileName>` (this
fork) it writes their eigenvalues to a file. Code:
[task_smear_quark_field](https://github.com/Tag-E/quda_laph/wiki/task_smear_quark_field).

```xml
<QudaLaph>
   <LatticeLayoutInfo>
      <XYZTExtents>24 24 24 48</XYZTExtents>
   </LatticeLayoutInfo>
   <Task>
      <Name>SMEAR_QUARK_FIELD</Name>
      <GaugeConfigurationInfo>
         <EnsembleName>CLS_A653</EnsembleName>
         <FileFormat>CERN</FileFormat>
         <ConfigType>WilsonImproved</ConfigType>
         <FileName>/path/to/cfgs/A653r000n1</FileName>
         <ConfigNumber>1</ConfigNumber>
      </GaugeConfigurationInfo>
      <GluonStoutSmearingInfo>
         <LinkIterations>20</LinkIterations>
         <LinkStapleWeight>0.1</LinkStapleWeight>
      </GluonStoutSmearingInfo>
      <SmearedGaugeFileName>/path/to/out/smeared_gauge_n1</SmearedGaugeFileName>
      <QuarkLaphSmearingInfo>
         <LaphSigmaCutoff>0.32</LaphSigmaCutoff>
         <NumberLaphEigvecs>64</NumberLaphEigvecs>
      </QuarkLaphSmearingInfo>
      <SmearedQuarkFileStub>/path/to/out/laph_eigvecs_n1</SmearedQuarkFileStub>
      <LaphEigenvaluesFileName>/path/to/out/laph_eigvals_n1</LaphEigenvaluesFileName>
      <LaphEigenSolverInfo>
         <ResidualTolerance>1.0e-12</ResidualTolerance>
         <MaxIterations>200</MaxIterations>
         <KrylovDimension>128</KrylovDimension>
         <ChebyshevOrder>8</ChebyshevOrder>
         <MaxEigenvalue>15.0</MaxEigenvalue>
         <CutoffEigenvalue>0.5</CutoffEigenvalue>
      </LaphEigenSolverInfo>
      <Verbosity>low</Verbosity>
      <PrintEigenvalues/>
   </Task>
</QudaLaph>
```

This example reads the smeared field written by the example of `SMEAR_GAUGE_FIELD`; in a job that runs both tasks, the
file name can be left out.

| Tag | Where | If absent | Values and checks |
| --- | --- | --- | --- |
| `<GaugeConfigurationInfo>`, `<GluonStoutSmearingInfo>` | direct children of `<Task>` | an error | as for `SMEAR_GAUGE_FIELD` |
| `<SmearedGaugeFileName>` | a direct child of `<Task>` | the smeared field must be in memory | a file written by `SMEAR_GAUGE_FIELD` (`.h5` appended if missing), read only if the field is not in memory; its header must match. Neither: `Unable to get the smeared gauge field: cannot continue`. Given twice: ignored |
| `<QuarkLaphSmearingInfo>` | a direct child of `<Task>` | an error | [field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info#input) |
| `<SmearedQuarkFileStub>` | a direct child of `<Task>` | no file | a stub: one HDF5 file, the stub with `.h5` appended if missing, holding the eigenvectors and their eigenvalues. If it exists, the eigensolve is skipped and nothing is put into memory. Missing folders are created. Given twice: ignored |
| `<LaphEigenvaluesFileName>` | a direct child of `<Task>` | no file | this fork: one HDF5 file, `.h5` appended if missing; at most once (`SMEAR_QUARK_FIELD: the tag <LaphEigenvaluesFileName> may appear at most once`); empty: `... could not read a file name from <LaphEigenvaluesFileName> (empty tag?) ...`. When it is written, refused or skipped: [quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler#the-eigenvalue-file-this-fork) |
| `<LaphEigenSolverInfo>` | a direct child of `<Task>` | an error: `Bad XML input: Expected one <LaphEigenSolverInfo> tag` | [laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info#input), including the flag `<CheckSolution/>` |
| `<Verbosity>` | a direct child of `<Task>` | the level of the run | `none`, `low`, `medium` or `med`, `high` or `full`, for this task only; another value: `Invalid input string for verbosity` |
| `<PrintEigenvalues/>` | a direct child of `<Task>` | off | a flag: prints the eigenvalues of every time slice |

Output: the eigenvectors in memory (for the perambulator tasks), the HDF5 eigenvector file (datasets `eigvecs` and
`eigenvalues`: [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#eigenvectors)) and the HDF5
eigenvalue file ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#eigenvalues)).

## LAPH_QUARK_PERAMBULATORS

Computes the perambulators $`{\tau(t',t)}`$ of the source times listed, for all sink times, spins and eigenvectors,
and writes them to a file list. Code:
[task_quark_perambulators](https://github.com/Tag-E/quda_laph/wiki/task_quark_perambulators#laph_quark_perambulators);
computation: [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#perambulatorhandler).

```xml
<QudaLaph>
   <LatticeLayoutInfo>
      <XYZTExtents>24 24 24 48</XYZTExtents>
   </LatticeLayoutInfo>
   <QudaInfo>
      <CPUPrecision>double</CPUPrecision>
      <CUDAPrecision>double</CUDAPrecision>
      <CUDASloppyPrecision>single</CUDASloppyPrecision>
   </QudaInfo>
   <Task>
      <Name>LAPH_QUARK_PERAMBULATORS</Name>
      <QuarkPerambulatorInfo>
         <GaugeConfigurationInfo>
            <EnsembleName>CLS_A653</EnsembleName>
            <FileFormat>CERN</FileFormat>
            <ConfigType>WilsonImproved</ConfigType>
            <FileName>/path/to/cfgs/A653r000n1</FileName>
            <ConfigNumber>1</ConfigNumber>
            <FermionTimeBC>antiperiodic</FermionTimeBC>
         </GaugeConfigurationInfo>
         <GluonStoutSmearingInfo>
            <LinkIterations>20</LinkIterations>
            <LinkStapleWeight>0.1</LinkStapleWeight>
         </GluonStoutSmearingInfo>
         <QuarkLaphSmearingInfo>
            <LaphSigmaCutoff>0.32</LaphSigmaCutoff>
            <NumberLaphEigvecs>64</NumberLaphEigvecs>
         </QuarkLaphSmearingInfo>
         <SmearedQuarkFileStub>/path/to/out/laph_eigvecs_n1</SmearedQuarkFileStub>
         <QuarkActionInfo>
            <Name>WILSON_CLOVER</Name>
            <Flavor>ud</Flavor>
            <Kappa>0.1365716</Kappa>
            <clovCoeff>2.0668577</clovCoeff>
            <TimeBC>antiperiodic</TimeBC>
         </QuarkActionInfo>
         <FileListInfo>
            <FileNameStub>/path/to/out/perambs_n1</FileNameStub>
         </FileListInfo>
         <InverterInfo>
            <Name>GCR_MULTIGRID</Name>
         </InverterInfo>
      </QuarkPerambulatorInfo>
      <ComputationSet>
         <UseMultiSrcInverter>yes</UseMultiSrcInverter>
         <NumSinksBeforeProject>8</NumSinksBeforeProject>
         <NumSinksInProjectBatch>8</NumSinksInProjectBatch>
         <NumEigsInProjectBatch>16</NumEigsInProjectBatch>
         <Computation>
            <SourceTime>0</SourceTime>
         </Computation>
         <Computation>
            <SourceTime>12</SourceTime>
         </Computation>
      </ComputationSet>
      <Verbosity>low</Verbosity>
   </Task>
</QudaLaph>
```

| Tag | Where | If absent | Values and checks |
| --- | --- | --- | --- |
| `<QuarkPerambulatorInfo>` | a direct child of `<Task>` | an error: `Must have one <QuarkPerambulatorInfo> tag` (also if given twice) | the block of the parameters below |
| `<GaugeConfigurationInfo>`, `<GluonStoutSmearingInfo>`, `<QuarkLaphSmearingInfo>` | direct children of `<QuarkPerambulatorInfo>` | an error | as for the smearing tasks; they must match the eigenvectors (whose files are checked except for the configuration) |
| `<SmearedQuarkFileStub>` | a direct child of `<QuarkPerambulatorInfo>` | the eigenvectors must be in memory | the stub of `SMEAR_QUARK_FIELD`, read only if they are not in memory. Neither: `Could not load the LapH eigenvectors--computation cannot continue` |
| `<QuarkActionInfo>` | anywhere inside `<QuarkPerambulatorInfo>`, exactly once | an error | [quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#input) |
| `<FileListInfo>` | anywhere inside `<QuarkPerambulatorInfo>`, exactly once | an error: `seek unique of tag FileListInfo failed: none or plural` | `<FileNameStub>`: one HDF5 file per source time, the stub with `{tsrc}` replaced by the time or with `_tsrc<t>` appended, `.h5` (missing folders are created; any other `{...}` stops the run); `<FileMode>overwrite</FileMode>` computes the records on file again. `<MinFileNumber>` and `<MaxFileNumber>` are ignored, with a notice ([filelist_info](https://github.com/Tag-E/quda_laph/wiki/filelist_info#input)) |
| `<InverterInfo>` | anywhere inside `<QuarkPerambulatorInfo>`, exactly once | an error: `seek unique of tag InverterInfo failed: none or plural` | [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info#input); the multigrid solver needs `single` for `<CUDASloppyPrecision>` |
| `<ExtraSolutionChecks/>` | a direct child of `<QuarkPerambulatorInfo>` | off | a flag: QUDA applies the Dirac matrix to each solution and the largest difference from the source is printed |
| `<UpperSpinComponentsOnly/>` | a direct child of `<QuarkPerambulatorInfo>` | off | a flag. **Do not use it**: it corrupts memory and the records ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#notes)) |
| `<ComputationSet>` | anywhere inside `<Task>`, exactly once | an error: `seek unique of tag ComputationSet failed: none or plural` | `<UseMultiSrcInverter>`, `<NumSinksBeforeProject>`, `<NumSinksInProjectBatch>`, `<NumEigsInProjectBatch>` and one `<Computation>` per source time, with `<SourceTime>` and, in testing mode, a selection of source eigenvectors: [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#input) |
| `<Verbosity>` | a direct child of `<Task>` | the level of the run | as for `SMEAR_QUARK_FIELD` |
| `<PrintCoefficients/>` | a direct child of `<Task>` | off | a flag: prints every record (`coef for eigenlevel n = (re, im)`): long |
| `<ReportGflops/>` | a direct child of `<Task>` | off | a flag: prints what QUDA reports for each solve, `... speed was N gflops` (a count, not a rate: [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#notes)) |
| `<TestingMode>` | a direct child of `<Task>` | off | [above](#testing-mode) |

Output: one HDF5 file per source time, for the example `/path/to/out/perambs_n1_tsrc0.h5` and
`/path/to/out/perambs_n1_tsrc12.h5`, with the dataset `peram[t, n, k, a, b]`
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#perambulators)). Each file is held in memory
while it is computed and written after each source spin; the log prints the memory it takes, each write
(`perambulator file NAME written in S seconds (M of N records missing)`), and the files of the stub before and after
the computation, and ends the task with `LAPH_PERAMBULATORS: ran successfully` (sic). Solves that did not converge
leave their records missing (NaN) without stopping the task: run the same input again, or check the files with
`LAPH_CHECK_PERAMBULATORS`.

## LAPH_GENER_PERAMBULATORS

This fork. Computes the generalized perambulators $`{J_\Gamma(t_f,t,t_i;q)}`$ of each pair of source and sink times,
for all insertion times between them, the 16 Dirac matrices $`{\Gamma}`$ and the momenta of the current, and, from the
same solves, the ordinary perambulators of the source and the sink times. Code:
[task_quark_perambulators](https://github.com/Tag-E/quda_laph/wiki/task_quark_perambulators#laph_gener_perambulators);
method and computation: [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#genperambulatorhandler).

```xml
<QudaLaph>
   <LatticeLayoutInfo>
      <XYZTExtents>24 24 24 48</XYZTExtents>
   </LatticeLayoutInfo>
   <QudaInfo>
      <CPUPrecision>double</CPUPrecision>
      <CUDAPrecision>double</CUDAPrecision>
      <CUDASloppyPrecision>single</CUDASloppyPrecision>
   </QudaInfo>
   <Task>
      <Name>LAPH_GENER_PERAMBULATORS</Name>
      <QuarkPerambulatorInfo>
         <GaugeConfigurationInfo>
            <EnsembleName>CLS_A653</EnsembleName>
            <FileFormat>CERN</FileFormat>
            <ConfigType>WilsonImproved</ConfigType>
            <FileName>/path/to/cfgs/A653r000n1</FileName>
            <ConfigNumber>1</ConfigNumber>
            <FermionTimeBC>antiperiodic</FermionTimeBC>
         </GaugeConfigurationInfo>
         <GluonStoutSmearingInfo>
            <LinkIterations>20</LinkIterations>
            <LinkStapleWeight>0.1</LinkStapleWeight>
         </GluonStoutSmearingInfo>
         <QuarkLaphSmearingInfo>
            <LaphSigmaCutoff>0.32</LaphSigmaCutoff>
            <NumberLaphEigvecs>64</NumberLaphEigvecs>
         </QuarkLaphSmearingInfo>
         <SmearedQuarkFileStub>/path/to/out/laph_eigvecs_n1</SmearedQuarkFileStub>
         <QuarkActionInfo>
            <Name>WILSON_CLOVER</Name>
            <Flavor>ud</Flavor>
            <Kappa>0.1365716</Kappa>
            <clovCoeff>2.0668577</clovCoeff>
            <TimeBC>antiperiodic</TimeBC>
         </QuarkActionInfo>
         <FileListInfo>
            <FileNameStub>/path/to/out/gen_perambs_n1</FileNameStub>
            <MaxFileNumber>1023</MaxFileNumber>
         </FileListInfo>
         <PerambulatorFileListInfo>
            <FileListInfo>
               <FileNameStub>/path/to/out/gen_job_perambs_n1</FileNameStub>
            </FileListInfo>
         </PerambulatorFileListInfo>
         <InverterInfo>
            <Name>GCR_MULTIGRID</Name>
         </InverterInfo>
      </QuarkPerambulatorInfo>
      <ComputationSet>
         <UseMultiSrcInverter>yes</UseMultiSrcInverter>
         <NumSinksBeforeProject>8</NumSinksBeforeProject>
         <NumSinksInProjectBatch>8</NumSinksInProjectBatch>
         <NumEigsInProjectBatch>16</NumEigsInProjectBatch>
         <InsertionMomentumSquaredMax>3</InsertionMomentumSquaredMax>
         <Computation>
            <SourceTime>2</SourceTime>
            <SinkTime>14</SinkTime>
         </Computation>
      </ComputationSet>
      <Verbosity>low</Verbosity>
   </Task>
</QudaLaph>
```

The tags are those of `LAPH_QUARK_PERAMBULATORS`, with these differences:

| Tag | Where | If absent | Values and checks |
| --- | --- | --- | --- |
| `<FileListInfo>` | a **direct** child of `<QuarkPerambulatorInfo>`, exactly once | an error: `Must have one <FileListInfo> (generalized perambulator files) directly inside <QuarkPerambulatorInfo>` | the generalized perambulator files, one per source time, sink time and source spin, ID `Laph--QuarkGenPeramb`. Files written with another list of $`{\Gamma}`$ or another `<InsertionMomentumSquaredMax>` do not match: use a new stub |
| `<PerambulatorFileListInfo>` | a direct child of `<QuarkPerambulatorInfo>`, exactly once, holding one `<FileListInfo>` | an error: `Must have one <PerambulatorFileListInfo><FileListInfo>...</FileListInfo></PerambulatorFileListInfo> inside <QuarkPerambulatorInfo>: ...` | the ordinary perambulator files, in the format of `LAPH_QUARK_PERAMBULATORS`; the stub must differ from the other one (`The ordinary perambulator files must have a FileNameStub different from ...`) |
| `<UpperSpinComponentsOnly/>` | | | refused: `<UpperSpinComponentsOnly/> is not allowed in LAPH_GENER_PERAMBULATORS` |
| `<ComputationSet>` | a direct child of `<Task>`, exactly once | an error: `Must have one <ComputationSet> tag` (also if given twice) | as for `LAPH_QUARK_PERAMBULATORS`, plus `<InsertionMomentumSquaredMax>` (default 0), `<InsertionGammas>` (a list other than the 16 defaults only in testing mode) and, in each `<Computation>`, `<SinkTime>` and, in testing mode, insertion times: [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#input-1) |

The example computes, for $`{t_i = 2}`$ and $`{t_f = 14}`$, the 13 insertion times 2 to 14, the 16 matrices and the 27
momenta with $`{n^2 \le 3}`$; and the full ordinary perambulators of source times 2 and 14. A second `<Computation>` with
the same `<SinkTime>` reuses the sink-leg solves. A test of a subset, for example two matrices and three insertion
times:

```xml
      <ComputationSet>
         ...
         <InsertionGammas>
            <Gamma>gamma4</Gamma>
            <Gamma>gamma3 gamma5</Gamma>
         </InsertionGammas>
         <Computation>
            <SourceTime>2</SourceTime>
            <SinkTime>14</SinkTime>
            <InsertionTimes>4 8 12</InsertionTimes>
         </Computation>
      </ComputationSet>
      <TestingMode>true</TestingMode>
```

Output: the generalized perambulator files (`stub.N`) and the ordinary perambulator files (one HDF5 file per source
time, as for `LAPH_QUARK_PERAMBULATORS`, written after each source spin of the source leg and at the end of each sink
leg); the suffix map of the generalized and the list of the ordinary perambulator files are printed before and after
the computation; the task ends with `LAPH_GENER_PERAMBULATORS: ran successfully`. A sink-leg solve that does not
converge stops the run.

## LAPH_CHECK_PERAMBULATORS

Reads perambulator files and checks that every record of the source times (and eigenvectors) asked for is there, of
the right size, without NaN. It solves nothing. Code:
[task_quark_perambulators](https://github.com/Tag-E/quda_laph/wiki/task_quark_perambulators#laph_check_perambulators).

```xml
<QudaLaph>
   <LatticeLayoutInfo>
      <XYZTExtents>24 24 24 48</XYZTExtents>
   </LatticeLayoutInfo>
   <Task>
      <Name>LAPH_CHECK_PERAMBULATORS</Name>
      <QuarkPerambulatorInfo>
         <GaugeConfigurationInfo>
            <EnsembleName>CLS_A653</EnsembleName>
            <FileFormat>CERN</FileFormat>
            <ConfigType>WilsonImproved</ConfigType>
            <FileName>/path/to/cfgs/A653r000n1</FileName>
            <ConfigNumber>1</ConfigNumber>
            <FermionTimeBC>antiperiodic</FermionTimeBC>
         </GaugeConfigurationInfo>
         <GluonStoutSmearingInfo>
            <LinkIterations>20</LinkIterations>
            <LinkStapleWeight>0.1</LinkStapleWeight>
         </GluonStoutSmearingInfo>
         <QuarkLaphSmearingInfo>
            <LaphSigmaCutoff>0.32</LaphSigmaCutoff>
            <NumberLaphEigvecs>64</NumberLaphEigvecs>
         </QuarkLaphSmearingInfo>
         <QuarkActionInfo>
            <Name>WILSON_CLOVER</Name>
            <Flavor>ud</Flavor>
            <Kappa>0.1365716</Kappa>
            <clovCoeff>2.0668577</clovCoeff>
            <TimeBC>antiperiodic</TimeBC>
         </QuarkActionInfo>
         <FileListInfo>
            <FileNameStub>/path/to/out/perambs_n1</FileNameStub>
         </FileListInfo>
      </QuarkPerambulatorInfo>
      <CheckSet>
         <Check>
            <SourceTime>0</SourceTime>
         </Check>
         <Check>
            <SourceTime>12</SourceTime>
         </Check>
      </CheckSet>
      <LogFileStub>/path/to/out/check_perambs_n1</LogFileStub>
      <VerboseOutput/>
   </Task>
</QudaLaph>
```

| Tag | Where | If absent | Values and checks |
| --- | --- | --- | --- |
| `<QuarkPerambulatorInfo>` | a direct child of `<Task>` | an error | `<GaugeConfigurationInfo>`, the two smearings, `<QuarkActionInfo>` and `<FileListInfo>` as in `LAPH_QUARK_PERAMBULATORS`, describing the files to check; a file whose header does not match fails its checks. No inverter, no eigenvectors |
| `<CheckSet>` | anywhere inside `<Task>`, exactly once | an error: `seek unique of tag CheckSet failed: none or plural` | `<Check>` blocks with `<SourceTime>` and, optionally, `<SourceLaphEigvecIndices>` or `<SourceLaphEigvecIndexMin>` and `<SourceLaphEigvecIndexMax>` (all eigenvectors by default; a subset needs no testing mode; a repeated or lone selection tag means all): [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#check-and-merge) |
| `<LogFileStub>` | a direct child of `<Task>` | `perambs_check` | the logs are `<stub>_0.checklog`, `<stub>_1.checklog`, ..., one per check and source spin (log $`{4c + b - 1}`$ for check $`{c}`$ and source spin $`{b}`$). Given twice: ignored |
| `<VerboseOutput/>` | a direct child of `<Task>` | off | a flag: the logs list the records that failed (missing, i.e. NaN) |
| `<UpperSpinComponentsOnly/>` | a direct child of `<QuarkPerambulatorInfo>` | off | only for files written with two spins |

Output: the logs, each with `Checks OK` or `Some checks FAILED`. The task succeeds even when checks fail: read the
logs. Each check (source time) is done by one MPI rank, which reads its file alone and writes its four logs.

## LAPH_MERGE_PERAMBULATORS

Copies the perambulators of several stubs into the files of one, source time by source time, for example the ordinary
perambulators of jobs that ran at the same time with their own stubs, or the files of testing-mode runs with
different source eigenvectors. It solves nothing. Code:
[task_quark_perambulators](https://github.com/Tag-E/quda_laph/wiki/task_quark_perambulators#laph_merge_perambulators).
This task always stopped before this fork ([details](https://github.com/Tag-E/quda_laph/wiki/task_quark_perambulators#origin)).

```xml
<QudaLaph>
   <LatticeLayoutInfo>
      <XYZTExtents>24 24 24 48</XYZTExtents>
   </LatticeLayoutInfo>
   <Task>
      <Name>LAPH_MERGE_PERAMBULATORS</Name>
      <QuarkPerambulatorInfo>
         <GaugeConfigurationInfo>
            <EnsembleName>CLS_A653</EnsembleName>
            <FileFormat>CERN</FileFormat>
            <ConfigType>WilsonImproved</ConfigType>
            <FileName>/path/to/cfgs/A653r000n1</FileName>
            <ConfigNumber>1</ConfigNumber>
            <FermionTimeBC>antiperiodic</FermionTimeBC>
         </GaugeConfigurationInfo>
         <GluonStoutSmearingInfo>
            <LinkIterations>20</LinkIterations>
            <LinkStapleWeight>0.1</LinkStapleWeight>
         </GluonStoutSmearingInfo>
         <QuarkLaphSmearingInfo>
            <LaphSigmaCutoff>0.32</LaphSigmaCutoff>
            <NumberLaphEigvecs>64</NumberLaphEigvecs>
         </QuarkLaphSmearingInfo>
         <QuarkActionInfo>
            <Name>WILSON_CLOVER</Name>
            <Flavor>ud</Flavor>
            <Kappa>0.1365716</Kappa>
            <clovCoeff>2.0668577</clovCoeff>
            <TimeBC>antiperiodic</TimeBC>
         </QuarkActionInfo>
         <FileListInfo>
            <FileNameStub>/path/to/out/all_perambs_n1</FileNameStub>
         </FileListInfo>
      </QuarkPerambulatorInfo>
      <InputFileListInfos>
         <FileListInfo>
            <FileNameStub>/path/to/out/perambs_n1</FileNameStub>
         </FileListInfo>
         <FileListInfo>
            <FileNameStub>/path/to/out/gen_job_perambs_n1</FileNameStub>
         </FileListInfo>
      </InputFileListInfos>
   </Task>
</QudaLaph>
```

This example merges the perambulators of the example of `LAPH_QUARK_PERAMBULATORS` (source times 0 and 12) with the
ordinary perambulators written by that of `LAPH_GENER_PERAMBULATORS` (source times 2 and 14).

| Tag | Where | If absent | Values and checks |
| --- | --- | --- | --- |
| `<QuarkPerambulatorInfo>` | a direct child of `<Task>` | an error | as for `LAPH_CHECK_PERAMBULATORS`; its `<FileListInfo>` is the output list |
| `<InputFileListInfos>` | a direct child of `<Task>`, exactly once | an error, after the banner: `Must have one <InputFileListInfos> tag` | the input stubs, each in a `<FileListInfo>` that is a direct child of it (its `<FileMode>` is not used); an empty block merges nothing |

For every source time whose input file exists, the entries computed there (not NaN) are copied into the output file
of that source time, which is created if missing and read back if it exists; the headers of the inputs must match the
parameters. An entry that is already in the output with **another value stops the run** (`N entries of FILE differ
from those of FILE already there`), unless the output list has `<FileMode>overwrite</FileMode>`, which replaces it;
equal entries are fine, so merging twice, or giving the same input twice, changes nothing. The log says, per file,
`merged A into B: N entries added, M identical, R replaced`. A `<SmearedQuarkFileStub>`, which upstream's comments show,
is not read.

## The common info blocks

Each block below is read by a class, of [tier 4](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata)
except `<LatticeLayoutInfo>`, `<FileListInfo>` and the two sets read by the perambulator handler of tier 5, whose page lists the tags, the defaults, the checks and the error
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
| `<ComputationSet>`, `<CheckSet>` | the perambulator tasks | see the tasks above | [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#input) |

The perambulator tasks are `LAPH_QUARK_PERAMBULATORS`, `LAPH_GENER_PERAMBULATORS`, `LAPH_CHECK_PERAMBULATORS` and
`LAPH_MERGE_PERAMBULATORS`. The blocks `<LaphNoiseInfo>` and `<LaphDilutionScheme>` of stochastic LapH have classes
([laph_noise_info](https://github.com/Tag-E/quda_laph/wiki/laph_noise_info),
[dilution_scheme_info](https://github.com/Tag-E/quda_laph/wiki/dilution_scheme_info)) but no task reads them, and the
task `LAPH_QUARK_LINE_ENDS` of upstream's sample input
[`aux/input_quark_sinks_A653.xml`](https://github.com/cosmon-collaboration/quda_laph/blob/e74c74b/aux/input_quark_sinks_A653.xml)
no longer exists ([tasks](https://github.com/Tag-E/quda_laph/wiki/tasks#notes)).

Two rules hold for the blocks of tier 4: a required tag that is missing or given twice stops the run with
`seek unique of tag X failed: none or plural`, while an optional tag given twice is in most cases ignored without a
message (the exceptions are on the pages); and the reals that go into the headers of the output files should have at
most 12 significant digits ([Tier 4](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata#conventions)).
