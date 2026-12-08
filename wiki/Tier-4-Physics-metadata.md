**Tier 4 of 6**, in the folder [`source/tier4_info/`](https://github.com/Tag-E/quda_laph/tree/HEAD/source/tier4_info): the Info classes: each holds the parameters of one ingredient of the computation (gauge configuration, smearing, eigenvectors, noise, quark action, dilution, inverter, QUDA settings), read from the input XML.

A file of this tier may include headers of this tier and of tiers 1 to 3, never of a higher tier. The rule and the other tiers are described on the [Home page](https://github.com/Tag-E/quda_laph/wiki#source-layout).

## Files

Each module (a header and its implementation, if it has one) has a page of its own.

| Page | Files |
| --- | --- |
| [gauge_configuration_info](https://github.com/Tag-E/quda_laph/wiki/gauge_configuration_info) | [`gauge_configuration_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/gauge_configuration_info.h), [`gauge_configuration_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/gauge_configuration_info.cc) |
| [field_smearing_info](https://github.com/Tag-E/quda_laph/wiki/field_smearing_info) | [`field_smearing_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/field_smearing_info.h), [`field_smearing_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/field_smearing_info.cc) |
| [laph_eigen_info](https://github.com/Tag-E/quda_laph/wiki/laph_eigen_info) | [`laph_eigen_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/laph_eigen_info.h), [`laph_eigen_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/laph_eigen_info.cc) |
| [laph_noise_info](https://github.com/Tag-E/quda_laph/wiki/laph_noise_info) | [`laph_noise_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/laph_noise_info.h), [`laph_noise_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/laph_noise_info.cc) |
| [quark_action_info](https://github.com/Tag-E/quda_laph/wiki/quark_action_info) | [`quark_action_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/quark_action_info.h), [`quark_action_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/quark_action_info.cc) |
| [dilution_scheme_info](https://github.com/Tag-E/quda_laph/wiki/dilution_scheme_info) | [`dilution_scheme_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/dilution_scheme_info.h), [`dilution_scheme_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/dilution_scheme_info.cc) |
| [inverter_info](https://github.com/Tag-E/quda_laph/wiki/inverter_info) | [`inverter_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/inverter_info.h), [`inverter_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/inverter_info.cc) |
| [quda_info](https://github.com/Tag-E/quda_laph/wiki/quda_info) | [`quda_info.h`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/quda_info.h), [`quda_info.cc`](https://github.com/Tag-E/quda_laph/blob/HEAD/source/tier4_info/quda_info.cc) |

## Overview

*To be written.*

---

Previous: [Tier 3: I/O infrastructure](https://github.com/Tag-E/quda_laph/wiki/Tier-3-IO-infrastructure) · next: [Tier 5: Physics handlers](https://github.com/Tag-E/quda_laph/wiki/Tier-5-Physics-handlers)
