How to run quda_laph: the command line, the environment, the layout of the MPI ranks, the input file, what happens
during a run, the log, and what to do when a run stops. The tasks and their parameters are on
[Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML); how to build the program on
[Building](https://github.com/Tag-E/quda_laph/wiki/Building). The code of the main program is described on
[quda_laph](https://github.com/Tag-E/quda_laph/wiki/quda_laph).

## The command line

```sh
quda_laph -i input.xml                                   # serial build
mpirun -n 16 quda_laph -i input.xml -npartitions 1 2 2 4   # parallel build: 16 ranks
```

| Option | Meaning |
| --- | --- |
| `-i <file>` | the input file; required |
| `-npartitions <nx> <ny> <nz> <nt>` | how many MPI ranks split the lattice in each direction; required in a parallel build, whose number of ranks must be their product; a serial build accepts only `1 1 1 1`, or no option. A value of 0 or less ends the reading of the command line |

The options may come in any order; other arguments are ignored. The log goes to standard output: redirect it to a
file. Without `-i`, or in a parallel build without four positive partitions, the program prints
`Invalid command line options: should be -i <inputxmlfile> -npartitions <nx> <ny> <nz> <nt>` and stops with exit status 1. Write the
partitions as numbers: a value that is not a number is not detected
([quda_laph](https://github.com/Tag-E/quda_laph/wiki/quda_laph#notes)).

On a cluster with SLURM, [distillation_workspace](https://github.com/Tag-E/distillation_workspace) generates the
input files and the job scripts, which run one rank per GPU:

```sh
srun -n <nodes x GPUs per node> quda_laph -i input.xml -npartitions <nx> <ny> <nz> <nt> >& quda_laph.log
```

## The environment

- **One GPU per rank.** Every MPI rank needs a GPU of its own: QUDA chooses it (`initQuda` with device $`{-1}`$ in a
  parallel build; device 0 in a serial one).
- **`QUDA_RESOURCE_PATH`**: the folder, which must exist, where QUDA keeps its tuning cache, the parameters of its GPU
  kernels found by trying them out. Without it, the log says `Environment variable QUDA_RESOURCE_PATH is not set.`
  and QUDA tunes its kernels again at every run.
- QUDA reads other variables of its own (for example `QUDA_ENABLE_P2P`, `QUDA_ENABLE_GDR`), which quda_laph passes on
  untouched; the job scripts of distillation_workspace set them.
- **OpenMP**: if the build found OpenMP, the host contraction of the generalized perambulators (`GENPERAMB_CONTRACT=HOST`)
  uses `OMP_NUM_THREADS` threads ([Building](https://github.com/Tag-E/quda_laph/wiki/Building#the-contraction-of-the-generalized-perambulators)).
  If QUDA was built with OpenMP (`QUDA_OPENMP`), the log has a line `Maximum number of threads is 1`, which is wrong
  whatever the number of threads ([quda_laph](https://github.com/Tag-E/quda_laph/wiki/quda_laph#notes)).

## The MPI ranks and the lattice

The lattice is split into $`{P_x \times P_y \times P_z \times P_t}`$ equal sublattices, one per rank: each extent must
be divisible by its number of partitions, and each local extent must be even and at least 4 (QUDA's requirements).
The program finds out how the launcher placed the ranks on the nodes (consecutive ranks on one node, or round-robin)
and numbers the grid of ranks so that the ranks of a node hold sublattices that differ only in space; the log says
`MPI rank distribution is block ...`, `cyclic ...`, or `not block nor cyclic` (then QUDA's default numbering). Whether a node really holds a single time slab also depends on
the partitions: with $`{k}`$ ranks per node and a block distribution, $`{k}`$ must divide $`{P_x P_y P_z}`$. The rules,
the messages and an example are on [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#the-grid-of-ranks).

## The input file

The input file is one XML document with the root `<QudaLaph>`, whose children are:

| Child | Required | Meaning |
| --- | --- | --- |
| `<LatticeLayoutInfo>` | yes | the extents of the lattice, `<XYZTExtents>Lx Ly Lz Lt</XYZTExtents>` ([layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#input)) |
| `<QudaInfo>` | no | the precisions of the host and of the GPU, double by default ([quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info#input)) |
| `<Verbosity>` | no | how much QUDA and the tasks print: `none` (the default), `low`, `medium`, `high` ([verbosity_info](https://github.com/Tag-E/quda_laph/wiki/verbosity_info)) |
| `<EchoXML/>` | no | print the layout, the precisions and the XML of each task before it runs: useful to find a wrong tag |
| `<Task>` | no | one task each, run in the order of the file ([Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML)) |

Any other child stops the run (`Error: Invalid XML input ... exiting...`); a block other than `<Task>` given twice
counts once, the last one. Comments may stand anywhere: a task can be switched off by commenting it out. A complete input that computes the
LapH eigenvectors of one configuration and keeps them in files:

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
   <Verbosity>low</Verbosity>
   <EchoXML/>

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
   </Task>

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
      <QuarkLaphSmearingInfo>
         <LaphSigmaCutoff>0.32</LaphSigmaCutoff>
         <NumberLaphEigvecs>64</NumberLaphEigvecs>
      </QuarkLaphSmearingInfo>
      <SmearedQuarkFileStub>/path/to/out/laph_eigvecs_n1</SmearedQuarkFileStub>
      <LaphEigenSolverInfo>
         <ResidualTolerance>1.0e-12</ResidualTolerance>
         <MaxIterations>200</MaxIterations>
         <KrylovDimension>128</KrylovDimension>
         <ChebyshevOrder>8</ChebyshevOrder>
         <MaxEigenvalue>15.0</MaxEigenvalue>
         <CutoffEigenvalue>0.5</CutoffEigenvalue>
      </LaphEigenSolverInfo>
   </Task>
</QudaLaph>
```

The perambulators of the same configuration can be added as a third task, or run by a later job that reads the
eigenvector file ([Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#sequences-of-tasks)).
A template of a whole job is
[`examples/input_template.xml`](https://github.com/Tag-E/quda_laph/blob/HEAD/examples/input_template.xml): the four
tasks that compute, from the smeared gauge field to the generalized perambulators, with the optional tags commented
out and a comment on each block. Copy it, replace every `/path/to/` with a real path, and set the parameters of your
ensemble. It was run in the same way as the examples of
[Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML), and run again in the same folder
(the second run computed nothing). `tests/test_input_template.py` checks that it names only tasks and tags of the code
and only placeholder paths. Upstream's sample inputs, written for its own machines, were removed from this fork; they
are in upstream's repository, in the folder
[`aux`](https://github.com/cosmon-collaboration/quda_laph/tree/e74c74b/aux) of the commit this fork started from.

## What happens during a run

1. The program starts MPI and QUDA's communication grid (parallel build), reads the input file, sets up the lattice
   layout, the precisions and the verbosity, and starts QUDA.
2. It runs the tasks one after the other. Each reads its parameters, prints them, and works through the handlers of
   [tier 5](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers). What a task keeps in memory (the gauge
   field, the smeared field, the LapH eigenvectors) and on the GPU stays there for the next tasks, which is how a
   perambulator task finds the eigenvectors computed before it in the same run.
3. After the last task it frees the GPU, prints the total time, stops QUDA and MPI, and returns 0.

Because of 2, **a run should treat one gauge configuration**: a task on a second configuration can silently use the
gauge field of the first one, still on the GPU
([Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#one-configuration-per-run)).

## The log

Everything is printed by the primary rank, except error messages, which every rank that meets an error prints. The
landmarks of a log:

| Line | Meaning |
| --- | --- |
| `Starting QUDA_LAPH`, `Current date/time: ...`, `Name of input XML file: ...` | the start |
| `Number of tasks is N`, `Number of MPI ranks = R` | the input has been read and QUDA started |
| a box `Starting Task N`, then `Task name = ...` | a task begins |
| a box `Laph Task: ...`, then the parameters | the task has read most of its input (the perambulator tasks read `<ComputationSet>`, `<CheckSet>` and `<InputFileListInfos>` after it) |
| `WARNING ...`, `... already exists` | something was skipped or found; read these |
| `TESTING MODE is ON` in a box of `#` | a perambulator task runs in testing mode: the files may not hold the full set |
| `Perambulator files BEFORE ...`, `... AFTER ...` (`Files BEFORE ...` in `LAPH_GENER_PERAMBULATORS`, with the suffix map of the generalized perambulator files) | the perambulator files of the stub that exist, one per source time, with their missing records |
| `... GB in memory per rank`, `perambulator file NAME written in S seconds (M of N records missing)` | a perambulator file is held in memory while computed, and written after each source spin |
| `... task: ran successfully`, `LAPH_PERAMBULATORS: ran successfully` (for `LAPH_QUARK_PERAMBULATORS`) | the task ended normally |
| `Task N done using time = ... secs` | the task's time |
| `QUDA_LAPH: total time = ... secs`, `QUDA_LAPH: completion` | the run ended normally |

A perambulator task ends normally even if some solves did not converge (their records are missing): search the log
for `FAILED to converge`, `failed to reach required tolerance` and `NOT WRITTEN`, or check the files with
`LAPH_CHECK_PERAMBULATORS`. QUDA adds its own lines,
more of them at a higher `<Verbosity>`.

## Errors and exit status

Any error stops the run: the tasks after it do not run. In the first three cases below all ranks stop at once; the exit status that `mpirun` or `srun` reports, and how the ranks end in the last case, depend on the launcher.

| Kind of error | What the log shows | Exit status |
| --- | --- | --- |
| found by quda_laph (`errorLaph`) | `Error: <message>` (serial) or `Error from rank R: <message>` (parallel), on each rank that found it; then QUDA's `ERROR: aborting` with the place in the code | 1 (`MPI_Abort` in a parallel build) |
| an exception in a task, such as invalid input | the same, with `<message>` = `Error on Task N: <what>` | 1 |
| an error inside QUDA | QUDA's `ERROR: ...` | 1 |
| an exception that is not a standard one (from the file layer) | `terminate called after throwing an instance of 'std::__cxx11::basic_string<...>'`, often after `IOMap error: ...` | the process is killed by `SIGABRT` (134 in a shell); how the other ranks end depends on the MPI launcher |

In the first two cases quda_laph frees the fields it holds on the GPU before it stops. The files that were complete
at the error are kept, and running the same input again computes only what is missing. An HDF5 file holds what was
written up to its last checkpoint (a file being written is under a temporary name `.<name>.tmp-<tag>`, which can be
removed). A binary file of generalized perambulators that was being written is left incomplete: it stops the next run
that opens it (`corrupted from prior aborted execution`), so remove it; its records are then computed again
([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#complete-and-incomplete-files)).

### Frequent messages

| Message | Cause | What to do |
| --- | --- | --- |
| `Invalid command line options: ...` | `-i` missing, or (parallel) `-npartitions` missing, incomplete or not positive | [above](#the-command-line) |
| `Unable to read/parse XML content in input file` | the input file cannot be read | check the path |
| `Serious XML document error: fatal  Invalid XML` | the input is not XML that quda_laph accepts (an attribute, an unclosed tag ...; entities are not an error, they stay as written) | `xmllint --noout input.xml` finds syntax errors; [xml_handler](https://github.com/Tag-E/quda_laph/wiki/xml_handler#the-xml-that-quda_laph-accepts) |
| `Root tag of input XML must be named "QudaLaph"` | another root | |
| `Error: Invalid XML input ... exiting...` | a child of `<QudaLaph>` other than those of the table above, or a text between them | |
| `No <LatticeLayoutInfo> tag was found as child of root tag`, `Problem reading contents of <LatticeLayoutInfo>` | the layout is missing or invalid, or a serial build got partitions other than `1 1 1 1` | [layout_info](https://github.com/Tag-E/quda_laph/wiki/layout_info#input) |
| `Lattice is not partitioned into identical sublattices`, `... cannot be less than 4`, `QUDA does not support an odd extent ...` | the partitions do not fit the extents | choose other partitions |
| `Invalid input string for verbosity` | a `<Verbosity>` other than `none`, `low`, `medium`, `med`, `high`, `full` | |
| `Error on Task N: Unknown task name` | a misspelt `<Name>`, or a task that no longer exists (`LAPH_QUARK_LINE_ENDS`) | [the tasks](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML) |
| `Error on Task N: err` | a tag with no text, somewhere in task N | look for `<X/>` or `<X></X>` with `<EchoXML/>` |
| `Error on Task N: seek unique of tag X failed: none or plural` | a required tag missing, or given twice | |
| `Bad XML input: Expected one <X> tag` | a block missing, repeated, or not a direct child where it must be | [Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#how-the-tasks-read-their-input) |
| `Unable to get the smeared gauge field: cannot continue` | `SMEAR_QUARK_FIELD` without a smeared field in memory or in `<SmearedGaugeFileName>` | [Sequences of tasks](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#other-sequences-that-fail) |
| `Could not load the LapH eigenvectors--computation cannot continue` | a perambulator task without the eigenvectors in memory and without `<SmearedQuarkFileStub>` | give the stub |
| `no suffix numbers are available for writing ... increase maxFilenumber`, then `Error: aborting` | the list of generalized perambulator files is full; the default `<MaxFileNumber>` 0 allows one file | raise `<MaxFileNumber>` ([filelist_info](https://github.com/Tag-E/quda_laph/wiki/filelist_info#how-many-files)) |
| `the existing perambulator file NAME cannot be used: ...` | a file of the stub and source time belongs to another computation (header, `src_time`) | another `<FileNameStub>`, or move the file away |
| `... has the placeholder {x}, but only {tsrc} is known here` | a `{...}` in a perambulator stub other than `{tsrc}` | [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files#the-files) |
| `not enough memory to hold the file NAME` | the ranks of a node need more memory for the perambulator file than the node has | more nodes, or fewer ranks per node ([perambulator_h5_file](https://github.com/Tag-E/quda_laph/wiki/perambulator_h5_file#memory)) |
| `merge: N entries of FILE differ from those of FILE already there` | a merge met other values for entries already in its output | check the inputs, or `<FileMode>overwrite</FileMode>` in the output list |
| `... Selecting a subset is only allowed in testing mode ...` | selection tags that do not select the full set | remove them, or add `<TestingMode>true</TestingMode>` for a test |
| `IOMap error: key already in map and overwrites disallowed`, then `terminate called ...` | a run of generalized perambulators met records it did not expect (a file list shared with a testing-mode run) | a new stub, or `<FileMode>overwrite</FileMode>` ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#notes)) |
| `duplicate keys in fileMap ...`, `file collision: another process has created a file` | two jobs wrote into the same stub of generalized perambulators at the same time | one stub per job ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#repeated-and-concurrent-runs)) |
| QUDA: `Precise gauge field doesn't exist` | a second `SMEAR_QUARK_FIELD` in one run that really runs the eigensolve | one eigensolve per run |
| `<ExponentialClover> needs a QUDA with the exponentiated clover term ...` | an action with `<ExponentialClover>`, in a build against a QUDA without that term | a build against the QUDA fork that has it ([Building](https://github.com/Tag-E/quda_laph/wiki/Building#which-quda)) |

## Running again

quda_laph does not overwrite results: an existing smeared-field file or eigenvector file makes its task skip the
work, and perambulator records already on file are not computed again (unless the file list is in overwrite mode). A
run that stopped, at the time limit of a job for example, is therefore completed by submitting the same input again,
after removing the files it left incomplete
([Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML#restarting-and-adding-source-times)).
