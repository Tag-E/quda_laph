*This page is still to be written.* It will describe the requirements (QUDA, CUDA, MPI, a host BLAS), the CMake options of `source/CMakeLists.txt`, and the build on JURECA with distillation_workspace.

## QUDA for this fork

The fork needs a QUDA whose `QudaInvertParam` has the field `clover_exponential`, which selects the exponentiated
clover term ([quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info#the-exponentiated-clover-term)).
Upstream QUDA does not have it (checked on its `develop` branch in June 2026): it comes from a fork of QUDA that
implements the exponentiated clover term, by a colleague of the maintainer, which is not public yet. With an upstream
QUDA, `source/tier4_info/quark_action_info.cc` does not compile. The README of upstream, which asks for QUDA's
`develop` branch, predates this option.

QUDA must also be built with `QUDA_CLOVER_DYNAMIC` and `QUDA_CLOVER_RECONSTRUCT` off, or the exponentiated term is
silently wrong; the build script of distillation_workspace does so by default
([Clover term build options](https://github.com/Tag-E/distillation_workspace/wiki/Clover-term-build-options)).

## The contraction of the generalized perambulators

The CMake option `GENPERAMB_CONTRACT` of `source/CMakeLists.txt`, added by this fork, chooses where the task
`LAPH_GENER_PERAMBULATORS` contracts its two legs:

| Value | Contraction | Needs |
| --- | --- | --- |
| `HOST` (default) | on the CPU, with the host BLAS of `HOSTCBLAS` ([gen_perambulator_kernels](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_kernels)) | nothing more; works with a CUDA or a HIP build of QUDA |
| `CUBLAS` | on the GPU, with cuBLAS ([gen_perambulator_gpu](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_gpu)) | a CUDA build of QUDA; links cuBLAS, the static CUDA runtime (the one QUDA uses) and the CUDA driver |

Any other value stops CMake. The results are the same up to rounding; `CUBLAS` is much faster when the contraction
matters (many momenta, insertion times or eigenvectors). If CMake finds OpenMP, it is linked, and the loops of the host
contraction use its threads. The build script of [distillation_workspace](https://github.com/Tag-E/distillation_workspace)
passes the option (`GENPERAMB_CONTRACT=HOST` or `CUBLAS`; its default is `CUBLAS`).
