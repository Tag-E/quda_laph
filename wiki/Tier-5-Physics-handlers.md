**Tier 5 of 6**, in the folder [`source/tier5_handlers/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier5_handlers): the classes that do the computations: reading and smearing the gauge field, the LapH eigenvectors, noise and dilution, operations on fields, and the ordinary and generalized perambulators.

A file of this tier may include headers of this tier and of tiers 1 to 4, never of a higher tier. The rule and the other tiers are described on the [Home page](https://github.com/Tag-E/quda_laph/wiki#source-layout).

## Files

Each module (a header and its implementation, if it has one) has a page of its own.

| Page | Files |
| --- | --- |
| [read_gauge_field](https://github.com/Tag-E/quda_laph/wiki/read_gauge_field) | [`read_gauge_field.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/read_gauge_field.h), [`read_gauge_field.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/read_gauge_field.cc) |
| [gauge_configuration_handler](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_handler) | [`gauge_configuration_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gauge_configuration_handler.h), [`gauge_configuration_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gauge_configuration_handler.cc) |
| [gluon_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/gluon_smearing_handler) | [`gluon_smearing_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gluon_smearing_handler.h), [`gluon_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gluon_smearing_handler.cc) |
| [quark_smearing_handler](https://github.com/Tag-E/quda_laph/wiki/quark_smearing_handler) | [`quark_smearing_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.h), [`quark_smearing_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/quark_smearing_handler.cc) |
| [laph_noise](https://github.com/Tag-E/quda_laph/wiki/laph_noise) | [`laph_noise.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/laph_noise.h), [`laph_noise.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/laph_noise.cc) |
| [field_ops](https://github.com/Tag-E/quda_laph/wiki/field_ops) | [`field_ops.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/field_ops.h), [`field_ops.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/field_ops.cc) |
| [dilution_handler](https://github.com/Tag-E/quda_laph/wiki/dilution_handler) | [`dilution_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/dilution_handler.h), [`dilution_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/dilution_handler.cc) |
| [perambulator_handler](https://github.com/Tag-E/quda_laph/wiki/perambulator_handler) | [`perambulator_handler.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.h), [`perambulator_handler.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/perambulator_handler.cc) |
| [gen_perambulator_kernels](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_kernels) | [`gen_perambulator_kernels.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_kernels.h), [`gen_perambulator_kernels.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_kernels.cc) |
| [gen_perambulator_gpu](https://github.com/Tag-E/quda_laph/wiki/gen_perambulator_gpu) | [`gen_perambulator_gpu.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_gpu.h), [`gen_perambulator_gpu.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/gen_perambulator_gpu.cc) |
| [host_global](https://github.com/Tag-E/quda_laph/wiki/host_global) | [`host_global.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier5_handlers/host_global.h) |

## Overview

*To be written.*

---

Previous: [Tier 4: Physics metadata](https://github.com/Tag-E/quda_laph/wiki/Tier-4-Physics-metadata) · next: [Tier 6: Tasks and main driver](https://github.com/Tag-E/quda_laph/wiki/Tier-6-Tasks-and-main-driver)
