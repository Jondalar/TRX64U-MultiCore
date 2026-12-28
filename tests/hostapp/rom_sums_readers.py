#!/usr/bin/env python3
"""T378 S3: a .cor with the checksums of the known dumps (record 11) and the same core without them, read by the released hosts and by this tree.

  tests/hostapp/rom_sums_readers.py [tag ...]        (default: v0.3.5 .. v0.3.10)

The readers are the released sources (git archive of the tag: coreapp/src, host/app/lib, uicore), compiled with rom_sums_readers.cc. Two made-up cores, each packed with and without `sha1`: one with
named ROMs (tests/coreapp/golden/desc_romsums.toml), one with a ROM set (tests/hostapp/golden/roms_amiga.toml). A released reader has to print the same for both files; this tree prints the sums as well, and reads the core without them
as the released ones do. Run by hand: a pipeline's checkout has not the tags (a tag that is not there is said and counts as a failure). Exit 0 = all as expected."""
import os, re, shutil, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests", "coreapp"))
import cor_pack, descrec, gen_bundle  # noqa: E402
TAGS = sys.argv[1:] or ["v0.3.%d" % i for i in range(5, 11)]
SHA = 'sha1 = ["0102030405060708090a0b0c0d0e0f1011121314 1.3 (34.5) A500"]\n'


def build(tree, out):
    """the reader of a source tree; the generated header with the tree's own tool (tests/hostgen.sh)"""
    gen, src = out + ".gen", os.path.join(tree, "coreapp", "src")
    os.makedirs(gen)
    for what in ("hostio", "basetab"):
        subprocess.run([sys.executable, "-I", os.path.join(tree, "tools", "descrec.py"), what, os.path.join(tree, "coreapp", "gateware", "host.toml"), gen], check=True, stdout=subprocess.DEVNULL)
    inc = ["-I" + gen, "-I" + os.path.join(tree, "host", "app", "lib"), "-I" + src, "-I" + os.path.join(tree, "uicore")]
    subprocess.run(["cc", "-c", "-w", "-o", out + ".o", os.path.join(src, "sha256.c")], check=True)
    subprocess.run(["c++", "-std=gnu++11", "-w", *inc, "-o", out, os.path.join(HERE, "rom_sums_readers.cc"), os.path.join(tree, "host", "app", "lib", "coremaint.cc"),
                    *[os.path.join(src, f) for f in ("cor.cc", "fileops.cc", "bootcfg.cc", "descrec.cc", "overlay.cc")], out + ".o"], check=True)
    return out


def main():
    work, bad = tempfile.mkdtemp(), 0
    try:
        cors = {}
        amiga = open(os.path.join(HERE, "golden", "roms_amiga.toml")).read()
        for name, title, text in (("named", "Test Machine", open(os.path.join(ROOT, "tests", "coreapp", "golden", "desc_romsums.toml")).read()), ("set", "Amiga (OCS/ECS, 68000)", amiga.replace("[romset]\n", "[romset]\n" + SHA))):
            plain = re.sub(r'sha1 = \[[^\]]*\]\n', "", text)
            desc = descrec.compile_text(text)
            assert desc == descrec.compile_text(plain) and "sha1 =" not in plain       # record 6 does not change
            for what, sums in (("with", descrec.rom_sums_files([("desc.toml", text)])), ("without", descrec.rom_sums_files([("desc.toml", plain)]))):
                cors[name, what] = os.path.join(work, "%s-%s.cor" % (name, what))
                open(cors[name, what], "wb").write(cor_pack.pack_large("test", title, "1.0", gen_bundle.large_bit(), bytes(64), desc=desc, sums=sums))
        read = lambda exe, cor: subprocess.run([exe, cor], stdout=subprocess.PIPE, check=True).stdout.decode()
        new = build(ROOT, os.path.join(work, "new"))
        want = {n: read(new, cors[n, "without"]) for n in ("named", "set")}
        for n in ("named", "set"):
            got = read(new, cors[n, "with"])
            ok = "a large core" in want[n] and "records whole" in want[n] and "rom " in want[n] and got.startswith(want[n]) and "sum of rom" in got and "sum of rom" not in want[n]
            bad += not ok
            print("%s this tree, %s ROMs: reads both files, the sums of the one that has them\n%s" % ("PASS" if ok else "FAIL", n, "".join("     " + x + "\n" for x in got.splitlines())), end="")
        for tag in TAGS:
            tree = os.path.join(work, tag)
            os.makedirs(tree)
            p = subprocess.run(["git", "-C", ROOT, "archive", tag, "coreapp/src", "coreapp/gateware", "host/app/lib", "uicore", "tools", "cores"], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            if p.returncode:
                print("FAIL %s is not in this clone" % tag)
                bad += 1
                continue
            subprocess.run(["tar", "-x", "-C", tree], input=p.stdout, check=True)
            old = build(tree, os.path.join(work, "old-" + tag))
            for n in ("named", "set"):
                a, b = read(old, cors[n, "with"]), read(old, cors[n, "without"])
                ok = a == b == want[n]
                bad += not ok
                print("%s %s, %s ROMs: the .cor with sha1 reads as the one without%s" % ("PASS" if ok else "FAIL", tag, n, "" if ok else "\n" + a + "---\n" + b))
            shutil.rmtree(tree)
    finally:
        shutil.rmtree(work, True)
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
