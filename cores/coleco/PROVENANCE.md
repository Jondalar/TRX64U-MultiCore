# Provenance

Rights holders who see a problem with any part listed here: please contact us, and we remove the part concerned.

No ROM, BIOS, cartridge or game data is in this repository, the CI artefacts or a `.cor` (`tools/check_no_roms.sh` checks the tree).

## Upstream ported core: ColecoVision_MiSTer

- URL: https://github.com/MiSTer-devel/ColecoVision_MiSTer
- Commit: 084cf4c88a857812857ea859ec01b507b3641f0c (2026-09-12)
- Taken: `rtl/` (the console, T80, vdp18, SN76489, YM2149) and the top-level `COPYING` (GPL-2.0 text, kept as `cores/coleco/rtl/src/COPYING`).
- Not taken: `ColecoVision.sv` (MiSTer top), `sys/`, `bios.mif` and every ROM, `pll*`, `sdram.sv`, `savestate*`, `bram.vhd`, `T80s.vhd`.
- Header terms are kept exactly as in the files (no header was edited). `COPYING` is GPL-2.0 and covers the MiSTer top level, which is not vendored;
  the vendored files carry their own BSD-style headers, which are GPL-compatible.
- Changes are listed in `cores/coleco/rtl/NOTICE` (two mechanical edits for Vivado). sha256 below is of the pristine upstream file at that commit
  (re-checked against a fresh clone of the commit on 2026-12-01).

| File (cores/coleco/rtl/src/) | Header terms, as written in the file | What we changed | sha256 of the pristine upstream file |
|---|---|---|---|
| COPYING | GNU GPL v2 text as shipped | unchanged | `dcc100d4161cc0b7177545ab6e47216f84857cda3843847c792a25289852dcaa` |
| T80/T80.vhd | Sorgelig 2018 / Daniel Wallner 2001-2002, BSD-style (header) | changed (see NOTICE: entity instantiation and T80 literal) | `22f0ad3961b2503501d4e9b9f2f2ded26d6279b56da07bde3c4c3809555c1841` |
| T80/T80_ALU.vhd | Sorgelig 2018 / Daniel Wallner 2001-2002, BSD-style (header) | unchanged | `8e1dfd1c47fc0ce4a902f3d789f657a93f2b9faa6a72df70e1f12f27649291b8` |
| T80/T80_MCode.vhd | Sorgelig 2018 / Daniel Wallner 2001-2002, BSD-style (header) | unchanged | `a73c512d7f03bc34759de560efe78c1813785c5ae3f52714df149455b876e5a5` |
| T80/T80_Reg.vhd | Sorgelig 2018 / Daniel Wallner 2001-2002, BSD-style (header) | unchanged | `b40f92eb96fc55fa0adc8ca1bbb20d99133ae1dfe3728b146e37ee00ef588783` |
| T80/T80pa.vhd | Sorgelig 2018 / Daniel Wallner 2001-2002, BSD-style (header) | changed (see NOTICE: entity instantiation) | `b159480ee539d1914c94d5d116863ded72ce68a1d06a5663034f146205c56b4d` |
| cv_addr_dec.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `e8b1c1c2e062f4e3de0f3901f8db5598a06c7c10b8d9abded35cc2d090645c89` |
| cv_bus_mux.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `e692307981af189885f71ea14041ca7c247eefbc10aeb070a6f7e16d23083847` |
| cv_clock.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `2576ecd10c4ae85d2a44b57ffe0d7a51ec25677b1aa6ab3787e5a35459c1806a` |
| cv_console.vhd | Arnim Laeuger 2006, BSD-style (header) | changed (see NOTICE: entity instantiation) | `f5f3aeccaacadc6fdf6d2563aec6447ca69a7867448220b7b04a641fe3a391b7` |
| cv_ctrl.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `15af9ade83b8bd67b466704a6e1dffe36a2fb180efadea99259a23eda3f87ce2` |
| cv_por.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `01e3813519a2218c203eb084e847c56dc4022b3c1aab1ec0b53e7c1c54b83bab` |
| sn76489_audio.vhd | Matthew Hagerty 2020, 3-Clause BSD (header) | unchanged | `94098b0acfc91e9bd89840d53eda20e6667c3b71412e97523e39c778a77bd4b6` |
| vdp18/COPYING | GNU GPL v2 text as shipped | unchanged | `dcc100d4161cc0b7177545ab6e47216f84857cda3843847c792a25289852dcaa` |
| vdp18/README | Arnim Laeuger, see COPYING | unchanged | `7bd892487a568f4cc7bc5b443f2a9d58de5c329b45f958fd9cd94ddddc006e5d` |
| vdp18/vdp18_addr_mux.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `8358e039221ec1ad39bbdf90957ad939f738c556957d796abc656594b0e68eb8` |
| vdp18/vdp18_clk_gen.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `6aa118d638f5612b60e911274b043883328b5fe8fc5c5aeec94425b3f4e816af` |
| vdp18/vdp18_col_mux.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `225f1ea7db3966dcb5f2c6cd327c7bc028551bc6a7532f9ea74556a01c170891` |
| vdp18/vdp18_col_pack-p.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `745a8aa589af166c5feeb5cf841f1c467d7d9d0debe895458fe72fcdbb5a3ec2` |
| vdp18/vdp18_core.vhd | Arnim Laeuger 2006, BSD-style (header) | changed (see NOTICE: entity instantiation) | `3b827ed5e8dde307ae66434fbc411388a7852f8d06e4d60f6a327b9a6ff1653f` |
| vdp18/vdp18_cpuio.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `b274121e8cb554b60f46b0916f658e942101f67b10e8844dbbbb23116b71cd06` |
| vdp18/vdp18_ctrl.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `6285e4c61ed023a7fad026d7376ab4ec82a2125c081200a47f4e0fc207fc84e0` |
| vdp18/vdp18_hor_vert.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `c4941da6792a2c4c2c7fe937567cb1c79b3edbe9e1482c3a91c313f155a4b152` |
| vdp18/vdp18_pack-p.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `e4c844f9d5b871a8384e4e96ff14022dc84a9333a5dedfed4692d76c919f5cb8` |
| vdp18/vdp18_pattern.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `a17f8ec8ea93c2ced5a70a3b9793268792f879ac2505d3e25454c5cecd5a0b48` |
| vdp18/vdp18_sprite.vhd | Arnim Laeuger 2006, BSD-style (header) | unchanged | `b57454a1ce20d3e36b01b87e369becfc2ec856fbb320400fdfc93356b4bb091a` |
| ym2149_audio.vhd | Matthew Hagerty 2020, 3-Clause BSD (header) | unchanged | `27e22ff597ede56cfa3d62c7b56407dd0e173660779c2e4aef5f6813b10c6c9f` |

## Copied from TRX64U-MultiCore

Alex Damhuis's host repository: https://github.com/Jondalar/TRX64U-MultiCore, GPL-3.0-or-later. Reference commit for the hashes below:
07729bd583780d64f209d94b502e1a6ef45e1f17. The port was made against host release 0.2.0; TODO(user): confirm that these files were copied
from that release (the hashes are of the files at 07729bd, they may differ from the 0.2.0 versions).

- `cores/coleco/rtl/trx/coleco_regs.v`: Copied from TRX64U-MultiCore (https://github.com/Jondalar/TRX64U-MultiCore, commit 07729bd583780d64f209d94b502e1a6ef45e1f17) by Alex Damhuis, GPL-3.0-or-later. Adapted from `cores/c264/rtl/trx/c264_regs.v` (sha256 `d612bdb434eec83517e11d8f52f76e48b699a45b42ea3cee240c46e32637761e`): ID, register map and core-specific registers changed.
- `cores/coleco/rtl/trx/coleco_pixw.v`: Copied from TRX64U-MultiCore (https://github.com/Jondalar/TRX64U-MultiCore, commit 07729bd583780d64f209d94b502e1a6ef45e1f17) by Alex Damhuis, GPL-3.0-or-later. Adapted from `cores/c264/rtl/trx/c264_pixw.v` (sha256 `28acf060577b69cd8a04fa83a66e155cf570e2cc8d9559172e3d0a5903680e5f`): VDP picture geometry and RGB565 packing.
- `cores/coleco/rtl/trx/coleco_audio.v`: Copied from TRX64U-MultiCore (https://github.com/Jondalar/TRX64U-MultiCore, commit 07729bd583780d64f209d94b502e1a6ef45e1f17) by Alex Damhuis, GPL-3.0-or-later. Adapted from `cores/c264/rtl/trx/c264_audio.v` (sha256 `850c8e788168d8de574898679ed1e20c415e7fc035f40da026a33549ba6c8286`): input width and source (SN76489 plus AY).
- `cores/coleco/layer2_coleco.v`: Copied from TRX64U-MultiCore (https://github.com/Jondalar/TRX64U-MultiCore, commit 07729bd583780d64f209d94b502e1a6ef45e1f17) by Alex Damhuis, GPL-3.0-or-later. Generated by `cores/coleco/gen_layer2_coleco.py` from `cores/apple2/layer2_apple2.v` (sha256 `566dc4933dec55220b351aac5402dbb1cbb685944a2a5be9a3fc65dcf7139959`): exact-count text edits, 1541 and IEC removed.
- `tools/check_no_roms.sh`: Copied from TRX64U-MultiCore (https://github.com/Jondalar/TRX64U-MultiCore, commit 07729bd583780d64f209d94b502e1a6ef45e1f17) by Alex Damhuis, GPL-3.0-or-later. Unchanged (sha256 `5c970265707615cf519a32ae52cdd4b488d244e2e6e26f3dfb33fd90ffed2ef9`). Its content rules target Apple //e ROMs; the generic checks are not ColecoVision specific. TODO(user): decide whether to add ColecoVision BIOS hashes.
- `LICENSE`: the GPL-3.0 text, identical to the host repository's `LICENSE` (sha256 `3972dc9744f6499f0f9b2dbf76696f2ae7ad8af9b23dde66d6af86c9dfb36986`).

The other files under `cores/coleco/rtl/trx` (coleco_core.v, coleco_machine.vhd, coleco_nco.v, coleco_mem.v, coleco_win.v, coleco_ctrl.v),
`coreapp/cores/coleco.cc`, `coleco_regs.h`, `register_coleco.py`, `sim/` and `core_sources.tcl`/`synth_check.tcl` were written for this project. Their headers
say whether they follow a host circuit (`amiga_fb.v`, `vc20_regs.vhd`); no text of those is claimed beyond what the headers state. TODO(user): confirm.

## Licence

GPL-3.0-or-later for everything we wrote and for the files adapted from the host's `c264` core (Alex Damhuis confirmed). Vendored upstream files keep their own notices.
