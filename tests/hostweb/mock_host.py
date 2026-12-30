#!/usr/bin/env python3
"""T360 C/D13: a stand-in for the host's /v1 routes and the board's state, to look at the page (host/web/) in a browser without a board: python3 tests/hostweb/mock_host.py [port].

Serves the page of host/web/ as the host does (one document at /, with its policy), answers the routes of the page's contract with made-up data from
docs/host-web-ui/prototype/data, and keeps a small BOARD: the screen, the tab, the cursor, the folder, the modal (config overlay, text entry, question, page with a bar) and the
hold of the editor and the upload. The page reads it from the WebSocket exactly as it reads the real board's; what it sends are the board's own intents (do/item/args).
It is a rig to run every view of the page in seconds (tests/hostweb/views.js), not a test of the host: the host's routes are tested in tests/hostapp and in the emulator."""
import base64, hashlib, json, os, struct, sys, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
WEB = os.path.join(ROOT, "host", "web")
sys.path.insert(0, WEB)
import build  # noqa: E402

VER, FILES, CSP = build.web.served(build.HOST, build.web.sources(build.HOST))
FILES = {n: (t, d) for n, t, d in FILES}
REG = json.load(open(os.path.join(ROOT, "docs/host-web-ui/prototype/data/registry.json")))
CORES = {c["name"]: c for c in REG["cores"]}
TOKEN = "trx_MadeUpKeyForTheTestsNotARealOne01234"              # the access key of the made-up board; MOCK_NOKEY=1: a board without one
NOKEY = bool(os.environ.get("MOCK_NOKEY"))
PIN = ["" if NOKEY else "1234"]                                   # T360 D21: the PIN of the web page; MOCK_NOKEY=1: the first visit sets it
GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
lock = threading.RLock()
st = {"rev": 7, "boot": "menu", "def": "amiga1200.cor", "entries": [
    {"id": "e%d-%04x" % (i, i * 77), "file": f, "name": t, "path": "/SD/cores/" + f, "state": "ok", "startable": True,
     "configs": 2 if f == "amiga1200.cor" else 0, "version": CORES.get(f, {}).get("version", "")}
    for i, (f, t) in enumerate(REG["menu"])]}
st["entries"][4]["state"] = "missing"
st["entries"][4]["startable"] = False
CFGS = {"amiga1200.cor": ["Day", "Night"]}
AUTO = {"amiga1200.cor": "Day"}
FS = {"/SD": ["cores", "roms", "demos", "readme.txt", "boot.bin"], "/SD/cores": [e["file"] for e in st["entries"]] + ["new-core.cor"], "/SD/demos": ["a.d64"], "/SD/roms": []}
MEDIA = ["SD", "USB", "Flash"]
MPATH = {"SD": "/SD", "USB": "/Usb1", "Flash": "/Flash"}
B = {"ssel": 0, "screen": "menu", "tab": 0, "focus": 0, "path": "/", "fsel": 0, "modal": None, "hold": "", "mode": "normal", "dl_sel": "", "dialog": None, "jobs": [], "ov": None, "snapn": 0, "ups": None}
SOCKS = []

# F5's rows of every kind and mark, as hc_dl_web_json gives them (`act` is rc_row_act of host/app/lib/regrow.h: '' = the board refuses the row)
def reg_row(i, name, mark, ver, inst, flags, act, kind="patch", needs="", src=0):
    return {"id": "%s@%s" % (i, src if src >= 0 else "-"), "name": name, "kind": kind, "mark": mark, "version": ver, "installed": inst, "medium": "SD" if inst else "", "src": src, "origin": "", "site": "", "size": 900000,
            "flags": flags, "act": act, "failed": "", **({"needs": needs} if kind == "patch" else {})}


REG_ROWS = [reg_row("hostnew", "TRX64 MultiCore host", "host update", "0.4.1", "", 4, "update", "host"),
            reg_row("hostold", "TRX64 MultiCore host of another registry", "not newer", "0.3.0", "", 0, "", "host"),
            reg_row("p-holds", "Patch that stays", "installed", "1.3.0s2p1", "1.2.1s2p24", 1 | 32 | 64, "", needs="It does not fit yet: it needs Maker firmware 1.3.0, installed is 1.2.1."),
            reg_row("p-current", "Patch of today", "installed", "1.2.1s2p24", "1.2.1s2p24", 1 | 64, ""),
            reg_row("p-update", "Patch with an update", "update", "1.2.1s2p24", "1.2.1s2p9", 1 | 32 | 64, "update"),
            reg_row("p-needs", "Patch without its firmware", "needs fw", "1.2.1s2p24", "", 0, "install", needs="It needs Maker firmware 1.2.1, which is not in the boot menu."),
            reg_row("p-nofit", "Patch for another version", "no fit", "1.3.0s2p1", "", 0, "install", needs="It does not fit yet: it needs Maker firmware 1.3.0, installed is 1.2.1."),
            reg_row("c-nosrc", "Core copied by hand", "no source", "0.2.0", "0.1.0", 1, "bind", "core"),
            reg_row("c-other", "Core of another registry", "", "0.2.0", "0.1.0", 1 | 8, "", "core"),
            reg_row("c-loose", "Core no list has", "no source", "", "0.1.0", 1, "", "core", src=-1)]
# F8 as the board lists it: the rows of each tab in the board's order, the divider's place, the registries and the board's cursor (hc_set_kinds_of_tab, hc_set_divider)
REGS0 = [{"name": "trx64-mc/registry", "url": "https://github.com/trx64-mc/registry", "official": True, "read": True, "why": ""},
        {"name": "alice/cores", "url": "https://github.com/alice/cores", "official": False, "read": False, "why": "No index found at that address"},
        {"name": "bob/retro-registry", "url": "https://github.com/bob/retro-registry", "official": False, "read": True, "why": ""}]
REGS = [dict(g) for g in REGS0]
SETI = {"settings.boot": (3, "Boot behaviour", "Menu"), "settings.hdmi": (3, "Picture", "Auto"), "settings.report": (5, "Bug report", ""), "settings.power_cycle": (5, "Power cycle", ""),
        "settings.eth": (5, "Ethernet", ""), "settings.ftp": (1, "FTP service", ""), "settings.webkey": (5, "Access key", TOKEN), "settings.webpin": (5, "Web PIN", "1234"), "settings.appslot": (4, "Application slot", "1.8 MB"),
        "settings.format": (5, "Format flash drive", ""), "settings.showtest": (1, "Show test entries", ""), "settings.regadd": (5, "Add registry by URL", ""), "settings.ndadd": (5, "Add network drive", "")}
st["showtest"] = False


def set_rows(t):
    if t == 3:
        return ["settings.showtest"] + ["settings.source#%d" % i for i in range(len(REGS))] + ["settings.regadd"]
    return [["settings.boot", "settings.hdmi", "settings.report", "settings.power_cycle"], ["settings.eth", "settings.ftp", "settings.webpin", "settings.webkey"], ["settings.appslot", "settings.format"], None, ["settings.ndadd"]][t]


def set_div(t):
    return {0: 2, 3: 1, 2: 1}.get(t, -1)


def set_cur():
    r = set_rows(B["tab"])
    return r[min(B["ssel"], len(r) - 1)]


def settings_json():
    order = []
    for t in range(5):
        rows = []
        for i in set_rows(t):
            if i.startswith("settings.source#"):
                g = REGS[int(i.split("#")[1])]
                rows.append({"id": i, "name": g["name"], "url": g["url"], "official": g["official"], "read": g["read"], "why": g["why"]})
            else:
                rows.append({"id": i, **({"k": {"settings.report": "B", "settings.power_cycle": "P"}[i]} if i in ("settings.report", "settings.power_cycle") else {})})
        order.append({"div": set_div(t), "rows": rows})
    items = [{"id": i, "page": "settings", "tab": 0, "title": v[1], "value": st["boot"].title() if i == "settings.boot" else v[2], "kind": v[0], "enabled": True, "visible": True, "action": v[0] == 5,
              **({"prev": "set.boot_prev"} if i == "settings.boot" else {}), **({"on": st["showtest"] if i == "settings.showtest" else False} if v[0] == 1 else {})} for i, v in SETI.items()]
    return {"tabs": ["Host menu", "Network", "Flash", "Registries", "Network drives"], "items": items, "order": order, "data": set_data(B["tab"])}


def set_data(t):
    """The data boxes above the rows of the board's tab (hc_web_set_data): label, value, tone."""
    if t == 0:
        return {"tab": 0, "boxes": [[["FPGA", "XC7A100T", 1], ["FPGA ID", "0123456789abcde", 1], ["Flash", "Winbond W25Q128, 16 MB", 1], ["Flash ID", "0011223344556677", 1]]]}
    if t == 1:
        return {"tab": 1, "boxes": [[["Ethernet", "link up, 192.0.2.5", 3], ["FTP", "on, port 21", 1], ["REST", "on, port 80", 1]],
                                    [["State", "Connected", 3], ["Connected to", "home", 1], ["IP address", "192.0.2.6", 1], ["MAC", "aa:bb:cc:dd:ee:ff", 2]]]}
    if t == 2:
        return {"tab": 2, "boxes": [[["Largest free run", "1.2 MB", 1], ["Lost / bad", "0", 1], ["Slots", "3 of 4", 1], ["Check", "ok", 3]]], "map": "1111222200003333" + "0" * 20, "leg": ["free", "slots", "files", "lost"]}
    return None


SEARCHABLE = ["Video mode", "Sound output", "Network: WiFi", "Network: Ethernet", "Power cycle", "Remove all web access", "Boot menu", "Files", "Download", "Registry sources"]


def search_run(m):
    q = m["typed"].lower()
    m["hits"] = [x for x in SEARCHABLE if all(t in x.lower() for t in q.split())]
    m["sel"] = min(m.get("sel", 0), max(0, len(m["hits"]) - 1))


def entries():
    return st["entries"]


def listing():
    """What the board's F3 shows at B.path: the media at the root, else the folders then the files."""
    if B["path"] in ("", "/"):
        return [(m, True) for m in MEDIA]
    names = FS.get(B["path"].rstrip("/"), [])
    ds = sorted([n for n in names if "." not in n], key=str.lower)
    fs = sorted([n for n in names if "." in n], key=str.lower)
    return [(n, True) for n in ds] + [(n, False) for n in fs]


def snap():
    B["snapn"] += 1
    s = {"t": "snap", "mrev": st["rev"], "rev": st["rev"] * 1000 + B["snapn"], "screen": B["screen"], "title": B["screen"], "areas": [], "tabs": [], "jobs": B["jobs"], "status": {"text": B.get("note") or ("Pick a .cfw or .ue2 and press RETURN. <- goes back to the settings." if B["mode"] == "inspect" else ""), "bad": False}}
    if B["screen"] == "settings":
        s["tab"] = B["tab"]
        s["sel"] = set_cur()
        s["shelp"] = "Help of " + set_cur()
        s["srev"] = hash(json.dumps(settings_json(), sort_keys=True)) & 0xffffffff
    items = []
    modal = B["modal"]
    if modal and modal["kind"] == "pick":
        for i, t in enumerate(modal["rows"]):
            items.append({"id": "pick:" + t[0], "kind": "choice", "title": t[0], "enabled": True, **({"badge": t[1]} if t[1] else {}), **({"focused": True} if i == modal["sel"] else {})})
        s["rows"] = {"first": 0, "total": len(items)}
    elif B["screen"] in ("menu", "edit"):
        for i, e in enumerate(entries()):
            items.append({"id": "entry:" + e["name"], "kind": "entry", "title": e["name"], "enabled": True, "startable": e["startable"], **({"default": True} if e["file"] == st["def"] else {}),
                          **({"focused": True} if i == B["focus"] else {})})
        s["rows"] = {"first": 0, "total": len(items)}
    elif B["screen"] == "browse":
        ls = listing()
        for i, (n, d) in enumerate(ls):
            items.append({"id": "file:" + n, "kind": "dir" if d else "file", "title": n, "enabled": True, **({"focused": True} if i == B["fsel"] else {})})
        s["rows"] = {"first": 0, "total": len(items)}
        s["path"] = "" if B["path"] == "/" else B["path"]
        s["mode"] = B["mode"]
    else:
        s["rows"] = {"first": 0, "total": 0}
    s["items"] = items
    if B["screen"] == "download":
        s["dl"] = {"sel": B["dl_sel"], "busy": False, "reading": False}
    if modal:
        m = {k: v for k, v in modal.items() if k not in ("rows", "sel", "act", "hits", "orows", "items", "cur", "top", "page")}
        if modal["kind"] == "overlay" and modal.get("ov") != "search":
            m["rows"] = modal["orows"]
        elif modal["kind"] == "overlay":
            m["rows"] = [{"name": h, "value": "", "focused": i == modal["sel"], "enabled": True} for i, h in enumerate(modal["hits"][:8])]
            m["first"], m["total"], m["footer"], m["lines"] = 0, len(modal["hits"]), "RETURN goes there    ESC closes", []
        s["modal"] = m
    if B["dialog"]:
        s["dialog"] = {k: v for k, v in B["dialog"].items() if k != "on_yes"}
    if B["hold"]:
        s["hold"] = B["hold"]
    return s


def push():
    with lock:
        B["snapn"] += 0
        msg = json.dumps(snap())
    for q in list(SOCKS):
        q.append(msg)


def ws_frame(text):
    b = text.encode()
    h = b"\x81"
    if len(b) < 126:
        h += bytes([len(b)])
    elif len(b) < 65536:
        h += b"\x7e" + struct.pack(">H", len(b))
    else:
        h += b"\x7f" + struct.pack(">Q", len(b))
    return h + b



# ---- the overlays of the generic kind: the settings of a core, the Picture page, the wizard (a coach step too), the picture question and the colour test --------------------------
SETTINGS = [["System", "System Mode", ["PAL", "NTSC"], 0, True, ""], ["System", "Memory Expansion (at next reset)", ["None", "3K", "8K", "16K"], 0, False, ""],
            ["Drive", "Drive Bus ID", ["8", "9", "10", "11"], 0, True, ""], ["Drive", "JiffyDOS", ["Off", "On"], 1, False, ""], ["Keys", "Hotkeys", ["Standard", "Custom"], 0, False, "The choices come from the running core."]]
PICMODES = [["Auto", "", "now"], ["720p", "50.0 Hz", ""], ["1080p", "50.0 Hz", "native"], ["576p", "50.0 Hz", ""]]
WIZ = [{"title": "Setup 1/3 - Welcome", "lines": ["This guides you through the first settings."], "rows": []},
       {"title": "Setup 2/3 - System Mode", "lines": ["Choose how the machine runs."], "rows": [["PAL", "50 Hz"], ["NTSC", "60 Hz"]]},
       {"title": "Boot menu 2/4", "lines": ["The boot menu lists your cores.", "Step 2/4   Look at: Machine list"], "rows": [], "coach": True}]


def set_items():
    out, last = [], None
    for i, r in enumerate(SETTINGS):
        if r[0] != last:
            out.append(("h", r[0]))
            last = r[0]
        out.append(("r", i))
    return out


def settings_fill(m):
    items = set_items()
    cur, top = m["cur"], m["top"]
    if cur < top:
        top = cur - 1 if cur > 0 and items[cur - 1][0] == "h" else cur
    elif cur >= top + 8:
        top = cur - 7
    m["top"] = top
    rows = []
    for k in range(top, min(len(items), top + 8)):
        t, v = items[k]
        if t == "h":
            rows.append({"name": v, "value": "", "focused": False, "enabled": True, "heading": True})
        else:
            r = SETTINGS[v]
            rows.append({"name": r[1], "value": r[2][r[3]], "focused": k == cur, "enabled": not r[5], "act": 0 if r[5] else 1, "tag": "locked" if r[5] else "saved" if r[4] else "default"})
    m["orows"], m["first"], m["total"] = rows, top, len(items)


def open_overlay_kind(ov):
    if ov == "settings":
        m = {"kind": "overlay", "ov": "settings", "title": "Alpha - settings", "sub": "Saved settings of the core", "lines": [], "cur": 1, "top": 0, "msg": "", "tone": 2,
             "footer": "UP/DOWN row    LEFT/RIGHT change    RETURN change or edit    ESC closes"}
        settings_fill(m)
    elif ov == "picmodes":
        m = {"kind": "overlay", "ov": "picmodes", "title": "Settings > Picture", "sub": "Auto follows the screen. 1080p is native.", "lines": [], "sel": 0, "first": 0, "total": len(PICMODES), "msg": "", "tone": 0,
             "footer": "UP/DOWN select    RETURN use this mode    ESC back", "orows": []}
        picmodes_fill(m)
    elif ov == "wizard":
        m = {"kind": "overlay", "ov": "wizard", "page": 1, "sel": 0, "first": 0, "total": 0, "footer": "RETURN next    LEFT back    ESC ends", "orows": [], "title": "", "sub": "", "lines": []}
        wizard_fill(m)
    elif ov == "picture":
        m = {"kind": "overlay", "ov": "picture", "title": "Keep this picture mode?", "lines": ["The board goes back to the old mode after a few seconds unless a key keeps it."], "footer": "RETURN keeps it    ESC or LEFT goes back", "orows": [], "first": 0, "total": 0}
    else:
        m = {"kind": "overlay", "ov": "colors", "title": "Colour test", "lines": ["The board shows its colour test pattern."], "footer": "ESC or RETURN leaves", "orows": [], "first": 0, "total": 0}
    B["modal"] = m


def picmodes_fill(m):
    m["orows"] = [{"name": r[0], "value": ("%s   %s" % (r[1], r[2])).strip(), "focused": i == m["sel"], "enabled": True, "act": 2} for i, r in enumerate(PICMODES)]


def wizard_fill(m):
    w = WIZ[m["page"] - 1]
    m["title"], m["lines"] = w["title"], w["lines"]
    m["orows"] = [{"name": r[0], "value": r[1], "focused": i == m["sel"], "enabled": True, "act": 2} for i, r in enumerate(w["rows"])]
    m["total"] = len(w["rows"])


def ov_key(m, k):
    ov = m["ov"]
    if k == "esc":
        B["modal"] = None
        return
    if ov == "settings":
        items = set_items()
        if k in ("up", "down"):
            c = m["cur"] + (1 if k == "down" else -1)
            while 0 <= c < len(items) and items[c][0] == "h":
                c += 1 if k == "down" else -1
            if 0 <= c < len(items):
                m["cur"] = c
            r = SETTINGS[items[m["cur"]][1]]
            m["msg"], m["tone"] = (r[5], 4) if r[5] else ("", 2)                  # the board says why a row cannot be changed as soon as the cursor stands on it
        elif k in ("left", "right", "ret"):
            r = SETTINGS[items[m["cur"]][1]]
            if r[5]:
                m["msg"], m["tone"] = r[5], 4
            else:
                r[3] = (r[3] + (-1 if k == "left" else 1)) % len(r[2])
                r[4] = True
                m["msg"], m["tone"] = "Saved.", 3
        settings_fill(m)
    elif ov == "picmodes":
        if k in ("up", "down"):
            m["sel"] = max(0, min(len(PICMODES) - 1, m["sel"] + (1 if k == "down" else -1)))
        elif k == "ret":
            m["msg"], m["tone"] = "%s is used." % PICMODES[m["sel"]][0], 3
        picmodes_fill(m)
    elif ov == "wizard":
        w = WIZ[m["page"] - 1]
        if k in ("up", "down") and w["rows"]:
            m["sel"] = max(0, min(len(w["rows"]) - 1, m["sel"] + (1 if k == "down" else -1)))
        elif k == "ret":
            if m["page"] >= len(WIZ):
                B["modal"] = None
                return
            m["page"], m["sel"] = m["page"] + 1, 0
        elif k == "left" and m["page"] > 1:
            m["page"], m["sel"] = m["page"] - 1, 0
        wizard_fill(m)
    elif k == "ret":
        B["modal"] = None


def cur_entry():
    return entries()[B["focus"]]


def open_overlay(e):
    rows = [("No config", "")] + [(n, "auto" if AUTO.get(e["file"]) == n else "") for n in CFGS.get(e["file"], [])] + [("Boot safe graphics mode", "")]
    B["ov"] = e["file"]
    B["modal"] = {"kind": "pick", "title": e["name"] + " - start with", "cfg": True, "rows": rows, "sel": 0, "hint": "RETURN starts, A auto, R rename, DEL delete", "msg": ""}


def refresh_overlay(sel_name=None, msg=""):
    f = B["ov"]
    e = next(x for x in entries() if x["file"] == f)
    old = B["modal"]
    open_overlay(e)
    B["modal"]["msg"] = msg
    if sel_name:
        B["modal"]["sel"] = [r[0] for r in B["modal"]["rows"]].index(sel_name)
    elif old:
        B["modal"]["sel"] = min(old["sel"], len(B["modal"]["rows"]) - 1)


def text_modal(title, sub, typed, act, msg=""):
    B["modal"] = {"kind": "page", "title": title, "sub": sub, "lines": [], "typed": typed, "hint": "RETURN saves, ESC cancels", "msg": msg, "act": act, "back": B["modal"]}


def finish_text(v):
    m = B["modal"]
    act = m["act"]
    prev = m.get("back")
    kind = act[0]
    B["modal"] = prev
    if kind == "rename_entry":
        entries()[act[1]]["name"] = v
        st["rev"] += 1
        B["modal"] = None
    elif kind == "new_cfg":
        f = B["ov"]
        CFGS.setdefault(f, []).append(v)
        refresh_overlay(v, 'Made config "%s".' % v)
    elif kind == "rename_cfg":
        f = B["ov"]
        L = CFGS[f]
        L[L.index(act[1])] = v
        if AUTO.get(f) == act[1]:
            AUTO[f] = v
        refresh_overlay(v, 'Renamed to "%s".' % v)
    elif kind == "regadd":
        REGS.append({"name": v.replace("https://github.com/", ""), "url": v, "official": False, "read": False, "why": ""})
        B["modal"] = None
    elif kind == "mkdir":
        FS.setdefault(act[1], []).append(v)
        FS[act[1].rstrip("/") + "/" + v] = []
        B["modal"] = None
    elif kind == "rename_file":
        d = act[1].rsplit("/", 1)[0]
        FS[d][FS[d].index(act[1].rsplit("/", 1)[1])] = v
        B["modal"] = None


def do_intent(b):
    d = b.get("do")
    item = b.get("item", "")
    a = b.get("args", {}) or {}
    m = B["modal"]
    if d == "open":
        B["screen"] = {"menu": "menu", "browse": "browse", "download": "download", "edit": "edit", "settings": "settings"}.get(b.get("target"), B["screen"])
        B["modal"] = None
        return {"r": "taken"}
    if d == "back":
        if m and m.get("kind") == "page" and m.get("act"):
            B["modal"] = m.get("back")
        else:
            B["modal"] = None
        return {"r": "taken"}
    if d == "select":
        if B["screen"] in ("menu", "edit"):
            names = [e["name"] for e in entries()]
            i = int(item[1:]) if item.startswith("#") else (names.index(b["value"]) if b.get("value") in names else -1)
            if i < 0 or i >= len(names) or (item.startswith("#") and names[i] != b.get("value")):
                return {"r": "gone", "why": "no row or item with that id on this screen"}
            B["focus"] = i
        elif B["screen"] == "browse":
            names = [n for n, _ in listing()]
            if b.get("value") not in names:
                return {"r": "gone", "why": "no row or item with that id on this screen"}
            B["fsel"] = names.index(b["value"])
        elif B["screen"] == "download":
            B["dl_sel"] = item[4:]
        elif B["screen"] == "settings":
            r = set_rows(B["tab"])
            if item not in r:
                return {"r": "gone", "why": "no row or item with that id on this screen"}
            B["ssel"] = r.index(item)
        elif m and m["kind"] == "pick":
            ids = ["pick:" + r[0] for r in m["rows"]]
            if item in ids:
                m["sel"] = ids.index(item)
        return {"r": "taken"}
    if d == "activate":
        if m and m["kind"] == "pick":
            ids = ["pick:" + r[0] for r in m["rows"]]
            if item in ids:
                m["sel"] = ids.index(item)
                B["modal"] = None
                return {"r": "taken"}
        if B["screen"] == "settings" and item == "settings.showtest":
            st["showtest"] = not st["showtest"]
            return {"r": "taken"}
        if B["screen"] == "settings" and item == "settings.regadd":
            text_modal("Add registry", "The URL of the registry repository", "https://github.com/", ("regadd",))
            return {"r": "taken"}
        if B["screen"] == "browse" and item == "=":
            names = dict(listing())
            n = b.get("value")
            if n in names and names[n]:
                B["path"] = MPATH[n] if B["path"] in ("", "/") else B["path"].rstrip("/") + "/" + n
                B["fsel"] = 0
                return {"r": "taken"}
        return {"r": "gone", "why": "no such item"}
    if d == "text" and m and m["kind"] == "overlay":
        m["typed"] = b.get("value", "")
        search_run(m)
        return {"r": "taken"}
    if d == "text":
        if m and m.get("typed") is not None and m.get("act"):
            m["typed"] = b.get("value", "")
            if b.get("submit"):
                finish_text(m["typed"])
        return {"r": "taken"}
    if d == "answer":
        if B["dialog"] and B["dialog"].get("q") == b.get("q"):
            if b.get("choice") == "yes":
                B["dialog"]["on_yes"]()
            B["dialog"] = None
        return {"r": "taken"}
    if d == "key":
        k = b.get("key")
        if k == "find" and not m:
            B["modal"] = {"kind": "overlay", "ov": "search", "title": "Search", "typed": "", "sel": 0}
            search_run(B["modal"])
        elif m and m["kind"] == "overlay" and m.get("ov") != "search":
            ov_key(m, k)
        elif m and m["kind"] == "overlay":
            if k == "esc":
                B["modal"] = None
            elif k in ("up", "down"):
                m["sel"] = max(0, min(len(m["hits"]) - 1, m["sel"] + (1 if k == "down" else -1)))
            elif k == "ret" and m["hits"]:
                B["modal"] = None
        elif m and m["kind"] == "pick":
            row = m["rows"][m["sel"]][0]
            if k == "a" and row not in ("No config", "Boot safe graphics mode"):
                f = B["ov"]
                AUTO[f] = "" if AUTO.get(f) == row else row
                refresh_overlay(None, "Auto config set." if AUTO[f] else "Auto cleared.")
            elif k == "r" and row not in ("No config", "Boot safe graphics mode"):
                text_modal("Rename config", m["title"], row, ("rename_cfg", row))
            elif k == "del" and row not in ("No config", "Boot safe graphics mode"):
                if m.get("armed"):
                    f = B["ov"]
                    CFGS[f].remove(row)
                    if AUTO.get(f) == row:
                        AUTO[f] = ""
                    refresh_overlay(None, "Deleted.")
                else:
                    m["armed"] = True
                    m["msg"] = "Press DEL again to delete."
            elif k == "ret":
                B["modal"] = None
            elif k == "esc":
                B["modal"] = None
        elif m and m.get("act"):
            if k == "ret":
                finish_text(m["typed"])
            elif k == "esc":
                B["modal"] = m.get("back")
        elif k in ("1", "2", "3", "4", "5") and B["screen"] == "settings":
            B["tab"], B["ssel"] = int(k) - 1, 0
        elif k in ("up", "down") and B["screen"] == "settings" and not B["dialog"]:
            B["ssel"] = max(0, min(len(set_rows(B["tab"])) - 1, B["ssel"] + (1 if k == "down" else -1)))
        elif k == "del" and B["screen"] == "settings" and set_cur().startswith("settings.source#"):
            g = REGS[int(set_cur().split("#")[1])]
            if g["official"]:
                pass
            else:
                q = "q%d" % B["snapn"]
                def yes(g=g):
                    REGS.remove(g)
                    B["ssel"] = min(B["ssel"], len(set_rows(3)) - 1)
                B["dialog"] = {"q": q, "text": "Remove %s? RETURN = yes, <- = no" % g["name"], "destructive": True, "on_yes": yes}
        return {"r": "taken"}
    if d == "set":
        if item == "settings.boot":
            st["boot"] = b.get("value", "menu")
        return {"r": "taken"}
    if d == "cancel":
        B["jobs"] = [j for j in B["jobs"] if j["id"] != b.get("job")]
        return {"r": "taken"}
    if d == "op":
        e = entries()
        names = [x["name"] for x in e]
        if item == "web.menu.move":
            i, t = int(a.get("row", -1)), int(a.get("to", -1))
            if not (0 <= i < len(e) and 0 <= t < len(e)) or e[i]["name"] != a.get("ident"):
                return {"r": "gone", "why": "The list has changed."}
            e.insert(t, e.pop(i))
            B["focus"] = t
            st["rev"] += 1
            return {"r": "taken"}
        if item.startswith("entry.") or item == "config.list":
            i = int(a["row"]) if a.get("row", "").isdigit() else (names.index(a["ident"]) if a.get("ident") in names else -1)
            if i < 0 or i >= len(e) or e[i]["name"] != a.get("ident"):
                return {"r": "gone", "why": "no row or item with that id on this screen"}
            B["focus"] = i
            if item in ("entry.move_up", "entry.move_down"):
                t = i + (-1 if item == "entry.move_up" else 1)
                if 0 <= t < len(e):
                    e[i], e[t] = e[t], e[i]
                    B["focus"] = t
                    st["rev"] += 1
            elif item == "entry.default":
                st["def"] = "" if st["def"] == e[i]["file"] else e[i]["file"]
                st["rev"] += 1
            elif item == "entry.rename":
                text_modal("Rename menu entry", e[i]["path"], e[i]["name"], ("rename_entry", i))
            elif item == "entry.remove":
                q = "q%d" % B["snapn"]
                def yes(i=i):
                    del e[i]
                    st["rev"] += 1
                B["dialog"] = {"q": q, "text": "Remove %s from the boot menu?" % e[i]["name"], "destructive": True, "on_yes": yes}
                return {"r": "asked", "q": q}
            elif item == "config.list":
                open_overlay(e[i])
            return {"r": "taken"}
        if item == "browse.up":
            B["path"] = "/" if B["path"].count("/") <= 1 else B["path"].rsplit("/", 1)[0]
            B["fsel"] = 0
            return {"r": "taken"}
        if item == "browse.delete":
            n = a.get("ident")
            q = "q%d" % B["snapn"]
            def yes():
                FS[B["path"].rstrip("/")].remove(n)
            B["dialog"] = {"q": q, "text": "Delete %s?" % n, "destructive": True, "on_yes": yes}
            return {"r": "asked", "q": q}
        if item == "web.cfg.create":
            if not (m and m["kind"] == "pick" and m.get("cfg")):
                return {"r": "blocked", "why": "Open the config list of a core first."}
            text_modal("New config", m["title"], "", ("new_cfg",))
            return {"r": "taken"}
        if item in ("web.fs.mkdir", "web.fs.rename"):
            text_modal("New folder" if item.endswith("mkdir") else "Rename file", a.get("path", ""), "" if item.endswith("mkdir") else a["path"].rsplit("/", 1)[1], ("mkdir", a["path"]) if item.endswith("mkdir") else ("rename_file", a["path"]))
            return {"r": "taken"}
        if item == "web.cfg.edit":                                  # the settings overlay of the board (the config overlay is gone)
            open_overlay_kind("settings")
            return {"r": "taken"}
        if item == "mock.regs":                                      # the registries as at the first start
            REGS[:] = [dict(g) for g in REGS0]
            return {"r": "taken"}
        if item == "mock.note":                                      # the board's own note: a toast to the page, its text in the status line until the board clears it
            B["note"] = a.get("text", "")
            if B["note"]:
                for q in list(SOCKS):
                    q.append(json.dumps({"t": "toast", "text": B["note"]}))
            return {"r": "taken"}
        if item == "mock.open":                                      # the mock's own: the board shows an overlay, a start panel or the inspect pick
            if a.get("ov") == "start":
                B["jobs"] = [{"id": "j1", "kind": "start", "title": "Starting VC-20 (PAL)", "step": "Copying the core to the drive", "done": 40, "total": 100, "phase": "running", "cancelable": True}]
            elif a.get("ov") == "inspect":
                B["screen"], B["mode"] = "browse", "inspect"
            elif a.get("ov") == "reset":
                B["screen"], B["mode"], B["modal"], B["jobs"] = "menu", "normal", None, []
            else:
                open_overlay_kind(a["ov"])
            return {"r": "taken"}
        return {"r": "gone", "why": "no such action: " + item}
    return {"r": "gone", "why": "no such intent"}


class H(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def send(self, code, body, typ="application/json", extra=None):
        if not isinstance(body, bytes):
            body = json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", typ)
        self.send_header("Content-Length", str(len(body)))
        for k, v in (extra or {}).items():
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)

    def authed(self):
        if self.headers.get("X-Trx-Token") == TOKEN or parse_qs(urlparse(self.path).query).get("t") == [TOKEN]:
            return True
        self.send(401, {"error": 401, "why": "This needs the access key of the board: host menu, F8, tab Network, row Access key."})
        return False

    def ws(self):
        key = self.headers.get("Sec-WebSocket-Key", "")
        acc = base64.b64encode(hashlib.sha1((key + GUID).encode()).digest()).decode()
        self.send_response(101)
        self.send_header("Upgrade", "websocket")
        self.send_header("Connection", "Upgrade")
        self.send_header("Sec-WebSocket-Accept", acc)
        self.end_headers()
        q = []
        for old in SOCKS:                                           # T360 D14: ONE page at a time: the newest session wins; the one before is told once and closed
            old.append('{"t":"taken"}')
            old.append(None)
        SOCKS.append(q)
        self.connection.settimeout(0.1)
        try:
            with lock:
                q.append(json.dumps(snap()))
            while True:
                while q:
                    m = q.pop(0)
                    if m is None:
                        return
                    self.connection.sendall(ws_frame(m))
                try:
                    d = self.connection.recv(1024)
                    if not d or d[0] & 15 == 8:
                        break
                    if d[0] & 15 == 1:
                        q.append('{"t":"sub","push":"snap"}')           # the only message the page sends here: is the board there
                except OSError:
                    pass
        except OSError:
            pass
        finally:
            SOCKS.remove(q)
            self.close_connection = True

    def do_GET(self):
        u = urlparse(self.path)
        q = parse_qs(u.query)
        p = u.path
        if p == "/v1/ui/hello":
            return self.send(200, {"ui": 1, "ui_min": 1, "app": "host", "pin": bool(PIN[0]), "key": not NOKEY or bool(PIN[0]), "version": "0.3.8"})
        if p == "/v1/ui/ws":
            if q.get("t") != [TOKEN]:
                return self.send(401, {"error": 401})
            return self.ws()
        if p.startswith("/v1/"):
            if not self.authed():
                return
            if p == "/v1/ui/state":                                  # the page tries a typed key here
                return self.send(200, snap())
            if p == "/v1/web/menu":
                with lock:
                    return self.send(200, {"rev": st["rev"], "boot": st["boot"], "def": st["def"], "entries": [dict(x, configs=len(CFGS.get(x["file"], []))) for x in entries()]})
            if p == "/v1/web/icon":
                e = next((x for x in entries() if x["id"] == q["id"][0]), None)
                c = CORES.get(e["file"]) if e else None
                if not c or not c.get("icon"):
                    return self.send(404, {"error": 404})
                return self.send(200, base64.b64decode(c["icon"]), "application/octet-stream")
            if p == "/v1/web/registry":
                rows = [{"id": c["id"] + "@0", "name": c["title"], "kind": "core", "version": c["version"], "installed": c["version"] if c["name"] in [x["file"] for x in entries()] else "", "mark": "installed" if c["name"] in [x["file"] for x in entries()] else "",
                         "src": 0, "size": c["size"], "origin": c["registry"]} for c in REG["cores"]]
                for r in rows:
                    r.update({"flags": 1 if r["installed"] else 0, "act": "" if r["installed"] else "install", "failed": "", "site": ""})
                rows = REG_ROWS + rows
                return self.send(200, {"state": "list", "rows": rows, "sources": [{"name": "trx64-mc/registry", "ok": True}], "time": 1766600000, "updates": 0, "busy": False})
            if p == "/v1/web/roms":
                return self.send(200, {"known": True, "folder": "/SD/roms", "need": 2, "have": 1, "rows": [{"role": "Kickstart", "required": True, "present": True, "names": ["kick.rom"]}, {"role": "Extended ROM", "required": False, "present": False, "names": ["ext.rom"]}]})
            if p == "/v1/web/settings":
                return self.send(200, settings_json())
            if p == "/v1/web/fs/volumes":
                return self.send(200, {"volumes": [{"name": "SD", "path": "/SD", "kind": "sd"}, {"name": "USB", "path": "/Usb1", "kind": "usb"}, {"name": "Flash", "path": "/Flash", "kind": "flash"}]})
            if p == "/v1/web/fs/list":
                path = q["path"][0].rstrip("/") or "/"
                names = FS.get(path)
                if names is None:
                    return self.send(503, {"error": 503, "why": "USB drive removed."}) if path.startswith("/Usb") else self.send(404, {"error": 404})
                n = min(int(q.get("n", ["100"])[0]), 100)
                items = [{"n": x, "dir": "." not in x, "size": 0 if "." not in x else 3287790 if x.endswith(".cor") else 1234} for x in names]
                items.sort(key=lambda i: (not i["dir"], i["n"].lower()))
                total = len(items)
                if q.get("after"):
                    a, ad = q["after"][0].lower(), q.get("adir", ["0"])[0] == "1"
                    items = [i for i in items if (i["dir"] != ad and not ad) or (i["dir"] == ad and i["n"].lower() > a)]
                return self.send(200, {"path": path, "total": total, "items": items[:n]})
            if p == "/v1/web/fs/check":
                return self.send(200, {"ok": True})
            if p == "/v1/mock/state":
                return self.send(200, {"screen": B["screen"], "tab": B["tab"], "ssel": set_cur(), "rows": [set_rows(t) for t in range(5)], "regs": [g["name"] for g in REGS], "showtest": st["showtest"], "focus": B["focus"], "path": B["path"], "modal": {k: v for k, v in (B["modal"] or {}).items() if k not in ("back", "act")}, "names": [e["name"] for e in entries()], "cfgs": CFGS, "auto": AUTO, "fs": FS})
            return self.send(404, {"error": 404})
        if p == "/" or p == "/index.html" or not p.startswith("/w/"):
            return self.send(200, FILES["index.html"][1], FILES["index.html"][0], {"Cache-Control": "no-cache", "Content-Security-Policy": CSP})
        self.send(404, {"error": 404})

    def do_POST(self):
        u = urlparse(self.path)
        n = int(self.headers.get("Content-Length") or 0)
        body = json.loads(self.rfile.read(n) or b"{}") if n else {}
        if u.path == "/v1/ui/pin":                                # T360 D21
            if "new" in body:
                if PIN[0]:
                    return self.send(409, {"error": "This board has a PIN already."})
                PIN[0] = body["new"]
            elif body.get("pin") != PIN[0]:
                return self.send(403, {"error": "That is not the PIN of this board."})
            return self.send(200, {"key": TOKEN})
        if not self.authed():
            return
        if u.path == "/v1/ui/intent":
            how = B.get("fault") if body.get("do") in ("select", "open") else None      # the rig: the next select or open is refused, answered late, or lost (every one, until the rig ends it: the page and the browser repeat it)
            if how != "lost":
                B["fault"] = None
            if how == "refused":
                return self.send(409, {"rev": st["rev"], "r": "blocked", "why": "the keys belong to download now"})
            if how == "lost":
                self.close_connection = True
                return self.connection.close()
            if how == "late":
                time.sleep(4)
            with lock:
                r = do_intent(body)
                if os.environ.get("MOCK_LOG"):
                    print("intent", json.dumps(body)[:200], "->", r.get("r"), flush=True)
            push()
            return self.send({"taken": 200, "asked": 200, "held": 200, "gone": 404, "bad": 400}.get(r.get("r"), 409), dict({"rev": st["rev"]}, **r))      # the statuses of uic_http
        if u.path == "/v1/mock/fault":
            B["fault"] = body.get("fault")
            return self.send(200, {})
        if u.path == "/v1/mock/hold":                                      # the rig sets a hold or a job by hand: the upload page of the board
            with lock:
                B["hold"] = body.get("hold", "")
                B["jobs"] = body.get("jobs", [])
            push()
            return self.send(200, {})
        self.send(404, {"error": 404})


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8099
    print("mock host on http://127.0.0.1:%d/ (page version %s)" % (port, VER), flush=True)
    ThreadingHTTPServer(("127.0.0.1", port), H).serve_forever()
