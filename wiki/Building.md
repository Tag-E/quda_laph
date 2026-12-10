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
