# quda_laph

quda_laph computes the quark building blocks of lattice QCD calculations with Laplacian-Heaviside (LapH) smeared
quarks (*distillation*) on GPUs, with the [QUDA](https://github.com/lattice/quda) library. For each gauge
configuration it smears the gauge field, computes the LapH eigenvectors and solves the Dirac equation on them to get
the *perambulators*, from which hadron correlation functions are built afterwards.

**This is a fork** of [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph),
maintained by Emilio Taggi ([Tag-E](https://github.com/Tag-E)). Its branch `gen-peramb` is upstream's `develop`
(commit `e74c74b`) plus the additions below. Upstream's README is quoted at the [end of this page](#upstream-readme).

## What this fork adds

- the task `LAPH_GENER_PERAMBULATORS`: generalized perambulators (a local Dirac matrix inserted between two quark
  lines, projected onto the momenta of the inserted current), computed together with the ordinary perambulators,
  with the contraction on the CPU or on the GPU (CMake option `GENPERAMB_CONTRACT=HOST|CUBLAS`);
- the LapH eigenvalues saved to a file (`<LaphEigenvaluesFileName>` of `SMEAR_QUARK_FIELD`);
- the exponential clover term (`<ExponentialClover>`, which needs a QUDA that supports it: see
  [Building](https://github.com/Tag-E/quda_laph/wiki/Building#which-quda)), and a few smaller changes (see the
  commit history);
- all output in HDF5 files, written in parallel, instead of upstream's binary files
  ([Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files));
- Doxygen docstrings and comments throughout the sources;
- the sources sorted into one folder per tier, from `source/tier1_infrastructure/` to `source/tier6_tasks/`, and the
  [wiki](#documentation).

## Building

quda_laph needs an installed QUDA, HDF5 and a CBLAS library, and is built with CMake:

```sh
cmake -S source -B build -DQUDA_DIR=<QUDA install folder>
cmake --build build
```

The requirements and the options are on the wiki page [Building](https://github.com/Tag-E/quda_laph/wiki/Building).
On JURECA, [distillation_workspace](https://github.com/Tag-E/distillation_workspace) builds quda_laph, and generates
and submits its jobs.

## Running

```sh
quda_laph -i input.xml                                     # serial build
mpirun -n 16 quda_laph -i input.xml -npartitions 1 2 2 4   # parallel build: 16 ranks
```

The input file lists the tasks to run: start from the template
[`examples/input_template.xml`](examples/input_template.xml). The wiki pages
[Running](https://github.com/Tag-E/quda_laph/wiki/Running) and
[Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML) describe the command line and
every task with its tags.

## Documentation

The documentation is the [wiki](https://github.com/Tag-E/quda_laph/wiki), written in the folder [`wiki/`](wiki) of
this repository and published from there. It describes the method, the build, the input and the output files, and
every module of the sources; where a page and the code disagree, the code is right.

## License, credits and AI tools

This fork is not endorsed by the authors of quda_laph. Their code, its history and its license (BSD 3-Clause, see
[LICENSE](LICENSE)) are kept as they are, and the additions are distributed under the same license. If you use
quda_laph, please cite and acknowledge it as its authors ask; the wiki's
[Credits](https://github.com/Tag-E/quda_laph/wiki#credits) say who wrote what.

The additions of this fork, its comments and its wiki were written with the help of AI tools throughout; their
validation is ongoing.

## Upstream README

The README of upstream's `develop` at commit `e74c74b`, unchanged except for its title. It is kept for reference:
where it disagrees with the sections above, they apply. The Ruby build scripts, the sample input files and the IOMap
binary files it mentions are not part of this fork, and no task of this branch computes stochastic LapH quark sinks.

> Lattice QCD computations with stochastic Laph and distillation using the QUDA library.
>
> Date: April 25, 2025
> Version 1.0
>
> Quda_laph carries out lattice QCD computations involving Laplacian-Heaviside (LapH) smeared
> Wilson-type quarks.  It utilizes the QUDA library in order to carry out its calculations on GPUs.
> It uses no other libraries, except HDF5 (in the future) and those needed by QUDA.
> An installed library of QUDA is needed, compiled using the CUDA or ROCm toolkit.
> The installed QUDA library does NOT need to be compiled with any of the USQCD helper libraries, 
> such as QIO, QMP, QDP, or Chroma.  QUDA must be compiled with QUDA_INTERFACE_QDP=ON since QDP
> ordering of the lattice sites is used on the hosts, but all other USQCD interfaces can be 
> safely turned OFF. Either a serial or an MPI-based parallel implementation with or without 
> OpenMP threads can be compiled.
>
> IMPORTANT:  currently, you must use the develop branch of QUDA
>
> Current remarks:
>   -- This latest version uses a HostGlobal singleton instead of a NamedObjMap for
>      persistent memory.  The user no longer needs to use  NOM_id for saving into
>      memory.  
>   -- Currently, there is a BUG in the split-grid communicator of QUDA that causes
>      issues with peer-to-peer communications.  The bug can easily be avoided by using
>      an MPI rank distribution that does not keep separate time slices on the same node.
>
> There are few BLAS routines used on the CPU, so either gsl or openblas should be available
> for the quda_laph compile.  There are ruby build scripts which provide cmake compilation
> information and set needed macros.
>
> Compilation macros:
>
> - define either ARCH_PARALLEL or ARCH_SERIAL for parallel (MPI) or serial architecture
> - define either USE_GSL_CBLAS or USE_OPENBLAS to use BLAS on the CPU
>
> Once a quda_laph executable is created, it can be run as follows:
>
> - (parallel)  mpirun -n 4 --host host1,host2,host3,host4  quda_laph  -npartitions 1 1 2 2 -i input.xml >& output.log
> - (serial)    quda_laph -i input.xml >& output.log
>
> The tasks to be performed by quda_laph must be specified in an input XML file.  The header
> files provide information on the necessary form of the XML file.  Sample input XML files
> are provided.
>
> Remarks:
>
> - Currently, only CLS gauge configurations can be read.  Support for SZIN format will come soon.
>
> - A HostGlobal singleton is available for persistent memory between different tasks.
>
> - An IOMap is used for input/output.  When specifying a path+filename, three different behaviors can occur:
>
>       <FileName>/path/filename</FileName>             --  read/write to file using fstreams(serial) MPI-IO (parallel)
>       <FileName>/path/filename[grouppath]</FileName>  --  read/write to an HDF5 file/group (Not yet supported)
>
> - Tasks currently available are 
>       - smearing the gauge field
>       - computing the LapH eigenvectors 
>       - computing quark perambulators
>       - computing stochastic LapH quark sinks
