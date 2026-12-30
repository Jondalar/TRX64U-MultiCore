#!/usr/bin/env python3
"""The host of a release in ue2emu with a full stick, to take the pictures of the manual, the wiki and the website (T121, T360).

    tests/hostweb/release_pics.py <images dir of tools/dev.sh riscv> <out dir> <version x.y.z> <folder tree with the .cor files> [--web 8392] [--control 8393]

The .cor files (<id>.cor, the ones for the XC7A50T) go to MultiCore/cores of an emulated stick with a menu of them all; no ROM is there, the pictures show that. The host carries
the version of the release. The web page is http://127.0.0.1:<web>/ (PIN 1234, made up), the control language listens on 127.0.0.1:<control> (key f1, png FILE, wait MS, quit).
F5 asks the real registry. Needs ue2emu and its kit as tests/hostweb/emu_serve.py does."""
import glob, os, shutil, subprocess, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import cor_pack  # noqa: E402

a = sys.argv[1:]
opt = {"--web": "8392", "--control": "8393"}
for k in opt:
    if k in a:
        i = a.index(k)
        opt[k] = a[i + 1]
        del a[i:i + 2]
if len(a) != 4:
    sys.exit(__doc__)
IMG, OUT, VER, CORS = os.path.abspath(a[0]), os.path.abspath(a[1]), a[2], os.path.abspath(a[3])
KIT = os.environ.get("UE2EMU_KIT") or os.path.expanduser("~/scratch/ue2emu-kit")
EMU = os.environ.get("UE2EMU_BIN") or os.path.expanduser("~/Development/u64-emulator/target/release/ue2emu")
W = os.path.join(OUT, "work")
shutil.rmtree(W, ignore_errors=True)
cores = os.path.join(W, "stick", "MultiCore", "cores")
os.makedirs(cores)


def run(*c):
    r = subprocess.run(list(c), capture_output=True, text=True)
    if r.returncode:
        sys.exit("%s: %s" % (" ".join(c[:4]), (r.stderr or r.stdout).strip()[-400:]))


FIRST = ["trx64u", "trx64uk", "amiga1200", "amiga", "c128", "vc20", "c264", "pet", "c64scpu"]
found = {os.path.basename(f)[:-4]: f for f in glob.glob(CORS + "/**/*.cor", recursive=True) if not f.endswith("_100T.cor")}
menu = "countdown=0\ndirect=0\ndefault=0\n"
for i in sorted(found, key=lambda i: (FIRST.index(i) if i in FIRST else 99, i)):
    blob = open(found[i], "rb").read()
    m = cor_pack.parse(blob)[0]
    name = m["name"]
    if "-dev+" in m["version"]:                                            # a branch build stands for its release
        blob = cor_pack.retag(blob, m["version"].split("-dev+")[0])
    open(os.path.join(cores, i + ".cor"), "wb").write(blob)
    menu += "core=/Usb0/MultiCore/cores/%s.cor|%s|||0|0\n" % (i, name)
    os.makedirs(os.path.join(cores, i))
    open(os.path.join(cores, i, i + ".source"), "w").write("url=https://github.com/trx64-mc/registry\nname=trx64-mc/registry\n")
menu += "end=1\n"
elf, flash = os.path.join(W, "hostapp_emu.elf"), os.path.join(W, "flash.bin")
shutil.copy(os.path.join(IMG, "hostapp_emu.elf"), elf)
shutil.copy(os.path.join(KIT, "flash.bin"), flash)
for mark in ("TRXVSTAMP", "TRXHSTAMP", "TRXBSTAMP"):
    run("python3", "-I", ROOT + "/tools/stamp_version.py", "stamp", elf, "--marker", mark, "--version", VER)
FAT = ["python3", "-I", ROOT + "/tests/updater/fatwrite.py", "--caps", "24E40226"]
run(*FAT, "section", flash, "trx/host.cfg", "Setup", "Wizard=none", "Version=" + VER)
for name, text in (("trx/menu.cfg", menu), ("boot.cfg", menu), ("trx/ui.token", "trx_MadeUpKeyForTheTestsNotARealOne01234\npin=1234\n")):
    f = os.path.join(W, os.path.basename(name))
    open(f, "w").write(text)
    run(*FAT, "put", flash, name, f)
# no pointer to the MultiCore folder is written here (the installer does that), so the host looks for F5's program in the flash (setloc_app_dir)
run(*FAT, "put", flash, "trx/registry.u2a", os.path.join(IMG, "registry.u2a"))
print("%d cores; page http://127.0.0.1:%s/ (PIN 1234)  control 127.0.0.1:%s" % (len(found), opt["--web"], opt["--control"]), flush=True)
with open(os.path.join(OUT, "emu.log"), "wb") as log:
    sys.exit(subprocess.call(["nice", "-n", "15", EMU, "run", "--board", "c64u", "--caps", "24E40226", "--trx-io=on", "--icap", "--firmware", elf, "--roms", KIT + "/roms", "--flash", flash,
                              "--usb-dir", W + "/stick", "--usb-dir-work", W + "/usbwork", "--headless", "--speed", "max", "--screen", "1080p60", "--net", "user", "--hostfwd", "tcp:127.0.0.1:%s:80" % opt["--web"],
                              "--control", "127.0.0.1:" + opt["--control"], "--max-seconds", "3000"], stdout=log, stderr=subprocess.STDOUT))
