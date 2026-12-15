#!/usr/bin/env python3
"""T310 D6: the verdict of one case of run_crt.sh. Reads the bench log (tb_c64scpu.v with +DEXPECT, the "mark|n|cycle" lines) and tools/gen_c64scpu_crt.py's
expect.json.
  check_crt.py <case> <log> <expect.json> <20|1> <n>     n = the number of +DEXPECT bytes; prints "crt| ..." lines and one PASS or FAIL line; exit 1 on FAIL
A case passes when the bench passed (every +DEXPECT byte in the 65816's SRAM as the program stored it, the CPU enable spacing kept), all n bytes were checked,
markers 0, 1 and 2 came in order (the program ran to its end), and - where expect.json has loop_cycles - the PHI2 cycles between markers 0 and 1 show the speed:
at 1 MHz the loop's 65816 cycles within 2 %, at 20 MHz fewer than a tenth of them."""
import json
import re
import sys


def main():
    case, log, exp, mhz, n = sys.argv[1], sys.argv[2], json.load(open(sys.argv[3])), int(sys.argv[4]), int(sys.argv[5])
    text = open(log).read().splitlines()
    bad = []
    # a mirrored store prints twice (the 65816 completing it, then the C64 bus a few PHI2 cycles later): the first one is the CPU's
    mk = {}
    for ln in text:
        g = re.match(r"mark\|(\d)\|(\d+)", ln)
        if g and int(g.group(1)) not in mk:
            mk[int(g.group(1))] = int(g.group(2))
    for ln in text:
        if ln.startswith("cart|"):
            print("crt| " + ln)
    nok = sum(1 for ln in text if ln.startswith("ok   ddr["))
    fails = [ln for ln in text if ln.startswith("FAIL")]
    for ln in fails[:6]:
        print("crt| " + ln)
    if not any(ln.startswith("PASS tb_c64scpu") for ln in text):
        bad.append("the bench failed")
    if nok != n:
        bad.append("%d of %d stored bytes right" % (nok, n))
    print("crt| %d of %d stored bytes right; markers %s" % (nok, n, ", ".join("%d at PHI2 cycle %d" % (k, mk[k]) for k in sorted(mk))))
    want = exp.get("marks", [])
    if any(k not in mk for k in want) or [mk[k] for k in want] != sorted(mk[k] for k in want if k in mk):
        bad.append("markers %s not all there in order (the program did not run to its end)" % want)
    lc = exp.get("loop_cycles")
    if lc and 0 in mk and 1 in mk:
        iv = mk[1] - mk[0]
        ok = abs(iv - lc) * 50 <= lc if mhz == 1 else 0 < iv * 10 < lc
        print("crt| %s the RAM loop of %d 65816 cycles took %d PHI2 cycles (%s)" % ("ok  " if ok else "FAIL", lc, iv,
              "1 MHz: within 2 %" if mhz == 1 else "20 MHz: under a tenth"))
        if not ok:
            bad.append("the loop's speed")
    if bad:
        print("FAIL %s: %s" % (case, "; ".join(bad)))
        return 1
    print("PASS %s" % case)
    return 0


if __name__ == "__main__":
    sys.exit(main())
