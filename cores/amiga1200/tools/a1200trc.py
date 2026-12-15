#!/usr/bin/env python3
"""T317 P1 (#232): the decoder of the Amiga 1200 measurement core's IDE trace.

Reads a .trc file (the app lib's a1200trc-NNN.trc, or the dump of cores/amiga1200/sim/sdc/tb_sdc.sv), prints the timeline and one verdict per
hypothesis of #232's hard disk boot hang:
  H1  the application builds a FAT link map inside the first out-of-order IDE read (the read waits for the build)
  H2  a late DONE (the answer to a request a reset gave up) answers the next request
  H3  Kickstart probes Gayle before the hard disk is announced to the Minimig

File (little endian): header 32 bytes: "A12TRC" 0x01 0x00, header size, records, reason (0 bench, 1 a POST without DONE for 5 s, 2 no IDE
access after a reset, 3 the task "Save IDE trace", 4 a reset), the microsecond counter at the write, flags (b0 the ring lost records since the previous file or the last reset), records
of the kept first part; then 16 bytes per record: the 9 bytes of page 2's 2010-2018 (bits 71:0, byte 0 = 71:64), 3 zero bytes, the record's
sequence number (u32); then text (the app's diagnostic log) to the end.

Record (cores/amiga1200/rtl/amiga_trc.v): type 6 | time in microseconds 32 | payload 34.
"""
import argparse
import struct
import sys

MAGIC = b"A12TRC\x01\x00"
TYPES = {1: "ACC", 2: "REP", 3: "DSUM", 4: "IRQ", 5: "POST", 6: "DONE", 7: "MACH", 8: "ENG", 9: "MNT", 10: "HEART", 11: "CPU"}
# the application's events: type 32 + code, argument 32 bit (the app lib and the bench's app model use these codes)
APP_CODES = {1: "SVC", 2: "LBA", 3: "STAGED_BE", 4: "STAGED_LE", 5: "DONE_WR", 6: "MOUNT_BEGIN", 7: "MOUNT_END", 8: "CTRL",
             9: "LINKMAP", 10: "SLOW", 11: "ALIVE", 12: "FILE", 13: "START"}
MACH_BITS = ["paused", "pause", "cpu_reset", "kbd_reset", "reset_req", "ctrl_hold", "sys_rst", "minimig_reset", "video_off"]
RESET_MASK = (1 << 7) | (1 << 6) | (1 << 4) | (1 << 3) | (1 << 2)
TF_READ = ["data", "error", "count", "sector", "cyl lo", "cyl hi", "dev/head", "status"]
TF_WRITE = ["data", "feature", "count", "sector", "cyl lo", "cyl hi", "dev/head", "command"]
ENG_ST = ["none", "mounted", "parsing", "present"]
REASONS = {0: "bench", 1: "R1 a request without DONE for 5 s", 2: "R2 no IDE access after a reset", 3: "R3 Save IDE trace", 4: "R4 reset"}


class Rec:
    __slots__ = ("i", "seq", "ty", "t", "pl")

    def __init__(self, i, seq, ty, t, pl):
        self.i, self.seq, self.ty, self.t, self.pl = i, seq, ty, t, pl

    @property
    def name(self):
        if self.ty >= 32:
            return APP_CODES.get(self.ty - 32, "APP%d" % (self.ty - 32))
        return TYPES.get(self.ty, "T%d" % self.ty)

    @property
    def arg(self):
        return self.pl & 0xFFFFFFFF


def load(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != MAGIC:
        sys.exit("%s: not an A1200 trace (magic %r)" % (path, data[:8]))
    hsize, nrec, reason, us_now, flags, nfirst = struct.unpack_from("<6I", data, 8)
    recs = []
    off = hsize
    hi = 0
    prev = None
    for i in range(nrec):
        raw = data[off:off + 16]
        if len(raw) < 16:
            break
        v = int.from_bytes(raw[:9], "big")
        seq = struct.unpack_from("<I", raw, 12)[0]
        t = (v >> 34) & 0xFFFFFFFF
        if prev is not None and t + hi < prev - (1 << 31):   # the 32-bit microsecond counter wrapped (71 minutes)
            hi += 1 << 32
        prev = t + hi
        recs.append(Rec(i, seq, v >> 66, t + hi, v & ((1 << 34) - 1)))
        off += 16
    text = data[off:].decode("latin-1")
    hdr = dict(nrec=nrec, reason=reason, us_now=us_now, flags=flags, nfirst=nfirst)
    return hdr, recs, text


def acc_fields(pl):
    rd = (pl >> 32) & 1
    gay = (pl >> 31) & 1
    addr = ((pl >> 16) & 0x7FFF) << 1
    return rd, gay, addr, pl & 0xFFFF


def reg_name(rd, gay, addr):
    if gay:
        return "gayle id" if addr >> 12 == 1 else "gayle"
    if addr >> 14 == 0:
        n = (addr >> 2) & 7
        return (TF_READ if rd else TF_WRITE)[n] + (" ch1" if addr & 0x1000 else "")
    return {8: "gayle cs", 9: "gayle irq", 10: "gayle int ena", 11: "gayle cfg"}.get(addr >> 12, "?")


def is_status_read(r):
    if r.ty != 1:
        return False
    rd, gay, addr, _ = acc_fields(r.pl)
    return rd and not gay and addr >> 14 == 0 and (addr >> 2) & 7 == 7


def describe(r):
    p = r.pl
    if r.ty == 1:
        rd, gay, addr, d = acc_fields(p)
        return "%s $%s%04X %-10s %s $%04X" % ("R" if rd else "W", "DE" if gay else "DA", addr, reg_name(rd, gay, addr), "=" if rd else "<-", d)
    if r.ty == 2:
        return "  again x%d" % (p & 0xFFFFFF)
    if r.ty == 3:
        return "data %s ch%d %d words ck $%06X" % ("R" if p >> 33 & 1 else "W", p >> 32 & 1, p >> 23 & 0x1FF, p & 0x7FFFFF)
    if r.ty == 4:
        return "gayle irq %d" % (p & 1)
    if r.ty == 5:
        return "HD%d %s lba %d tag %d" % (p >> 27 & 3, "write" if p >> 29 & 1 else "read", p & 0x7FFFFFF, p >> 30 & 15)
    if r.ty == 6:
        return "tag %d, %d us after the last POST" % (p >> 30 & 15, p & 0x3FFFFFFF)
    if r.ty == 7:
        bits = [MACH_BITS[b] for b in range(9) if p >> b & 1]
        return " ".join(bits) if bits else "running"
    if r.ty == 8:
        return "HD0 %s HD1 %s HD2 %s probe %d" % (ENG_ST[p >> 1 & 3], ENG_ST[p >> 3 & 3], ENG_ST[p >> 5 & 3], p & 1)
    if r.ty == 9:
        n = p & 0xFFFFFFFF
        return "HD%d announced, %d sectors (%.1f MB)" % (p >> 32 & 3, n, n * 512 / 1e6)
    if r.ty == 10:
        return "frames %d lost %d" % (p >> 16 & 0xFFFF, p & 0xFFFF)
    if r.ty == 11:
        return "cpustate %d fetch $%08X" % (p >> 32 & 3, p & 0xFFFFFFFF)
    a = r.arg
    c = r.ty - 32
    if c == 1:
        return "status $%02X (tag %d, %s, HD%d)" % (a & 0xFF, a >> 4 & 15, "write" if a & 2 else "read", a >> 2 & 3)
    if c in (3, 4):
        return "ck $%06X" % (a & 0x7FFFFF)
    if c == 5:
        return "DONE $%02X lba %d" % (a & 0xFF, a >> 8)
    if c in (9, 10):
        return "%d us" % a
    return "%d ($%08X)" % (a, a)


def ck_of(words):
    ck = 0
    for w in words:
        ck = (((ck << 1) | (ck >> 22)) & 0x7FFFFF) + w & 0x7FFFFF
    return ck


class Model:
    """The requests, resets, services and data reads of one trace."""

    def __init__(self, recs):
        self.recs = recs
        self.posts = []           # dict: rec, tag, we, drv, lba, done (rec) / None
        self.resets = []          # (rec rising, rec falling or None)
        self.dones = []           # dict: rec, tag, post, late, foreign
        self.svcs = []            # dict: rec, st, lba, be, le, done_wr
        self.dsum = [r for r in recs if r.ty == 3]
        self.app = [r for r in recs if r.ty >= 32]
        prev_m = 0
        for r in recs:
            if r.ty == 7:
                m = r.pl & 0x1FF
                if m & RESET_MASK and not prev_m & RESET_MASK:
                    self.resets.append([r, None])
                elif prev_m & RESET_MASK and not m & RESET_MASK and self.resets:
                    self.resets[-1][1] = r
                prev_m = m
            elif r.ty == 5:
                self.posts.append(dict(rec=r, tag=r.pl >> 30 & 15, we=r.pl >> 29 & 1, drv=r.pl >> 27 & 3, lba=r.pl & 0x7FFFFFF, done=None))
            elif r.ty == 6:
                tag = r.pl >> 30 & 15
                post = None
                for p in reversed(self.posts):
                    if p["tag"] == tag:
                        post = p
                        break
                late = post is not None and any(post["rec"].i < rs.i < r.i for rs, _ in self.resets)
                foreign = bool(self.posts) and self.posts[-1] is not post
                if post is not None and post["done"] is None:
                    post["done"] = r
                self.dones.append(dict(rec=r, tag=tag, post=post, late=late, foreign=foreign))
            elif r.ty == 32 + 1:
                self.svcs.append(dict(rec=r, st=r.arg & 0xFF, lba=None, be=None, le=None, done_wr=None))
            elif r.ty >= 33 and self.svcs:
                s = self.svcs[-1]
                key = {34: "lba", 35: "be", 36: "le", 37: "done_wr"}.get(r.ty)
                if key and s[key] is None:
                    s[key] = r.arg & (0x7FFFFF if key in ("be", "le") else 0xFFFFFFFF)

    def svc_of(self, post):
        """The application's service of a request: the latest SVC before its DONE with its tag and lba."""
        end = post["done"].i if post["done"] else len(self.recs)
        for s in reversed(self.svcs):
            if s["rec"].i < end and s["st"] >> 4 & 15 == post["tag"] and s["lba"] == post["lba"]:
                return s
        return None

    def data_after(self, i, upto=None):
        """The first read of 256 data words after record index i (before upto)."""
        for d in self.dsum:
            if d.i > i and (upto is None or d.i < upto) and d.pl >> 33 & 1 and d.pl >> 23 & 0x1FF == 256:
                return d
        return None

    def in_window(self, a, b, ty):
        return [r for r in self.recs[a:b] if r.ty == ty]


def data_match(svc, d):
    ck = d.pl & 0x7FFFFF
    if svc is None or svc["be"] is None:
        return None
    if ck == svc["be"]:
        return "byte 2i high"
    if ck == svc["le"]:
        return "byte 2i low"
    return ""


def verdict_h1(m, recs):
    reads = [p for p in m.posts if not p["we"]]
    if not reads:
        return "H1 NO DATA: no hard disk read in the trace"
    first = None
    for a, b in zip(reads, reads[1:]):
        if (b["drv"], b["lba"]) != (a["drv"], a["lba"] + 1):
            first = b
            break
    if first is None:
        return "H1 NO DATA: every read is the next sector of the read before it"
    if not m.app:
        return "H1 UNDECIDED: no application events in the trace (the app lib did not run)"
    a = first["rec"].i
    b = first["done"].i if first["done"] else len(recs)
    t0 = first["rec"].t
    dur = "POST to DONE %d us" % (first["done"].t - t0) if first["done"] else "never answered"
    polls = 0
    for r in recs[a:b]:
        if is_status_read(r):
            polls += 1
        elif r.ty == 2 and polls:
            polls += r.pl & 0xFFFFFF
    rst = [rs for rs, _ in m.resets if a < rs.i < b]
    amiga = "the Amiga polled the status %d times%s" % (polls, ", then reset at %.6f s" % (rst[0].t / 1e6) if rst else "")
    what = "first out-of-order read HD%d lba %d at %.6f s, %s" % (first["drv"], first["lba"], t0 / 1e6, dur)
    lm = [r for r in recs[a:b] if r.ty in (32 + 9, 32 + 10)]
    if lm:
        builds = ", ".join("%s %d us" % (r.name, r.arg) for r in lm)
        return "H1 SUPPORTED: the link map build (%s) ran inside the %s; %s" % (builds, what, amiga)
    other = [r for r in m.app if r.ty == 32 + 9]
    where = "; the first LINKMAP is at %.6f s" % (other[0].t / 1e6) if other else "; no LINKMAP in the trace"
    return "H1 NOT SUPPORTED: no link map build inside the %s%s" % (what, where)


def verdict_h2(m):
    if not m.posts:
        return ["H2 NO DATA: no hard disk request in the trace"]
    lines = []
    late = [d for d in m.dones if d["late"]]
    open_at_reset = 0
    for rs, _ in m.resets:
        if any(p["rec"].i < rs.i and (p["done"] is None or p["done"].i > rs.i) for p in m.posts):
            open_at_reset += 1
    if not late:
        return ["H2 NOT SUPPORTED: no late DONE in the trace (%d resets, %d of them with a request open)" % (len(m.resets), open_at_reset)]
    bad = []
    for d in late:
        p = d["post"]
        rst = [rs for rs, _ in m.resets if p["rec"].i < rs.i < d["rec"].i][-1]
        nxt = next((q for q in m.posts if q["rec"].i > rst.i), None)
        desc = "late DONE tag %d (HD%d lba %d, posted %.6f s) at %.6f s, after the reset at %.6f s" % (
            d["tag"], p["drv"], p["lba"], p["rec"].t / 1e6, d["rec"].t / 1e6, rst.t / 1e6)
        if nxt is None:
            lines.append("  %s; no request after the reset" % desc)
            continue
        own = nxt["done"]
        early = m.data_after(nxt["rec"].i, own.i if own else None) if not nxt["we"] else None
        late_svc = m.svc_of(p)
        res = []
        if own is None:
            res.append("the next request (HD%d lba %d tag %d) got no DONE of its own" % (nxt["drv"], nxt["lba"], nxt["tag"]))
        else:
            res.append("the next request (HD%d lba %d tag %d) got its own DONE at %.6f s" % (nxt["drv"], nxt["lba"], nxt["tag"], own.t / 1e6))
        if early is not None:
            res.append("the Amiga read data words before that DONE")
            bad.append(d)
        if own is not None and not nxt["we"]:
            after = next((q["rec"].i for q in m.posts if q["rec"].i > own.i), None)
            dd = m.data_after(own.i, after)
            if dd is not None:
                mo = data_match(m.svc_of(nxt), dd)
                ml = data_match(late_svc, dd)
                if ml:
                    res.append("its data words are the late request's sector (%s)" % ml)
                    bad.append(d)
                elif mo:
                    res.append("its data words are its own sector (%s)" % mo)
                elif mo == "":
                    res.append("its data words match no staged sector")
        lines.append("  %s; %s" % (desc, "; ".join(res)))
    if bad:
        head = "H2 SUPPORTED: %d of %d late DONEs answered the next request" % (len(set(id(b) for b in bad)), len(late))
    else:
        head = "H2 NOT SUPPORTED: %d late DONEs after a reset; each next request waited for its own DONE" % len(late)
    return [head] + lines


def verdict_h3(m, recs):
    probes = [r for r in recs if r.ty in (1, 3)]
    mnt0 = [r for r in recs if r.ty == 9 and r.pl >> 32 & 3 == 0]
    if not probes:
        return ["H3 NO DATA: no Gayle access in the trace"]
    if not mnt0:
        return ["H3 NO DATA: HD0 is never announced in the trace"]
    # a boot starts where a reset ends, or at the trace's start when the trace does not start inside a reset
    starts = [(f, "the reset that ended at %.6f s" % (f.t / 1e6)) for rs, f in m.resets if f is not None]
    if not m.resets or m.resets[0][0].i > 0:
        starts.insert(0, (recs[0], "the trace's start"))
    lines = []
    first_hit = None
    quiet = 0
    for k, (s, why) in enumerate(starts):
        end = starts[k + 1][0].i if k + 1 < len(starts) else len(recs)
        pr = next((r for r in recs[s.i:end] if r.ty in (1, 3)), None)
        if pr is None:
            quiet += 1
            continue
        ann = [r for r in mnt0 if r.i < pr.i]
        eng = [r for r in recs[:pr.i] if r.ty == 8]
        st = ENG_ST[eng[-1].pl >> 1 & 3] if eng else "no record"
        gap = any(recs[j].seq != recs[j - 1].seq + 1 for j in range(1, pr.i + 1))
        where = "HD0 announced at %.6f s, before it" % (ann[-1].t / 1e6) if ann else "HD0 not announced before it (first at %.6f s)" % (mnt0[0].t / 1e6)
        lines.append("  boot after %s: first Gayle access %.6f s: %s; %s; engine HD0 %s%s" % (
            why, pr.t / 1e6, describe(pr), where, st, " (the file has a gap before it)" if gap else ""))
        if not ann and first_hit is None:
            first_hit = pr
    if quiet:
        lines.append("  %d boots without a Gayle access" % quiet)
    if first_hit is not None:
        return ["H3 SUPPORTED: Kickstart probed Gayle at %.6f s, before HD0 was announced (%.6f s)" % (first_hit.t / 1e6, mnt0[0].t / 1e6)] + lines
    return ["H3 NOT SUPPORTED: every boot touched Gayle after HD0 was announced"] + lines


def idle_tail(recs):
    ide = [r for r in recs if r.ty in (1, 2, 3)]
    if not ide or not recs:
        return None
    last = ide[-1]
    quiet = recs[-1].t - last.t
    if quiet < 1000000:
        return None
    pcs = []
    for r in recs[last.i:]:
        if r.ty == 11 and (r.pl & 0xFFFFFFFF) not in pcs:
            pcs.append(r.pl & 0xFFFFFFFF)
    return "the CPU last touched Gayle at %.6f s, then %.1f s without; opcode fetches after it: %s" % (
        last.t / 1e6, quiet / 1e6, " ".join("$%08X" % a for a in pcs[:8]) or "none")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("trc", help="the .trc file")
    ap.add_argument("--brief", action="store_true", help="leave heartbeat and CPU records out of the timeline")
    ap.add_argument("--verdicts", action="store_true", help="print only the verdicts")
    a = ap.parse_args()
    hdr, recs, text = load(a.trc)
    print("%s: %d records, reason %s, flags %d%s" % (a.trc, len(recs), REASONS.get(hdr["reason"], hdr["reason"]), hdr["flags"],
                                                     " (the ring lost records)" if hdr["flags"] & 1 else ""))
    if not a.verdicts:
        prev = None
        for r in recs:
            if prev is not None and r.seq != prev.seq + 1:
                print("---- %d records not kept ----" % (r.seq - prev.seq - 1))
            prev = r
            if a.brief and r.ty in (10, 11):
                continue
            print("%12.6f %-10s %s" % (r.t / 1e6, r.name, describe(r)))
    m = Model(recs)
    print("---- verdicts")
    print(verdict_h1(m, recs))
    for line in verdict_h2(m):
        print(line)
    for line in verdict_h3(m, recs):
        print(line)
    t = idle_tail(recs)
    if t:
        print(t)
    if text.strip() and not a.verdicts:
        print("---- text")
        print(text.rstrip())


if __name__ == "__main__":
    main()
