# Licensing

Our own code is under the **GNU General Public License v3.0 or later** (`LICENSE`). The CERN-OHL-S v2 parts by
Dag Lem keep their licence; our GPL code is marked as **"Available Components"** in the sense of CERN-OHL-S v2 §1.2
with respect to them. Dag Lem wrote to us on 2026-10-06: "I have no objections to you using my work, as long as the
(modified) work itself stays open and under the same license"; he does not dual-license.

Origin, licence as the files state it and our changes, per block: [PROVENANCE.md](PROVENANCE.md).

| Part | Where | Licence | Note |
|---|---|---|---|
| TRX64 Ultimate gateware, tools, CI, docs (ours) | everything not listed below | GPL-3.0-or-later | Available Components for the CERN-OHL-S parts |
| Frozen test copies of files of the cores that left, since T336 S9 | `tests/hostapp/render/logos/*.rgb565`, `tests/coreapp/golden/vc20/*`, `tests/coreapp/golden/c128_iectrace.toml`, `tests/hostapp/golden/roms_*.toml` | GPL-3.0-or-later (ours) | copied or cut down from the cores' repositories; no ROM content; origin of each: PROVENANCE.md section 11 |
| reDIP-SID, reDIP-CIA (incl. VIA) by Dag Lem | `vendor/icepi/c64_redip_sid/reDIP-SID`, `vendor/icepi/c64_redip_cia/reDIP-CIA` | CERN-OHL-S-2.0 | modifications stay open under CERN-OHL-S-2.0 |
| icepi-zero C64 core (Mateusz Nalewajski) | `vendor/icepi` (except the subfolders below) | GPL-3.0-or-later | |
| VIC-II Kawari | `vendor/icepi/vicii-kawari` | GPL-3.0 | |
| hdl-util HDMI | `vendor/icepi/hdmi` | MIT or Apache-2.0 | |
| usb_hid_host | `vendor/icepi/usb_hid_host` | Apache-2.0 | |
| Gideon's 1541 Ultimate FPGA sources and the software of his application that our applications compile | `vendor/gideon` (our own copy, in git; commit in `vendor/gideon/VENDOR.md`), `cores/c64u/gideon` | GPL-3.0 | FreeRTOS, lwIP, LVGL, FatFS, httpd inside it keep their own licences next to their files |
| Mbed TLS 3.6.8 (the host's HTTPS client, T239.4.2) | `vendor/mbedtls` (release, tarball sha256 and what was taken: `vendor/mbedtls/README.md`) | Apache-2.0 OR GPL-2.0-or-later | our file there: `include/mbedtls/mbedtls_config.h`; compiled into `registry.u2a` (T239.4.2 D9) through `apps/registry/src/https_tls_*.c` |
| libsmb2 (SMB2/3 client, T352), vendored | `vendor/libsmb2` (tag libsmb2-7.0.0, commit in `vendor/libsmb2/VENDOR.md`) | LGPL-2.1-or-later (links statically into our GPL-3.0 application, the combined work is GPL-3.0; LGPL-2.1 section 3 and "or later"); `md4c.c`: RSA Data Security MD4 licence (notice: "derived from the RSA Data Security, Inc. MD4 Message-Digest Algorithm"), `md5.c`, `aes_reference.c`, `portable-endian.h` public domain, `sha*.c`, `hmac*.c`, `usha.c` RFC 6234 / RFC 2104 reference code | none of ours: the text of the library is `vendor/libsmb2/LICENCE-LGPL-2.1.txt`, its source is in this repository. In the board's files libsmb2 is not linked into an application but sits in the separate file `/Flash/trx/netdrives.u2a` (`apps/netdrives`), which the host and the core applications load by name: a person can replace that file with one built from the source here (LGPL-2.1 section 6) |
| Host boot app: copies of Gideon's GPL files, our own code | `host-app` | GPL-3.0 (copies keep their headers; origin of every copy in `host-app/PROVENANCE.md`) | FreeRTOS, lwIP, LVGL, FatFS are linked from the copies in `vendor/gideon/software` under their own licences |
| Vendored cores (upstream trees, copied unchanged where the NOTICE says so), since T336 S9 in the repositories of the organisation [trx64-mc](https://github.com/trx64-mc) | `cores/<name>/rtl` (`release/external_cores.txt` names the repository of each core) | the licence the upstream files state, per core below; `NOTICE` and the licence texts (`COPYING`, `LICENSE`) are in each `rtl/` | our glue around each core (`layer2_<name>.v`, `trx/`, `gen/` generators) is GPL-3.0-or-later |
| NES (NES_MiSTer) | `trx64-mc/nintendo:cores/nes/rtl` | GPL-3.0 | T65 BSD-style |
| ZX Spectrum (ZX-Spectrum_MiSTer) | `trx64-mc/sinclair:cores/zx/rtl` | GPL-3.0 or later; YM2149 and T80 BSD-style | |
| ZX Spectrum Next | `trx64-mc/sinclair:cores/zxnext/rtl` | GPL-3.0 or later | |
| Super Nintendo (SNES_MiSTer) | `trx64-mc/nintendo:cores/snes/rtl` | GPL-3.0 by the repository's `LICENSE` (the files carry no header) | the S-SMP boot ROM is cut out, see NOTICE |
| Neo Geo (NeoGeo_MiSTer) | `trx64-mc/neogeo:cores/neogeo/rtl` | GPL-2.0 or later (furrtek files), GPL-3.0 (FX68K, jt10, jt49); T80 BSD-style | see NOTICE |
| Amstrad CPC (Amstrad_MiSTer) | `trx64-mc/cpc:cores/cpc/rtl` | GPL-2.0 or later | two files without licence text, see NOTICE |
| C16 / Plus 4 (C16Nano) | `trx64-mc/c264:cores/c264/rtl` | GPL-3.0 or later; T65 BSD-style | |
| Amiga 500 / 1200 (NanoMig) | `trx64-mc/amiga:cores/amiga/rtl`, `trx64-mc/amiga:cores/amiga1200/rtl` | mostly GPL-3.0 or later; FX68K GPL-3.0; TG68K LGPL-3.0 or later | files without licence text, see NOTICE |
| VIC-20 (VIC20Nano) | `trx64-mc/vc20:cores/vc20/rtl` | GPL-3.0 as a repository; three files carry "Replay hardware only" headers; T65 BSD-style | see NOTICE |

Distribution: the sources of every part go with a bitstream or app we publish, under the licence of that part. The host
update file (`.cfw`) and the cores (`.cor`) are published as built files with the source, without ROM images.
Rights holders who see a problem: please contact us, and we remove the part concerned.

Open: SPDX headers in our own source files (`SPDX-License-Identifier: GPL-3.0-or-later`) are not added everywhere;
the table above is the reference.
