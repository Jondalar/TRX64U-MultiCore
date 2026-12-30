#!/usr/bin/env python3
"""The two archives of a release, one per FPGA (T53 D6), and the files in them.

  tools/release_zips.py make <bundle dir> <id> <out dir>    writes trx64mc-<id>-50T.zip and trx64mc-<id>-100T.zip
  tools/release_zips.py check <bundle dir> <zip>...         each archive holds exactly the files of its FPGA, byte for byte

A .cor is made for one FPGA. The files of a release lie flat beside each other, so the one for the XC7A100T is <id>_100T.cor there. A person downloads one archive
and copies its content: inside it every core has the name the card uses, <id>.cor, and only the cores and the .txu of that FPGA are there. The installer (.cfw, .ue2)
carries the host for both FPGAs and is in both archives. <id>.source and NOTICE-<id> go with their core."""
import hashlib
import io
import os
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cor_pack  # noqa: E402
import txu_pack  # noqa: E402

PARTS = ("50T", "100T")
SUFFIX = "_100T.cor"
IDCODE = {"%08x" % cor_pack.IDCODE_XC7A50T: "50T", "%08x" % cor_pack.IDCODE_XC7A100T: "100T"}


def part_of_cor(name, data):
    """'50T' or '100T' from the manifest; the file name has to say the same (<id>.cor or <id>_100T.cor)."""
    m, _ = cor_pack.parse(data)
    part = IDCODE.get(str(m.get("idcode", "")).lower())
    if part is None:
        raise SystemExit("%s: names neither the XC7A50T nor the XC7A100T" % name)
    if name.endswith(SUFFIX) != (part == "100T"):
        raise SystemExit("%s: the file is for the XC7A%s, its name says the other FPGA" % (name, part))
    return part


def sd_of(data, out):
    """SD.zip without the folders cores/<id>/ of the cores in `out` (they are not in this archive); None when nothing is left."""
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        keep = [(i, z.read(i)) for i in z.infolist() if not (i.filename.count("/") >= 2 and i.filename.split("/")[1] in out)]
        if len(keep) == len(z.infolist()):
            return data
    if not keep:
        return None
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_DEFLATED) as z:
        for i, d in keep:
            zi = zipfile.ZipInfo(i.filename, date_time=(2026, 1, 1, 0, 0, 0))
            zi.compress_type = zipfile.ZIP_DEFLATED
            zi.external_attr = 0o644 << 16
            z.writestr(zi, d)
    return b.getvalue()


def archive_files(files, part):
    """{name in the archive: bytes} of one FPGA from the flat files {name: bytes} of a release (no .zip and no SHA256SUMS among them); SHA256SUMS is made here."""
    ids = {}
    for n, b in files.items():
        if n.endswith(".cor") and part_of_cor(n, b) == part:
            ids[n[:-len(SUFFIX)] if n.endswith(SUFFIX) else n[:-4]] = b
    every = {n[:-len(SUFFIX)] if n.endswith(SUFFIX) else n[:-4] for n in files if n.endswith(".cor")}
    out = {c + ".cor": b for c, b in ids.items()}
    for n, b in files.items():
        if n.endswith((".cor", ".zip")) and n != "SD.zip" or n == "SHA256SUMS":
            continue
        if n == "SD.zip":
            b = sd_of(b, every - set(ids))
            if b is None:
                continue
        cid = n[:-7] if n.endswith(".source") else n[7:] if n.startswith("NOTICE-") else None
        if cid in every and cid not in ids:
            continue
        if n.endswith(".txu") and txu_pack.parse(b)["part"] != part.lower():
            continue
        out[n] = b
    out["SHA256SUMS"] = "".join("%s  %s\n" % (hashlib.sha256(b).hexdigest(), n) for n, b in sorted(out.items())).encode()
    return out


def zip_name(rid, part):
    return "trx64mc-%s-%s.zip" % (rid, part)


def write(path, files, top=""):
    top = top or os.path.basename(path)[:-4]
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for n, b in sorted(files.items()):
            zi = zipfile.ZipInfo("%s/%s" % (top, n), date_time=(2026, 1, 1, 0, 0, 0))
            zi.compress_type = zipfile.ZIP_DEFLATED
            zi.external_attr = 0o644 << 16
            z.writestr(zi, b)


def make(files, rid, out):
    """Writes the two archives; [(path, number of files)]."""
    done = []
    for part in PARTS:
        inside = archive_files(files, part)
        p = os.path.join(out, zip_name(rid, part))
        write(p, inside)
        done.append((p, len(inside)))
    return done


def read_dir(d):
    out = {}
    for n in sorted(os.listdir(d)):
        p = os.path.join(d, n)
        if os.path.isfile(p) and not n.startswith("."):
            with open(p, "rb") as f:
                out[n] = f.read()
    return out


def check_zip(files, path):
    """A list of complaints; empty: the archive holds the files of its FPGA, all of them and no other."""
    base = os.path.basename(path)
    part = next((p for p in PARTS if base.endswith("-%s.zip" % p)), None)
    if part is None:
        return ["%s: the name says neither 50T nor 100T" % base]
    want = archive_files(files, part)
    with zipfile.ZipFile(path) as z:
        have = {n: z.read(n) for n in z.namelist() if not n.endswith("/")}
    top = base[:-4] + "/"
    bad = ["%s holds %s outside %s" % (base, n, top) for n in have if not n.startswith(top)]
    have = {n[len(top):]: b for n, b in have.items() if n.startswith(top)}
    bad += ["%s is missing %s" % (base, n) for n in sorted(want) if n not in have]
    bad += ["%s holds %s, which is not part of it" % (base, n) for n in sorted(have) if n not in want]
    bad += ["%s: %s is not the file of the bundle" % (base, n) for n in sorted(want) if n in have and have[n] != want[n]]
    return bad


def main(argv):
    if len(argv) == 5 and argv[1] == "make":
        for p, n in make(read_dir(argv[2]), argv[3], argv[4]):
            print("%s: %d files" % (p, n))
        return 0
    if len(argv) >= 4 and argv[1] == "check":
        files, bad = read_dir(argv[2]), []
        for p in argv[3:]:
            bad += check_zip(files, p)
        for b in bad:
            print("FAIL %s" % b)
        if not bad:
            print("    %d archives hold the files of their FPGA" % len(argv[3:]))
        return 1 if bad else 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
