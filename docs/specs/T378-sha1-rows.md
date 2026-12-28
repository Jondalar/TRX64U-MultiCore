# T378: the `sha1` rows of our cores

Ready to paste into the cores' own `desc.toml` ([T378-rom-checksums.md](T378-rom-checksums.md)). Each `sha1` list goes into the `[[rom]]` with the role that the comment names, or into the
`[romset]`. A core needs the SDK that knows the field; an older `descrec.py` refuses the unknown key. Nothing here was computed from a ROM file.

The comment behind a sum names the public lists that state it:

| Name | Source |
|---|---|
| MAME | the driver sources of MAME, tag `mame0280`: `src/mame/commodore/` plus4, vic20, pet, c128, c64; `src/mame/amiga/amiga.cpp`; `src/devices/bus/cbmiec/` c1541, c1571, c1581; `src/devices/bus/ieee488/c8050.cpp`; `src/devices/bus/pet/superpet.cpp`; `src/devices/bus/c64/supercpu.cpp` |
| WinUAE | `rommgr.cpp` of github.com/tonioni/WinUAE at `bfac746cd4b0` (the table of the Kickstarts with version, size, CRC-32 and SHA-1) |
| libretro | `dat/System.dat` of github.com/libretro/libretro-database at `a5a2ece03e18` |
| retrobios | `emulators/vice-standalone.yml` of github.com/Abdess/retrobios at `f51802ab3157`: the SHA-1 of the ROM files that VICE ships, by VICE's file name |

`retrobios` is the weakest of the four. Seven sums stand on it alone: the joined images that VICE ships as one file (three PET BASICs, the PET BASIC 1 KERNAL, the 4040 and 8250 DOS) and VICE's own
64K SuperCPU ROM. MAME lists the chips these are joined from, not the joined file. Every other file of VICE used here has the same sum in
MAME's list.

VICE's documentation states no checksums (looked through: `vice/doc/vice.texi`).

Left out: VICE's `edit-4-80-b-50Hz.901474-04_.bin`, a changed file under almost the same name as the chip 901474-04 that is listed; and, because no public list states a sum, the C128 system ROM image (73728 bytes, its six parts are listed), the PET editor `edit-4-40-b-60Hz.ts.bin`, the 2048-byte images of the 4040 and 8250
controllers (MAME lists the 1024-byte chips), a joined 1571 ROM `318047-02`.

The first word of a label is in one of the role's `names` wherever the core has a name for that version, so the import gives the file that name. The PET chooses its model by it.

## c264

File `cores/c264/app/desc.toml`.

```toml
# [[rom]] role = "KERNAL"
sha1 = ["7c7e07f016391174a557e790c4ef1cbe33512cdb 318004-05 PAL",  # MAME, retrobios
        "514ad3c29d01a2c0a3b143d9c1d4143b1912b793 318004-04 PAL",  # MAME
        "97814dab9d757fe5a3a61d357a9a81da588a9783 318004-03 PAL"]  # MAME
# [[rom]] role = "NTSC KERNAL"
sha1 = ["a3d9e5be091b98de39a046ab167fb7632d053682 318005-05 NTSC",  # MAME, retrobios
        "5df52c693387c0e2b5d682613a3b5a65477311cf 318005-04 NTSC"]  # MAME
# [[rom]] role = "BASIC"
sha1 = ["161c96b4ad20f3a4f2321808e37a5ded26a135dd 318006-01"]  # MAME, retrobios
# [[rom]] role = "Function ROM low (Plus/4)"
sha1 = ["3b69f6e7cb4c18bb08e203fb18b7dabfa853390f 317053-01"]  # MAME, retrobios
# [[rom]] role = "Function ROM high (Plus/4)"
sha1 = ["0ad7ac2db7da692d972e586ca0dfd747d82c7693 317054-01"]  # MAME, retrobios
# [[rom]] role = "1541 drive"
sha1 = ["ab16f56989b27d89babe5f89c5a8cb3da71a82f0 325302-01+901229-05",  # MAME, retrobios
        "d3b78c3dbac55f5199f33f3fe0036439811f7fb3 251968-03 1541-II",  # MAME, retrobios
        "38a7a489c7bbc8661cf63476bf1eb07b38b1c704 251968-02 1541C",  # MAME
        "8e893932de8cce244117fcea4c46b7c39c6a7765 251968-01 1541C"]  # MAME
# [[rom]] role = "1571 drive"
sha1 = ["f1be619c106641a685f6609e4d43d6fc9eac1e70 310654-05",  # MAME, retrobios
        "e649ef4419d65829d2afd65e07d31f3ce147d6eb 310654-03",  # MAME
        "14ee7a0fb7e1c59c51fbf781f944387037daa3ee 318047-01 1571CR"]  # MAME, retrobios
# [[rom]] role = "1581 drive"
sha1 = ["01228eae6f066bd9b7b2b6a7fa3f667e41dad393 318045-02",  # MAME, retrobios
        "3fc088349ab83e8f5948b7670c866a3c954e6164 318045-01"]  # MAME
```

## amiga

File `cores/amiga/app/desc.toml`.

```toml
# [romset] Kickstart
sha1 = ["891e9a547772fe0c6c19b610baf8bc4ea7fcb785 1.3 (34.5) A500/A2000",  # MAME, libretro, WinUAE
        "11f9e62cf299f72184835b7b2a70a16333fc0d88 1.2 (33.180) A500",  # MAME, libretro, WinUAE
        "6a7bfb5dbd6b8f179f03da84d8d9528267b6273b 1.2 (33.166) A1000",  # WinUAE
        "c5839f5cb98a7a8947065c3ed2f14f5f42e334a1 2.04 (37.175) A500+",  # MAME, libretro, WinUAE
        "02843c4253bbd29aba535b0aa3bd9a85034ecde4 2.05 (37.350) A600",  # MAME, libretro, WinUAE
        "f72d89148dac39c696e30b10859ebc859226637b 2.05 (37.300) A600HD",  # MAME, WinUAE
        "87508de834dc7eb47359cede72d2e3c8a2e5d8db 2.05 (37.299) A600",  # MAME, WinUAE
        "3b7f1493b27e212830f989f26ca76c02049f09ca 3.1 (40.63) A500/A600",  # MAME, libretro, WinUAE
        "d81cd6f131040895843d9dfa95a45bc95edd9704 3.1.4 (46.143) A500",  # WinUAE
        "8a2405087ce182225656dd0b93069c45743f9e34 3.1.4-1 (46.143) A500",  # WinUAE
        "b88e364daf23c9c9920e548b0d3d944e65b1031d 3.2 (47.96) A500",  # MAME, WinUAE
        "8f64ada68a7f128ba782e8dc9fa583344171590a 3.2.1 (47.102) A500",  # MAME, WinUAE
        "7d5ebe686b69d59a863cc77a36b2cd60359a9ed2 3.2.2 (47.111) A500",  # MAME
        "a9d51491d4b1356673621b61f789aed979bd01be 3.2.3 (47.115) A500"]  # WinUAE
```

## amiga1200 (the Amiga repository)

File `cores/amiga1200/app/desc.toml`.

```toml
# [romset] Kickstart
sha1 = ["e21545723fe8374e91342617604f1b3d703094f1 3.1 (40.68) A1200",  # libretro, WinUAE
        "70033828182fffc7ed106e5373a8b89dda76faa5 3.0 (39.106) A1200",  # libretro, WinUAE
        "ef36c4638ee45de6bb93701761216c958cd0d57b 3.1.4 (46.143) A1200",  # WinUAE
        "6355a9ed5dc840422f9b73308a91be0d0bb506bd 3.1.4-1 (46.143) A1200",  # WinUAE
        "5b2982876fec2166673be447643881262c84090e 3.2 (47.96) A1200",  # WinUAE
        "0984fc0df07dc0585db0923d580629f70fca420d 3.2.1 (47.102) A1200",  # WinUAE
        "d9622547d84741b52c5472607f9aca75565cbba3 3.2.2 (47.111) A1200",  # WinUAE
        "3f48ef0eca607855d7872796ba886d7889451fad 3.2.3 (47.115) A1200",  # WinUAE
        "5fe04842d04a489720f0f4bb0e46948199406f49 3.1 (40.68) A4000",  # libretro, WinUAE
        "f0b4e9e29e12218c2d5bd7020e4e785297d91fd7 3.0 (39.106) A4000",  # libretro, WinUAE
        "3b7f1493b27e212830f989f26ca76c02049f09ca 3.1 (40.63) A500/A600",  # MAME, libretro, WinUAE
        "c5839f5cb98a7a8947065c3ed2f14f5f42e334a1 2.04 (37.175) A500+",  # MAME, libretro, WinUAE
        "891e9a547772fe0c6c19b610baf8bc4ea7fcb785 1.3 (34.5) A500/A2000"]  # MAME, libretro, WinUAE
```

## vc20

File `cores/vc20/app/desc.toml`.

```toml
# [[rom]] role = "BASIC"
sha1 = ["587d1e90950675ab6b12d91248a3f0d640d02e8d 901486-01"]  # MAME, retrobios
# [[rom]] role = "KERNAL"
sha1 = ["ce0137ed69f003a299f43538fa9eee27898e621e 901486-07 PAL"]  # MAME, retrobios
# [[rom]] role = "NTSC KERNAL"
sha1 = ["06de7ec017a5e78bd6746d89c2ecebb646efeb19 901486-06 NTSC",  # MAME, retrobios
        "c9ead45e6674d1042ca6199160e8583c23aeac22 901486-02 VIC-1001"]  # MAME, retrobios
# [[rom]] role = "CHAR"
sha1 = ["4fd85ab6647ee2ac7ba40f729323f2472d35b9b4 901460-03",  # MAME, retrobios
        "dae61ac03065aa2904af5c123ce821855898c555 901460-02 VIC-1001"]  # MAME, retrobios
# [[rom]] role = "1541 drive"
sha1 = ["ab16f56989b27d89babe5f89c5a8cb3da71a82f0 325302-01+901229-05",  # MAME, retrobios
        "d3b78c3dbac55f5199f33f3fe0036439811f7fb3 251968-03 1541-II",  # MAME, retrobios
        "38a7a489c7bbc8661cf63476bf1eb07b38b1c704 251968-02 1541C",  # MAME
        "8e893932de8cce244117fcea4c46b7c39c6a7765 251968-01 1541C"]  # MAME
# [[rom]] role = "JiffyDOS VC-20 KERNAL"
sha1 = ["5a03623a4b855531b8bffd756f701306f128be2d JiffyDOS PAL"]  # MAME
# [[rom]] role = "JiffyDOS VC-20 NTSC KERNAL"
sha1 = ["83fb83e97b5a840311dbf7e1fe56fe828f41936d JiffyDOS NTSC"]  # MAME
# [[rom]] role = "JiffyDOS 1541 ROM"
sha1 = ["b1a5b826304d3df2a27d7163c6a81a532e040d32 JiffyDOS 6.01 1541-II",  # MAME, libretro
        "36ccb9ff60328c4460b68522443ecdb7f002a234 JiffyDOS 6.01 SX-64"]  # MAME
# [[rom]] role = "1571 drive"
sha1 = ["f1be619c106641a685f6609e4d43d6fc9eac1e70 310654-05",  # MAME, retrobios
        "e649ef4419d65829d2afd65e07d31f3ce147d6eb 310654-03",  # MAME
        "14ee7a0fb7e1c59c51fbf781f944387037daa3ee 318047-01 1571CR"]  # MAME, retrobios
# [[rom]] role = "1581 drive"
sha1 = ["01228eae6f066bd9b7b2b6a7fa3f667e41dad393 318045-02",  # MAME, retrobios
        "3fc088349ab83e8f5948b7670c866a3c954e6164 318045-01"]  # MAME
```

## pet

File `cores/pet/app/desc.toml`.

```toml
# [[rom]] role = "BASIC"
sha1 = ["d70bec479e1e3a0d0908a4897066e9959bbc11c8 901465-23-20-21 BASIC 4",  # retrobios
        "9322a9f0354b9049847d98d3a045fbec860a6264 901465-01-02 BASIC 2",  # retrobios
        "3be9cd41b646fefa00d80f1c3433a06146e97c59 901439-09-05-02-06"]  # retrobios
# [[rom]] role = "Editor"
sha1 = ["8cbf086c1ce4dfb2a2fe24c47476dfb878493dee 901499-01 40N 60Hz",  # MAME
        "05af284c914d53a52987b5f602466de75765f650 901498-01 40N 50Hz",  # MAME, retrobios
        "c605fa343fd77c73cbe1e0e9567e2f014f6e7e30 901474-03 80B 60Hz",  # MAME
        "66887061b6c4ebef7d6efb90af9afd5e2c3b08ba 901474-04 80B 50Hz",  # MAME
        "5e5502ce32f5a7e387d65efe058916282041e54b 901447-24 BASIC 2 N",  # MAME, retrobios
        "174ace3a8c0348cd21d39cc864e2adc58b0101a9 901474-01 BASIC 2 B",  # MAME, retrobios
        "f02f5fb492ba93dbbd390f24c10f7a832dec432a 901439-03 BASIC 1"]  # MAME, retrobios
# [[rom]] role = "KERNAL"
sha1 = ["96a0fa56e0c937da92971d9c99d504e44e898806 901465-22 BASIC 4",  # MAME, retrobios
        "38742bdf449f629bcba6276ef24d3daeb7da6e84 901465-03 BASIC 2",  # MAME, retrobios
        "32dc08828e88c74d6433156e64d402b564556308 901439-04-07 BASIC 1"]  # retrobios
# [[rom]] role = "Characters"
sha1 = ["bf346f11595a3e65e55d6aeeaa2c0cec807b66c7 901640-01 SuperPET",  # MAME, retrobios
        "0157a2d55b7ac4eaeb38475889ebeea52e2593db 901447-10",  # MAME, retrobios
        "3e067cc621e4beafca2b90cb8f6dba975df2855b 901447-08 PET 2001"]  # MAME, retrobios
# [[rom]] role = "4040 DOS"
sha1 = ["245abbe76581558d270cdbb6fe55f56748403d8e 901468-14-16"]  # retrobios
# [[rom]] role = "8250 DOS"
sha1 = ["d50b093828888146596f17ae0df9ef3dfde71b05 901887+8-01"]  # retrobios
# [[rom]] role = "Waterloo A000"
sha1 = ["0414b3ab847c8977eb05c2fcc72efcf2f9d92871 901898-01"]  # MAME, retrobios
# [[rom]] role = "Waterloo B000"
sha1 = ["df154939b934d0aeeb376813ec1ba0d43c2a3378 901898-02"]  # MAME, retrobios
# [[rom]] role = "Waterloo C000"
sha1 = ["6c5b0cce97068f8841112ba6d5cd8e568b562fa3 901898-03"]  # MAME, retrobios
# [[rom]] role = "Waterloo D000"
sha1 = ["b42a2050a319a1ffca7868a8d8d635fadd37ec37 901898-04"]  # MAME, retrobios
# [[rom]] role = "Waterloo E000"
sha1 = ["e8ce8347451a001214a5e71a13081b38b4be23bc 901897-01"]  # MAME, retrobios
# [[rom]] role = "Waterloo F000"
sha1 = ["9b4a5134d20345171e7303445f87c4e0b9addc96 901898-05"]  # MAME, retrobios
```

## c128

File `cores/c128/app/desc.toml`.

```toml
# [[rom]] role = "1541 drive"
sha1 = ["ab16f56989b27d89babe5f89c5a8cb3da71a82f0 325302-01+901229-05",  # MAME, retrobios
        "d3b78c3dbac55f5199f33f3fe0036439811f7fb3 251968-03 1541-II",  # MAME, retrobios
        "38a7a489c7bbc8661cf63476bf1eb07b38b1c704 251968-02 1541C",  # MAME
        "8e893932de8cce244117fcea4c46b7c39c6a7765 251968-01 1541C"]  # MAME
# [[rom]] role = "1581 drive"
sha1 = ["01228eae6f066bd9b7b2b6a7fa3f667e41dad393 318045-02",  # MAME, retrobios
        "3fc088349ab83e8f5948b7670c866a3c954e6164 318045-01"]  # MAME
# [[rom]] role = "1571 drive"
sha1 = ["f1be619c106641a685f6609e4d43d6fc9eac1e70 310654-05",  # MAME, retrobios
        "e649ef4419d65829d2afd65e07d31f3ce147d6eb 310654-03",  # MAME
        "14ee7a0fb7e1c59c51fbf781f944387037daa3ee 318047-01 1571CR"]  # MAME, retrobios
# [[rom]] role = "JiffyDOS 1571 drive"
sha1 = ["d4b79b60cf1eaa399d0932200eb7811e00455249 JiffyDOS 6.01 1571",  # MAME, libretro
        "823b178561302b403e6bfd8dd741d757efef3958 JiffyDOS 6.01 1571CR"]  # MAME
# [[rom]] role = "C64 BASIC"
sha1 = ["79015323128650c742a3694c9429aa91f355905e 901226-01"]  # MAME, retrobios
# [[rom]] role = "C64 KERNAL"
sha1 = ["1d503e56df85a62fee696e7618dc5b4e781df1bb 901227-03"]  # MAME, retrobios
# [[rom]] role = "C128 editor and KERNAL"
sha1 = ["ceb6e1a1bf7e08eb9cbc651afa29e26adccf38ab 318020-05"]  # MAME, retrobios
# [[rom]] role = "C128 BASIC low"
sha1 = ["d53a7884404f7d18ebd60dd3080c8f8d71067441 318018-04"]  # MAME, retrobios
# [[rom]] role = "C128 BASIC high"
sha1 = ["c4fb4a714e48a7bf6c28659de0302183a0e0d6c0 318019-04"]  # MAME, retrobios
# [[rom]] role = "Character ROM"
sha1 = ["638f8aff51c2ac4f99a55b12c4f8c985ef4bebd3 315079-01",  # MAME, retrobios
        "29ed066d513f2d5c09ff26d9166ba23c2afb2b3f 390059-01"]  # MAME, retrobios
```

## c64scpu

File `cores/c64scpu/app/desc.toml`.

```toml
# [[rom]] role = "SuperCPU ROM"
sha1 = ["6aa529a7b1b6de53e8979e407a77b4d5657727f5 2.04",  # MAME, libretro
        "3422a7735f0f959d990ab39512d8815a5d8eab7a 1.4",  # libretro
        "f5b6da17ee8206ff0d2258e1d6e8b798147c2650 VICE scpu64"]  # retrobios
# [[rom]] role = "BASIC"
sha1 = ["79015323128650c742a3694c9429aa91f355905e 901226-01"]  # MAME, retrobios
# [[rom]] role = "KERNAL"
sha1 = ["1d503e56df85a62fee696e7618dc5b4e781df1bb 901227-03",  # MAME, retrobios
        "0e2e4ee3f2d41f00bed72f9ab588b83e306fdb13 901227-02",  # MAME, retrobios
        "87cc04d61fc748b82df09856847bb5c2754a2033 901227-01"]  # MAME, retrobios
# [[rom]] role = "CHAR"
sha1 = ["adc7c31e18c7c7413d54802ef2f4193da14711aa 901225-01"]  # MAME, retrobios
# [[rom]] role = "1541 drive"
sha1 = ["ab16f56989b27d89babe5f89c5a8cb3da71a82f0 325302-01+901229-05",  # MAME, retrobios
        "d3b78c3dbac55f5199f33f3fe0036439811f7fb3 251968-03 1541-II",  # MAME, retrobios
        "38a7a489c7bbc8661cf63476bf1eb07b38b1c704 251968-02 1541C",  # MAME
        "8e893932de8cce244117fcea4c46b7c39c6a7765 251968-01 1541C"]  # MAME
# [[rom]] role = "JiffyDOS 1541 ROM"
sha1 = ["b1a5b826304d3df2a27d7163c6a81a532e040d32 JiffyDOS 6.01 1541-II",  # MAME, libretro
        "36ccb9ff60328c4460b68522443ecdb7f002a234 JiffyDOS 6.01 SX-64"]  # MAME
# [[rom]] role = "1581 drive"
sha1 = ["01228eae6f066bd9b7b2b6a7fa3f667e41dad393 318045-02",  # MAME, retrobios
        "3fc088349ab83e8f5948b7670c866a3c954e6164 318045-01"]  # MAME
# [[rom]] role = "JiffyDOS 1581 ROM"
sha1 = ["65bbf2be7bcd5bdcbff609d6c66471ffb9d04bfe JiffyDOS 6.01 1581"]  # MAME, libretro
# [[rom]] role = "1571 drive"
sha1 = ["f1be619c106641a685f6609e4d43d6fc9eac1e70 310654-05",  # MAME, retrobios
        "e649ef4419d65829d2afd65e07d31f3ce147d6eb 310654-03",  # MAME
        "14ee7a0fb7e1c59c51fbf781f944387037daa3ee 318047-01 1571CR"]  # MAME, retrobios
```
