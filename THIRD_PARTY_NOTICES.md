# Third-party notices

## Project license

The original C implementation, tests and packaging in deepcool-tiny-display are licensed under [MIT](LICENSE). The Windows executable also contains a separately licensed, unmodified PawnIO module. The Linux build contains no PawnIO code.

## PawnIO Modules

Copyright © 2025 namazso <admin@namazso.eu>. Licensed under the [GNU Lesser General Public License, version 2.1 or later](third_party/pawnio/LICENSE-LGPL-2.1.txt).

| File | Purpose |
| --- | --- |
| [AMDFamily17.bin](third_party/pawnio/AMDFamily17.bin) | Official signed module, 9,300 bytes, embedded verbatim as Windows RCDATA resource 101 |
| [AMDFamily17.p](third_party/pawnio/AMDFamily17.p) | Supplied Pawn source for the module |
| [LICENSE-LGPL-2.1.txt](third_party/pawnio/LICENSE-LGPL-2.1.txt) | Full license text |

SHA-256 of the supplied binary is `099dc01d6db97ea997fec4a461e191cc64b9d7ce47c9d2153c451c56c2adcf50`.

Keep this notice, the license and the corresponding source with Windows distributions. Provide the project sources and build scripts so recipients can rebuild the executable with a replacement resource. The [upstream repository](https://github.com/namazso/PawnIO.Modules) contains the module development files, including Pawn includes and build instructions. See also the [module releases](https://github.com/namazso/PawnIO.Modules/releases) and [PawnIO documentation](https://pawnio.eu/).

To rebuild, place the replacement module at the path referenced by [app.rc](src/win32/app.rc) in a separate source tree and run `make mingw` with MinGW-w64. The offline check expects the distributed module's size. The official PawnIO driver requires signed modules. The driver and optional [IntelMSR.bin](https://github.com/namazso/PawnIO.Modules/blob/main/IntelMSR.p) are obtained separately and are not distributed here.

## Interface references

The HID encoder is independently written from the public [AK](https://github.com/Nortank12/deepcool-digital-linux/blob/main/device-list/tables/ak-series.md) and [AG](https://github.com/Nortank12/deepcool-digital-linux/blob/main/device-list/tables/ag-series.md) field mappings. No GPL implementation is included. The Windows client uses the [PawnIO user-mode interface](https://github.com/namazso/PawnIO/blob/master/PawnIO/include/pawnio_um.h). The Linux client uses the kernel's [hidraw](https://docs.kernel.org/hid/hidraw.html) and [hwmon](https://docs.kernel.org/hwmon/sysfs-interface.html) interfaces.
