#!/usr/bin/env python3
"""The round of a rebuilt core under the real host in ue2emu, everything in /SD/MultiCore (T383) and the web PIN (T360 D21): start from the menu with ROMs and settings, PIN and key, a disk in,
Reset, Restart Core (the disk stays in), back to the host. The core's gateware is the emulator's profile, so picture and sound of the machine are not tested.

  emu_core_folder.py OUT ID COR ELF PROFILE [screen]      environment as emu_t366_restart.py: HOST UE2EMU ROMS FLASH
The ROM files are zeros: a core that checks what is in them ([round] ends = "rompage" in its ue2emu.toml) stops on its ROM page, and its round ends with the PIN, the key and the way back. Not part of CI. The key and the PIN are made up."""
import json, os, re, shutil, subprocess, sys, tomllib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import emu_t366_restart as T
from emu_t366_restart import row

CORES = {   # the cores whose round has a disk; any other core: described() reads its desc.toml, without a medium. name in the menu, settings section, ROM files, the mount (operation, arguments)
    "c264": ("Commodore 264 (C16, Plus/4)", "C16 Settings", (("kernal.bin", 16384), ("basic.bin", 16384), ("1541.rom", 16384)), ("drive.mount", {"slot": "iec:drive_a", "path": "/SD/disks/work.d64", "mode": "rw"})),
    "amiga": ("Amiga (OCS/ECS, 68000)", "Amiga Settings", (("kick13.rom", 262144),), ("window.mount", {"path": "/SD/disks/work.adf", "slot": 0})),
    "amiga1200": ("Amiga 1200 (AGA, 68020)", "Amiga 1200 Settings", (("kick31.rom", 524288),), ("window.mount", {"path": "/SD/disks/work.adf", "slot": 0})),
}
PIN, SERIAL = "4711", "00C0FFEE"


def described(prof):
    d = tomllib.load(open(os.path.join(os.path.dirname(prof), "desc.toml"), "rb")); c = d["core"]
    return c["name"], c["store"], [(r["names"][0], r["sizes"][0]) for r in d.get("rom", [])], (None, {})


def main(out, cid, cor, elf, prof, screen="720p60"):
    name, section, roms, (op, args) = CORES.get(cid) or described(prof); V = re.search(rb"TRXHSTAMP:([-+.\w]+)", open(T.ENV["HOST"], "rb").read())[1].decode(); nm = cid
    rompage = tomllib.load(open(prof, "rb")).get("round", {}).get("ends") == "rompage"
    c = {"id": cid, "cor": cor, "elf": elf, "prof": re.sub(r"(?ms)^\[round\].*?(?=^\[|\Z)", "", open(prof).read()), "name": name, "off": {}}
    st = os.path.join(out, "stick-" + nm); shutil.rmtree(st, ignore_errors=True); mc = st + "/MultiCore"; f = "%s/cores/%s" % (mc, cid)
    os.makedirs(f + "/roms"); os.makedirs(mc + "/trx"); os.makedirs(st + "/disks"); shutil.copy(cor, mc + "/cores/%s.cor" % cid)
    for n, s in roms:
        open(f + "/roms/" + n, "wb").write(bytes(s))
    open("%s/%s.cfg" % (f, cid), "w").write("[%s]\nPersist medium mounts=Yes\n" % section)
    open(st + "/disks/work.d64", "wb").write(bytes(174848)); open(st + "/disks/work.adf", "wb").write(bytes(901120))
    menu = T.menu_cfg([c], "/SD/MultiCore")
    for n, t in (("host.cfg", "[Setup]\nWizard=none\nVersion=%s\n" % V), ("menu.cfg", menu), ("boot.cfg", menu), ("ui.token", "%s\npin=%s\n" % (T.KEY, PIN))):
        open(mc + "/trx/" + n, "w").write(t)
    fl = T.flash(nm, [c], V, "/SD/MultiCore", token=T.OLD)
    subprocess.check_call([sys.executable, "-I", os.path.join(T.HERE, "t358_media.py"), "ptr", fl, "multicore=sd\nsettings=multicore\nserial=%s\nfolder=/MultiCore\n" % SERIAL])
    e = T.Emu(nm, T.ENV["HOST"], fl, st, screen, [c], T.sdcard(nm, st, SERIAL)); tok = T.KEY
    row(e.up("host") and "there on /SD" in e.log(), nm + ": the host is up, its settings in /SD/MultiCore", re.findall(r"\[setloc\] .*", e.log())[-1:]); e.wait(3000); e.png("host")
    e.keys("return"); first = r"\[coreapp\] ROM files:" if rompage else T.START
    ok = e.until(first, 1, 60) and (rompage or e.up("core")); row(ok, nm + ": the core started from the menu", re.findall(first + ".*", e.log())[-1:]); e.wait(5000)
    if not ok:
        e.png("stuck"); e.quit(); return 1
    if rompage:                                              # the ROM page serves no web page and no key; RUN/STOP goes back
        page = e.log(); row(re.search(r"ROM files:.*(is not the dump|/SD/MultiCore/cores/|cores/%s/roms)" % cid, page), nm + ": it read the file in the core's folder and refused it (zeros)", re.findall(r"ROM files:.*", page)[:1]); e.png("rompage")
        e.keys("runstop"); ok = e.up("host"); e.wait(2500); s = e.st(tok)[0]; row(ok and s == 200, nm + ": back in the host, the key is good there", s); e.png("host-again")
        T.end(e, nm, tok, st, [c]); bad = T.REP.count(False); print("emu_core_folder %s: %d rows, %d FAIL (ends on the ROM page)" % (cid, len(T.REP), bad)); return bad
    log = e.log(); wait = "boot_start returned (waiting for a program)" in log      # a cartridge core: its menu stays open until a program runs
    row(wait or "phase boot_start returned (running)" in log, nm + (": the core waits for a program" if wait else ": the core runs with its ROMs from the folder"), re.findall(r"phase boot_start.*|ROM files:.*", log)[-2:])
    h = e.http("GET", "/v1/ui/hello")[1]; row('"pin":true' in h.replace(" ", "") and tok not in h, nm + ": the core knows the board's PIN", h)
    s, b = e.http("GET", "/"); row(s == 200 and "<html" in b.lower() or len(b) > 2000, nm + ": the web page of the core", (s, len(b)))
    s, b = e.http("POST", "/v1/ui/pin", '{"pin":"1234"}'); row(s == 403 and tok not in b, nm + ": a wrong PIN is refused", s)
    s, b = e.http("POST", "/v1/ui/pin", '{"pin":"%s"}' % PIN); row(s == 200 and tok in b, nm + ": the right PIN gives the key", s)
    row(e.st(tok)[0] == 200 and e.st(T.OLD)[0] == 401 and e.st(None)[0] == 401, nm + ": the key opens the core, the old one and none do not", (e.st(tok)[0], e.st(T.OLD)[0], e.st(None)[0]))
    if op:
        r = e.op(op, tok, **args); row(r[0] == 200, nm + ": the disk is in", r)
    if wait:
        e.keys("f1"); e.wait(800); e.png("f1"); ti = [x.get("title") for x in e.items(tok)]; row(ti[:2] == ["Reset", "Restart Core"], nm + ": F1 begins with Reset and Restart Core", ti)
    else:
        T.pages(e, tok, nm)
    e.keys("f7"); e.wait(800); e.png("f7"); i = [x for x in e.items(tok) if x.get("title") == "Persist medium mounts"]
    row(not op and not i or i and '"Yes"' in json.dumps(i[0]), nm + ": the saved setting is there (Persist medium mounts = Yes)", i); e.keys("f1"); e.wait(600)
    row(e.pick(tok, "Restart Core")[0] == 200, nm + ": the focus is on Restart Core"); e.keys("return")
    ok = e.until("a core asks to be started again") and e.until(T.START, 2) and (not op or e.until("the media of before the restart go in again")); e.up("core"); e.wait(4000)
    row(ok and e.log().count("phase Building the menu") <= 1, nm + ": Restart Core: the host started it again without its menu")
    if op:
        row(T.media_in(e, tok), nm + ": the disk is still in")
    else:
        e.ctl("rocker up") if not wait else e.keys("f1"); e.wait(1200)
    e.png("after-restart")
    ok = T.back(e, tok); s = e.st(tok)[0]; row(ok and s == 200, nm + ": back in the host, the key is good there", s); e.png("host-again")
    e.keys("return"); ok = e.until(T.START, 3) and e.up("core"); row(ok, nm + ": and a normal start after that")
    T.end(e, nm, tok, st, [c]); bad = T.REP.count(False); print("emu_core_folder %s: %d rows, %d FAIL" % (cid, len(T.REP), bad)); return bad


if __name__ == "__main__":
    os.makedirs(T.OUT, exist_ok=True)
    sys.exit(1 if main(T.OUT, *sys.argv[2:]) else 0)
