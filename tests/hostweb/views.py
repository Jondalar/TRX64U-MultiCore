#!/usr/bin/env python3
"""T360 D13: every view of the page against the mock board in a headless browser, in seconds (no emulator): python3 tests/hostweb/views.py <out dir>.
It opens ONE page, clicks through the tabs, the config list and the settings of a core, the page's own dialogs (rename, new folder, new config, copy and move, ROM import), questions and a running job, saves a picture of each view, and fails on any error of the page's console
(a name used before it is defined, a wrong id, a view that waits for data nobody sends) or on a state that the mock board and the page do not show alike."""
import json, os, subprocess, sys, threading, time, urllib.request
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pwrig import PW, free_port

OUT = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "views-out")
os.makedirs(OUT, exist_ok=True)
here = os.path.dirname(os.path.abspath(__file__))
TOKEN = "trx_MadeUpKeyForTheTestsNotARealOne01234"
bad = []
port = None


def start_mock(width):
    global port
    port = free_port()
    m = subprocess.Popen([sys.executable, os.path.join(here, "mock_host.py"), str(port)], stdout=open(os.path.join(OUT, "mock-%d.log" % width), "w"), env=dict(os.environ, MOCK_LOG="1"))
    time.sleep(1)
    return m


def post(path, obj=None):
    r = urllib.request.Request("http://127.0.0.1:%d%s" % (port, path), None if obj is None else json.dumps(obj).encode(), {"X-Trx-Token": TOKEN, "Content-Type": "application/json"})
    return json.load(urllib.request.urlopen(r))


def state():
    return post("/v1/mock/state")


def intent(obj):
    return post("/v1/ui/intent", obj)


def mock(item, **args):
    return intent({"do": "op", "item": item, "args": args})


def fault(how):
    post("/v1/mock/fault", {"fault": how})


def check(name, ok, what=""):
    print("%-66s %s %s" % (name, "PASS" if ok else "FAIL", "" if ok else what), flush=True)
    if not ok:
        bad.append(name)
    return ok


def waitfor(cond, secs=8):
    t0 = time.time()
    while time.time() - t0 < secs:
        try:
            if cond():
                return True
        except Exception:
            pass
        time.sleep(0.25)
    return False


def views(pw, width):
    T = lambda: pw.text("A")
    ev = lambda js: pw.eval("A", js)
    J = json.dumps
    DLG = lambda: ev("document.querySelector('dialog[open]')?.innerText || ''")
    BD = lambda: ev("document.querySelector('#bd[open]')?.innerText || ''")
    toast = lambda: ev("document.querySelector('#toast').textContent")

    def shot(name):
        time.sleep(0.5)
        open(os.path.join(OUT, "%s-%d.png" % (name, width)), "wb").write(pw.shot("A"))

    def press(sel):
        """A click by the element itself: at 390 px the details of a row are folded."""
        if not waitfor(lambda: ev("(() => { const b = document.querySelector(%s); if (!b) return false; b.click(); return true })()" % J(sel))):
            raise RuntimeError("no element " + sel)

    def button(scope, text):
        js = "(() => { const b = [...document.querySelectorAll(%s)].find(x => x.textContent.trim() === %s); if (!b) return false; b.click(); return true })()" % (J(scope + " button"), J(text))
        if not waitfor(lambda: ev(js)):
            raise RuntimeError("no button %r in %s" % (text, scope))

    def sent(operation, **args):
        """The page sent this operation with these arguments."""
        return waitfor(lambda: any(n == operation and all(a.get(k) == v for k, v in args.items()) for n, a in state()["ops"]))

    def answer(yes, what):
        check("%s: the board's question is on the page (%d)" % (what, width), waitfor(lambda: ev("!!document.querySelector('#bd[open] button[data-a=ans]')")), T()[:300])
        shot("question-" + what)
        press("#bd button[data-a=ans][data-n$=%s]" % ("yes" if yes else "no"))
        check("%s: answered %s on the page, closed on both (%d)" % (what, "yes" if yes else "no", width), waitfor(lambda: not state()["modal"] and not BD()), str(state()["modal"]))

    def fill(label, value):
        pw.fill("A", "dialog input[aria-label=%s]" % J(label), value)

    def submit():
        press("dialog[open] button.primary")

    def tab(k):
        pw.press("A", k)
        ok = waitfor(lambda: state()["screen"] == {"F1": "menu", "F3": "browse", "F5": "download", "F7": "edit", "F8": "settings"}[k])
        check("a tab key reaches the board: %s (%d)" % (k, width), ok, state()["screen"])
        time.sleep(1.2)

    def systab(t):
        press("button[data-a=systab][data-n='%d']" % t)
        waitfor(lambda: state()["tab"] == t and pw_ids() == state()["rows"][t])

    pw_ids = lambda: ev("[...document.querySelectorAll('[data-sysrow]')].map(x => x.dataset.sysrow)")
    setgo = lambda i: press("[data-sysrow='settings.%s'] button[data-a=setgo]" % i)

    def cd(path):
        press("button[data-a=cd][data-n=%s]" % J(path))
        waitfor(lambda: state()["path"] == path and "upload to " + path in T())

    def filebtn(name, verb):
        press(".row[data-file=%s] button[data-a=%s]" % (J(name), verb))

    pw.open("A", width)
    ids = state()["ids"]
    names = state()["names"]
    amiga = next(i for i, x in enumerate(ids) if ev("!!document.querySelector('tr[data-id=%s] button.cfg')" % J(x)))
    eid = ids[amiga]
    R = "tr[data-id=%s]" % J(eid)

    # ---- F1, F7: the menu ----
    check("F1 lists the machines (%d)" % width, waitfor(lambda: names[0] in T()), T()[:300])
    check("F1 shows the registry version and the ROMs of the selected machine (%d)" % width, waitfor(lambda: ev("!!document.querySelector('aside .facts')")))
    shot("menu-F1")
    for k in ("F7", "F3", "F5", "F8", "F1"):
        tab(k)
        shot("tab-" + k)
        if k == "F5":
            f5 = ev("(() => {\n%s\n})()" % open(os.path.join(here, "check_f5.js")).read())
            check("F5: a button only where the board takes it, else the reason (%d)" % width, f5 == [], J(f5))
            pw.click("A", "tr[data-reg='c-skipped@0']")                  # T412 S5
            check("F5: a skipped row shows both versions and the button of the way back (%d)" % width, waitfor(lambda: ev(
                "(() => { const t = document.querySelector('aside')?.textContent || ''; return t.includes('Version before') && t.includes('Left out by Update all') && "
                "document.querySelector('aside [data-a=regprevious]')?.textContent === 'Change to 0.2.0' })()")))

    # ---- the search: the board's overlay ----
    pw.fill("A", "#search", "net")
    check("typing in the page's search opens the board's overlay (%d)" % width, waitfor(lambda: state()["modal"].get("ov") == "search" and state()["modal"].get("typed") == "net"), J(state()["modal"])[:160])
    check("the page lists the board's results (%d)" % width, waitfor(lambda: "Network: WiFi" in BD() and "Video mode" not in BD()))
    shot("search")
    press("#bd button[data-a=bkey][data-n=esc]")
    check("Close (ESC) on the page closes it on the board (%d)" % width, waitfor(lambda: not state()["modal"]))

    # ---- the config list of a core and the page's own dialogs ----
    press(R + " button.cfg")
    check("the config list opens on the page (%d)" % width, waitfor(lambda: "Configs of " in DLG() and "Day" in DLG() and "PRKL patch" in DLG()), DLG()[:300])
    shot("configs")
    check("no row of the config list is cut off or squeezed (%d)" % width, ev("(() => { const d = document.querySelector('dialog[open]'); return d.scrollWidth <= d.clientWidth + 1 && [...d.querySelectorAll('.row .nm')].every(n => n.getBoundingClientRect().width > 100) })()"))
    cfgs = lambda: state()["cfgs"]["amiga1200.cor"]
    button("dialog", "New config")
    check("New config is the page's own dialog (%d)" % width, waitfor(lambda: ev("!!document.querySelector('dialog[open] input[aria-label=Name]')")))
    fill("Name", "Proof")
    shot("dialog-newconfig")
    submit()
    check("the config is made and listed again (%d)" % width, sent("config.create", entry=eid, name="Proof") and waitfor(lambda: "Proof" in DLG()), DLG()[:300])
    cfg = lambda row, text: ev("[...document.querySelectorAll('dialog[open] .row')].find(r => r.querySelector('.nm')?.textContent.trim().startsWith(%s))?.querySelectorAll('button').forEach(b => { if (b.textContent.trim() === %s) b.click() })" % (J(row), J(text)))
    cfg("Proof", "Make auto")
    check("Make auto (%d)" % width, sent("config.default", entry=eid, config="Proof") and waitfor(lambda: "Proof auto" in DLG()), DLG()[:300])
    cfg("Proof", "Rename")
    waitfor(lambda: ev("!!document.querySelector('dialog[open] input[aria-label=Name]')"))
    fill("Name", "Proof2")
    shot("dialog-renameconfig")
    submit()
    check("a config is renamed (%d)" % width, sent("config.rename", config="Proof", name="Proof2") and waitfor(lambda: "Proof2" in DLG()), DLG()[:300])
    cfg("Proof2", "Delete")
    answer(True, "deleteconfig")
    check("the config is gone (%d)" % width, waitfor(lambda: "Proof2" not in cfgs()), str(cfgs()))
    press(R + " button.cfg")
    waitfor(lambda: "Configs of " in DLG())
    cfg("Day", "Settings")
    check("the settings of a config are listed (%d)" % width, waitfor(lambda: ev("!!document.querySelector('dialog[open] select[data-cfg=\"System Mode\"]')")), DLG()[:300])
    ev("(() => { const s = document.querySelector('dialog[open] select[data-cfg=\"System Mode\"]'); s.value = 'NTSC'; s.dispatchEvent(new Event('change', { bubbles: true })) })()")
    check("a setting of a core is set and read back (%d)" % width, sent("config.set", key="System Mode", value="NTSC", config="Day") and waitfor(lambda: ev("document.querySelector('dialog[open] select[data-cfg=\"System Mode\"]')?.value") == "NTSC"))
    shot("coresettings")
    press("dialog[open] button[data-a=close]")
    check("Close leaves the sheet (%d)" % width, waitfor(lambda: not DLG()))
    press(R + " button.cfg")
    waitfor(lambda: "Configs of " in DLG())
    cfg("Day", "▶ Start")
    check("a config is started (%d)" % width, sent("menu.start", entry=eid, config="Day"))
    check("a start shows the board's panel with its bar (%d)" % width, waitfor(lambda: "Starting " in BD() and ev("!!document.querySelector('#bd progress')")), BD()[:200])
    shot("job-start")
    press("#bd button[data-a=bkey][data-n=esc]")
    intent({"do": "cancel", "job": "j1"})
    check("the start panel goes with the job (%d)" % width, waitfor(lambda: not BD()), BD()[:200])

    # ---- the config list the board opened by itself: the page mirrors it ----
    mock("mock.open", ov="configs")
    check("the board's own config list shows on the page (%d)" % width, waitfor(lambda: "start with" in BD().lower()), BD()[:200])
    shot("board-configlist")
    press("#bd button[data-a=bmanage]")
    check("Manage closes it and opens the page's list (%d)" % width, waitfor(lambda: not state()["modal"] and "Configs of " in DLG()), DLG()[:200])
    press("dialog[open] button[data-a=close]")

    # ---- F7: rename, default, move, remove ----
    tab("F7")
    second = "tr[data-id=%s]" % J(ids[2])
    press(second)
    waitfor(lambda: state()["focus"] == 2)
    shot("menu-F7")
    button("aside", "Rename")
    check("Rename of an entry is the page's own dialog (%d)" % width, waitfor(lambda: ev("!!document.querySelector('dialog[open] input[aria-label=Name]')")))
    fill("Name", "Renamed entry")
    shot("dialog-rename")
    submit()
    check("the entry is renamed (%d)" % width, sent("menu.rename", entry=ids[2], name="Renamed entry") and waitfor(lambda: "Renamed entry" in T()))
    button("aside", "Set as default")
    check("Set as default (%d)" % width, sent("menu.default", entry=ids[2]) and waitfor(lambda: ev("!!document.querySelector('tr[data-id=%s] .tag')" % J(ids[2]))))
    check("the default entry offers no 'Clear default', which the host cannot do (%d)" % width, waitfor(lambda: ev("document.querySelector('aside button[data-a=default]').disabled")))
    button("aside", "↓ Down")
    check("Down moves it, once (%d)" % width, waitfor(lambda: state()["ids"].index(ids[2]) == 3))
    time.sleep(1.5)
    button("aside", "Remove")
    answer(False, "remove-no")
    check("No keeps the entry (%d)" % width, ids[2] in state()["ids"])
    button("aside", "Remove")
    answer(True, "remove-yes")
    check("Yes removes it from the list (%d)" % width, waitfor(lambda: ids[2] not in state()["ids"] and "Renamed entry" not in T()), T()[:300])

    # ---- F3: folders, new folder, rename, copy, move, delete, upload, add to the menu ----
    tab("F3")
    if state()["path"] != "/":
        intent({"do": "open", "target": "browse:/"})
    check("F3 lists the drives (%d)" % width, waitfor(lambda: ev("document.querySelectorAll('button[data-a=cdmedia]').length") == 3), T()[:300])
    shot("files-drives")
    press("button[data-a=cdmedia][data-n=SD]")
    check("a drive entered from the page (%d)" % width, waitfor(lambda: state()["path"] == "/SD" and "upload to /SD" in T() and "readme.txt" in T()), state()["path"])
    shot("files")
    press("button[data-a=mkdir]")
    waitfor(lambda: "New folder in /SD" in DLG())
    fill("Name", "made")
    shot("dialog-newfolder")
    submit()
    check("the folder is made and listed (%d)" % width, sent("files.mkdir", name="/SD/made") and waitfor(lambda: ev("!!document.querySelector('.row[data-file=made]')")), T()[-300:])
    filebtn("readme.txt", "rename")
    waitfor(lambda: "Rename readme.txt" in DLG())
    fill("Name", "notes.txt")
    submit()
    check("a file is renamed (%d)" % width, sent("files.rename", path="/SD/readme.txt", name="notes.txt") and waitfor(lambda: ev("!!document.querySelector('.row[data-file=\"notes.txt\"]')")), T()[-300:])
    filebtn("notes.txt", "copy")
    check("Copy asks for the folder in the list (%d)" % width, waitfor(lambda: "Copy notes.txt: open the folder" in T()), T()[:300])
    cd("/SD/demos")
    shot("dialog-copy")
    press("button[data-a=usefolder]")
    check("Use this folder copies there (%d)" % width, sent("files.copy", **{"from": "/SD/notes.txt", "to": "/SD/demos"}))
    check("the running job shows with a bar and Cancel (%d)" % width, waitfor(lambda: "Copying notes.txt" in T() and ev("!!document.querySelector('section.q button[data-a=cancel]')")), T()[:300])
    shot("job-copy")
    press("section.q button[data-a=cancel]")
    check("Cancel ends the job (%d)" % width, waitfor(lambda: not state()["jobs"] and "Copying notes.txt" not in T()))
    filebtn("notes.txt", "move")
    waitfor(lambda: "Move notes.txt: open the folder" in T())
    press("nav button[data-n=F3]")
    press("section.meta button[data-a=cd][data-n=\"/SD\"]")
    waitfor(lambda: state()["path"] == "/SD")
    cd("/SD/made")
    shot("dialog-move")
    press("button[data-a=usefolder]")
    check("Move moves there (%d)" % width, sent("files.move", **{"from": "/SD/demos/notes.txt", "to": "/SD/made"}))
    waitfor(lambda: state()["jobs"])
    intent({"do": "cancel", "job": "j1"})
    waitfor(lambda: ev("!!document.querySelector('.row[data-file=\"notes.txt\"]')"))
    filebtn("notes.txt", "delete")
    answer(True, "deletefile")
    check("the file is gone from the list (%d)" % width, waitfor(lambda: ev("!document.querySelector('.row[data-file=\"notes.txt\"]')")), T()[-300:])
    pw.rpc("A", "setInputFiles", "#upload", {"__gen": {"name": "up.bin", "size": 3000}})
    check("a file is uploaded and listed (%d)" % width, waitfor(lambda: ["/SD/made/up.bin", 3000] in state()["uploads"] and ev("!!document.querySelector('.row[data-file=\"up.bin\"]')")), str(state()["uploads"]) + T()[-300:])
    shot("files-upload")
    press("section.meta button[data-a=cd][data-n=\"/SD\"]")
    waitfor(lambda: state()["path"] == "/SD")
    cd("/SD/cores")
    filebtn("new-core.cor", "addmenu")
    check("Add to boot menu (%d)" % width, sent("menu.add", path="/SD/cores/new-core.cor") and waitfor(lambda: "Added to the boot menu." in T()), toast())

    # ---- F5 ----
    tab("F5")
    check("F5 lists the registry's rows (%d)" % width, waitfor(lambda: "Patch with an update" in T()), T()[:300])
    press("tr[data-reg='p-update@0']")
    shot("registry-list")
    press("tr[data-reg='p-update@0'] button[data-a=reginstall]")
    check("Update on a row installs it (%d)" % width, sent("cores.install", id="p-update@0"))
    check("the download shows its title and bar (%d)" % width, waitfor(lambda: "Installing Patch with an update" in T() and ev("!!document.querySelector('section.q progress')")), T()[:300])
    shot("job-download")
    press("section.q button[data-a=bkey][data-n=esc]")
    check("Cancel ends the download (%d)" % width, waitfor(lambda: not state()["dl"] and "Installing Patch" not in T()))

    # ---- F8: the tabs, their rows and data ----
    tab("F8")
    check("F8 draws the board's rows (%d)" % width, waitfor(lambda: "Boot behaviour" in T()))
    mock("mock.regs")
    for t in range(5):
        systab(t)
        check("F8 tab %d lists the board's rows in its order (%d)" % (t + 1, width), waitfor(lambda: pw_ids() == state()["rows"][t]), "%s vs %s" % (pw_ids(), state()["rows"][t]))
        check("F8 tab %d marks the board's selected row (%d)" % (t + 1, width), waitfor(lambda: ev("document.querySelector('[data-sysrow].selected')?.dataset.sysrow") == state()["ssel"]))
        want = {0: ("FPGA ID", "Flash ID"), 1: ("IP address", "MAC"), 2: ("Largest free run", "Lost / bad")}.get(t)
        if want:
            check("F8 tab %d shows the board's data boxes (%d)" % (t + 1, width), waitfor(lambda: all(x in T() for x in want)), T()[:300])
        shot("settings-tab%d" % (t + 1))
    systab(0)
    ev("(() => { const s = document.querySelector('select[data-set=\"settings.boot\"]'); s.value = 'Last'; s.dispatchEvent(new Event('change', { bubbles: true })) })()")
    check("a choice of F8 is set (%d)" % width, sent("settings.set", name="settings.boot", value="Last") and waitfor(lambda: state()["boot"] == "last"))
    setgo("hdmi")
    check("Picture opens the board's mode list on both (%d)" % width, waitfor(lambda: "Settings > Picture" in BD()), BD()[:200])
    press("#bd button[data-a=bkey][data-n=esc]")
    waitfor(lambda: not BD())
    setgo("power_off")
    answer(False, "poweroff")

    # ---- Cores and ROMs ----
    setgo("cores")
    check("Cores and ROMs opens its page (%d)" % width, waitfor(lambda: state()["screen"] == "settings/cores" and "Import ROMs" in T()), state()["screen"] + T()[:300])
    shot("roms")
    pw.rpc("A", "setInputFiles", "#upload", {"__gen": {"name": "made.rom", "size": 64}})
    check("a dropped ROM file is sent to the import folder (%d)" % width, sent("roms.drop") and waitfor(lambda: any(p.endswith("/trx64-rom-drop/made.rom") for p, n in state()["uploads"])) and sent("roms.import"), str(state()["ops"][-3:]) + toast())
    answer(True, "romimport-drop")
    button("main", "Import ROMs")
    check("the import asks for the folder in F3 (%d)" % width, waitfor(lambda: state()["screen"] == "browse" and "Import ROMs: open the folder" in T()), T()[:300])
    if state()["path"] == "/":
        press("button[data-a=cdmedia][data-n=SD]")
    else:
        press("section.meta button[data-a=cd][data-n=\"/SD\"]")
    waitfor(lambda: state()["path"] == "/SD")
    cd("/SD/roms")
    shot("dialog-romimport")
    press("button[data-a=usefolder]")
    check("Use this folder imports from it (%d)" % width, sent("roms.import", path="/SD/roms"))
    answer(True, "romimport")

    # ---- Network: WiFi, Ethernet, PIN, key ----
    tab("F8")
    if state()["screen"] != "settings":
        press("button[data-a=bback]")
    systab(1)
    setgo("wifi")
    check("WiFi opens its page (%d)" % width, waitfor(lambda: state()["screen"] == "settings/wifi" and "Scan for access points" in T()), state()["screen"] + T()[:300])
    shot("wifi")
    button("main", "Scan for access points")
    check("the scan lists the access points (%d)" % width, waitfor(lambda: "guest" in DLG(), 12), DLG()[:200])
    shot("wifi-scan")
    ev("[...document.querySelectorAll('dialog[open] button[data-a=joinap]')][0].click()")
    check("an access point is joined; the board asks its key on both (%d)" % width, sent("wifi.join", ssid="home") and waitfor(lambda: "Key of home" in BD()), BD()[:200])
    shot("wifi-key")
    press("#bd button[data-a=bback]")
    waitfor(lambda: not BD())
    button("main", "Enter by hand")
    waitfor(lambda: "Enter an access point" in DLG())
    fill("Name", "made-up-net")
    fill("Key", "made-up-key")
    shot("dialog-wifimanual")
    submit()
    check("an access point typed by hand (%d)" % width, sent("wifi.join", ssid="made-up-net", key="made-up-key"))
    press("button[data-a=bback]")
    waitfor(lambda: state()["screen"] == "settings")
    setgo("eth")
    check("Ethernet opens its page (%d)" % width, waitfor(lambda: state()["screen"] == "settings/eth" and "DHCP" in T()), state()["screen"])
    shot("ethernet")
    press("button[data-a=bback]")
    waitfor(lambda: state()["screen"] == "settings")
    setgo("webpin")
    waitfor(lambda: "Web PIN" in DLG())
    fill("Four digits", "4321")
    submit()
    check("the web PIN is changed in the page's dialog (%d)" % width, sent("access.pin", pin="4321"))

    # ---- network drives ----
    systab(4)
    setgo("ndadd")
    waitfor(lambda: "Add a network drive" in DLG())
    for label, v in (("Name", "attic"), ("Server", "192.0.2.20"), ("Path", "share")):
        fill(label, v)
    shot("dialog-netdrive")
    submit()
    check("a network drive is added and listed (%d)" % width, sent("netdrive.add", name="attic") and waitfor(lambda: "attic" in T()), str(state()["drives"]) + T()[:300])
    shot("netdrives")

    # ---- Flash: a question ----
    systab(2)
    setgo("format")
    answer(False, "format")

    # ---- registries ----
    systab(3)
    check("Registries: name, address, official or added, the last read (%d)" % width, waitfor(lambda: all(x in T() for x in ("trx64-mc/registry", "https://github.com/alice/cores", "Official", "Added", "No index found at that address", "Index read"))), T()[:400])
    press("[data-sysrow='settings.source#2'] .meta")
    check("a click on a registry moves the board's cursor (%d)" % width, waitfor(lambda: state()["ssel"] == "settings.source#2"))
    setgo("showtest")
    check("Show test entries switches on (%d)" % width, waitfor(lambda: state()["showtest"] is True))
    waitfor(lambda: ev("document.querySelector('[data-sysrow=\"settings.showtest\"] button')?.textContent") == "On")
    setgo("showtest")
    check("... and off (%d)" % width, waitfor(lambda: state()["showtest"] is False))
    setgo("regadd")
    waitfor(lambda: "Add a registry" in DLG())
    fill("URL of its repository", "https://github.com/carol/cores")
    shot("dialog-addregistry")
    submit()
    check("the added registry is listed (%d)" % width, waitfor(lambda: "carol/cores" in state()["regs"] and "https://github.com/carol/cores" in T()), str(state()["regs"]))
    press("[data-sysrow='settings.source#1'] button[data-a=regrm]")
    answer(True, "removeregistry")
    check("yes removes the registry on both (%d)" % width, waitfor(lambda: "alice/cores" not in state()["regs"] and "alice/cores" not in T()), str(state()["regs"]))
    check("the official registry has no Remove (%d)" % width, not ev("!!document.querySelector('[data-sysrow=\"settings.source#0\"] button[data-a=regrm]')"))

    # ---- the board's notes ----
    mock("mock.note", text="Reading cores ...")
    check("a note of the board shows on the page (%d)" % width, waitfor(lambda: toast() == "Reading cores ..."), toast())
    time.sleep(0.6)
    mock("mock.note", text="")
    check("the page's note goes when the board's goes (%d)" % width, waitfor(lambda: toast() == "", 2), toast())

    # ---- every overlay of the board, the start panel, the inspect pick ----
    tab("F1")
    for ov, want in (("settings", "System Mode"), ("picmodes", "Settings > Picture"), ("wizard", "Setup 1/3"), ("picture", "Keep this picture mode"), ("colors", "Colour test")):
        mock("mock.open", ov=ov)
        check("the overlay %s is drawn on the page (%d)" % (ov, width), waitfor(lambda: want in BD()), BD()[:200])
        if ov == "settings":
            v0 = [r["value"] for r in state()["modal"]["orows"] if not r.get("heading")][0]
            press("#bd .ovr.selected button[data-a=bovstep][data-n$='right']")
            check("the row's arrow changes the board's value (%d)" % width, waitfor(lambda: [r["value"] for r in state()["modal"]["orows"] if not r.get("heading")][0] != v0 and "Saved." in BD()))
        shot("overlay-" + ov)
        press("#bd button[data-a=bkey][data-n=esc]")
        waitfor(lambda: not state()["modal"])
    mock("mock.open", ov="inspect")
    check("the board's inspect pick shows its note and keys (%d)" % width, waitfor(lambda: "Pick a .cfw or .ue2" in T() and ev("!!document.querySelector('section.q button[data-a=pickboard]')")), T()[:300])
    shot("overlay-inspect")
    mock("mock.open", ov="reset")

    # ---- a select the board refuses, loses or answers late ----
    pw.press("A", "F1")
    waitfor(lambda: state()["screen"] == "menu" and names[0] in T())
    time.sleep(1.5)
    cur = "[...document.querySelectorAll('tr[data-id]')].findIndex(r => r.classList.contains('selected'))"
    for how, want in (("refused", "reading the registries"), ("lost", "does not answer"), ("late", "")):
        at = state()["focus"]
        to = 1 if at == 2 else 2
        fault(how)
        pw.click("A", "tr[data-id]:nth-child(%d)" % (to + 1))
        if how == "late":
            time.sleep(3.4)
            check("a select not answered does not leave the page on its own row (%d)" % width, ev(cur) == at == state()["focus"], "page %s board %s" % (ev(cur), state()["focus"]))
            check("... and its late answer moves both (%d)" % width, waitfor(lambda: ev(cur) == to == state()["focus"]))
        else:
            seen = waitfor(lambda: want in T())
            fault("")
            check("a select that is %s: said, the board's row stays (%d)" % (how, width), seen and waitfor(lambda: ev(cur) == at == state()["focus"]), "page %s board %s %s" % (ev(cur), state()["focus"], toast()))
    fault("refused")
    pw.click("A", "nav button[data-n=F3]")
    time.sleep(1)
    check("a tab the board refuses is not shown (%d)" % width, state()["screen"] == "menu" and "F1" in ev("document.querySelector('nav button.active').textContent"))
    pw.log()                                                                       # the refused and the lost one are in the browser's log by design

    # ---- ONE page at a time (D14) ----
    pw.open("B", width)
    check("a second page takes over: the first says so (%d)" % width, waitfor(lambda: "open on another device" in pw.text("A")) and "open on another device" not in pw.text("B"))
    shot("taken")
    pw.click("A", "main button[data-a=usehere]")
    check("Use it here takes the page back (%d)" % width, waitfor(lambda: "open on another device" in pw.text("B") and "open on another device" not in pw.text("A") and names[0] in pw.text("A")))
    pw.close("B")


for width in (1440, 390):
    proc = start_mock(width)
    pw = PW(port)
    try:
        views(pw, width)
        # the 409 of a refused or busy intent is the browser's own log line
        log = [x for x in pw.log() if "409" not in x and not ("404" in x and "/v1/web/icon" in x)]      # 404: a core without an icon
        check("no error of the page's console (%d)" % width, not log, "; ".join(log)[:900])
    except Exception as ex:
        print("   EXCEPTION at %d: %s" % (width, ex))
        try:
            print("   page text:", pw.text("A")[:600].replace("\n", "|"), "| mock:", json.dumps({k: v for k, v in state().items() if k in ("screen", "path", "modal", "ops")})[-600:])
            open(os.path.join(OUT, "fail-%d.png" % width), "wb").write(pw.shot("A"))
            print("   console:", "; ".join(pw.log())[:900])
        except Exception as ex2:
            print("   no more from the page:", ex2)
        bad.append("exception at %d" % width)
    finally:
        pw.stop()
        proc.terminate()
print("FAILED: %s" % bad if bad else "all views ok")
sys.exit(1 if bad else 0)
