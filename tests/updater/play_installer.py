#!/usr/bin/env python3
"""T351 S11: play_installer.sh (its header says how to call it)."""
import os
import shutil
import socket
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
MAIN = os.path.dirname(os.path.abspath(subprocess.run(["git", "-C", ROOT, "rev-parse", "--path-format=absolute", "--git-common-dir"], capture_output=True, text=True).stdout.strip() or ROOT + "/.git"))
KIT = os.environ.get("INSTALLER_KIT") or os.path.join(MAIN, ".ci", "installer-play")
UE2 = next((d for d in (os.environ.get("UE2EMU_DIR"), os.path.join(MAIN, "..", "u64-emulator"), os.path.join(ROOT, "..", "u64-emulator")) if d and os.path.isfile(d + "/target/release/ue2emu")), None)
FILES = ("installer.ue2", "installer.cfw", "vendor110.ue2", "vendor121.ue2", "hostapp_emu.elf", "flash110.bin", "flash121.bin", "sd.img", "usb.img")
QUIET = bool(os.environ.get("PLAY_TRY"))          # one try without a person: PLAY_TRY=1 answers every question with RETURN, installs, looks at the host and closes


def make_kit(pkgs, pkg, elf, vendor):
    """The packages, the media and the two stock flashes (each after the firmware's first boot)."""
    sys.path.insert(0, HERE)
    import emu_t351 as T
    shutil.rmtree(KIT, ignore_errors=True)
    os.makedirs(KIT + "/work")

    class A:
        w, u, bin = KIT + "/work", UE2, UE2 + "/target/release/ue2emu"
        roms, pkgs = UE2 + "/firmware/1541ultimate/roms", None
    T.A = A
    A.pkgs, A.pkg = os.path.abspath(pkgs), os.path.abspath(pkg)
    for v in ("110", "121"):
        shutil.copy(os.path.join(vendor, "c64u_v1.%s.%s.ue2" % (v[1], v[2])), KIT + "/vendor%s.ue2" % v)
        subprocess.check_call([sys.executable, "-I", HERE + "/make_flash.py", "vendor", KIT + "/vendor%s.ue2" % v, KIT + "/flash%s.bin" % v])
        open(A.w + "/q.ctl", "w").write("wait 30000\nquit\n")
        subprocess.check_call([A.bin, "run", "--board", "c64u", "--caps", T.CAPS, "--headless", "--speed", "max", "--firmware", KIT + "/vendor%s.ue2" % v, "--roms", A.roms, "--c64-roms",
                               "--flash", KIT + "/flash%s.bin" % v, "--script", A.w + "/q.ctl"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=UE2)
    A.vendor110 = KIT + "/vendor110.ue2"
    files = {n + ".cor": T.core(n, i) for i, n in enumerate(T.NAMES)}
    for e in ("ue2", "cfw"):
        shutil.copy(A.pkgs + "/rel." + e, KIT + "/installer." + e)
        files["trx64host_update_0.4.0." + e] = KIT + "/installer." + e
    files.update({n: A.pkg + "/" + n for n in ("registry.u2a", "netdrives.u2a")})
    T.clone(T.image("usb", T.fill("usb", files), "8G", "5C5C0201"), KIT + "/usb.img")          # a clone keeps the holes: the kit takes megabytes, not the media's 12 GB
    T.clone(T.image("sd", T.fill("sd", {"GAMES/README.TXT": b"a card in use\n"}), "4G", "5C5C0202"), KIT + "/sd.img")
    shutil.copy(elf, KIT + "/hostapp_emu.elf")
    shutil.rmtree(A.w)
    print("the kit is in %s" % KIT)


class Emu:
    def __init__(self, work, tag, firmware, extra=()):
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            self.port = s.getsockname()[1]
        cmd = [UE2 + "/target/release/ue2emu", "run", "--board", "c64u", "--caps", "24E40226", "--firmware", firmware, "--roms", UE2 + "/firmware/1541ultimate/roms", "--c64-roms", "--flash", work + "/flash.bin",
               "--sd", work + "/sd.img", "--usb", work + "/usb.img", "--control", "127.0.0.1:%d" % self.port] + list(extra)
        self.log = open(work + "/%s.log" % tag, "w")
        self.p = subprocess.Popen(cmd, stdout=self.log, stderr=subprocess.STDOUT, cwd=UE2)
        self.s = None

    def alive(self):
        return self.p.poll() is None

    def ask(self, line):
        """One control command; its answer up to the ok line, None when the window is gone."""
        try:
            for _ in range(100):
                if self.s or not self.alive():
                    break
                try:
                    self.s = socket.create_connection(("127.0.0.1", self.port), 5)
                    self.s.settimeout(120)
                except OSError:
                    time.sleep(0.2)
            if not self.s:
                return None
            self.s.sendall((line + "\n").encode())
            out = b""
            while True:
                b = self.s.recv(65536)
                if not b:
                    return None
                out += b
                last = out.decode(errors="replace").rstrip("\n").split("\n")[-1]
                if out.endswith(b"\n") and (last == "ok" or last.startswith(("ok ", "err"))):
                    return out.decode(errors="replace")
        except OSError:
            return None

    def quit(self):
        self.ask("quit")
        try:
            self.p.wait(15)
        except subprocess.TimeoutExpired:
            self.p.terminate()


def play(kind):
    missing = [f for f in FILES if not os.path.isfile(KIT + "/" + f)]
    if missing or not UE2:
        sys.exit("play_installer: %s (see the header of tests/updater/play_installer.sh)" % ("no %s in %s" % (", ".join(missing), KIT) if missing else "no emulator: UE2EMU_DIR"))
    v = "121" if kind == "cfw" else "110"
    work = KIT + "/work"
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    for a, b in (("flash%s.bin" % v, "flash.bin"), ("sd.img", "sd.img"), ("usb.img", "usb.img")):
        subprocess.check_call(["cp", "-c", KIT + "/" + a, work + "/" + b])
    print("Commodore's firmware starts; the script opens the installer from the USB stick. Wait for the page 'Where to install?', then it is yours.", flush=True)
    e = Emu(work, "installer", KIT + "/vendor%s.ue2" % v)
    names = sorted([os.path.basename(f) for f in ("trx64host_update_0.4.0.cfw", "trx64host_update_0.4.0.ue2", "registry.u2a", "netdrives.u2a")] + [n + ".cor" for n in
                   ("a500", "a1200", "amiga", "apple2", "atari800", "bbc", "c128", "c264", "coleco", "cpc", "gameboy", "msx", "neogeo", "nes", "oric", "pcengine", "pet", "sms", "snes", "vc20", "zx", "zxnext")])
    keys = ["wait 20000", "button", "wait 2000", "key return", "wait 2500"] + ["key down"] * 3 + ["wait 500", "key return", "wait 3000", "key return", "wait 2500"] + \
        ["key down"] * names.index("trx64host_update_0.4.0." + kind) + ["wait 500", "key return", "wait 3000", "key return", 'expect-c64 "Where to install?" 120000']
    for k in keys:
        a = e.ask(k)
        if a is None:
            return print("The window was closed.")
        if a.rstrip().split("\n")[-1].startswith("err"):
            e.quit()
            sys.exit("play_installer: '%s' failed:\n%s" % (k, a))
    print("Your turn: cursor keys and RETURN; ESC or F12 cancels.", flush=True)
    if QUIET:
        for k in ('wait 600', 'key return', 'expect-c64 "Where to keep settings?" 9000', 'wait 600', 'key return', 'expect-c64 "What starts at power-on?" 9000', 'wait 600', 'key return', 'expect-c64 "Copy the cores?" 9000', 'wait 600',
                  'key return', 'expect-c64 "Ready to install" 9000', 'wait 600', 'key right', 'wait 300', 'key return'):
            print(k, (e.ask(k) or "closed").rstrip().split("\n")[-1], flush=True)
    t0 = time.time()
    while e.alive():
        s = e.ask("c64screen") or ""
        if "Switching off.." in s:
            time.sleep(1.5)
            e.quit()
            print("The installer switched the machine off after %d s. The installed host starts now, with C= held at power-on: its menu comes up. Close the window to end." % (time.time() - t0), flush=True)
            e = Emu(work, "host", KIT + "/hostapp_emu.elf", ["--trx-io=on", "--icap"])
            e.ask("hold cbm")
            e.ask("wait 9000")
            e.ask("release cbm")
            if QUIET:
                e.ask("wait 9000")
                e.ask("png %s/host.png" % work)
                e.quit()
            e.p.wait()
            return None
        if "Back to the menu.." in s:
            time.sleep(1.5)
            e.quit()
            print("Cancelled. The ESP32 restarts the machine: the old firmware starts again. Close the window to end.", flush=True)
            e = Emu(work, "old", KIT + "/vendor%s.ue2" % v)
            e.p.wait()
            return None
        time.sleep(0.5)
    return print("The window was closed.")


if __name__ == "__main__":
    if sys.argv[1:2] == ["kit"] and len(sys.argv) == 6 and UE2:
        make_kit(*sys.argv[2:])
    elif sys.argv[1:] in ([], ["ue2"], ["cfw"]):
        play(sys.argv[1] if len(sys.argv) > 1 else "ue2")
    else:
        sys.exit("usage: tests/updater/play_installer.sh [ue2|cfw]")
