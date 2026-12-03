# Credits

The console is vendored from [MiSTer-devel/ColecoVision_MiSTer](https://github.com/MiSTer-devel/ColecoVision_MiSTer)
commit 084cf4c88a857812857ea859ec01b507b3641f0c (2026-09-12), see `cores/coleco/rtl/NOTICE`:

- Arnim Laeuger: fpgacolecovision (`cv_*.vhd`) and the TMS9918A/9928A `vdp18`.
- Daniel Wallner, MikeJ, Sorgelig and others: the T80 Z80.
- Matthew Hagerty: SN76489 and YM2149 sound.
- MiSTer-devel contributors: the SGM, MegaCart and SG-1000 additions in the console.
- Alex Damhuis (Jondalar): the TRX64U-MultiCore host (https://github.com/Jondalar/TRX64U-MultiCore); `coleco_regs.v`, `coleco_pixw.v` and
  `coleco_audio.v` are adapted from the `cores/c264/rtl/trx` files (see PROVENANCE.md).
- OldMan2525: the TRX64U-MultiCore port (glue in `rtl/trx`, `layer2_coleco.v`, the first application descriptor, the simulation benches).

Each vendored file's own header is authoritative.
