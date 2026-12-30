# T398 — Our cores name the known dumps of their ROMs, and each checksum says where it comes from

**Status:** PROPOSED (2026-12-30).
**Repo:** the core repositories of trx64-mc (`cores/<id>/app/desc.toml`). Nothing in TRX64U-MultiCore's code or in the SDK.
**Number:** T398.
**Origin:** issue #517; the open part of [T378](T378-rom-checksums.md) (D8).
**Depends on:** SDK 0.10.0 (the field; every core repository pins 0.10.0 or 0.10.1), T391 D4 (the `[[rom]]` row of `gba`).
**Milestone:** M3, release 0.4.1; a core's users get it with that core's next release.
**Architecture:** open.

---

## §1 The problem

Searched on 2026-12-30 in the `main` of the 18 core repositories of trx64-mc and in `cores/` of this repository:

- **P1** No description has a `sha1` list. So F8's ROM import finds a file for our cores by its name only, although host 0.4.0 finds a listed
  dump under any name (T378 S1).
- **P2** For the same reason no menu says which version a ROM is (T378 S4).

The comment on #517 says MSX and MSX2 have checksums. Their descriptions have no `[[rom]]` row; the SHA-1 they show come from the code that
reads the machine's ROM pack (`cores/msx2/app/lib/msxpack.cc`), which the import does not use.

No core of this repository has a `[[rom]]` row. The rows are in: amiga (`amiga`, `amiga1200`), apple2, atari800, c128, c264, c64scpu, cpc,
exelvision, gameboy (`gba`), lynx, neogeo, pet, sinclair (`zx`), vc20.

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1, P2 | Each core's `.cor` holds exactly the sums of §6 for its roles | the core repository's lint (`descrec.py` compiles the list); `tools/cor_pack.py check` of the new `.cor` lists them; compared with §6 by script | core repository |
| S2 | P1 | A listed dump under another name is imported and named | proven for the field by T378 S1 (host test, emulator); no new run per core | — |
| S3 | P1 | A host of 0.3.2 to 0.3.10, released before the field, reads the new `.cor` as before; 0.4.0 reads it with its sums | `tests/hostapp/rom_sums_readers.py` (made-up cores, the released readers) | by hand, once (result in §5) |
| S4 | P1 | A file that is not listed and has a fitting name and size is taken as before | T378 S2 (host and core tests) | — |

## §3 Decision

- **D1** Every `[[rom]]` row and `[romset]` gets the sums of §6 that carry its role. A row without a public sum gets none and is named in §4.
  No row, name or size changes.
- **D2 A sum is taken only from a public list, never computed from a file and never from memory.** §6 names file and line:
  `M` = MAME, tag `mame0280`, the driver's source file (under `src/mame/` or `src/devices/`); `W` = WinUAE `rommgr.cpp` at `bfac746cd4b0`;
  `L` = libretro-database `dat/System.dat` at `a5a2ece03e18`; `R` = retrobios `emulators/vice-standalone.yml` at `f51802ab3157` (the files VICE
  ships, by VICE's name); `<core> README` = the maintainer's README of the core's repository (`main`, 2026-12-30). VICE's own documentation
  states no checksums.
- **D3 Seven sums stand on `R` alone** (the three joined PET BASICs, the PET BASIC 1 KERNAL, the 4040 and 8250 DOS, VICE's 64K SuperCPU ROM):
  MAME lists the chips these files are joined from, not the file. They are kept: a wrong sum refuses no file, it only fails to name one.
- **D4 Three sums with a remark:** MAME marks the Lynx boot ROM `BAD_DUMP` (it is the file libretro and the core's README name); the 32 KiB
  `128.rom` of `zx` is listed by libretro alone (`ep128emu/roms/zx128.rom`; MAME splits it in two halves); `c64scpu`'s SuperCPU ROM 1.4 is
  libretro's alone.
- **D5 Labels** are those of §6, at most 23 characters, the preferred dump first. Where a core has a name for that version the first word of
  the label is in it (T378 D5).
- **D6** [T378-sha1-rows.md](T378-sha1-rows.md) gives way to §6 (one list): it is removed when this is built. Its values were looked up again
  in the four sources on 2026-12-30: all found.
- **D7 The field's limits** (`tools/descrec.py`, the same in the SDK): a list in a `[[rom]]` or the `[romset]`; each entry 40 hex digits and, if
  wanted, a blank and a label of 1 to 23 printable ASCII characters; no sum twice in one list; 128 per core (the most here: `pet`, 24). The sums
  go into record 11 of the `.cor`; record 6 stays byte for byte.
- **D8 Old hosts (run on 2026-12-30, `rom_sums_readers.py v0.3.0 ... v0.3.10`, and `v0.4.0` in a run before it):** 0.3.2 to 0.3.10 read a
  `.cor` with the list exactly as the one without it. 0.4.0 reads it and the sums (the script prints `FAIL` for that tag, because it expects
  no sums from a released reader; the only difference in its output are the `sum of rom` lines). **0.3.0 and 0.3.1 refuse the file**
  (`not a valid core bundle`, `application: SHA-256 mismatch: the file is damaged`), while they read the same core without the list. T378's
  proof began at 0.3.5. Kept: whether those two hosts take today's cores at all was not checked; the core READMEs that name a minimum say
  0.3.8. For Alex to see.

## §4 Out

Roles that get no sum, because no list named in D2 states one for that file:

| Core | Role | File | Why |
|---|---|---|---|
| apple2 | System ROM | `apple2e.rom` (16 KiB) | MAME lists the two 8 KiB chips, not the joined file |
| apple2 | Video ROM | `apple2e-video.rom` (8 KiB) | MAME lists 4 KiB character chips for the US machines |
| c128 | C128 system ROM image | 73,728 bytes | the joined image; its six parts have sums |
| cpc | OS and BASIC of 464, 664, 6128 (6 rows) | 16 KiB each | MAME and libretro list the 32 KiB file of both |
| exelvision | Exelmemoire CROS, EXL135 disk boot ROM | 8 KiB | not listed; the README says "not checked" |
| pet | 4040 and 8250 controller | 2 KiB | MAME lists 1 KiB chips |

Single versions left out: `sp-s1.sp1` of `neogeo` (MAME 0280 has no file of that name); the 64 KiB zoom table; Atari BASIC rev A and the XL OS
that MAME marks "Rev. 3B ?"; the PET editor `edit-4-40-b-60Hz.ts.bin`; the joined 1571 ROM `318047-02`.

Also out: ROMs that a core's code loads without a row (the SNES DSP chips, the MSX machine pack, the Game Boy boot ROMs); community cores
outside trx64-mc; a release of any core only for this.

## §5 Decisions taken while building


## §6 The sums

| Core | Role | Dump (label) | SHA-1 | Source |
|---|---|---|---|---|
| c264 | KERNAL | 318004-05 PAL | `7c7e07f016391174a557e790c4ef1cbe33512cdb` | M plus4.cpp:1141; R 1853 |
| c264 | KERNAL | 318004-04 PAL | `514ad3c29d01a2c0a3b143d9c1d4143b1912b793` | M plus4.cpp:1139 |
| c264 | KERNAL | 318004-03 PAL | `97814dab9d757fe5a3a61d357a9a81da588a9783` | M plus4.cpp:1137 |
| c264 | NTSC KERNAL | 318005-05 NTSC | `a3d9e5be091b98de39a046ab167fb7632d053682` | M plus4.cpp:1112; R 1865 |
| c264 | NTSC KERNAL | 318005-04 NTSC | `5df52c693387c0e2b5d682613a3b5a65477311cf` | M plus4.cpp:1110 |
| c264 | BASIC | 318006-01 | `161c96b4ad20f3a4f2321808e37a5ded26a135dd` | M plus4.cpp:1070; R 1841 |
| c264 | Function ROM low (Plus/4) | 317053-01 | `3b69f6e7cb4c18bb08e203fb18b7dabfa853390f` | M plus4.cpp:1091; R 1817 |
| c264 | Function ROM high (Plus/4) | 317054-01 | `0ad7ac2db7da692d972e586ca0dfd747d82c7693` | M plus4.cpp:1092; R 1829 |
| c264 | 1541 drive | 325302-01+901229-05 | `ab16f56989b27d89babe5f89c5a8cb3da71a82f0` | M c1541.cpp:287; R 3394 |
| c264 | 1541 drive | 251968-03 1541-II | `d3b78c3dbac55f5199f33f3fe0036439811f7fb3` | M c1541.cpp:283; R 3416 |
| c264 | 1541 drive | 251968-02 1541C | `38a7a489c7bbc8661cf63476bf1eb07b38b1c704` | M c1541.cpp:263 |
| c264 | 1541 drive | 251968-01 1541C | `8e893932de8cce244117fcea4c46b7c39c6a7765` | M c1541.cpp:261 |
| c264 | 1571 drive | 310654-05 | `f1be619c106641a685f6609e4d43d6fc9eac1e70` | M c1571.cpp:86; R 3438 |
| c264 | 1571 drive | 310654-03 | `e649ef4419d65829d2afd65e07d31f3ce147d6eb` | M c1571.cpp:84 |
| c264 | 1571 drive | 318047-01 1571CR | `14ee7a0fb7e1c59c51fbf781f944387037daa3ee` | M c1571.cpp:110; R 3449 |
| c264 | 1581 drive | 318045-02 | `01228eae6f066bd9b7b2b6a7fa3f667e41dad393` | M c1581.cpp:55; R 3460 |
| c264 | 1581 drive | 318045-01 | `3fc088349ab83e8f5948b7670c866a3c954e6164` | M c1581.cpp:53 |
| amiga | Kickstart (romset) | 1.3 (34.5) A500/A2000 | `891e9a547772fe0c6c19b610baf8bc4ea7fcb785` | M amiga.cpp:2413; W 152; L 111 |
| amiga | Kickstart (romset) | 1.2 (33.180) A500 | `11f9e62cf299f72184835b7b2a70a16333fc0d88` | M amiga.cpp:2410; W 150; L 108 |
| amiga | Kickstart (romset) | 1.2 (33.166) A1000 | `6a7bfb5dbd6b8f179f03da84d8d9528267b6273b` | W 148 |
| amiga | Kickstart (romset) | 2.04 (37.175) A500+ | `c5839f5cb98a7a8947065c3ed2f14f5f42e334a1` | M amiga.cpp:2416; W 160; L 114 |
| amiga | Kickstart (romset) | 2.05 (37.350) A600 | `02843c4253bbd29aba535b0aa3bd9a85034ecde4` | M amiga.cpp:2541; W 166; L 115 |
| amiga | Kickstart (romset) | 2.05 (37.300) A600HD | `f72d89148dac39c696e30b10859ebc859226637b` | M amiga.cpp:2539; W 164 |
| amiga | Kickstart (romset) | 2.05 (37.299) A600 | `87508de834dc7eb47359cede72d2e3c8a2e5d8db` | M amiga.cpp:2537; W 162 |
| amiga | Kickstart (romset) | 3.1 (40.63) A500/A600 | `3b7f1493b27e212830f989f26ca76c02049f09ca` | M amiga.cpp:2418; W 185; L 112 |
| amiga | Kickstart (romset) | 3.1.4 (46.143) A500 | `d81cd6f131040895843d9dfa95a45bc95edd9704` | W 243 |
| amiga | Kickstart (romset) | 3.1.4-1 (46.143) A500 | `8a2405087ce182225656dd0b93069c45743f9e34` | W 224 |
| amiga | Kickstart (romset) | 3.2 (47.96) A500 | `b88e364daf23c9c9920e548b0d3d944e65b1031d` | M amiga.cpp:2423; W 262 |
| amiga | Kickstart (romset) | 3.2.1 (47.102) A500 | `8f64ada68a7f128ba782e8dc9fa583344171590a` | M amiga.cpp:2425; W 281 |
| amiga | Kickstart (romset) | 3.2.2 (47.111) A500 | `7d5ebe686b69d59a863cc77a36b2cd60359a9ed2` | M amiga.cpp:2427 |
| amiga | Kickstart (romset) | 3.2.3 (47.115) A500 | `a9d51491d4b1356673621b61f789aed979bd01be` | W 311 |
| amiga1200 | Kickstart (romset) | 3.1 (40.68) A1200 | `e21545723fe8374e91342617604f1b3d703094f1` | W 187; L 113 |
| amiga1200 | Kickstart (romset) | 3.0 (39.106) A1200 | `70033828182fffc7ed106e5373a8b89dda76faa5` | W 173; L 116 |
| amiga1200 | Kickstart (romset) | 3.1.4 (46.143) A1200 | `ef36c4638ee45de6bb93701761216c958cd0d57b` | W 227 |
| amiga1200 | Kickstart (romset) | 3.1.4-1 (46.143) A1200 | `6355a9ed5dc840422f9b73308a91be0d0bb506bd` | W 208 |
| amiga1200 | Kickstart (romset) | 3.2 (47.96) A1200 | `5b2982876fec2166673be447643881262c84090e` | W 246 |
| amiga1200 | Kickstart (romset) | 3.2.1 (47.102) A1200 | `0984fc0df07dc0585db0923d580629f70fca420d` | W 265 |
| amiga1200 | Kickstart (romset) | 3.2.2 (47.111) A1200 | `d9622547d84741b52c5472607f9aca75565cbba3` | W 284 |
| amiga1200 | Kickstart (romset) | 3.2.3 (47.115) A1200 | `3f48ef0eca607855d7872796ba886d7889451fad` | W 303 |
| amiga1200 | Kickstart (romset) | 3.1 (40.68) A4000 | `5fe04842d04a489720f0f4bb0e46948199406f49` | W 197; L 118 |
| amiga1200 | Kickstart (romset) | 3.0 (39.106) A4000 | `f0b4e9e29e12218c2d5bd7020e4e785297d91fd7` | W 177; L 117 |
| amiga1200 | Kickstart (romset) | 3.1 (40.63) A500/A600 | `3b7f1493b27e212830f989f26ca76c02049f09ca` | M amiga.cpp:2418; W 185; L 112 |
| amiga1200 | Kickstart (romset) | 2.04 (37.175) A500+ | `c5839f5cb98a7a8947065c3ed2f14f5f42e334a1` | M amiga.cpp:2416; W 160; L 114 |
| amiga1200 | Kickstart (romset) | 1.3 (34.5) A500/A2000 | `891e9a547772fe0c6c19b610baf8bc4ea7fcb785` | M amiga.cpp:2413; W 152; L 111 |
| vc20 | BASIC | 901486-01 | `587d1e90950675ab6b12d91248a3f0d640d02e8d` | M vic20.cpp:970; R 1640 |
| vc20 | KERNAL | 901486-07 PAL | `ce0137ed69f003a299f43538fa9eee27898e621e` | M vic20.cpp:1009; R 1700 |
| vc20 | NTSC KERNAL | 901486-06 NTSC | `06de7ec017a5e78bd6746d89c2ecebb646efeb19` | M vic20.cpp:990; R 1688 |
| vc20 | NTSC KERNAL | 901486-02 VIC-1001 | `c9ead45e6674d1042ca6199160e8583c23aeac22` | M vic20.cpp:973; R 1676 |
| vc20 | CHAR | 901460-03 | `4fd85ab6647ee2ac7ba40f729323f2472d35b9b4` | M vic20.cpp:995; R 1652 |
| vc20 | CHAR | 901460-02 VIC-1001 | `dae61ac03065aa2904af5c123ce821855898c555` | M vic20.cpp:976; R 1664 |
| vc20 | 1541 drive | 325302-01+901229-05 | `ab16f56989b27d89babe5f89c5a8cb3da71a82f0` | M c1541.cpp:287; R 3394 |
| vc20 | 1541 drive | 251968-03 1541-II | `d3b78c3dbac55f5199f33f3fe0036439811f7fb3` | M c1541.cpp:283; R 3416 |
| vc20 | 1541 drive | 251968-02 1541C | `38a7a489c7bbc8661cf63476bf1eb07b38b1c704` | M c1541.cpp:263 |
| vc20 | 1541 drive | 251968-01 1541C | `8e893932de8cce244117fcea4c46b7c39c6a7765` | M c1541.cpp:261 |
| vc20 | JiffyDOS VC-20 KERNAL | JiffyDOS PAL | `5a03623a4b855531b8bffd756f701306f128be2d` | M vic20.cpp:1011 |
| vc20 | JiffyDOS VC-20 NTSC KERNAL | JiffyDOS NTSC | `83fb83e97b5a840311dbf7e1fe56fe828f41936d` | M vic20.cpp:992 |
| vc20 | JiffyDOS 1541 ROM | JiffyDOS 6.01 1541-II | `b1a5b826304d3df2a27d7163c6a81a532e040d32` | M c1541.cpp:289; L 124 |
| vc20 | JiffyDOS 1541 ROM | JiffyDOS 6.01 SX-64 | `36ccb9ff60328c4460b68522443ecdb7f002a234` | M c1541.cpp:315 |
| vc20 | 1571 drive | 310654-05 | `f1be619c106641a685f6609e4d43d6fc9eac1e70` | M c1571.cpp:86; R 3438 |
| vc20 | 1571 drive | 310654-03 | `e649ef4419d65829d2afd65e07d31f3ce147d6eb` | M c1571.cpp:84 |
| vc20 | 1571 drive | 318047-01 1571CR | `14ee7a0fb7e1c59c51fbf781f944387037daa3ee` | M c1571.cpp:110; R 3449 |
| vc20 | 1581 drive | 318045-02 | `01228eae6f066bd9b7b2b6a7fa3f667e41dad393` | M c1581.cpp:55; R 3460 |
| vc20 | 1581 drive | 318045-01 | `3fc088349ab83e8f5948b7670c866a3c954e6164` | M c1581.cpp:53 |
| pet | BASIC | 901465-23-20-21 BASIC 4 | `d70bec479e1e3a0d0908a4897066e9959bbc11c8` | R 2043 |
| pet | BASIC | 901465-01-02 BASIC 2 | `9322a9f0354b9049847d98d3a045fbec860a6264` | R 2031 |
| pet | BASIC | 901439-09-05-02-06 | `3be9cd41b646fefa00d80f1c3433a06146e97c59` | R 2019 |
| pet | Editor | 901499-01 40N 60Hz | `8cbf086c1ce4dfb2a2fe24c47476dfb878493dee` | M pet.cpp:2204 |
| pet | Editor | 901498-01 40N 50Hz | `05af284c914d53a52987b5f602466de75765f650` | M pet.cpp:2248; R 2139 |
| pet | Editor | 901474-03 80B 60Hz | `c605fa343fd77c73cbe1e0e9567e2f014f6e7e30` | M pet.cpp:2288 |
| pet | Editor | 901474-04 80B 50Hz | `66887061b6c4ebef7d6efb90af9afd5e2c3b08ba` | M pet.cpp:2305 |
| pet | Editor | 901447-24 BASIC 2 N | `5e5502ce32f5a7e387d65efe058916282041e54b` | M pet.cpp:2134; R 2103 |
| pet | Editor | 901474-01 BASIC 2 B | `174ace3a8c0348cd21d39cc864e2adc58b0101a9` | M pet.cpp:2156; R 2115 |
| pet | Editor | 901439-03 BASIC 1 | `f02f5fb492ba93dbbd390f24c10f7a832dec432a` | M pet.cpp:2115; R 2091 |
| pet | KERNAL | 901465-22 BASIC 4 | `96a0fa56e0c937da92971d9c99d504e44e898806` | M pet.cpp:2182; R 2079 |
| pet | KERNAL | 901465-03 BASIC 2 | `38742bdf449f629bcba6276ef24d3daeb7da6e84` | M pet.cpp:2135; R 2067 |
| pet | KERNAL | 901439-04-07 BASIC 1 | `32dc08828e88c74d6433156e64d402b564556308` | R 2055 |
| pet | Characters | 901640-01 SuperPET | `bf346f11595a3e65e55d6aeeaa2c0cec807b66c7` | M pet.cpp:2379; R 2199 |
| pet | Characters | 901447-10 | `0157a2d55b7ac4eaeb38475889ebeea52e2593db` | M pet.cpp:2138; R 2187 |
| pet | Characters | 901447-08 PET 2001 | `3e067cc621e4beafca2b90cb8f6dba975df2855b` | M pet.cpp:2120; R 2175 |
| pet | 4040 DOS | 901468-14-16 | `245abbe76581558d270cdbb6fe55f56748403d8e` | R 3515 |
| pet | 8250 DOS | 901887+8-01 | `d50b093828888146596f17ae0df9ef3dfde71b05` | R 3482 |
| pet | Waterloo A000 | 901898-01 | `0414b3ab847c8977eb05c2fcc72efcf2f9d92871` | M superpet.cpp:40; R 2211 |
| pet | Waterloo B000 | 901898-02 | `df154939b934d0aeeb376813ec1ba0d43c2a3378` | M superpet.cpp:41; R 2223 |
| pet | Waterloo C000 | 901898-03 | `6c5b0cce97068f8841112ba6d5cd8e568b562fa3` | M superpet.cpp:42; R 2235 |
| pet | Waterloo D000 | 901898-04 | `b42a2050a319a1ffca7868a8d8d635fadd37ec37` | M superpet.cpp:43; R 2247 |
| pet | Waterloo E000 | 901897-01 | `e8ce8347451a001214a5e71a13081b38b4be23bc` | M superpet.cpp:44; R 2259 |
| pet | Waterloo F000 | 901898-05 | `9b4a5134d20345171e7303445f87c4e0b9addc96` | M superpet.cpp:45; R 2271 |
| c128 | 1541 drive | 325302-01+901229-05 | `ab16f56989b27d89babe5f89c5a8cb3da71a82f0` | M c1541.cpp:287; R 3394 |
| c128 | 1541 drive | 251968-03 1541-II | `d3b78c3dbac55f5199f33f3fe0036439811f7fb3` | M c1541.cpp:283; R 3416 |
| c128 | 1541 drive | 251968-02 1541C | `38a7a489c7bbc8661cf63476bf1eb07b38b1c704` | M c1541.cpp:263 |
| c128 | 1541 drive | 251968-01 1541C | `8e893932de8cce244117fcea4c46b7c39c6a7765` | M c1541.cpp:261 |
| c128 | 1581 drive | 318045-02 | `01228eae6f066bd9b7b2b6a7fa3f667e41dad393` | M c1581.cpp:55; R 3460 |
| c128 | 1581 drive | 318045-01 | `3fc088349ab83e8f5948b7670c866a3c954e6164` | M c1581.cpp:53 |
| c128 | 1571 drive | 310654-05 | `f1be619c106641a685f6609e4d43d6fc9eac1e70` | M c1571.cpp:86; R 3438 |
| c128 | 1571 drive | 310654-03 | `e649ef4419d65829d2afd65e07d31f3ce147d6eb` | M c1571.cpp:84 |
| c128 | 1571 drive | 318047-01 1571CR | `14ee7a0fb7e1c59c51fbf781f944387037daa3ee` | M c1571.cpp:110; R 3449 |
| c128 | JiffyDOS 1571 drive | JiffyDOS 6.01 1571 | `d4b79b60cf1eaa399d0932200eb7811e00455249` | M c1571.cpp:88; L 125 |
| c128 | JiffyDOS 1571 drive | JiffyDOS 6.01 1571CR | `823b178561302b403e6bfd8dd741d757efef3958` | M c1571.cpp:112 |
| c128 | C64 BASIC | 901226-01 | `79015323128650c742a3694c9429aa91f355905e` | M c64.cpp:1928; R 148 |
| c128 | C64 KERNAL | 901227-03 | `1d503e56df85a62fee696e7618dc5b4e781df1bb` | M c64.cpp:1937; R 208 |
| c128 | C128 editor and KERNAL | 318020-05 | `ceb6e1a1bf7e08eb9cbc651afa29e26adccf38ab` | M c128.cpp:2019; R 1165 |
| c128 | C128 BASIC low | 318018-04 | `d53a7884404f7d18ebd60dd3080c8f8d71067441` | M c128.cpp:2017; R 1081 |
| c128 | C128 BASIC high | 318019-04 | `c4fb4a714e48a7bf6c28659de0302183a0e0d6c0` | M c128.cpp:2018; R 1069 |
| c128 | Character ROM | 315079-01 | `638f8aff51c2ac4f99a55b12c4f8c985ef4bebd3` | M c128.cpp:2062; R 1093 |
| c128 | Character ROM | 390059-01 | `29ed066d513f2d5c09ff26d9166ba23c2afb2b3f` | M c128.cpp:2030; R 1105 |
| c64scpu | SuperCPU ROM | 2.04 | `6aa529a7b1b6de53e8979e407a77b4d5657727f5` | M supercpu.cpp:34; L 123 |
| c64scpu | SuperCPU ROM | 1.4 | `3422a7735f0f959d990ab39512d8815a5d8eab7a` | L 122 |
| c64scpu | SuperCPU ROM | VICE scpu64 | `f5b6da17ee8206ff0d2258e1d6e8b798147c2650` | R 2862 |
| c64scpu | BASIC | 901226-01 | `79015323128650c742a3694c9429aa91f355905e` | M c64.cpp:1928; R 148 |
| c64scpu | KERNAL | 901227-03 | `1d503e56df85a62fee696e7618dc5b4e781df1bb` | M c64.cpp:1937; R 208 |
| c64scpu | KERNAL | 901227-02 | `0e2e4ee3f2d41f00bed72f9ab588b83e306fdb13` | M c64.cpp:1935; R 196 |
| c64scpu | KERNAL | 901227-01 | `87cc04d61fc748b82df09856847bb5c2754a2033` | M c64.cpp:1933; R 184 |
| c64scpu | CHAR | 901225-01 | `adc7c31e18c7c7413d54802ef2f4193da14711aa` | M c64.cpp:1994; R 160 |
| c64scpu | 1541 drive | 325302-01+901229-05 | `ab16f56989b27d89babe5f89c5a8cb3da71a82f0` | M c1541.cpp:287; R 3394 |
| c64scpu | 1541 drive | 251968-03 1541-II | `d3b78c3dbac55f5199f33f3fe0036439811f7fb3` | M c1541.cpp:283; R 3416 |
| c64scpu | 1541 drive | 251968-02 1541C | `38a7a489c7bbc8661cf63476bf1eb07b38b1c704` | M c1541.cpp:263 |
| c64scpu | 1541 drive | 251968-01 1541C | `8e893932de8cce244117fcea4c46b7c39c6a7765` | M c1541.cpp:261 |
| c64scpu | JiffyDOS 1541 ROM | JiffyDOS 6.01 1541-II | `b1a5b826304d3df2a27d7163c6a81a532e040d32` | M c1541.cpp:289; L 124 |
| c64scpu | JiffyDOS 1541 ROM | JiffyDOS 6.01 SX-64 | `36ccb9ff60328c4460b68522443ecdb7f002a234` | M c1541.cpp:315 |
| c64scpu | 1581 drive | 318045-02 | `01228eae6f066bd9b7b2b6a7fa3f667e41dad393` | M c1581.cpp:55; R 3460 |
| c64scpu | 1581 drive | 318045-01 | `3fc088349ab83e8f5948b7670c866a3c954e6164` | M c1581.cpp:53 |
| c64scpu | JiffyDOS 1581 ROM | JiffyDOS 6.01 1581 | `65bbf2be7bcd5bdcbff609d6c66471ffb9d04bfe` | M c1581.cpp:57; L 126 |
| c64scpu | 1571 drive | 310654-05 | `f1be619c106641a685f6609e4d43d6fc9eac1e70` | M c1571.cpp:86; R 3438 |
| c64scpu | 1571 drive | 310654-03 | `e649ef4419d65829d2afd65e07d31f3ce147d6eb` | M c1571.cpp:84 |
| c64scpu | 1571 drive | 318047-01 1571CR | `14ee7a0fb7e1c59c51fbf781f944387037daa3ee` | M c1571.cpp:110; R 3449 |
| lynx | Lynx boot ROM (512 bytes) | lynxboot | `e4ed47fae31693e016b081c6bda48da5b70d7ccb` | M lynx.cpp:140 (BAD_DUMP); L 88; lynx README:15 |
| gba | GBA BIOS | gba_bios | `300c20df6731a33952ded8c436f7f186d25d3492` | M gba.cpp:1489; L 353 |
| atari800 | XL OS | ATARIXL rev 2 | `ae4f523ba08b6fd59f3cae515a2b2410bbd98f55` | M atari400.cpp:2371; L 70 |
| atari800 | XL OS | ATARIXL rev 3 | `f03b9b93000ee84abb9cf8d6367241006f172182` | M atari400.cpp:2398 |
| atari800 | BASIC | BASIC rev C | `3693c9cb9bf3b41bae1150f7a8264992468fc8c0` | M atari400.cpp:2378; L 67 |
| atari800 | BASIC | BASIC rev B | `7ad88dd99ff4a6ee66f6d162074db6f8bef7a9b6` | M atari400.cpp:2364 |
| zx | 48K ROM | 48 | `5ea7c2b824672e914525d1d5c419d71b84a426a2` | M spectrum.cpp:840; L 546 |
| zx | 128K ROM | 128 | `16375d42ea109b47edded7a16028de7fdb3013a1` | L 581 |
| cpc | AMSDOS | amsdos | `39102c8e9cb55fcc0b9b62098780ed4a3cb6a4bb` | M amstrad.cpp:1201; L 34 |
| apple2 | Disk II ROM | diskii 341-0027 P5 | `d4181c9f046aafc3fb326b381baac809d9e38d16` | M a2diskiing.cpp:42 |
| neogeo | MVS system ROM | sp-s2.sp1 Europe | `4f5ed7105b7128794654ce82b51723e16e389543` | M neogeo.cpp:2260 |
| neogeo | AES system ROM | neo-epo.sp1 Asia | `1b3b22092f30c4d1b2c15f04d1670eb1e9fbea07` | M neogeo.cpp:2409 |
| neogeo | AES system ROM | neo-po.sp1 Japan | `4e4a440cae46f3889d20234aebd7f8d5f522e22c` | M neogeo.cpp:2411 |
| neogeo | Universe BIOS | uni-bios 4.0 | `938a0bda7d9a357240718c2cec319878d36b8f72` | M neogeo.cpp:2210 |
| neogeo | Universe BIOS | uni-bios 3.3 | `0ad92efb0c2338426635e0159d1f60b4473d0785` | M neogeo.cpp:2212 |
| neogeo | Universe BIOS | uni-bios 3.2 | `c92f18c3f1edda543d264ecd0ea915240e7c8258` | M neogeo.cpp:2214 |
| neogeo | Universe BIOS | uni-bios 3.1 | `29329a3448c2505e1ff45ffa75e61e9693165153` | M neogeo.cpp:2216 |
| neogeo | Universe BIOS | uni-bios 3.0 | `97a5eff3b119062f10e31ad6f04fe4b90d366e7f` | M neogeo.cpp:2218 |
| neogeo | Universe BIOS | uni-bios 2.3 | `5b02900a3ccf3df168bdcfc98458136fd2b92ac0` | M neogeo.cpp:2220 |
| neogeo | Universe BIOS | uni-bios 2.3o | `1b8a72c720cdb5ee3f1d735bbcf447b09204b8d9` | M neogeo.cpp:2222 |
| neogeo | Universe BIOS | uni-bios 2.2 | `5241a4fb0c63b1a23fd1da8efa9c9a9bd3b4279c` | M neogeo.cpp:2224 |
| neogeo | Universe BIOS | uni-bios 2.1 | `c23732c4491d966cf0373c65c83c7a4e88f0082c` | M neogeo.cpp:2227 |
| neogeo | Universe BIOS | uni-bios 2.0 | `37bcd4d30f3892078b46841d895a6eff16dc921e` | M neogeo.cpp:2229 |
| neogeo | Universe BIOS | uni-bios 1.3 | `eca8851d30557b97c309a0d9f4a9d20e5b14af4e` | M neogeo.cpp:2231 |
| neogeo | Universe BIOS | uni-bios 1.2 | `682e13ec1c42beaa2d04473967840c88fd52c75a` | M neogeo.cpp:2234 |
| neogeo | Universe BIOS | uni-bios 1.2o | `af88ef837f44a3af2d7144bb46a37c8512b67770` | M neogeo.cpp:2236 |
| neogeo | Universe BIOS | uni-bios 1.1 | `4153d533c02926a2577e49c32657214781ff29b7` | M neogeo.cpp:2238 |
| neogeo | Universe BIOS | uni-bios 1.0 | `3b4c0cd26c176fc6b26c3a2f95143dd478f6abf9` | M neogeo.cpp:2240 |
| neogeo | Zoom table (LO ROM) | 000-lo 128K | `5992277debadeb64d1c1c64b0a92d9293eaf7e4a` | M neogeo.cpp:2374; L 593 |
| neogeo | Board fix ROM | sfix | `fd4a618cdcdbf849374f0a50dd8efe9dbab706c3` | M neogeo.cpp:2362 |
| exelvision | EXL 100 main CPU (TMS7020 internal ROM) | exl100in | `98a07297dcdacef41c793c197b6496dac1e8e744` | M exelv.cpp:945; exelvision README:22 |
| exelvision | EXL 100 I/O CPU (TMS7041 internal ROM) | exl100_7041 | `b71d545664a974d8ad39bdf600c5b9884c3efab6` | M exelv.cpp:948; exelvision README:23 |
| exelvision | Exeltel main CPU (TMS7040 internal ROM, optional) | exeltel_7040 | `442a852eb68ef78974733d169084752a131de23d` | M exelv.cpp:955 |
| exelvision | Exeltel / Amper system ROM (64 KB, optional) | exeltel14 French | `2cb4c784fba3aec52770999bb99a9a303269bf89` | M exelv.cpp:962 |
| exelvision | Exeltel / Amper system ROM (64 KB, optional) | amper Spanish | `3bff16542f8ac55b9841084ea38034132459facb` | M exelv.cpp:964 |
| exelvision | Exeltel speech ROM (16 KB, optional) | cm62312 | `03863087a071b8f22d36a52d18243f1c33e17ff7` | M exelv.cpp:967 |

