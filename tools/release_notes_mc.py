#!/usr/bin/env python3
"""INSTALL.md of a multi-core release bundle (tools/make_release_mc.sh, T94 P5).

Everything about the bundle in the text is read from the files it describes: the update file's manifest,
the app record, the .bit header and every .cor's metadata. The per-core ROM and media facts are the CORES
and PARAS tables below, each CORES line names the source (file:line) it was read from;
tools/test_make_release_mc.py checks that every core of this tree and of release/external_cores.txt has a line and that no link in the
text leaves LINK_HOSTS. A source in another repository is written <repository>:<path>.

  tools/release_notes_mc.py --id <id> --name <base> --bit <bit> --app <app>
      --bit-commit <sha> --app-commit <sha> --cor-dir <dir> [--txu <..._50T.txu> --txu100 <..._100T.txu>] -o INSTALL.md

T53 D6: one text for both FPGAs. The files of a release lie flat beside each other: <id>.cor is for the XC7A50T, <id>_100T.cor for the XC7A100T; the two archives
(tools/release_zips.py) hold the files of one FPGA and call every core <id>.cor.
--cores-online: the text of a release (tools/release_files.py). It holds no core but diag, in the archives; the cores come from trx64.org/mc and F5 Download.
"""
import argparse, hashlib, json, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import trx_pkg                                            # noqa: E402  (the layout lives there)

# The only hosts a link in INSTALL.md may point to: legal sources of ROMs and Kickstarts (Alex, 2026-10-21).
# Never a download or archive site for ROM images. ultimate64.com: Gideon's firmware, linked, never shipped (T120 M1,
# Alex 2026-10-23: "His .cfw we never ship, it lies with him. Just a link to it").
LINK_HOSTS = ("vice-emu.sourceforge.io", "www.amigaforever.com", "www.c64forever.com", "www.virtualdub.org", "ultimate64.com")
# Our own pages: the project and the cores' repositories, not GitHub as a whole.
OWN = re.compile(r"https://(github\.com/(Jondalar/TRX64U-MultiCore|trx64-mc)|trx64\.org/mc)(/|$)")
DOWNLOAD = "https://trx64.org/mc/download.html"

VICE = "https://vice-emu.sourceforge.io/"
AMIGA_FOREVER = "https://www.amigaforever.com/"
C64_FOREVER = "https://www.c64forever.com/"


def bad_links(text):
    """Every URL in text whose host is not in LINK_HOSTS."""
    bad = []
    for m in re.finditer(r"https?://([^/\s)>`\]\"']+)[^\s)>`\]\"']*", text):
        if m.group(1).lower() not in LINK_HOSTS and not OWN.match(m.group(0)):
            bad.append(m.group(0))
    return bad


# One entry per core id (= cores/<id>/core.toml; trx64 and c64u have none; amiga1200 and c128 are large cores, T115 7). `match` is looked for in the lower-cased name the .cor
# carries (core.toml `name`). `sources` says where each fact was read.
CORES = [
    dict(id="ddt_mandel", match=("mandelbrot",), title="DDT Mandelbrot (mandelbrUlt)", folder="ddt_mandel",
         files="none", needed="nothing",
         sources="cores/ddt_mandel/mono/core.toml (a large core without an application: no ROM list)"),
    dict(id="vc20", match=("vic-20", "vc20"), title="VIC-20", folder="vc20",
         files="`kernal.bin` 8,192, `basic.bin` 8,192, `char.bin` 4,096 bytes; NTSC: `kernal-ntsc.bin` 8,192", needed="all three; the NTSC Kernal for System Mode NTSC",
         sources="trx64-mc/vc20:cores/vc20/app/lib/vc20.cc (roms[], names and sizes); trx64-mc/vc20:cores/vc20/app/lib/vc20_regs.h"),
    dict(id="c264", match=("commodore 264", "c264", "c16"), title="Commodore 264 (C16, Plus/4)", folder="c16",
         files="`kernal.bin` and `basic.bin` 16,384 each; Plus/4: `3plus1lo.bin`, `3plus1hi.bin` 16,384 each; NTSC: `kernal-ntsc.bin` 16,384",
         needed="Kernal and Basic; the two function ROMs for the Plus/4; the NTSC Kernal for System Mode NTSC",
         sources="trx64-mc/c264:cores/c264/app/lib/c264.cc (roms[], names and sizes); trx64-mc/c264:cores/c264/app/lib/c264_regs.h"),
    dict(id="amiga1200", match=("amiga 1200",), title="Amiga 1200 (AGA, 68020)", folder="amiga",
         files="any `.rom` of 262,144 or 524,288 bytes (Kickstart); Auto takes 3.1", needed="one Kickstart (3.x for the hard disk)",
         sources="trx64-mc/amiga:cores/amiga1200/app/lib/amiga1200.cc (KS_VER_31, folder amiga); coreapp/src/romset.cc"),
    dict(id="c64scpu", match=("supercpu",), title="C64 with SuperCPU", folder="c64scpu",
         files="the SuperCPU ROM of 131,072, 65,536 or 262,144 bytes (`scpu64.rom`, `scpu.rom`, `supercpu.rom` or `scpu64-v2.04.rom`); "
               "`basic-901226-01.bin` (8,192), `kernal-901227-03.bin` (8,192), `chargen-901225-01.bin` (4,096); optional: the 1541 ROM "
               "(16,384 or 32,768), the 1581 ROM (32,768), the JiffyDOS 1541 and 1581 ROMs",
         needed="the SuperCPU ROM, BASIC, KERNAL and the character ROM",
         sources="host/app/lib/romreq_table.inc:53-60 (the core's RomSpec rows)"),
    dict(id="c128", match=("commodore 128",), title="Commodore 128", folder="c128",
         files="one system ROM image of 73,728 bytes: `boot0.rom`, `c128.rom`, `c128-system.rom` or `c128_system.rom`; or VICE's six files `basic64-901226-01.bin`, `kernal64-901227-03.bin`, `kernal-318020-05.bin`, `basiclo-318018-04.bin`, `basichi-318019-04.bin`, `chargen-315079-01.bin`",
         needed="the system ROM image",
         sources="trx64-mc/c128:cores/c128/app/lib/c128.cc (roms[]); trx64-mc/c128:cores/c128/app/lib/c128_regs.h (C128_ROM_BYTES)"),
    dict(id="pet", match=("commodore pet",), title="Commodore PET", folder="pet",
         files="per model: BASIC (8,192 or 12,288), Editor (2,048), KERNAL (4,096), Characters (2,048 or 4,096) bytes, VICE's file names (`basic-4.901465-23-20-21.bin`, `edit-4-40-n-60Hz.901499-01.bin`, `kernal-4.901465-22.bin`, `characters.901640-01.bin` and the 2 / 1 / 8032 variants) or `basic.bin`, `edit.bin`, `kernal.bin`, `chargen.bin`; optional: disk drive DOS and controller ROMs, SuperPET Waterloo ROMs",
         needed="BASIC, Editor, KERNAL and Characters of the chosen model; the drive and Waterloo ROMs only for those features",
         sources="trx64-mc/pet:cores/pet/app/lib/pet.cc (roms[], names and sizes)"),
    dict(id="amiga", match=("amiga (ocs", "amiga 500"), title="Amiga (OCS/ECS, 68000)", folder="amiga",
         files="any `.rom` of 262,144 or 524,288 bytes (Kickstart); Auto takes 1.3", needed="one Kickstart",
         sources="trx64-mc/amiga:cores/amiga/app/lib/amiga.cc (variant table, Kickstart, folder); coreapp/src/romset.cc:39-126; app/loaders/kickstart.cc:11-58"),
    dict(id="snes", match=("super nintendo",), title="Super Nintendo", folder="snes",
         files="none: the S-SMP's 64 byte boot ROM is embedded in the application",
         needed="nothing",
         sources="trx64-mc/nintendo:cores/snes/app/lib/snes.cc (spc_ipl); trx64-mc/nintendo:cores/snes/rtl/NOTICE"),
    dict(id="nes", match=("nintendo",), title="Nintendo Entertainment System", folder="nes",
         files="none", needed="nothing",
         sources="trx64-mc/nintendo:cores/nes/app/lib/nes.cc:139-160 (no ROM list in the descriptor)"),
    dict(id="diag", match=("port diagnostics",), title="Port Diagnostics", folder="diag",
         files="none", needed="nothing",
         sources="cores/diag/app/lib/portdiag.cc (the folders `tests/`, `panels/`, `presets/` and `results/` under the core folder); T260 D6, P6; T239.5 D21 (the tests, panels and presets are the repository folder cores/diag/sd; a package and a pre-release carry them as SD/cores/diag/ (SD.zip), diag.cor does not, and a release bundle carries neither the core nor them); cores/diag/mono/core.toml (no ROM, no media)"),
    dict(id="zxnext", match=("spectrum next",), title="ZX Spectrum Next", folder="zxnext",
         files="`next.img`: a whole SD card image (FAT, MBR) with the Next's system files on it (any size the machine reads; it is written back)",
         needed="the image; without it the machine's boot ROM shows its own error",
         sources="trx64-mc/sinclair:cores/zxnext/app/lib/zxnext.cc (mount_default, sd_card); trx64-mc/sinclair:cores/zxnext/app/lib/zxnext_regs.h"),
    dict(id="neogeo", match=("neo geo",), title="SNK Neo Geo (MVS / AES)", folder="neogeo",
         files="`sp-s2.sp1` (MVS) or `neo-epo.sp1` (AES) or `uni-bios.rom`, 131,072 bytes each; `000-lo.lo` 65,536 bytes (zoom table); `sfix.sfix` 131,072 bytes; `romsets.xml`",
         needed="one BIOS, the zoom table and the fix ROM; a game set for anything to run",
         sources="trx64-mc/neogeo:cores/neogeo/app/lib/neogeo.cc (roms); trx64-mc/neogeo:cores/neogeo/app/lib/neoset.cc"),
    dict(id="zx", match=("spectrum",), title="ZX Spectrum 48K / 128K", folder="zx",
         files="`48.rom` 16,384 bytes (48K); `128.rom` 32,768 bytes (128K)", needed="one of the two (each gives its model)",
         sources="trx64-mc/sinclair:cores/zx/app/lib/zx.cc (roms[]); trx64-mc/sinclair:cores/zx/app/lib/zx_regs.h (the sizes); coreapp/src/romfind.cc (sets)"),
    dict(id="cpc", match=("amstrad",), title="Amstrad CPC 464 / 664 / 6128", folder="cpc",
         files="464: `os464.rom`, `basic464.rom`; 664: `os664.rom`, `basic664.rom`, `amsdos.rom`; 6128: `os6128.rom`, `basic6128.rom`, `amsdos.rom` (16,384 bytes each)",
         needed="the files of one model (a disk drive needs `amsdos.rom`)",
         sources="trx64-mc/cpc:cores/cpc/app/lib/cpc.cc (roms[]); trx64-mc/cpc:cores/cpc/app/lib/cpc_regs.h (the sizes); coreapp/src/romfind.cc (sets)"),
]


# What lies in each roms/ folder (the exact names are in CORES.files).
TREE = {
    "c128": "boot0.rom (73,728 bytes, the system ROM image)",
    "vc20": "kernal.bin  basic.bin  char.bin",
    "c16": "kernal.bin  basic.bin  3plus1lo.bin  3plus1hi.bin",
    "pet": "basic*.bin  edit*.bin  kernal*.bin  characters*.bin (VICE names) or basic.bin edit.bin kernal.bin chargen.bin",
    "amiga": "any name.rom, 256 KB or 512 KB (Kickstart)",
    "zx": "48.rom  128.rom",
    "cpc": "os464.rom basic464.rom  os664.rom basic664.rom  os6128.rom basic6128.rom  amsdos.rom",
    "zxnext": "next.img (a whole SD card image)",
    "neogeo": "sp-s2.sp1 neo-epo.sp1 uni-bios.rom  000-lo.lo  sfix.sfix  romsets.xml",
}


def core_of(name):
    n = name.lower()
    for c in CORES:
        if any(m in n for m in c["match"]):
            return c
    return None


PARAS = {
    "c64scpu": [
        "Needs the **SuperCPU ROM** in `cores/c64scpu/roms/`: `scpu64.rom` (131,072 bytes; 65,536 or 262,144 bytes and the names",
        "`scpu.rom`, `supercpu.rom`, `scpu64-v2.04.rom` work too), and the three C64 ROMs `basic-901226-01.bin`, `kernal-901227-03.bin`",
        "and `chargen-901225-01.bin`. The 1541 and 1581 ROMs and the JiffyDOS ROMs are optional: they are for the drives.",
    ],
    "amiga1200": [
        "Needs its own copy of a Kickstart in `cores/amiga1200/roms/` (not shared with the Amiga core): one `.rom` of 256 or 512 KB. Its **Auto**",
        "setting takes **Kickstart 3.1**. The hard disk (`.hdf`, or a folder mounted as HD0, HD1 or HD2) needs a 3.x Kickstart.",
    ],
    "c128": [
        "Needs **one system ROM image** of exactly 73,728 bytes in `cores/c128/roms/`, named",
        "`boot0.rom`, `c128.rom`, `c128-system.rom` or `c128_system.rom`. Hold **C=** at the start for the C64 mode.",
    ],
    "vc20": [
        "Needs three files in `cores/vc20/roms/`: the **PAL** Kernal (8,192 bytes) as `kernal.bin`, Basic (8,192) as",
        "`basic.bin` and the character ROM (4,096) as `char.bin`. For System Mode NTSC add the NTSC Kernal as `kernal-ntsc.bin`",
        "or under VICE's name `kernal.901486-06.bin`; without it NTSC runs the PAL Kernal and says so. The application keeps trying while",
        "the stick mounts, and after about 10 seconds the screen says what is missing. The other names it knows: `chargen.bin`,",
        "`chargen-901460-03.bin`, `basic-901486-01.bin`, `kernal.901486-07.bin`.",
        "Where to get them: the VICE distribution (%s) holds the Commodore ROM images in `data/VIC20/`." % VICE,
        "Copy the PAL Kernal `901486-07`, Basic `901486-01` and the character ROM `901460-03` and rename them as",
        "above; the NTSC Kernal `kernal.901486-06.bin` needs no new name. If the core does not take a file, tell us the message it shows.",
    ],
    "pet": [
        "Needs four ROM files per model in `cores/pet/roms/`: BASIC, Editor, KERNAL and the character ROM, with VICE's file names (table below).",
        "Each model takes the files of its own row and no others: with one of them missing the model does not start and the screen names the missing file",
        "(no generic `basic.bin` or another model's file stands in).",
        "Optional: the disk drive's DOS and controller ROMs (`dos4040.bin`, `ctl4040.bin`, `dos1001` or `dos8250.bin`, `ctl8250.bin`) and the six SuperPET",
        "`waterloo-*.bin` ROMs. Where to get them: the VICE distribution (%s), folder `data/PET/`." % VICE,
        "",
        "**VICE files per model** (in `cores/pet/roms/`, the names are the ones the core looks for; the picture-rate setting chooses the 50 or 60 Hz editor):",
        "",
        "| Model | BASIC | Editor 60 Hz | Editor 50 Hz | KERNAL | Characters |",
        "|---|---|---|---|---|---|",
        "| 2001 | `basic-1.901439-09-05-02-06.bin` | `edit-1-n.901439-03.bin` | same | `kernal-1.901439-04-07.bin` | `characters-1.901447-08.bin` |",
        "| 3032 | `basic-2.901465-01-02.bin` | `edit-2-n.901447-24.bin` | same | `kernal-2.901465-03.bin` | `characters-2.901447-10.bin` |",
        "| 4032 | `basic-4.901465-23-20-21.bin` | `edit-4-40-n-60Hz.901499-01.bin` | `edit-4-40-n-50Hz.901498-01.bin` | `kernal-4.901465-22.bin` | `characters-2.901447-10.bin` |",
        "| 2001 + BASIC 2 | `basic-2.901465-01-02.bin` | `edit-2-n.901447-24.bin` | same | `kernal-2.901465-03.bin` | `characters-1.901447-08.bin` |",
        "| 8032, 8096 | `basic-4.901465-23-20-21.bin` | `edit-4-80-b-60Hz.901474-03.bin` | `edit-4-80-b-50Hz.901474-04.bin` (or `edit-4-80-b-50Hz.901474-04_.bin`) | `kernal-4.901465-22.bin` | `characters.901640-01.bin` (or `characters-2.901447-10.bin`) |",
        "| SuperPET | `basic-4.901465-23-20-21.bin` | `edit-4-80-b-60Hz.901474-03.bin` | `edit-4-80-b-50Hz.901474-04.bin` (or `edit-4-80-b-50Hz.901474-04_.bin`) | `kernal-4.901465-22.bin` | `characters.901640-01.bin` (4,096 bytes: its upper half is the Waterloo character set the 6809 uses) |",
        "",
        "The plain **2001** keeps BASIC 1 as the original has it, and BASIC 1 cannot use the disk drive (a Commodore bug, the core reproduces it). The model **2001 + BASIC 2** is the 2001",
        "with the 3032's BASIC 2, KERNAL 2 and editor 2, and does. The **SuperPET** has 96 KiB (32 KiB + 64 KiB of bank RAM behind `$9000`; the row **SuperPET RAM** takes the bank RAM away), and its",
        "6809 runs the six `waterloo-*.bin` files; the setting **SuperPET CPU** chooses the 6502 or the 6809. **Keyboard mapping**: *Symbolic* types the character on the key's legend (1 types 1, shift + 1 types !),",
        "*Positional* puts the PET key at the same place as the C64 key. A USB pad or a joystick presses the keys the rows **Pad / joystick up ... fire** name (default: 8 2 4 6 and SPACE).",
        "",
        "**The 4040 drive** (setting Drive = 4040) needs two files in the same folder, both of exactly these sizes (the core refuses any other size):",
        "",
        "- `dos4040.bin`, 12,288 bytes (also accepted as `dos4040-901468-14-16.bin`): the drive's DOS ROMs.",
        "- `ctl4040.bin`, 2,048 bytes: the controller ROM `901466-04.bin` written twice into one file, one copy after the other. The result must be 2,048 bytes.",
        "",
        "Join the controller ROM with the command of your system, in the folder that holds `901466-04.bin`, then check the size of `ctl4040.bin`:",
        "",
        "```",
        "macOS, Linux:   cat 901466-04.bin 901466-04.bin > ctl4040.bin",
        "Windows:        copy /b 901466-04.bin+901466-04.bin ctl4040.bin",
        "```",
    ],
    "c264": [
        "Needs `kernal.bin` and `basic.bin` (16,384 bytes each, PAL) in `cores/c264/roms/`. For System Mode NTSC add the",
        "NTSC Kernal as `kernal-ntsc.bin` or under VICE's name `kernal-318005-05.bin`; without it NTSC runs the PAL Kernal and says so.",
        "The Plus/4 model also needs `3plus1lo.bin` and `3plus1hi.bin` (16,384 each, the two halves of",
        "the built-in function ROM).",
        "Where to get them: the VICE distribution (%s), folder `data/PLUS4/`: Kernal `318004-05`, Basic" % VICE,
        "`318006-01`, function ROM `317053-01` (low) and `317054-01` (high). Copy and rename. The two function",
        "ROMs are optional: without them the Plus/4 model has its BASIC and no built-in programs.",
    ],
    "amiga": [
        "Needs **one Kickstart** as a `.rom` file of exactly 256 KB (262,144 bytes) or 512 KB (524,288) in",
        "`cores/amiga/roms/`. The file name does not matter. The core reads the version out of the image (header word",
        "`1111` or `1114`, version at offset 12), and its **Auto** setting takes **Kickstart 1.3**; if there is",
        "none, an older one, then any Kickstart. Up to eight files are listed, sorted by name, in the setting",
        "**Kickstart file (at reload)** (F5, Settings), so you can pick one yourself.",
        "A `.rom` of the wrong size is refused",
        "with a message. With none, the core stays held and the screen says \"Kickstart not found ... Put a 256K",
        "or 512K .rom file ... is missing in /SD/cores/amiga/roms/\" after about 10 seconds. A plain reset reloads the Kickstart when you",
        "picked another file; **Reload Kickstart, Reset** (top of F1) always does.",
        "Where to get it: Amiga Forever (%s), Cloanto's licensed package with Kickstart 1.3 and 3.1." % AMIGA_FOREVER,
        "The core needs a plain image: a file that does not begin with `1111` or `1114` is not recognised as a",
        "Kickstart, and Auto cannot tell what it is. A file that needs Cloanto's `rom.key` to be read has to be",
        "converted by you first.",
    ],
    "ddt_mandel": [
        "Needs **no ROM**. A large core: DDT's Mandelbrot generator with 20 engines, HDMI output only, no menu. It starts by itself; the joystick in port 2 pans and zooms. The way back to the host is a power cycle.",
    ],
    "nes": [
        "Needs **no ROM**. A `.nes` file carries its own program; start it from the core's file browser.",
    ],
    "zx": [
        "Needs the ROM of the model you want in `cores/zx/roms/`: `48.rom` (16,384 bytes, the 48K BASIC) for the 48K and",
        "`128.rom` (32,768 bytes, ROM 0 and ROM 1 one after the other) for the 128K. **One of the two is enough** to start:",
        "if the **Model** setting names the model whose file is missing, the other runs and the screen says so. A file of",
        "the wrong size is reported at once with its size, a missing one after about 10 seconds.",
        "Where to get them: **we cannot point you to a download.** Dump them from your own machine.",
    ],
    "cpc": [
        "Needs the files of **one model** in `cores/cpc/roms/` (16,384 bytes each): the 464 `os464.rom` and `basic464.rom`; the 664",
        "`os664.rom`, `basic664.rom` and `amsdos.rom`; the 6128 `os6128.rom`, `basic6128.rom` and `amsdos.rom`. One complete",
        "set is enough to start; if the **Model** setting names a model whose files are not all there, the highest model that",
        "is complete runs and the screen says so. Without `amsdos.rom` no disk can be mounted (the 464 has no drive).",
        "Where to get them: **we cannot point you to a download.** Dump them from your own machine.",
    ],
    "neogeo": [
        "Needs a **BIOS** (`sp-s2.sp1` for the arcade, `neo-epo.sp1` for the console, or `uni-bios.rom`), the zoom table `000-lo.lo` and the board fix ROM",
        "`sfix.sfix` in `cores/neogeo/roms/`, and `romsets.xml` (the list of the files of each game set). A game is a `.neo` file (choose it in the Files page) or a",
        "folder of a cartridge's files (**Load a ROM set from a folder**, the set's name from `romsets.xml`). Backup RAM and memory card are saved to",
        "`cores/neogeo/saves/<game>.sav`. Nothing of the Neo Geo's system or games is shipped here.",
    ],
    "diag": [
        "Needs no ROM file. The core has no machine: it measures the joystick and paddle ports from test files (`.toml`, in `cores/diag/tests/` on the stick or the card).",
        "The tests, panels and presets are not in `diag.cor`: they are in `SD.zip`. Unzip it in the folder whose `cores/` holds `diag.cor` (the SD card or the stick): the entries are `cores/diag/...`, so `tests/`, `panels/` and `presets/` land in `cores/diag/` beside the core, where it looks for them.",
        "A new test is one more `.toml` file in `cores/diag/tests/`; it needs no new build.",
        "A test says what to plug in, what to press and what to measure; the result is written next to it in `cores/diag/results/` as a `.toml` and a readable `.txt`.",
    ],
    "zxnext": [
        "Needs **one SD card image** as `cores/zxnext/roms/next.img` on the stick or the card (or choose a `.img` in the Files page and pick",
        "**Mount SD image and reset**). The image is the whole card as the Next reads it (the partition table, the FAT with the operating",
        "system files); the machine's own boot ROM is in the core and loads `TBBLUE.FW` from it. Nothing of the Next's system is shipped here.",
        "What the machine writes to its card goes back into the file. Without an image the boot ROM stops with \"Error initializing SD card!\".",
    ],
    "snes": [
        "Needs no ROM file: the 64 byte boot ROM of the console's sound processor is embedded in the application. Games are `.sfc` / `.smc` files chosen in the F3 Library.",
        "Battery saves go to `saves/<game>.srm` in the core's folder. Cartridges with an SA-1, Super FX, Cx4, SPC7110, S-DD1 or ST010/ST011 are refused.",
        "**DSP-n cartridges** (DSP-1/1B, DSP-2, DSP-3, DSP-4: Super Mario Kart, Pilotwings, Dungeon Master, SD Gundam GX, Top Gear 3000) run, but the chip's firmware is not part of this release and never will be:",
        "you supply it as 8192 bytes. The core takes it from the end of the `.sfc` when the file is a power-of-two ROM size plus 8192 bytes; otherwise from a file in `cores/snes/roms/` or `roms/snes/` on any medium:",
        "`dsp1b.bin` (else `dsp1.bin`) for DSP-1, `dsp2.bin`, `dsp3.bin`, `dsp4.bin`. A firmware file with the words high byte first is recognised and turned around. The chip is chosen from the game's title;",
        "the setting **DSP firmware** (F5, takes effect when the game is run again from F3; a Reset alone keeps the chip) overrides it (Auto, DSP-1 ... DSP-4). Without a firmware file the game is refused with a message that names the file and the folder.",
    ],
}

MEDIA = {
    "c64scpu": "`.prg` `.p00` (Load, Load + run: into the 65816's own RAM), `.d64` `.g64` on drive 8 (the 1541), `.d81` on the 1581; `.rom` sets the 1541 ROM.",
    "amiga1200": "`.adf` (Mount DF0 ... DF3), `.hdf` (Mount HD0, HD1, HD2), or a folder as a hard disk (Mount folder as HD0/HD1/HD2).",
    "c128": "`.d64` `.g64` on drive 8 (the 1541), `.d81` on the 1581; `.rom` loads a system ROM image.",
    "vc20": "`.prg` `.p00` (Run PRG: reset and run; Load PRG: into the running machine, nothing typed). The RAM expansion is a setting in F5. `.crt` and cartridge images. `.d64` `.g64` `.d71` `.g71` `.d81` on drive A (1541, 1571 or 1581).",
    "pet": "`.prg` `.p00` (Run PRG, Load PRG), `.d64` on the 4040, `.d80` `.d82` on the 8250, `.tap` (Datasette).",
    "c264": "`.prg` `.p00` (Run PRG, Load PRG), `.bin` of 16 or 32 KB (Load as cartridge: the Plus/4 model). `.d64` `.g64` `.d71` `.g71` `.d81` on drive A (1541, 1571 or 1581).",
    "amiga": "`.adf` (Mount DF0 ... DF3) and `.hdf` (Mount HD0, HD1, HD2) from the **F3 Library**.",
    "nes": "`.nes` (Run).",
    "ddt_mandel": "none (no disk, no tape, no file).",
    "diag": "`.toml` test files from `cores/diag/tests/` (a test says what to plug in and press); results go to `cores/diag/results/`.",
    "zx": "`.sna` `.z80` (Run snapshot: the machine starts where the snapshot was taken), `.tap` `.tzx` (Insert tape, then **Tape: Play** in the Tape row of F1; real speed).",
    "cpc": "`.dsk` (Mount A: and reset, Mount A:, Mount B: and reset, Mount B:; the F1 drive list mounts into an empty drive with the reset and replaces the disk of a filled drive without it, so a game of several disks keeps running; what the disk drive writes goes back into the file), `.cdt` (Insert tape, then **Tape: Play** in the Tape row of F1; real speed).",
    "snes": "`.sfc` `.smc` (Run; the battery RAM is saved as `.srm`); cartridges with a DSP-n chip need its firmware (section 5).",
    "neogeo": "`.neo` (Run); a folder set through the task Load a ROM set from a folder.",
    "zxnext": "`.img` (Mount SD image and reset, Mount SD image; the whole card, written back into the file).",
}


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def core_list(cors, big):
    """The names of the cores of one FPGA, `cors` as render() takes them, for a sentence."""
    return ", ".join(m["name"] for f, m in cors if f.endswith("_100T.cor") == big)


def cor_meta(path):
    out = subprocess.run([sys.executable, os.path.join(HERE, "cor_pack.py"), "check", path],
                         capture_output=True, text=True, check=True).stdout
    return json.loads(out)


def render(a, cors, bit_len, alen, dest):
    """The text of INSTALL.md and the names of the cores it has no ROM notes for."""
    L = []
    w = L.append
    present, unknown = [], []
    trx = [f for f in ("trx64u.cor", "trx64uk.cor") if any(n.replace("_100T", "") == f for n, _ in cors)]
    for f, m in cors:
        c = core_of(m["name"])
        if c is None:
            unknown.append(m["name"])
        elif c not in present:
            present.append(c)

    online = getattr(a, "cores_online", False)
    w("# TRX64 MultiCore %s" % a.id if online else "# TRX64 Ultimate multi-core bundle %s" % a.id)
    w("")
    n50, n100 = (sum(f.endswith("_100T.cor") == big for f, _ in cors) for big in (False, True))
    if online:
        w("One host for two FPGAs. The cores are not in the release: %s packs the ones you pick, with the installer, into one ZIP, and **F5** (Download) in the" % DOWNLOAD)
        w("boot menu installs them over the network. The installer writes the host into the flash and takes the cores that lie beside it;")
    else:
        w("One host for two FPGAs, %d cores for the XC7A50T, %d for the XC7A100T. The update file installs the host into the flash and copies the cores that lie beside it;" % (n50, n100))
    w("your old firmware stays as a core and keeps starting first. This file is the whole guide: what to download, where")
    w("to put it, and what to press.")
    w("")
    w("This bundle contains **no ROM, Kickstart or disk image** that you have to supply or copy; you bring those yourself (section 5).")
    w("")
    w("## 1. What you need")
    w("")
    w("- A C64 Ultimate (C64U) or a C64C Ultimate. The big chip on its board, the FPGA, comes in two sizes: **XC7A50T** (the C64U) and **XC7A100T** (a C64C")
    w("  Ultimate can have it). Both work. Each needs its own files: section 1a says which archive is yours.")
    w("- A USB stick formatted **FAT32 or exFAT**. An SD card works for cores and ROMs too.")
    w("- An HDMI screen, or one on the A/V port (RGB, S-Video, composite). The Neo Geo core has a picture on HDMI only.")
    w("- A PC to prepare the stick. Optional: a network cable, for the web page and FTP.")
    w("- A USB-Blaster, only for the way back if something goes wrong. You do not need it to install.")
    w("")
    w("### 1a. Which archive is mine?")
    w("")
    w("| The FPGA of your board | Download |")
    w("|---|---|")
    base = "TRX64-MC" if online else "trx64mc"
    w("| XC7A50T | `%s-%s-50T.zip` |" % (base, a.id))
    w("| XC7A100T | `%s-%s-100T.zip` |" % (base, a.id))
    w("")
    w("How to see which one you have:")
    w("")
    w("- **TRX64 MultiCore already runs on the board:** press **F8** in the boot menu. The box **Board** says `XC7A50T` or `XC7A100T`.")
    w("- **Not yet:** take the archive for the XC7A50T. The installer does not name the FPGA in a new installation; it picks the right host by itself.")
    w("")
    w("**The wrong archive does no harm.** The installer holds the host for both FPGAs and writes the one that fits. It does not copy a core that is for the other FPGA")
    w("and says so on the page about the cores. You then have the host without cores: get them with **F5** (Download) in the boot menu%s." % ("" if online else ", or from the other archive"))
    w("")
    w("What to do: download the archive, unzip it, copy everything in it to a USB stick, put the stick into the board and open the `.ue2` file (section 3).")
    w("")
    if online:
        w("**With cores:** build your ZIP on %s instead. It has the same installer and the cores you pick." % DOWNLOAD)
        w("")
    w("**The XC7A100T has fewer cores for now.** %s" % ("The download page and F5 list them." if online else ("This release has these for it: %s." % core_list(cors, True)) if n100 else "This release has no core for it; the host works, and F5 lists the cores when there are some."))
    if online:
        w("There is no `trx64u` core for it yet. The C64 there is `trx64uk` (F5), or Commodore's own firmware, which the installer keeps as a core.")
    w("")
    w("## 2. What is in here")
    w("")
    if online:
        w("These are the files of the release. The two archives differ in one file: `diag.cor`, the Port Diagnostics core, is made for one FPGA. It is in the archives only, not on the release page.")
        w("The `.txu` files are on the release page only.")
    else:
        w("These are the names on the release page. A core for the XC7A100T is `<core>_100T.cor` there. In the 100T archive it is called `<core>.cor`, and on the card too.")
    w("")
    if getattr(a, "txu", "") or getattr(a, "txu100", ""):
        w("A host 0.3.8 or older does not know the XC7A100T: on it, use the update with `_50T` in its name.")
        w("")
    w("| File | What it is |")
    w("|---|---|")
    w("| `%s.cfw` | the installer, for the file browser of a machine that runs our firmware |" % a.name)
    w("| `%s.ue2` | the same package without the pre-header, for a machine that still runs Gideon's |" % a.name)
    txus = [(t, p) for t, p in ((getattr(a, "txu", ""), "XC7A50T"), (getattr(a, "txu100", ""), "XC7A100T")) if t]
    for t, part in txus:
        w("| `%s` | the same host as an update for a board with the %s that already runs a TRX64 MultiCore host (section 3a) |" % (t, part))
    if os.path.exists(os.path.join(a.cor_dir, "hostrecovery.bin")):    # T265 S10
        w("| `hostrecovery.bin` | the host's own application, for the recovery: copy it to the **root** of a USB stick or the SD card (section 4) |")
    for f, m in cors:
        if m.get("kind") == "large":     # T115 7: a whole bitstream, started on its own (the host reloads itself after it)
            w("| `%s` | %s %s, for the %s, **large core**: a full bitstream of %s bytes + its application %s bytes |"
              % (f, m["name"], m["version"], "XC7A100T" if f.endswith("_100T.cor") else "XC7A50T", format(m["bit_size"], ","), format(m["app_size"], ",")))
        else:
            w("| `%s` | %s %s, partial %s bytes + its application %s bytes |"
              % (f, m["name"], m["version"], format(m["partial_size"], ","), format(m["app_size"], ",")))
    recs = sorted(f for f in os.listdir(a.cor_dir) if f.endswith(".source") and any(os.path.exists(os.path.join(a.cor_dir, f[:-7] + x)) for x in (".cor", "_100T.cor")))   # T512: the record beside a registry core
    if recs:
        w("| `<core>.source` (%d) | the record that says the core came from the registry (`url=` and `name=`, two lines): the installer copies each to `/cores/<core>/<core>.source`, and F5 of the host then knows the core and offers its updates (section 4) |" % len(recs))
    u2as = sorted(f for f in os.listdir(a.cor_dir) if f.endswith(".u2a") and f not in ("registry.u2a", "netdrives.u2a"))   # T180 D9: applications every core reads
    reg = os.path.exists(os.path.join(a.cor_dir, "registry.u2a"))   # T239.4.2 D9: the host's own app, for the flash drive
    ndl = os.path.exists(os.path.join(a.cor_dir, "netdrives.u2a"))  # T352 D1: the library of the network drives, the same way
    for f in u2as:
        what = {"unzip.u2a": ": **Unzip here** on a `.zip` in the F3 browser", "terminal.u2a": " and the boot menu: the terminal, on **F6**"}.get(f, "")
        w("| `%s` | an application for every core%s (section 4) |" % (f, what))
    if reg:
        w("| `registry.u2a` | the host's registry client (F5 Download): the installer writes it to `apps` in the cores folder; the `.txu` carries it too |")
    if ndl:
        w("| `netdrives.u2a` | the library of the network drives (NFS and SMB, F8 Network drives): the installer writes it to `apps` in the cores folder; the `.txu` carries it too |")
    if os.path.exists(os.path.join(a.cor_dir, "SD.zip")):   # T239.5 D21: the files the core lanes deliver for the card (diag's tests, presets, panels)
        import zipfile
        sdc = sorted({e.split("/")[1] for e in zipfile.ZipFile(os.path.join(a.cor_dir, "SD.zip")).namelist() if e.startswith("cores/") and e.count("/") >= 2})
        w("| `SD.zip` | the files of the cores %s for the SD card, entries `cores/<core>/...`: unzip it in the folder that holds `cores/` (`/MultiCore` in a new installation) |" % ", ".join("`%s`" % c for c in sdc))
    w("| `SHA256SUMS` | checksum of every file above |")
    w("")
    w("The installer writes two things, nothing else in the flash changes:")
    w("")
    w("- flash `0x000000`: the full bitstream of your FPGA (the one for the XC7A50T is %s bytes). It holds **the host as one"
      % format(bit_len, ","))
    w("  flat bitstream**: the boot menu and the platform, no machine. Every machine, the TRX64 C64 included,")
    w("  starts from its own `.cor`, which carries the core's own full bitstream.")
    w("- flash `0x220000` (XC7A50T) or `0x3C0000` (XC7A100T): the **host boot app**, %s bytes, loaded to and started at `0x%05X`. It is not the"
      % (format(alen, ","), dest))
    w("  Ultimate app: it is the boot menu that reads a `.cor` and starts that core.")
    w("")
    if re.match(r"^[0-9]+\.[0-9]+\.[0-9]+$", a.id):   # a release names its tag, no commit (Alex 2026-11-18: "with a tag it becomes the tag name, EVERYWHERE")
        w("Built from the tag `v%s`." % a.id)
    else:
        w("Commits: bitstream `%s`, app `%s`." % (a.bit_commit, a.app_commit))
    w("")
    w("## 3. Install the host")
    w("")
    w("1. Unzip the whole archive of your FPGA into **one folder** on a USB stick or the SD card, e.g. `/TRX64-MC/`: the update file and")
    w("   the `.cor` files side by side. The installer copies every `.cor` and `.cfw` that lies beside it into the cores folder (step 4), %sand every `.u2a` into its `apps`."
      % ("each `<core>.source` record beside a `.cor` it copied into that core's folder, " if recs or online else ""))
    w("2. In the file browser of the firmware the machine runs now, open `%s.ue2` (stock firmware: Gideon's, or" % a.name)
    w("   Commodore's 1.1.0, which takes no `.cfw`) or `%s.cfw` (our firmware) and pick **Run Update**." % a.name)
    w("   Keep the update file of the firmware the machine runs now (Commodore or Gideon) on the same medium, for the rare case that the flash cannot be written.")
    w("3. Answer the pages: where to install, which folder, what starts at power-on, whether to take the cores. RETURN is a safe answer on each. **Ready to install** has **Cancel**")
    w("   selected: cursor right to **Install**, then RETURN. Nothing is written before that. Installing possibly ends the warranty of your device. RUN/STOP goes back to the menu.")
    w("4. On the medium the installer makes the folder you chose, `/MultiCore` as a rule (an installation with `/cores` in the root stays there) and writes into its `cores`:")
    w("   - `TRXBK_<date>_nnn.BIN` and `TRXBK_<date>_nnn.CFW`: what was in the flash before; the `.CFW` reinstalls it;")
    w("   - the old firmware as a core, e.g. `commodore-110.cor` or `gideon-315a.cor` (recovery icon in the menu);")
    w("   - the cores that lay beside the update file;")
    w("   and the boot menu: the old firmware as the default, the copied cores as further entries.")
    w("   Then it writes the flash. Do not pull the medium or switch off meanwhile. If the page `Flash NOT complete` ever comes: do not switch off, select **Start it now** and run your old update file (manual 2.5.2).")
    w("5. Unplug a JTAG adapter, then **power-cycle the board**. The first start copies the old firmware's bitstream into")
    w("   the flash once (shown on screen); then your old firmware starts straight away, as before (or the boot menu, if you chose it).")
    w("6. **Hold C= (or fire on joystick port 1) while switching on** to get the boot menu with all cores instead.")
    w("   F8 Settings switches the direct start off if you want the menu every time.")
    w("")
    w("The way back: start the old firmware's `.cor` from the menu and run an update file it accepts with **Run Update**:")
    w("Gideon's firmware takes the backup `TRXBK_..CFW`; Commodore's 1.1.0 takes only a `.ue2`, so use Commodore's own")
    w("1.1.0 update file there. By cable: a USB-Blaster and `openFPGALoader -c usb-blaster --fpga-part xc7a50tfgg484 -f <bitstream>` (XC7A100T: `xc7a100tfgg484`).")
    w("")
    if txus:
        which = " or ".join("`%s` (%s)" % t for t in txus) if len(txus) > 1 else "`%s`" % txus[0][0]
        # T152: the host's own File Browser installs a .txu; a .cfw opened there starts as a core, it does not install
        w("### 3a. Already on a TRX64 MultiCore host (an earlier bundle)")
        w("")
        w("The quick way: **F5** in the boot menu lists the new host as `Host update`. By hand:")
        w("")
        w("**Order matters: update the host first, then copy the cores.** A `.cor` of this bundle can carry a record an older host does not know (`diag.cor` has record 8, the files it installs on the card); an older host refuses it.")
        w("")
        if reg:   # T239.4.2 D9: F5 takes the registry app from a .txu in <medium>/txu or a medium's root when a host before this one applied the update
            w("1. Copy %s into the folder `txu` on the SD card or stick (create it; `/MultiCore/txu` when you have that folder). Do not use the `.cfw` here: the host's File Browser starts a `.cfw` as a core." % which)
            w("   Leave it there: when the host that applies it is older than this bundle, it writes the flash only, and the new host takes its registry app")
            w("   (F5 Download) from this file the first time F5 opens.")
        else:
            w("1. Copy %s anywhere on the SD card or stick. Do not use the `.cfw` here: the host's File Browser starts a `.cfw` as a core." % which)
        if u2as:   # the .txu writes the flash and /Flash/trx/registry.u2a (T239.4.2 D9), no other file (#43: the tester who updated this way had no Unzip)
            w("   Also copy `%s` into `apps` in your cores folder (create it): the update does not copy it." % "`, `".join(u2as))
        w("2. Host menu, **F3**, open %s. It shows what it writes (only the parts that changed) and asks; answer **Yes**." % which)
        w("3. When it reports the flash written and verified, power-cycle the board. A host from this bundle on restarts by itself.")
        w("4. Only now update the cores, with **F5**." if online else "4. Only now copy every `.cor` of your archive into `/cores`, replacing the old ones.")
        if len(txus) > 1:
            w("")
            w("The host refuses an update that is for the other FPGA and writes nothing.")
        w("")
    w("## 4. The stick")
    w("")
    w("Prepare the stick (or the SD card) on the PC like this:")
    w("")
    if os.path.exists(os.path.join(a.cor_dir, "hostrecovery.bin")):    # T265 S10
        w("**Copy `hostrecovery.bin` to the root of the stick or the SD card** (not into a folder: the zip has a top folder, take the file out of it). If another firmware's updater ever")
        w("replaces the host in the flash, the board repairs itself from this file (or from its copy on the board's own drive) at the next power-on; without it a USB-Blaster is the way back.")
        w("")
    w("```")
    w("/MultiCore/cores/            the .cor files, and any .cfw full firmware (/cores/ on a medium with an older installation)")
    w("    vc20.cor  amiga.cor  ...")
    if u2as:
        w("    apps/                    applications every core reads (T180 D9), never a core's folder:")
        if "unzip.u2a" in u2as:
            w("        unzip.u2a            Unzip here / Unzip to folder / Extract one file, on a .zip in the F3 browser")
        if "terminal.u2a" in u2as:
            w("        terminal.u2a         the terminal: commands for files, settings and the machine, on F6")
    w("    <name>/                  one folder per core, made by the core at its first start; never part of a release:")
    w("        <name>.cfg           its settings")
    w("        roms/                its ROM files (section 5)")
    w("        saves/               what it saves")
    w("anywhere                     your media: .adf .hdf .atr .xex .d64 .prg .nes .dsk ...")
    w("```")
    w("")
    w("- **Cores:** the installer enters the cores it copied (section 3). Later cores you add yourself with **A** in the")
    w("  File Browser (F3), from any folder of the USB stick or the SD card; it does not search the media. One folder per core:")
    w("  `cores/<name>.cor`; its folder `cores/<name>/` (settings, `roms/`, `saves/`) appears beside it at the first start.")
    if recs:
        w("- **F5 Download and the registry (T512):** the installer writes a `<core>.source` record into the folder of every core it copies, so F5 of the host lists the core as installed from the registry and offers an update when the registry has a newer version.")
        w("  Cores you copy by hand have no record; F5 recognises a file of a registry core (this release's, or an earlier one the registry lists) by its size and SHA-256 in the idle time of F5 and writes the record itself. A file it does not recognise stays \"no source\" and is never overwritten without your question; **I** in F5 links it by hand.")
        w("  To have a hand-copied core known at once, copy its `<core>.source` into `/cores/<core>/` (the folder the core makes at its first start; make it if it is not there).")
    w("- **ROMs:** a core reads its ROM files from `roms/` in its own folder and nowhere else; no file is shared between cores.")
    w("  A file it finds missing is copied once, verified, from the old places (`roms/<folder>/` on `/flash`, `/usb0` ... `/usb3`,")
    w("  `/sd`, and a `roms/` folder beside the `.cor` for a file the core names). `/flash/roms` is only read, never written.")
    w("  A release copied over an older one leaves the folders as they are. F8, \"Cores and ROMs\", shows what is missing and what is double.")
    if "unzip.u2a" in u2as:
        w("- **Unzip (all cores):** the installer (section 3) writes `unzip.u2a` to `/MultiCore/cores/apps/unzip.u2a`; after the update in 3a, or by hand, copy it there yourself; every core finds it there, no copy per core folder. A `unzip.u2a`")
        w("  in a core's own `/cores/<name>/apps/` wins over that one. Then ENTER on a `.zip` in the File Browser (F3) offers **Unzip here**, **Unzip to folder**")
        w("  and **Extract one file**.")
    if "terminal.u2a" in u2as:   # T386 W4
        w("- **Terminal:** `terminal.u2a` lies in the same `apps` folder (copy it there yourself after the update in 3a). In the boot menu **F6** lists it, RETURN starts it,")
        w("  `/help` shows the commands and `/exit` leaves. A core shows it when it was built with this release's SDK; an older core refuses the file and is otherwise unchanged.")
    w("- **Media** (disks, games, images) can lie anywhere; you browse to them from the core's menu.")
    w("- **Settings:** the cores on the common application (Amiga, Amiga 1200, NES, ZX Spectrum, Amstrad CPC, ZX Spectrum Next, VIC-20, Commodore 264) keep")
    w("  them in `<name>.cfg` in the core's folder, `/cores/<name>/<name>.cfg`.")
    w("- **Full firmwares** (`.cfw`, section 8) lie beside the cores.")
    w("")
    w("## 5. ROMs per core")
    w("")
    w("This bundle contains **no ROM, Kickstart or disk image**. The C64 cores (TRX64 and C64U) use the ROMs already")
    w("in the board's flash (`/Flash/roms`), so nothing has to be downloaded for them; the TRX64 core copies them into its own folder at its first start.")
    w("A core that misses a required ROM stays **held** (no picture of the machine) and says so on the screen after")
    w("about 10 seconds. Put the file on the stick: the core keeps looking and starts by itself.")
    w("")
    if online:
        w("What each core needs, with file names and sizes, is in `ROMS.txt` on the release page and in chapter 12 of the manual (https://trx64.org/mc/manual/12-roms.html).")
        w("F8, row **Cores and ROMs**, shows what is missing; **I** there copies ROMs from a folder of yours to the cores that need them.")
        w("")
        present, trx, unknown = [c for c in present if c["id"] == "diag"], [], []
    w("| Core | Folder | File names and sizes | Needed |" if not online else "Port Diagnostics (`diag.cor`) needs none:")
    w("|---|---|---|---|" if not online else "")
    for c in present if not online else []:
        folder = c["folder"] if c["folder"].startswith("(") else "`cores/%s/roms/`" % c["id"]
        w("| %s | %s | %s | %s |" % (c["title"], folder, c["files"], c["needed"]))
    if not online:
        w("")
    for c in present:
        w("### %s" % c["title"])
        w("")
        for line in PARAS[c["id"]]:
            w(line)
        w("")
    if trx:                                                         # TRX64-Ultimate's cores: not ours, so no line of CORES (manual 11.2.2)
        w("### TRX64 (%s)" % ", ".join("`%s`" % f for f in trx))
        w("")
        w("Needs the three C64 ROMs in %s: BASIC `basic-901226-01.bin` or `basic.bin` (8,192 bytes)," % " and ".join("`cores/%s/roms/`" % f[:-4] for f in trx))
        w("KERNAL `kernal-901227-03.bin` or `kernal.bin` (8,192) and the character ROM `chargen-901225-01.bin` or `chars.bin` (4,096).")
        w("On the first start the core copies them from the board's flash (`/Flash/roms`) if they are there. The 1541 ROM is optional.")
        w("")
    for name in unknown:
        w("### %s" % name)
        w("")
        w("This guide has no ROM notes for this core. Start it: if it needs a file, it says which and where.")
        w("")
    w("These are the only sources named, because they are legal ones:")
    w("")
    w("- VICE (%s): its distribution holds the Commodore ROM images for the VIC-20 and the Plus/4." % VICE)
    w("- Amiga Forever (%s): Cloanto's licensed Kickstarts. C64 Forever (%s) is their C64 package." % (AMIGA_FOREVER, C64_FOREVER))
    w("")
    w("## 6. First start")
    w("")
    w("The host boots into its menu. Five pages, on the F keys of the C64 keyboard or a USB keyboard:")
    w("")
    w("| Key | Page | What it does |")
    w("|---|---|---|")
    w("| **F1** | Boot menu | UP/DOWN select, RETURN starts the core, **R** checks the selected entry again |")
    w("| **F3** | File Browser | the media and their files: RETURN opens a folder, **A** adds a `.cor` or `.cfw` to the menu (it reads the manifest), **S** starts it once, **P** packages a `.cfw` or `.ue2` as a `.cor` (section 8). On the list of media **F** formats the selected one as exFAT (images above 4 GiB need it): it asks for the medium's name and for RETURN twice |")
    w("| **F5** | Download | the cores of the registry: **I** installs or updates the selected one; it is in the boot menu at once. Needs the network |")
    w("| **F7** | Edit menu | **+/-** move an entry, **A** makes it the auto entry, **C** renames it, DEL twice removes it, LEFT/RIGHT picks its auto config |")
    w("| **F8** | System | the settings of the host, the network, the flash drive, the registries. On the C64 keyboard: SHIFT and F7 |")
    w("")
    w("1. Plug in the stick. Press **F3**, browse to `cores`, press **A** on the `.cor` files you want.")
    w("   Or press **F5** and install a core from the registry.")
    w("2. **F7**, **A** on an entry: this core starts at power-on when **F8**, Boot behaviour is `Auto`. The C= key or")
    w("   fire on joystick port 1 at power-on shows the menu.")
    w("3. **F1**, select a core, RETURN.")
    w("4. **No picture?** Press **V** in the menu. It steps through the resolutions one by one, applies each at")
    w("   once and saves the one that works. The menu asks the screen what it can do and uses 1080p, else 720p, else 576p/480p; a screen")
    w("   without a CEA block gets 1024 x 768.")
    w("5. **The network.** With an address the board serves a web page on port 80: the boot menu, the files, Download and the")
    w("   settings. The first visit sets a four-digit PIN. The FTP server on port 21 is for files. FTP and the JSON at")
    w("   `/v1/status` ask for no password: use a network you trust. The top bar says whether the board has an address.")
    w("")
    w("Old menu entries that point at a `.cor` of an older host keep working and are not refused; replace or delete")
    w("them yourself. A `.cor` of this bundle only fits **this** host.")
    w("")
    w("## 7. In a core")
    w("")
    w("**Open the menu** with the Menu button on the board (the rocker). The cores on the common application")
    w("(Amiga, Amiga 1200, NES, ZX Spectrum, Amstrad CPC, ZX Spectrum Next, VIC-20, Commodore 264) also open it with **F10**, **Scroll Lock** or the **Menu** key of a")
    w("USB keyboard and close it with **Esc** or **F10**; the machine stands still while it is open. TRX64 and C64U")
    w("show the Ultimate menu.")
    w("")
    w("The common menu: **F1** quick actions (the core's resets and reloads on top, then one row per drive or slot: RETURN on it opens")
    w("the list for that drive, e.g. mount from the Library, create a blank image, eject, tape controls; a line with the machine's model and memory; save and load")
    w("the core's config), **F3** Library (the file browser: ENTER on a file offers what to do with it), **F5** the machine (its settings: video, audio, input),")
    w("**F7** app settings (storage, where the menu opens, hotkeys; a setting that also exists in the host starts with the host's value),")
    w("**F8** System (build version, ROMs, libraries, network, **Reset to host defaults** - every setting of the core back to the host's values -, return to the host menu).")
    w("")
    w("**Media per core:** chapter 11 of the manual (https://trx64.org/mc/manual/11-cores.html) has them for every core." if online else "**Media per core:**")
    w("")
    for c in present:
        w("- **%s:** %s" % (c["title"], MEDIA[c["id"]]))
    w("")
    w("No core mounts a disk, an `.adf` or an `.hdf` by itself: mount what you want from the menu.")
    w("")
    w("**Analogue picture (the A/V port, T259):** every core and the host menu put their picture out on the A/V port as well. It powers up in")
    w("RGB (SCART): for a Y/C (S-Video) or composite set, set **Analog** (F5, Video) or the host's **Analogue out** (F8) to **S-Video**. PAL is")
    w("50 Hz and NTSC 60 Hz, as the machine runs; a 31 kHz picture (some Amiga modes) stays black on the port. For the menu on a television, pick")
    w("the **576p** (PAL) or **480p** (NTSC) picture row.")
    w("")
    w("**Back to the host menu:** in the common menu, **F8** System, \"Return to host menu\" - no power cycle needed.")
    w("TRX64 and C64U: switch the power off and on.")
    w("")
    w("## 8. Full firmwares (.cfw)")
    w("")
    w("A `.cfw` beside the cores shows up in the browser (F3) and can be added like a core. Tested: Gideon's original")
    w("3.15a and the TRX64 Ultimate rc1. The host keeps its bitstream as one file, `/Flash/legacy/fullcore.bit` (a new")
    w("file takes about 40 s the first time, then about 10 s), and hands over. Switch the power off and on to come back")
    w("to the host. Running Gideon's own updater from there replaces this host.")
    w("")
    w("Gideon's firmware is not part of this release and never will be: get it from the firmware page on")
    w("https://ultimate64.com")
    w("")
    w("A `.cfw` gets a small logo in the menu. Optional: a file `<name>.icon` beside it (`<name>` is the name of the `.cfw`,")
    w("32 x 32 pixels, RGB565 little endian, exactly 2048 bytes) replaces the built-in one; a file of any other size is ignored.")
    w("")
    w("A `.cfw` or a vendor's `.ue2` becomes a core of its own: in the File Browser (F3) select it and press **P** (Package). The host writes")
    w("`cores/<name>.cor` on the same medium (the folder is made when it is missing), with the logo, the name and the checksums of")
    w("both parts. The new file shows as `foreign` in the menu and starts like any large core. Your firmware file stays as it is,")
    w("and nothing is written to the flash. A `.cor` made this way is for your own board only: do not hand it on.")
    w("")
    w("## 9. Known problems")
    w("")
    w("- The C64, VIC-20, PET, C16/Plus/4, C128, SuperCPU and Amiga cores are maintained; every other core is experimental: expect rough edges.")
    if os.path.exists(os.path.join(a.cor_dir, "hostrecovery.bin")):    # T265 S10
        w("- The board stays dark after an updater of another firmware (for example a firmware's own flash patch run inside a started firmware): the host recovery starts by itself at the next")
        w("  power-on, from its copy on the board's drive, the SD card or a USB stick. Put `hostrecovery.bin` in the root of a stick or the SD card, switch the power off and on, and wait")
        w("  about a minute. The host menu then says that it repaired the flash.")
    w("- What is open in a core is in the [core overview](https://github.com/Jondalar/TRX64U-MultiCore/wiki/Cores) and in the README of the")
    w("  core's repository (`https://github.com/trx64-mc`). The known issues of a release are in its release notes.")
    if any(c["id"] == "nes" for c in present):
        w("- The NES reads the C64's own hardware: joystick 1 and 2 give the directions and A, **space** is B")
        w("  (right shift on port 2), **F3** is Select (F7), **F1** is Start (F5). USB pads work too.")
    w("")
    w("## 10. Reporting")
    w("")
    w("Send us:")
    w("")
    w("- a **photo of the screen**;")
    w("- the **core and its version** (the boot menu shows them; F8 System shows the app build; F8's Bug report has core, core version")
    w("  and build) and this bundle's id: `%s`;" % a.id)
    w("- what you did, step by step, and what you expected;")
    w("- for a ROM problem: the message on the screen, and the file name and size on your stick.")
    w("")
    w("## 11. Checksums")
    w("")
    w("```")
    for f in sorted(os.listdir(a.cor_dir)):
        if f not in ("SHA256SUMS", "INSTALL.md") and not f.startswith("."):
            w("%s  %s" % (sha256(os.path.join(a.cor_dir, f)), f))
    w("```")
    w("")
    w("For developers: bundle T94, generic application T104, core folders T112, full firmwares T115.")
    w("")
    text = "\n".join(L)
    bad = bad_links(text)
    if bad:
        raise SystemExit("INSTALL.md would link outside the allow-list: %s" % ", ".join(bad))
    return text, unknown


def main():
    p = argparse.ArgumentParser()
    for o in ("--id", "--name", "--bit", "--app", "--bit-commit", "--app-commit", "--cor-dir", "-o"):
        p.add_argument(o, required=True)
    p.add_argument("--txu", default="", help="file name of the host's .txu for the XC7A50T in the bundle (T152), if it ships")
    p.add_argument("--cores-online", action="store_true", help="a release: no core but diag, the others come from trx64.org/mc and F5")
    p.add_argument("--txu100", default="", help="the same for the XC7A100T (T53 D6)")
    a = p.parse_args()

    bit = open(a.bit, "rb").read()
    app = open(a.app, "rb").read()
    dest, alen, run = trx_pkg.check_app_record(app)
    bit_len = trx_pkg.bit_length_from_header(bit)
    cors = []
    for f in sorted(os.listdir(a.cor_dir)):
        if f.endswith(".cor"):
            cors.append((f, cor_meta(os.path.join(a.cor_dir, f))))
    text, unknown = render(a, cors, bit_len, alen, dest)
    for u in unknown:
        print("warning: no ROM notes for the core '%s' (tools/release_notes_mc.py CORES)" % u, file=sys.stderr)
    open(a.o, "w", encoding="utf-8").write(text)
    print("%s: %d lines, %d cores" % (a.o, text.count("\n") + 1, len(cors)))


if __name__ == "__main__":
    main()
