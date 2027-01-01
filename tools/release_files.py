#!/usr/bin/env python3
"""The files of a host release (from 0.4.0 on). Alex, 2026-12-30: the cores come from trx64.org/mc and F5 Download; a release holds the installer, the .u2a and the diag core.

  tools/release_mc.sh <pre-release> --out <dir>      downloads and checks the tag's pre-release (without --publish)
  tools/release_files.py <dir>/pkg-<pre-release> <out> --package <the pipeline's artifact `package`>      publish the files of <out>

<out> gets
  TRX64-MC-<version>-50T.zip, TRX64-MC-<version>-100T.zip   one archive per FPGA: the installer, the .u2a, hostrecovery.bin, INSTALL.md, the Port Diagnostics core of that
                                                            FPGA as diag.cor with its tests (SD.zip), SHA256SUMS
  TRX64-MC-Install-<version>.ue2, .cfw                      the installer, one for both FPGAs: the pre-release's trx64host_update_<version>.*, byte for byte
  the .txu of each FPGA                                     the names of the pre-release: the registry's host entry (F5) names these files
  the .u2a, hostrecovery.bin, INSTALL.md, ROMS.txt          trx64.org/mc builds its downloads from them
No .cor lies loose: .github/workflows/registry.yml offers every loose .cor of a release to the registry."""
import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import release_zips as Z  # noqa: E402

OLD, INSTALLER, ARCHIVE = "trx64host_update_", "TRX64-MC-Install-", "TRX64-MC-"
LOOSE = ("ROMS.txt",)                 # beside the archives only


def sums(files):
    return "".join("%s  %s\n" % (hashlib.sha256(b).hexdigest(), n) for n, b in sorted(files.items())).encode()


def version_of(names):
    v = [m.group(1) for m in (re.fullmatch(re.escape(OLD) + r"(\d+\.\d+\.\d+)\.ue2", n) for n in names) if m]
    if len(v) != 1:
        raise SystemExit("one %s<x.y.z>.ue2 expected, of a tag's pre-release" % OLD)
    return v[0]


def loose_files(src):
    """{name: bytes} of the release beside its archives, without INSTALL.md, from the files of the pre-release; and the version."""
    v = version_of(src)
    need = [OLD + v + x for x in (".ue2", ".cfw", "_50T.txu", "_100T.txu")] + ["hostrecovery.bin", "ROMS.txt", "registry.u2a", "netdrives.u2a", "unzip.u2a", "terminal.u2a"]
    missing = [n for n in need if n not in src]
    if missing:
        raise SystemExit("not in the pre-release: " + " ".join(missing))
    out = {n: src[n] for n in need[2:]}
    for x in (".ue2", ".cfw"):
        out[INSTALLER + v + x] = src[OLD + v + x]
    return out, v


def archive(loose, install, diag, sd, part):
    """{name: bytes} of the archive of one FPGA. diag: {"diag.cor": ..., "diag_100T.cor": ...}"""
    n = "diag.cor" if part == "50T" else "diag" + Z.SUFFIX
    if Z.part_of_cor(n, diag[n]) != part:
        raise SystemExit("%s is not for the XC7A%s" % (n, part))
    out = {k: b for k, b in loose.items() if not k.endswith(".txu") and k not in LOOSE}
    out.update({"INSTALL.md": install, "diag.cor": diag[n], "SD.zip": sd})
    out["SHA256SUMS"] = sums(out)
    return out


def sd_zip(folder):
    """The package's SD/ tree with the diag core's files only, entries cores/diag/..."""
    import io
    import zipfile
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w") as z:
        for root, dirs, names in os.walk(os.path.join(folder, "cores", "diag")):
            dirs.sort()
            for n in sorted(names):
                p = os.path.join(root, n)
                zi = zipfile.ZipInfo(os.path.relpath(p, folder), date_time=(2026, 1, 1, 0, 0, 0))
                zi.compress_type = zipfile.ZIP_DEFLATED
                zi.external_attr = 0o644 << 16
                with open(p, "rb") as f:
                    z.writestr(zi, f.read())
        if not z.namelist():
            raise SystemExit("no files of the diag core below " + folder)
    return b.getvalue()


def install_md(files, version, package):
    with tempfile.TemporaryDirectory() as td:
        d = os.path.join(td, "d")
        os.mkdir(d)
        for n, b in files.items():
            with open(os.path.join(d, n), "wb") as f:
                f.write(b)
        out = os.path.join(td, "INSTALL.md")
        subprocess.run([sys.executable, os.path.join(HERE, "release_notes_mc.py"), "--id", version, "--name", INSTALLER + version, "--bit", os.path.join(package, "c64_basic.bit"),
                        "--app", os.path.join(package, "hostapp.app"), "--bit-commit", "-", "--app-commit", "-", "--cor-dir", d, "--txu", "%s%s_50T.txu" % (OLD, version),
                        "--txu100", "%s%s_100T.txu" % (OLD, version), "--cores-online", "-o", out], check=True)
        with open(out, "rb") as f:
            return f.read()


def cable():
    """The way back with a USB-Blaster (manual 14.6): the script and the module it needs."""
    out = {}
    for n in ("board_cable.sh", "trx_pkg.py"):
        with open(os.path.join(HERE, n), "rb") as f:
            out[n] = f.read()
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("src")
    ap.add_argument("out")
    ap.add_argument("--package", required=True)
    a = ap.parse_args()
    if os.path.exists(a.out):
        raise SystemExit(a.out + " exists")
    loose, v = loose_files(Z.read_dir(a.src))
    pkg = {n: b for n, b in ((n, os.path.join(a.package, n)) for n in ("diag.cor", "diag" + Z.SUFFIX))}
    diag = {}
    for n, p in pkg.items():
        with open(p, "rb") as f:
            diag[n] = f.read()
    sd = sd_zip(os.path.join(a.package, "SD"))
    install = install_md(dict(loose, **{"SD.zip": sd}, **diag), v, a.package)
    os.makedirs(a.out)
    try:
        for part in Z.PARTS:
            inside = archive(loose, install, diag, sd, part)
            name = "%s%s-%s.zip" % (ARCHIVE, v, part)
            Z.write(os.path.join(a.out, name), inside)
            print("%s: %d files" % (name, len(inside)))
        for n, b in dict(loose, **{"INSTALL.md": install}).items():
            with open(os.path.join(a.out, n), "wb") as f:
                f.write(b)
        Z.write(os.path.join(a.out, "%s%s-cable.zip" % (ARCHIVE, v)), cable(), top=ARCHIVE + "cable")
        done = Z.read_dir(a.out)
        with open(os.path.join(a.out, "SHA256SUMS"), "wb") as f:
            f.write(sums(done))
    except BaseException:
        shutil.rmtree(a.out)
        raise
    print("%d files" % (len(done) + 1))


if __name__ == "__main__":
    main()
