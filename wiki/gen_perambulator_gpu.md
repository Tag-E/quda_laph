**[Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)** · files: [`source/tier5_handlers/gen_perambulator_gpu.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_gpu.h), [`source/tier5_handlers/gen_perambulator_gpu.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_gpu.cc)

> **Origin:** written for this fork; not part of upstream quda_laph. Its validation is ongoing
> ([details](#origin)).

The GPU version of the contraction of the generalized perambulators, with cuBLAS. It computes the same sums as the
host kernel `contractTimeSliceAllMomenta` of
[gen_perambulator_kernels](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_kernels#the-spin-resolved-contraction),
but keeps the large sink leg on the GPU and does the matrix products there. It is compiled only when quda_laph is built
with the CMake option `-DGENPERAMB_CONTRACT=CUBLAS`; otherwise the files are empty and the host kernel is used.

## Overview

### Why

In production runs the contraction on the host took about as long as everything else together (441 s against 483 s
in the run that motivated the change), while the GPU was idle: the matrix products, about all of its floating-point
work, ran in the host BLAS. They are large products of complex matrices, which a GPU does far faster.

### The algorithm

For every sink leg ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#the-sink-leg)):

1. the spin-split slices of the sink leg, $`{(3V) \times (4N_a)}`$ matrices with $`{N_a = 4N_\mathrm{ev}}`$, are copied
   to the GPU once (`uploadSinkSlice`) and stay there while that sink leg is in use;
2. at the first contraction of a slice, its phases are copied to the GPU "color-expanded": a $`{(3V) \times N_q}`$
   table whose column $`{i_q}`$ holds $`{e^{-iq\cdot x}}`$ at the three rows of each site (`setSlicePhases`).

For every chunk of $`{n_b}`$ source-leg solutions and every slice (`contract`):

3. the spin-split slice of the source leg, $`{(3V) \times (4n_b)}`$, is copied to the GPU;
4. for each momentum, `cublasZdgmm` multiplies its rows by the phases, $`{F_q = \mathrm{diag}(\mathrm{phase}_q)\, F}`$;
   the matrices of $`{N_{qc}}`$ momenta are placed side by side;
5. **one** `cublasZgemm` computes $`{D = B^\dagger [F_{q_1}\, F_{q_2} \dots]}`$ for these $`{N_{qc}}`$ momenta at once:
   the momenta are folded into the columns, so the sink leg is read once per group (once in all when the group
   holds all the momenta) and the product is large;
6. $`{D}`$ is copied back, and projected onto the spin matrices on the host, by the same function as in the host
   path (`projectSpinMatrices`).

The number $`{N_{qc}}`$ of momenta per product is the largest that keeps the work buffers of a chunk (the copy of
$`{F}`$, and per momentum one $`{F_q}`$ and one block of $`{D}`$) below 2 GiB per rank (`momentumChunk`), but at least 1. The resident
sink leg and phase tables come on top; the handler prints their size for each sink time
([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#memory-and-cost)). When the next
sink leg is computed, `clearSinkLeg` frees the slices and the phase tables of the previous one, so the GPU holds one
sink leg at a time.

### Which GPU

QUDA chooses the GPU of each rank. The constructor finds it from the CUDA context that QUDA made current
(`cuCtxGetCurrent`, `cuCtxGetDevice`), and identifies it by its PCI bus id, which the CUDA runtime translates into its
own device number (`cudaDeviceGetByPCIBusId`); then `cudaSetDevice`. This does not depend on how the driver and the
runtime number the GPUs, nor on which copy of the runtime is linked (QUDA links the static runtime, `CUDA::cudart_static`,
and quda_laph links the same one). If there is no current context, the runtime's current device is used, with a
warning (`Warning: GPU contraction could not find QUDA's CUDA context; using device N`). The log names the GPU of
rank 0.

### Timing

cuBLAS only queues work on the GPU, and a copy from ordinary host memory to the GPU may return before it has ended;
the code waits (`cudaDeviceSynchronize`) before each timer is stopped, so that the times of the phases, the product
and the copies are those of the GPU work. The copy time also counts the upload of the sink leg. Every CUDA or cuBLAS
error of an allocation, a copy or a computation stops the run with its text (the frees are not checked, and a failed
query of the driver context falls back as [above](#which-gpu)); a failed allocation also prints the free memory of the GPU
(`cannot allocate ... GB ... GPU memory free = ...`), since QUDA (gauge field, clover term, multigrid) usually holds
most of it.

### Building

```text
cmake ... -DGENPERAMB_CONTRACT=CUBLAS     (default: HOST)
```

defines `USE_CUBLAS_CONTRACTION` and links cuBLAS, the static CUDA runtime and the CUDA driver, from the CUDA toolkit
that QUDA found ([Building](https://github.com/Tag-E/quda_laph/wiki/Building#the-contraction-of-the-generalized-perambulators)).
No CUDA kernel of its own is compiled: cuBLAS is called from ordinary C++, and the header declares cuBLAS's handle type
itself, so that files that include it need no CUDA include path. The GPU path needs a CUDA build of QUDA; HIP is not
supported (`HOST` works with a HIP build of QUDA too).

## Classes and functions

`GpuGenPerambContraction` is in the namespace `LaphEnv`; it cannot be copied.

| Member | What it does |
| --- | --- |
| `GpuGenPerambContraction()` | Selects QUDA's GPU ([above](#which-gpu)) and creates the cuBLAS handle. |
| `~GpuGenPerambContraction()` | Frees all its GPU memory and the handle. |
| `getDevice()`, `getDeviceName()` | The device number and name, for the log. |
| `uploadSinkSlice(tg, Bs, n)`, `hasSinkSlice(tg)` | Copies the sink-leg slice of global time `tg` to the GPU (replacing an earlier copy); waits for the copy. |
| `setSlicePhases(tg, phases, indices)`, `hasSlicePhases(tg)` | Builds and copies the color-expanded phase table of slice `tg`. |
| `clearSinkLeg()` | Frees all sink-leg slices and phase tables. |
| `residentBytes()` | GPU memory of the slices and tables. |
| `contract(tg, Na, Fs, nb, V, nQ, nQc, PG, out, timers)` | The contraction of one chunk on slice `tg`, for all momenta (in groups of `nQc`) and matrices; the same output layout as `contractTimeSliceAllMomenta`. Stops the run if the slice or its phases are not on the GPU, or if the sizes differ. |
| `static momentumChunk(V, Na, nb, nQ, maxbytes)`, `static workBytes(V, Na, nb, nQc)` | The number of momenta per product for a memory budget; the bytes of the work buffers. |

## Usage

In [`source/tier5_handlers/perambulator_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.cc),
`computeGenPerambulators` creates the object (`gpuContract.reset(new GpuGenPerambContraction())`) and destroys it at
the end, which gives the memory back to QUDA; `computeSinkLeg` uploads each new sink leg; `contractAndWrite` calls,
instead of the host kernel:

```cpp
       if (!gpuContract->hasSlicePhases(tg)){
          gpuContract->setSlicePhases(tg,*momPhases,sliceSites.at(tg));}
       gpuContract->contract(tg,Na,Fslice.data(),nbk,V,nMoms,nQc,PG,
                             res.data()+size_t(jt)*tblk,&parttimes);
```

The MPI sum and the writing of the records are the same in both paths.

## Notes

- **The host keeps its copy of the sink leg** in the GPU build as well (it is not used there); the host memory is
  that of the host path.
- **The copies use ordinary (pageable) host memory**; page-locked buffers would copy faster if the copy time
  matters, and the projection stays on the host. These are possible improvements, not errors.
- **The results agree with the host path up to rounding**, not bit by bit: the sums are done in another order.

## Origin

- **Author.** Written for this fork by its maintainer, [Tag-E](https://github.com/Tag-E); it is not part of
  upstream quda_laph.
- **Commits.** [305cc6c](https://github.com/Tag-E/quda_laph/commit/305cc6c) (December 2026, "Move the generalized
  perambulator contraction to the GPU (cuBLAS) and time its parts") created the module, the CMake option and the
  timers; [f8eecd2](https://github.com/Tag-E/quda_laph/commit/f8eecd2) ("Fix review findings in the GPU contraction
  ...") freed the phase tables with the sink leg, added the synchronisations before the timers stop, and corrected
  comments; the move into tier folders, [a6775f1](https://github.com/Tag-E/quda_laph/commit/a6775f1), changed the
  include paths.
- **How this was checked.**
  - *When it was written* (recorded in the design note of 305cc6c, [Development](https://github.com/Tag-E/quda_laph/wiki/Development#the-forks-design-notes)): syntax checks of both build
    configurations, and a host test in which the CUDA and cuBLAS functions were replaced by plain loops: the GPU path
    agreed with the host path and with a brute-force sum to about $`{10^{-15}}`$, for several groupings of the
    momenta, and two deliberately wrong versions were caught.
  - *For these pages*, a test program built on the sources of tiers 1 to 5 in the CUBLAS configuration, with stand-ins
    for CUDA and cuBLAS written from their definitions, checked: the GPU contraction against the host one for 1, 3 and
    all momenta per product (and more than all, which is clamped), the number of products, the device found from the
    context and the fallback with its warning, the memory accounting, that every allocation is freed, the errors for a
    missing slice, for other sizes and for a failed allocation, and the memory budget. The whole handler then ran on a
    toy lattice in this configuration, with the same agreement with the definition as the host path
    ([perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler#validation)). Deliberate
    changes to a copy of the code (a transpose instead of the adjoint, the wrong phase column, a missing free, a
    missing upload) were each caught.
  - *On the cluster*: the CUBLAS build runs, and the contraction is much faster than on the host. Its records have
    **not** yet been compared with those of a HOST build.
