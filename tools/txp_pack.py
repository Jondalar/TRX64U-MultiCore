#!/usr/bin/env python3
"""TRX64 app patch (.txp) packer and checker (T271 P1, P6).

A .txp carries the patched application of a vendor firmware and names the bitstream it runs on by hash. The container is the
.cor's (tools/cor_pack.py): little endian,

  0   magic "TRXTXP01"
  8   u32 length of everything after this header
  12  records: u32 type, u32 length, value (back to back, no padding), each once, in this order:
        1 manifest   compact JSON, keys sorted
        3 app        the application image: the .app's bytes without its 12-byte header (T271 D13)

Manifest (docs/specs/T271-txp-app-patch.md "The file as decided"): format (1), name, version, author, base {product, version},
bits [{idcode, sha256}] (one per FPGA: the SHA-256 of the whole .bit file, header included), app_size, app_sha256, app_load and
app_entry (both 0x30000), app_commit, esp_version, esp_tested.

  txp_pack.py pack -o P.txp --name N --version V --author A --base-product "C64 Ultimate" --base-version 1.2.1
                   --bit B.bit [--bit B2.bit] --app A.bin --esp-version 1.14 [--esp-tested 1.14] [--app-commit C]
  txp_pack.py check P.txp          exit 0 = intact, prints the manifest
"""
import argparse
import hashlib
import json
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cor_pack as C  # noqa: E402

MAGIC = b"TRXTXP01"
FORMAT = 1
APP_ADDR = C.LARGE_APP_ADDR          # 0x30000: load and entry of a vendor application
APP_MAX = C.LARGE_APP_MAX            # 4 MiB, what the start stages (coreboot.h STAGE_APP_MAX)
MANIFEST_MAX = 4096                  # the host reads at most this many bytes of the manifest
IDCODE_RE = re.compile(r"[0-9a-f]{8}")
SHA_RE = re.compile(r"[0-9a-f]{64}")
ESP_RE = re.compile(r"[Vv]?[0-9]{1,5}\.[0-9]{1,5}")
TEXT_MAX = 63


class TxpError(Exception):
    pass


def bit_idcode(bit):
    """IDCODE the bitstream writes to its IDCODE register (the same walk as cor_pack pack-large)."""
    try:
        data = C.bit_config_data(bit)
        idcode, _ = C.scan_config(data)
    except C.CorError as e:
        raise TxpError("bitstream: %s" % e)
    if idcode is None:
        raise TxpError("bitstream: no IDCODE write; this is not a full bitstream")
    return idcode


def pack(name, version, author, base_product, base_version, bits, app, esp_version, esp_tested=None, app_commit=None):
    """bits: list of full .bit files (bytes). app: the .app form without its 12-byte header."""
    if not bits:
        raise TxpError("no bitstream named (bits)")
    if not app:
        raise TxpError("app: empty")
    if len(app) > APP_MAX:
        raise TxpError("app: %d bytes, the host stages at most %d" % (len(app), APP_MAX))
    if len(app) > 12:
        h_load, h_len, h_entry = struct.unpack("<III", app[:12])
        if h_load == APP_ADDR and h_entry == APP_ADDR and h_len == len(app) - 12:
            raise TxpError("app: a .app with its 12-byte header in front; pack the bytes without the header (D13)")
    ents = []
    for b in bits:
        ents.append({"idcode": "%08x" % bit_idcode(b), "sha256": hashlib.sha256(b).hexdigest()})
    m = {"format": FORMAT, "name": name, "version": version, "author": author,
         "base": {"product": base_product, "version": base_version},
         "bits": ents, "app_size": len(app), "app_sha256": hashlib.sha256(app).hexdigest(),
         "app_load": APP_ADDR, "app_entry": APP_ADDR,
         "esp_version": esp_version, "esp_tested": esp_tested or esp_version}
    if app_commit:
        m["app_commit"] = app_commit
    blob = _build(m, app)
    parse(blob)
    return blob


def _build(m, app):
    man = json.dumps(m, sort_keys=True, separators=(",", ":")).encode()
    body = C.rec(C.T_MANIFEST, man) + C.rec(C.T_APP, app)
    return MAGIC + struct.pack("<I", len(body)) + body


def _text(m, key, opt=False):
    v = m.get(key)
    if v is None and opt:
        return
    if not isinstance(v, str) or not v or len(v) > TEXT_MAX or any(ord(c) < 32 or ord(c) > 126 for c in v):
        raise TxpError("manifest: %s is not 1 to %d printable ASCII characters" % (key, TEXT_MAX))


def _no_dups(pairs):
    d = {}
    for k, v in pairs:
        if k in d:
            raise ValueError("key %r twice" % k)
        d[k] = v
    return d


def parse(blob):
    """Returns (manifest dict, app bytes); raises TxpError with the reason on any inconsistency (what the host refuses)."""
    if len(blob) < 12 or blob[:8] != MAGIC:
        raise TxpError("not a TRX64 app patch (magic)")
    total = struct.unpack("<I", blob[8:12])[0]
    if total != len(blob) - 12:
        raise TxpError("length field %d does not match the file (%d)" % (total, len(blob) - 12))
    recs, order, p = {}, [], 12
    while p < len(blob):
        if p + 8 > len(blob):
            raise TxpError("truncated record header")
        t, n = struct.unpack("<II", blob[p:p + 8])
        p += 8
        if p + n > len(blob):
            raise TxpError("record %d runs past the end" % t)
        if t in recs:
            raise TxpError("record %d twice" % t)
        recs[t] = blob[p:p + n]
        order.append(t)
        p += n
    if order != [C.T_MANIFEST, C.T_APP]:
        raise TxpError("records missing, extra or out of order: %s" % order)
    if len(recs[C.T_MANIFEST]) > MANIFEST_MAX:
        raise TxpError("manifest: %d bytes, the host reads at most %d" % (len(recs[C.T_MANIFEST]), MANIFEST_MAX))
    try:
        m = json.loads(recs[C.T_MANIFEST], object_pairs_hook=_no_dups)
    except ValueError as e:
        raise TxpError("manifest is not JSON: %s" % e)
    if not isinstance(m, dict):
        raise TxpError("manifest is not an object")
    if m.get("format") != FORMAT:
        raise TxpError("manifest: format %r, this checker knows %d" % (m.get("format"), FORMAT))
    _text(m, "name")
    _text(m, "version")
    _text(m, "author", opt=True)
    _text(m, "esp_version")
    _text(m, "esp_tested", opt=True)
    _text(m, "app_commit", opt=True)
    if not ESP_RE.fullmatch(m["esp_version"]):
        raise TxpError("manifest: esp_version %r is not <major>.<minor>" % m["esp_version"])
    base = m.get("base")
    if not isinstance(base, dict):
        raise TxpError("manifest lacks base")
    _text(base, "product")
    _text(base, "version")
    bits = m.get("bits")
    if not isinstance(bits, list) or not bits:
        raise TxpError("manifest: no bits entry (the bitstream the application runs on)")
    for b in bits:
        if not isinstance(b, dict) or not isinstance(b.get("idcode"), str) or not IDCODE_RE.fullmatch(b["idcode"]) \
                or not isinstance(b.get("sha256"), str) or not SHA_RE.fullmatch(b["sha256"]):
            raise TxpError("manifest: a bits entry needs idcode (8 lower-case hex) and sha256 (64 lower-case hex)")
    app = recs[C.T_APP]
    for k in ("app_size", "app_load", "app_entry"):
        if not isinstance(m.get(k), int) or isinstance(m.get(k), bool):
            raise TxpError("manifest: %s is not a number" % k)
    if not isinstance(m.get("app_sha256"), str):
        raise TxpError("manifest lacks app_sha256")
    if m["app_load"] != APP_ADDR or m["app_entry"] != APP_ADDR:
        raise TxpError("app: load %#x / entry %#x, the vendor application is linked for %#x" % (m["app_load"], m["app_entry"], APP_ADDR))
    if m["app_size"] != len(app):
        raise TxpError("app: app_size %d, the record holds %d bytes" % (m["app_size"], len(app)))
    if not 0 < len(app) <= APP_MAX:
        raise TxpError("app: %d bytes, 1 to %d allowed" % (len(app), APP_MAX))
    if m["app_sha256"] != hashlib.sha256(app).hexdigest():
        raise TxpError("app: SHA-256 mismatch")
    return m, app


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("pack")
    p.add_argument("-o", "--out", required=True)
    p.add_argument("--name", required=True)
    p.add_argument("--version", required=True)
    p.add_argument("--author", required=True)
    p.add_argument("--base-product", required=True)
    p.add_argument("--base-version", required=True)
    p.add_argument("--bit", action="append", default=[], help="a full bitstream (.bit, header included), once per FPGA")
    p.add_argument("--app", required=True, help="the application image without its 12-byte header")
    p.add_argument("--esp-version", required=True)
    p.add_argument("--esp-tested")
    p.add_argument("--app-commit")
    c = sub.add_parser("check")
    c.add_argument("file")
    a = ap.parse_args(argv)
    try:
        if a.cmd == "pack":
            blob = pack(a.name, a.version, a.author, a.base_product, a.base_version,
                        [open(f, "rb").read() for f in a.bit], open(a.app, "rb").read(), a.esp_version, a.esp_tested, a.app_commit)
            with open(a.out, "wb") as f:
                f.write(blob)
            print("%s: %d bytes" % (a.out, len(blob)))
        else:
            m, _ = parse(open(a.file, "rb").read())
            print(json.dumps(m, indent=1, sort_keys=True))
    except (TxpError, OSError) as e:
        print("txp_pack: %s" % e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
