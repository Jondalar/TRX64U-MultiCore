#!/usr/bin/env python3
"""T377: the host application and large cores in ue2emu, their web pages open on this machine, for a person or a browser tool to click through: host > core > host without a restart of the emulator.

    tests/hostweb/emu_serve.py <images dir of tools/dev.sh riscv> <out dir> [--web 8390] [--control 8391] [--stick DIR] [<core id>=<core repository> | <file.cor>]...

A plain <file.cor> is put on the stick only (for the boot menu and its settings; it cannot be started without its profile). Of each core repository it takes what tools/pack_core.sh left in build/<id>/ (<id>.cor, <id>.elf), the emulator profile cores/<id>/app/ue2emu.toml and zero-filled stand-ins of the ROM files. The page is
http://127.0.0.1:<web>/, the emulator's control language listens on 127.0.0.1:<control> (key f1, png FILE, wait MS, quit). The stick is <out>/work/stick, with the files of --stick DIR on it. It runs until `quit` or --max-seconds (3000).
Needs ue2emu (UE2EMU_BIN, or ~/Development/u64-emulator/target/release/ue2emu) and the emulator kit (UE2EMU_KIT, or ~/scratch/ue2emu-kit). Nothing leaves this machine."""
import os, shutil, subprocess, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
opt = {"--web": "8390", "--control": "8391", "--max-seconds": "3000", "--stick": ""}
pos, a = [], sys.argv[1:]
while a:
    x = a.pop(0)
    if x in opt:
        opt[x] = a.pop(0)
    else:
        pos.append(x)
if len(pos) < 2:
    sys.exit(__doc__)
IMG, OUT, CORES = os.path.abspath(pos[0]), os.path.abspath(pos[1]), [c.split("=", 1) for c in pos[2:] if "=" in c]
CORS = [os.path.abspath(c) for c in pos[2:] if "=" not in c]
KIT = os.environ.get("UE2EMU_KIT") or os.path.expanduser("~/scratch/ue2emu-kit")
EMU = os.environ.get("UE2EMU_BIN") or os.path.expanduser("~/Development/u64-emulator/target/release/ue2emu")
W = os.path.join(OUT, "work")
shutil.rmtree(W, ignore_errors=True)
for d in ("cors", "profiles", "stick/cores"):
    os.makedirs(os.path.join(W, d))


def run(*c, **k):
    r = subprocess.run(list(c), capture_output=True, text=True, **k)
    if r.returncode:
        sys.exit("%s: %s" % (" ".join(c[:4]), (r.stderr or r.stdout).strip()[-400:]))
    return r.stdout.strip()


for cid, repo in CORES:
    repo = os.path.abspath(repo)
    b = os.path.join(repo, "build", cid)
    env = dict(os.environ, SDK_TOOLS=os.path.join(run("python3", "-I", repo + "/tools/sdk_pin.py", "--path"), "tools") if not os.environ.get("SDK_TOOLS") else os.environ["SDK_TOOLS"])
    tool = [sys.executable, os.path.join(repo, "tools", "ue2emu_core.py")]
    cor = os.path.join(b, cid + ".cor")
    shutil.copy(cor, os.path.join(W, "cors"))
    shutil.copy(cor, os.path.join(W, "stick", "cores"))
    prof = os.path.join(W, "profiles", run(*tool, "profile", cid, cor, os.path.join(W, "profiles"), env=env).split()[-1])
    s = open(prof).read()
    open(prof, "w").write(s.replace('"coreapp.elf"', '"%s.elf"' % cid))                # two cores: each with the ELF of its own link
    shutil.copy(os.path.join(b, cid + ".elf"), os.path.join(W, "profiles"))
    roms = os.path.join(W, "stick", "cores", cid, "roms")
    os.makedirs(roms)
    run(*tool, "roms", cid, roms, env=env)
for c in CORS:
    shutil.copy(c, os.path.join(W, "stick", "cores"))
if opt["--stick"]:
    shutil.copytree(opt["--stick"], os.path.join(W, "stick"), dirs_exist_ok=True)
elf = os.path.join(W, "hostapp_emu.elf")
shutil.copy(os.path.join(IMG, "hostapp_emu.elf"), elf)
for mark, what in (("TRXVSTAMP", "hostapp"), ("TRXHSTAMP", "host"), ("TRXBSTAMP", "bundle")):
    run("python3", "-I", ROOT + "/tools/stamp_version.py", "stamp", elf, "--marker", mark, "--version", run(ROOT + "/ci/version.sh", what))
flash = os.path.join(W, "flash.bin")
shutil.copy(os.path.join(KIT, "flash.bin"), flash)
run("python3", "-I", ROOT + "/tests/updater/fatwrite.py", "--caps", "24E40226", "section", flash, "trx/host.cfg", "Setup", "Wizard=none", "Version=" + run(ROOT + "/ci/version.sh", "hostapp"))
reg = os.path.join(IMG, "registry.u2a")                       # F5 needs the registry app; without a MultiCore folder pointer the host looks in the flash
if os.path.exists(reg):
    run("python3", "-I", ROOT + "/tests/updater/fatwrite.py", "--caps", "24E40226", "put", flash, "trx/registry.u2a", reg)
print("page http://127.0.0.1:%s/  control 127.0.0.1:%s  console %s/emu.log" % (opt["--web"], opt["--control"], OUT), flush=True)
with open(os.path.join(OUT, "emu.log"), "wb") as log:
    sys.exit(subprocess.call(["nice", "-n", "15", EMU, "run", "--board", "c64u", "--caps", "24E40226", "--trx-io=on", "--icap", "--cor-dir", W + "/cors", "--core-dir", W + "/profiles", "--firmware", elf,
                              "--roms", KIT + "/roms", "--flash", flash, "--usb-dir", W + "/stick", "--usb-dir-work", W + "/usbwork", "--headless", "--speed", "max", "--net", "user",
                              "--hostfwd", "tcp:127.0.0.1:%s:80" % opt["--web"], "--control", "127.0.0.1:" + opt["--control"], "--max-seconds", opt["--max-seconds"]], stdout=log, stderr=subprocess.STDOUT, cwd=W))
