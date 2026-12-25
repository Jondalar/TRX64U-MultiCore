#!/usr/bin/env python3
"""T322 D3: every place that reconfigures the FPGA, cuts the power or copies another application over the memory must first stop the SD engine
(sd_engine_quiesce(): the engine reads and writes the DDR2 by itself and holds the card in a transfer). The check reads the board code: a file that holds
such a trigger (the IPROG sequence, the ESP32 power commands, the copy of an application over the running one, the ICAP data register) has to call
sd_engine_quiesce() too, or be in EXEMPT with the reason. A new place that is forgotten turns this red.

    tools/check_sd_quiesce.py             check the tree
    tools/check_sd_quiesce.py --selftest  plant a forgotten place in a scratch text: it must be found
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIRS = ["host/app", "host-app/software/hostrecovery", "coreapp/src", "cores"]
EXT = (".cc", ".c")
TRIGGER = re.compile(r"(?<![\w:])(?:cfw_iprog_seq|wifi_machine_reboot|wifi_machine_off|HW_ICAP_DATA_WR|HW_ICAP_ENABLE_WR)\s*\(|memcpy\s*\(\s*\(void\s*\*\)\s*dest\b")
DEFINITION = re.compile(r"^\s*(?:static\s+)?(?:void|bool|int)\s+\w+\s*\(")
EXEMPT = {
    "host/app/lib/cfw.cc": "builds the IPROG byte sequence only (cfw_iprog_seq); the jump is legacy_jump",
}


def strip(text):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    return "\n".join(re.sub(r"//.*", "", l) for l in text.split("\n"))


def triggers(text):
    out = []
    for ln, line in enumerate(strip(text).split("\n"), 1):
        if TRIGGER.search(line) and not DEFINITION.match(line):
            out.append(ln)
    return out


def ok(text):
    return "sd_engine_quiesce(" in strip(text)


def tree():
    bad = []
    for d in DIRS:
        for dp, _, fs in os.walk(os.path.join(ROOT, d)):
            for f in fs:
                if not f.endswith(EXT):
                    continue
                p = os.path.join(dp, f)
                rel = os.path.relpath(p, ROOT)
                t = open(p, errors="replace").read()
                tr = triggers(t)
                if tr and not ok(t) and rel not in EXEMPT:
                    bad.append("%s:%d: reconfigures, cuts the power or replaces the application without sd_engine_quiesce()" % (rel, tr[0]))
    return bad


def selftest():
    forgotten = "void go(void) {\n    portDISABLE_INTERRUPTS();\n    HW_ICAP_DATA_WR(seq[0]);\n}\n"
    fine = "void go(void) {\n    sd_engine_quiesce();\n    HW_ICAP_DATA_WR(seq[0]);\n}\n"
    only_comment = "// HW_ICAP_DATA_WR(x) is how it ends\nvoid cfw_iprog_seq(uint32_t a, uint8_t *o)\n{\n}\n"
    if not (triggers(forgotten) and not ok(forgotten)):
        print("selftest: a forgotten place was not found")
        return 1
    if not ok(fine) or triggers(only_comment):
        print("selftest: a false finding")
        return 1
    print("check_sd_quiesce selftest: ok")
    return 0


if __name__ == "__main__":
    if "--selftest" in sys.argv:
        sys.exit(selftest())
    b = tree()
    for x in b:
        print(x)
    print("check_sd_quiesce: %s" % ("%d findings" % len(b) if b else "ok"))
    sys.exit(1 if b else 0)
