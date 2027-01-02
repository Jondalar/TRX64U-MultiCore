#!/usr/bin/env python3
"""T415 (S1, S4): a board with no SD card and a USB stick, on the REAL host image in ue2emu (no --sd: the slot is empty).

  tests/hostapp/emu_t415.py <images dir> <out dir> --kit=DIR [--screens=1080p60]

<images dir>: hostapp_emu.elf and registry.u2a of one build (tools/dev.sh riscv). --kit: roms/ (ci/emu_kit.sh KIT) and flash.bin (ue2emu run --c64-roms).
Pictures <out>/<screen>-<step>.png (top bar, F3's media level, F8 tab 1 with both values of Core program), <out>/report.txt. Exit 0 = no FAIL."""
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
ARGV = sys.argv[1:]
MINE = {a.split("=")[0]: a.split("=", 1)[1] for a in ARGV if a.startswith("--") and "=" in a}
PLAIN = [a for a in ARGV if not a.startswith("--")]
if len(PLAIN) < 2 or "--kit" not in MINE:
    sys.exit(__doc__)
SCREENS = MINE.get("--screens", "1080p60").split(",")
sys.argv = ["walk", PLAIN[0], PLAIN[1], "--kit=" + MINE["--kit"], "--cors=none", "--no-page"]
sys.path[:0] = [HERE, os.path.join(ROOT, "tools")]
import emu_host040 as E4  # noqa: E402  (the media, the board and the emulator of the host's walks)

W, OUT, KIT, IMG, FAT, sh, row = E4.W, E4.OUT, E4.KIT, E4.IMG, E4.FAT, E4.sh, E4.row

shutil.copy(os.path.join(IMG, "hostapp_emu.elf"), os.path.join(W, "hostapp_emu.elf"))
for mark, kind in (("TRXVSTAMP", "hostapp"), ("TRXHSTAMP", "host"), ("TRXBSTAMP", "bundle")):
    ver = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), kind]).decode().strip()
    sh([sys.executable, "-I", os.path.join(ROOT, "tools", "stamp_version.py"), "stamp", os.path.join(W, "hostapp_emu.elf"), "--marker", mark, "--version", ver])


def media():
    b = os.path.join(W, "flash-t415.bin")
    shutil.copy(os.path.join(KIT, "flash.bin"), b)
    ver = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), "hostapp"]).decode().strip()
    sh(FAT + ["section", b, "trx/host.cfg", "Setup", "Wizard=none", "Version=" + ver])
    k = os.path.join(W, "ui.token")
    with open(k, "w") as f:
        f.write("trx_MadeUpKeyForTheTestsNotARealOne01234\n")
    sh(FAT + ["put", b, "trx/ui.token", k])
    s = os.path.join(W, "st")
    os.makedirs(os.path.join(s, "games"))
    with open(os.path.join(s, "games", "readme.txt"), "w") as f:
        f.write("made up\n")
    return b, E4.mkimg("u0", s, E4.U0_SER, "64M")


def run(scr):
    flash, stick = media()
    b = E4.Board("a", scr, flash, ["--usb", stick, "--usb-keyboard"])
    e = b.e

    def pic(step):
        e.ctl("wait 900", 60)
        e.ctl("png " + os.path.join(OUT, "%s-%s.png" % (b.scr, step)))

    def listing(name):
        return e.js("GET", "/v1/list/%s" % name)[1].get("items", [])

    def names(name):
        return [x.get("n") or x.get("name", "") for x in listing(name)]

    def focus():
        return "".join(x.get("title", "") for x in e.snap().get("items", []) if x.get("focused"))

    def core_program():
        return [x for x in e.snap().get("items", []) if x.get("title") == "Core program"]

    try:
        e.key("f1", 1500)
        pic("01-top-bar")
        drives = names("media")
        row("%s S1 no card: the drives are listed without SD" % scr, bool(drives) and not any(d.lower().startswith("sd") for d in drives), "%r" % drives)
        root = names("files?path=/")
        row("%s S1 no card: the root has no SD" % scr, bool(root) and not any(d.lower() == "sd" for d in root), "%r" % root)
        panels = json.dumps(listing("panels"))
        row("%s S1 no card: no panel row SD" % scr, "USB" in panels.upper() and '"SD"' not in panels, panels[:400])
        e.key("f3", 2000)
        pic("02-f3-media")
        row("%s S1 F3 shows no SD" % scr, not any(x.get("title", "").rstrip("/").upper() == "SD" for x in e.snap().get("items", [])), "%r" % [x.get("title") for x in e.snap().get("items", [])])
        e.key("f8", 1500)
        e.key("1", 1500)
        for k in ["up"] * 20 + ["down"] * 20:
            if focus() == "Core program":
                break
            e.key(k, 350)
        pic("03-f8-core-medium")

        def web_select(step, value):                              # the web page's select (host/web/pages.js): the choice that equals the value is the selected one
            it = next((x for x in listing("settings") if x.get("id") == "settings.coreapp"), {})
            row("%s S4 %s: the web page's select holds the value" % (scr, step), it.get("value") == value and it.get("choices") == ["Core medium", "Flash"], json.dumps(it)[:200])

        web_select("at start", "Core medium")
        was = core_program()
        row("%s S4 F8 says Core medium" % scr, "Core medium" in json.dumps(was), json.dumps(was))
        e.key("return", 1500)
        pic("04-f8-flash")
        now = core_program()
        row("%s S4 RETURN changes it to Flash" % scr, "Flash" in json.dumps(now) and now != was, json.dumps(now))
        web_select("after RETURN", "Flash")
        e.key("left", 1500)
        pic("05-f8-back")
        row("%s S4 LEFT changes it back" % scr, core_program() == was, json.dumps(core_program()))
    finally:
        e.stop()


if __name__ == "__main__":
    for scr in SCREENS:
        try:
            run(scr)
        except Exception as ex:                                  # noqa: BLE001
            row("%s the walk ran to its end" % scr, False, "%s: %s" % (type(ex).__name__, ex))
    sys.exit(1 if any(r.startswith("FAIL") for r in E4.REP) else 0)
