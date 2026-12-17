# quda_laph

> **This is a fork** of [cosmon-collaboration/quda_laph](https://github.com/cosmon-collaboration/quda_laph),
> maintained by Emilio Taggi ([Tag-E](https://github.com/Tag-E)). Its branch `gen-peramb` is upstream's `develop`
> (commit `e74c74b`) plus:
>
> - the task `LAPH_GENER_PERAMBULATORS`: generalized perambulators (a local Dirac matrix inserted between two
>   quark lines), computed together with the ordinary perambulators and projected onto the momenta of the inserted
>   current, with the contraction on the CPU or on the GPU (CMake option `GENPERAMB_CONTRACT=HOST|CUBLAS`);
> - the LapH eigenvalues saved to a file (`<LaphEigenvaluesFileName>` of `SMEAR_QUARK_FIELD`);
> - the exponential clover term in `QuarkActionInfo`, and a few smaller changes (see the commit history);
> - all output in HDF5 files, written in parallel, with the layout of distillation_workspace's former conversion of
>   upstream's binary files (which are no longer written), see the wiki page
>   [Output files](https://github.com/Tag-E/quda_laph/wiki/Output-files);
> - Doxygen docstrings and comments throughout the sources;
> - the sources sorted into one folder per tier, from `source/tier1_infrastructure/` to `source/tier6_tasks/` (a
>   file includes only headers of its own tier or a lower one), and a [wiki](https://github.com/Tag-E/quda_laph/wiki)
>   with a page per tier and per file, written in the folder `wiki/` (in progress).
>
> Parts of these additions were written with the help of AI tools; the commit messages say which, and their
> validation is ongoing. This fork is not endorsed by the authors of quda_laph. Their code, its history and its
> license (BSD 3-Clause, see [LICENSE](LICENSE)) are kept as they are, and the additions are distributed under the
> same license. If you use quda_laph, please cite and acknowledge it as its authors ask. The jobs of this fork can be
> generated and submitted on JURECA with
> [distillation_workspace](https://github.com/Tag-E/distillation_workspace).
>
> How to build quda_laph, with distillation_workspace or with CMake alone
> (`cmake -S source -B build -DQUDA_DIR=<QUDA install>`, then `cmake --build build`), is on the wiki page
> [Building](https://github.com/Tag-E/quda_laph/wiki/Building). The Ruby build scripts that the original README
> mentions below were removed: `source/CMakeLists.txt` now finds by itself most of what they set.
>
> A template of the input file is [`examples/input_template.xml`](examples/input_template.xml), and every task is
> described, with its tags and an example, on the wiki page
> [Tasks and input XML](https://github.com/Tag-E/quda_laph/wiki/Tasks-and-input-XML). They replace the sample input
> files that the original README mentions: upstream's folder `aux`, which held them (written for upstream's own
> machines) and an older copy of the README below, was removed from this fork.
>
> The original README follows.

Lattice QCD computations with stochastic Laph and distillation using the QUDA library.

Date: April 25, 2025
Version 1.0

Quda_laph carries out lattice QCD computations involving Laplacian-Heaviside (LapH) smeared
Wilson-type quarks.  It utilizes the QUDA library in order to carry out its calculations on GPUs.
It uses no other libraries, except HDF5 (in the future) and those needed by QUDA.
An installed library of QUDA is needed, compiled using the CUDA or ROCm toolkit.
The installed QUDA library does NOT need to be compiled with any of the USQCD helper libraries, 
such as QIO, QMP, QDP, or Chroma.  QUDA must be compiled with QUDA_INTERFACE_QDP=ON since QDP
ordering of the lattice sites is used on the hosts, but all other USQCD interfaces can be 
safely turned OFF. Either a serial or an MPI-based parallel implementation with or without 
OpenMP threads can be compiled.

IMPORTANT:  currently, you must use the develop branch of QUDA

Current remarks:
  -- This latest version uses a HostGlobal singleton instead of a NamedObjMap for
     persistent memory.  The user no longer needs to use  NOM_id for saving into
     memory.  
  -- Currently, there is a BUG in the split-grid communicator of QUDA that causes
     issues with peer-to-peer communications.  The bug can easily be avoided by using
     an MPI rank distribution that does not keep separate time slices on the same node.

There are few BLAS routines used on the CPU, so either gsl or openblas should be available
for the quda_laph compile.  There are ruby build scripts which provide cmake compilation
information and set needed macros.

Compilation macros:

- define either ARCH_PARALLEL or ARCH_SERIAL for parallel (MPI) or serial architecture
- define either USE_GSL_CBLAS or USE_OPENBLAS to use BLAS on the CPU

Once a quda_laph executable is created, it can be run as follows:

- (parallel)  mpirun -n 4 --host host1,host2,host3,host4  quda_laph  -npartitions 1 1 2 2 -i input.xml >& output.log
- (serial)    quda_laph -i input.xml >& output.log

The tasks to be performed by quda_laph must be specified in an input XML file.  The header
files provide information on the necessary form of the XML file.  Sample input XML files
are provided.

Remarks:

- Currently, only CLS gauge configurations can be read.  Support for SZIN format will come soon.

- A HostGlobal singleton is available for persistent memory between different tasks.

- (This fork) All output files are HDF5 files, written and read by all MPI ranks through parallel HDF5; their
  layout is described on the wiki page Output-files (https://github.com/Tag-E/quda_laph/wiki/Output-files).
  Upstream's binary IOMap files are no longer written.

- Tasks currently available are 
      - smearing the gauge field
      - computing the LapH eigenvectors 
      - computing quark perambulators
      - computing stochastic LapH quark sinks
