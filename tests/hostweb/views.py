#!/usr/bin/env python3
"""T360 D13: every view of the page against the mock board in a headless browser, in seconds (no emulator): python3 tests/hostweb/views.py <out dir>.
It opens ONE page, clicks through the tabs, the config overlay (new, auto, rename, delete), the text entries and the questions, and fails on any error of the page's console
(a name used before it is defined, a wrong id, a view that waits for data nobody sends) or on a state that the mock board and the page do not show alike."""
import json, os, subprocess, sys, threading, time, urllib.request
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pwrig import PW, free_port

OUT = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "views-out")
os.makedirs(OUT, exist_ok=True)
port = free_port()
here = os.path.dirname(os.path.abspath(__file__))
mock = subprocess.Popen([sys.executable, os.path.join(here, "mock_host.py"), str(port)], stdout=open(os.path.join(OUT, "mock.log"), "w"), env=dict(os.environ, MOCK_LOG="1"))
time.sleep(1)
bad = []


def state():
    r = urllib.request.Request("http://127.0.0.1:%d/v1/mock/state" % port, headers={"X-Trx-Token": "trx_MadeUpKeyForTheTestsNotARealOne01234"})
    return json.load(urllib.request.urlopen(r))


def intent(obj):
    r = urllib.request.Request("http://127.0.0.1:%d/v1/ui/intent" % port, json.dumps(obj).encode(), {"X-Trx-Token": "trx_MadeUpKeyForTheTestsNotARealOne01234", "Content-Type": "application/json"})
    return json.load(urllib.request.urlopen(r))


def fault(how):
    urllib.request.urlopen(urllib.request.Request("http://127.0.0.1:%d/v1/mock/fault" % port, json.dumps({"fault": how}).encode(), {"X-Trx-Token": "trx_MadeUpKeyForTheTestsNotARealOne01234", "Content-Type": "application/json"})).read()


def check(name, ok, what=""):
    print("%-58s %s %s" % (name, "PASS" if ok else "FAIL", what), flush=True)
    if not ok:
        bad.append(name)


def waitfor(pw, cond, secs=6):
    t0 = time.time()
    while time.time() - t0 < secs:
        if cond():
            return True
        time.sleep(0.25)
    return False


pw = PW(port)
try:
    for width in (1440, 390):
        try:
            pw.open("A", width)
            T = lambda: pw.text("A")
            check("F1 lists the machines (%d)" % width, waitfor(pw, lambda: "TRX64U" in T()), "")
            pw.shot("A")
            open(os.path.join(OUT, "F1-%d.png" % width), "wb").write(pw.shot("A"))
            for k, want in (("F7", "Edit Menu"), ("F3", "Files"), ("F5", "Download"), ("F8", "System"), ("F1", "Boot Menu")):
                pw.press("A", k)
                ok = waitfor(pw, lambda: state()["screen"] == {"F1": "menu", "F3": "browse", "F5": "download", "F7": "edit", "F8": "settings"}[k])
                check("a tab key reaches the board: %s (%d)" % (k, width), ok, state()["screen"])
                time.sleep(1.2)
                open(os.path.join(OUT, "%s-%d.png" % (k, width)), "wb").write(pw.shot("A"))
                if k == "F5":
                    f5 = pw.eval("A", "(() => {\n%s\n})()" % open(os.path.join(here, "check_f5.js")).read())
                    check("F5: a button only where the board takes it, else the reason; names in full width (%d)" % width, f5 == [], json.dumps(f5))
            # the page's search field IS the board's search overlay
            pw.fill("A", "#search", "net")
            check("typing in the page's search opens the board's overlay and fills it (%d)" % width, waitfor(pw, lambda: state()["modal"].get("ov") == "search" and state()["modal"].get("typed") == "net"), json.dumps(state()["modal"])[:160])
            check("the page lists the board's results (%d)" % width, waitfor(pw, lambda: "Network: WiFi" in T() and "Video mode" not in pw.eval("A", "document.querySelector('#bd').innerText")))
            check("the page's field shows the board's query (%d)" % width, waitfor(pw, lambda: pw.eval("A", "document.querySelector('#bdtext')?.value") == "net"))
            open(os.path.join(OUT, "search-%d.png" % width), "wb").write(pw.shot("A"))
            pw.fill("A", "#bdtext", "net eth")
            check("more typed in the page narrows the board's result list (%d)" % width, waitfor(pw, lambda: len(state()["modal"].get("hits", [])) == 1 and "Ethernet" in pw.eval("A", "document.querySelector('#bd').innerText")))
            pw.click("A", "#bd button[data-a=bkey][data-n=esc]")
            check("Close (ESC) on the page closes it on the board (%d)" % width, waitfor(pw, lambda: not state()["modal"]))
            # the config overlay of the first row: new, auto, rename, delete
            pw.click("A", "tr[data-id] button.cfg")
            check("the config overlay opens on the board and the page (%d)" % width, waitfor(pw, lambda: "start with" in T().lower() and state()["modal"].get("cfg")))
            open(os.path.join(OUT, "overlay-%d.png" % width), "wb").write(pw.shot("A"))
            pw.click("A", "dialog button[data-a=bnewcfg]")
            check("New config opens the board's text entry on both (%d)" % width, waitfor(pw, lambda: state()["modal"].get("title") == "New config" and pw.eval("A", "!!document.querySelector('#bdtext')")))
            pw.fill("A", "#bdtext", "Proof Cfg")
            check("what is typed on the page is on the board (%d)" % width, waitfor(pw, lambda: state()["modal"].get("typed") == "Proof Cfg"), state()["modal"].get("typed"))
            open(os.path.join(OUT, "newcfg-%d.png" % width), "wb").write(pw.shot("A"))
            pw.press("A", "Enter")
            check("Enter makes it: the overlay lists the config (%d)" % width, waitfor(pw, lambda: "Proof Cfg" in state()["cfgs"].get("amiga1200.cor", []) and "Proof Cfg" in T()))
            pw.click("A", "dialog .row.selected button[data-a=bcfg][data-n$='\\na']") if False else None
            # auto on the new config
            pw.eval("A", "[...document.querySelectorAll('#bd .row')].find(r => r.textContent.includes('Proof Cfg')).querySelector('button[data-a=bcfg]').click()")
            check("Make auto reaches the board (%d)" % width, waitfor(pw, lambda: state()["auto"].get("amiga1200.cor") == "Proof Cfg"), json.dumps(state()["auto"]))
            # rename
            pw.eval("A", "[...document.querySelectorAll('#bd .row')].find(r => r.textContent.includes('Proof Cfg')).querySelectorAll('button[data-a=bcfg]')[1].click()")
            check("Rename opens the board's entry (%d)" % width, waitfor(pw, lambda: state()["modal"].get("title") == "Rename config" and pw.eval("A", "!!document.querySelector('#bdtext')")))
            pw.fill("A", "#bdtext", "Proof Two")
            waitfor(pw, lambda: state()["modal"].get("typed") == "Proof Two")
            pw.press("A", "Enter")
            check("renamed on both (%d)" % width, waitfor(pw, lambda: "Proof Two" in state()["cfgs"]["amiga1200.cor"] and "Proof Two" in T()))
            # delete: twice
            for _ in range(2):
                pw.eval("A", "[...document.querySelectorAll('#bd .row')].find(r => r.textContent.includes('Proof Two')).querySelectorAll('button[data-a=bcfg]')[2].click()")
                time.sleep(0.8)
            check("delete (second press) removes it on both (%d)" % width, waitfor(pw, lambda: "Proof Two" not in state()["cfgs"]["amiga1200.cor"] and "Proof Two" not in T()))
            pw.click("A", "dialog button[data-a=bback]")
            check("the overlay closes on both (%d)" % width, waitfor(pw, lambda: not state()["modal"] and not pw.eval("A", "!!document.querySelector('#bd[open]')")))
            # F7 rename of an entry, typed on the page
            pw.press("A", "F7")
            time.sleep(1)
            pw.click("A", "tr[data-id]:nth-child(2)")
            time.sleep(0.8)
            pw.eval("A", "[...document.querySelectorAll('aside button')].find(b => b.textContent.trim() === 'Rename').click()")
            check("F7 rename opens the board's name field (%d)" % width, waitfor(pw, lambda: state()["modal"].get("title") == "Rename menu entry" and pw.eval("A", "!!document.querySelector('#bdtext')")))
            pw.fill("A", "#bdtext", "TRX64U renamed")
            pw.press("A", "Enter")
            check("renamed entry in the list (%d)" % width, waitfor(pw, lambda: "TRX64U renamed" in T() and "TRX64U renamed" in state()["names"]))
            # remove: the board's question shows on the page, No answers it
            pw.eval("A", "[...document.querySelectorAll('aside button')].find(b => b.textContent.trim() === 'Remove').click()")
            check("remove asks on the page (%d)" % width, waitfor(pw, lambda: "from the boot menu" in T()))
            print("   page at the question:", T()[:260].replace("\n", "|"), "| mock dialog", state().get("modal"))
            time.sleep(1)
            check("the question has a No on the page (%d)" % width, pw.eval("A", "!![...document.querySelectorAll('section.q button')].find(b => b.textContent.trim() === 'No')"))
            pw.eval("A", "[...document.querySelectorAll('section.q button')].find(b => b.textContent.trim() === 'No')?.click()")
            # F3: folder entered, new folder, rename
            pw.press("A", "F3")
            time.sleep(1.2)
            if state()["path"] != "/":                                # the board is where the first width left it
                intent({"do": "op", "item": "browse.up"})
                time.sleep(1)
            pw.eval("A", "[...document.querySelectorAll('button[data-a=cdmedia]')].find(b => b.textContent.includes('SD')).click()")
            check("F3: a drive entered from the page moves the board and the page follows (%d)" % width, waitfor(pw, lambda: state()["path"] == "/SD" and "upload to /SD" in T()), state()["path"])
            pw.click("A", "button[data-a=mkdir]")
            check("F3 new folder opens the board's entry (%d)" % width, waitfor(pw, lambda: state()["modal"].get("title") == "New folder" and pw.eval("A", "!!document.querySelector('#bdtext')")))
            pw.fill("A", "#bdtext", "made%d" % width)
            check("typed in the folder entry reaches the board (%d)" % width, waitfor(pw, lambda: state()["modal"].get("typed") == "made%d" % width), json.dumps(state()["modal"]))
            pw.press("A", "Enter")
            check("the folder is made and listed (%d)" % width, waitfor(pw, lambda: "made%d" % width in state()["fs"].get("/SD", []) and "made%d" % width in T()), "mock %s page %s" % (state()["fs"].get("/SD"), T()[-300:].replace("\n", "|")))
            open(os.path.join(OUT, "F3b-%d.png" % width), "wb").write(pw.shot("A"))
            # F8
            pw.press("A", "F8")
            check("F8 draws the board's rows (%d)" % width, waitfor(pw, lambda: "Boot behaviour" in T()))
            intent({"do": "op", "item": "mock.regs"})
            ids = lambda: pw.eval("A", "[...document.querySelectorAll('[data-sysrow]')].map(x => x.dataset.sysrow)")
            for t in range(5):                                                        # every tab: its rows in the board's own order, the board's cursor marked
                pw.click("A", "button[data-a=systab][data-n='%d']" % t)
                check("F8 tab %d lists the board's rows in the board's order (%d)" % (t + 1, width), waitfor(pw, lambda: state()["tab"] == t and ids() == state()["rows"][t]), "%s vs %s" % (ids(), state()["rows"][t]))
                check("F8 tab %d marks the board's selected row (%d)" % (t + 1, width), waitfor(pw, lambda: pw.eval("A", "document.querySelector('[data-sysrow].selected')?.dataset.sysrow") == state()["ssel"]))
                want = {0: ("FPGA ID", "0123456789abcde", "Flash ID"), 1: ("Ethernet", "IP address", "MAC"), 2: ("Largest free run", "Lost / bad", "Slots")}.get(t)
                if want:
                    check("F8 tab %d shows the board's data boxes (%d)" % (t + 1, width), waitfor(pw, lambda: all(x in T() for x in want)), T()[:300].replace("\n", "|"))
                if t == 2:
                    check("F8 tab 3 draws the drive as a bar with its legend (%d)" % width, pw.eval("A", "document.querySelectorAll('.dmap i').length") == 36 and "slots" in T())
                if t == 0:
                    check("F8 tab 1 draws the key caps B and P at their rows (%d)" % width, pw.eval("A", "[...document.querySelectorAll('.sysrow kbd')].map(x => x.textContent).join('')") == "BP")
                    check("F8 shows the selected row's help under the rows (%d)" % width, waitfor(pw, lambda: "Help of settings.boot" in T()))
                if t != 3:
                    open(os.path.join(OUT, "F8-tab%d-%d.png" % (t + 1, width)), "wb").write(pw.shot("A"))
            pw.click("A", "button[data-a=systab][data-n='3']")
            waitfor(pw, lambda: state()["tab"] == 3 and "alice/cores" in T())
            check("Registries: name, address, official or added and the state of the last read (%d)" % width, all(x in T() for x in ("trx64-mc/registry", "https://github.com/alice/cores", "Official", "Added", "No index found at that address", "Index read")), T()[:400].replace("\n", "|"))
            check("Registries: the divider stands before the first registry as the board has it (%d)" % width, pw.eval("A", "!!document.querySelector('.sysdiv')"))
            open(os.path.join(OUT, "F8-tab4-%d.png" % width), "wb").write(pw.shot("A"))
            pw.click("A", "[data-sysrow='settings.source#2'] .meta")
            check("a click on a registry moves the board's cursor (%d)" % width, waitfor(pw, lambda: state()["ssel"] == "settings.source#2"))
            check("the registry row of the board's cursor is marked on the page (%d)" % width, waitfor(pw, lambda: pw.eval("A", "document.querySelector('[data-sysrow].selected')?.dataset.sysrow") == "settings.source#2"))
            pw.click("A", "[data-sysrow='settings.showtest'] button[data-a=setgo]")
            check("Show test entries switches on from the page (%d)" % width, waitfor(pw, lambda: state()["showtest"] is True))
            pw.click("A", "[data-sysrow='settings.showtest'] button[data-a=setgo]")
            pw.click("A", "[data-sysrow='settings.regadd'] button[data-a=setgo]")
            check("Add registry opens the board's entry on both (%d)" % width, waitfor(pw, lambda: state()["modal"].get("title") == "Add registry" and pw.eval("A", "!!document.querySelector('#bdtext')")))
            pw.fill("A", "#bdtext", "https://github.com/carol/cores%d" % width)
            pw.press("A", "Enter")
            check("the added registry is listed with its address (%d)" % width, waitfor(pw, lambda: "carol/cores%d" % width in state()["regs"] and "https://github.com/carol/cores%d" % width in T()), str(state()["regs"]))
            pw.click("A", "[data-sysrow='settings.source#1'] button[data-a=regrm]")
            check("Remove asks the board's question on the page (%d)" % width, waitfor(pw, lambda: state()["ssel"] == "settings.source#1" and "Remove alice/cores?" in pw.text("A")))
            open(os.path.join(OUT, "F8-regremove-%d.png" % width), "wb").write(pw.shot("A"))
            pw.click("A", "button[data-a=yes]")
            check("yes removes the registry on both (%d)" % width, waitfor(pw, lambda: "alice/cores" not in state()["regs"] and "alice/cores" not in T()), str(state()["regs"]))
            check("the official registry has no Remove (%d)" % width, not pw.eval("A", "!!document.querySelector('[data-sysrow=\"settings.source#0\"] button[data-a=regrm]')"))
            intent({"do": "op", "item": "mock.note", "args": {"text": "Reading cores ..."}})
            check("a note of the board shows on the page (%d)" % width, waitfor(pw, lambda: pw.eval("A", "document.querySelector('#toast').textContent") == "Reading cores ..."))
            time.sleep(0.6)
            t0 = time.time()
            intent({"do": "op", "item": "mock.note", "args": {"text": ""}})
            check("the page's note goes when the board's goes, not 4 s later (%d)" % width, waitfor(pw, lambda: pw.eval("A", "document.querySelector('#toast').textContent") == "", 2) and time.time() - t0 < 2)
            intent({"do": "op", "item": "mock.note", "args": {"text": "Config made"}})
            waitfor(pw, lambda: pw.eval("A", "document.querySelector('#toast').textContent") == "Config made")
            time.sleep(0.6)
            intent({"do": "op", "item": "mock.note", "args": {"text": "Cores read"}})
            check("the page's note is replaced when the board's is (%d)" % width, waitfor(pw, lambda: pw.eval("A", "document.querySelector('#toast').textContent") == "Cores read", 2))
            intent({"do": "op", "item": "mock.note", "args": {"text": ""}})
            pw.click("A", "button[data-a=systab][data-n='0']")
            # the settings of a core: the board's overlay, drawn from its state, every key and every change the board's own (D13 D)
            pw.press("A", "F1")
            time.sleep(1)
            pw.click("A", "tr[data-id] button.cfg")
            waitfor(pw, lambda: "start with" in T().lower())
            pw.eval("A", "[...document.querySelectorAll('#bd button[data-a=bcfgset]')].pop().click()")
            check("Settings opens the board's settings overlay on both (%d)" % width, waitfor(pw, lambda: state()["modal"].get("ov") == "settings" and "System Mode" in pw.eval("A", "document.querySelector('#bd')?.innerText || ''")))
            check("the group headings are shown (%d)" % width, "SYSTEM" in pw.eval("A", "document.querySelector('#bd').innerText").upper() and "DRIVE" in pw.eval("A", "document.querySelector('#bd').innerText").upper())
            open(os.path.join(OUT, "settings-%d.png" % width), "wb").write(pw.shot("A"))
            v0 = [r["value"] for r in state()["modal"]["orows"] if not r.get("heading")][0]
            pw.click("A", "#bd .ovr.selected button[data-a=bovstep][data-n$='right']")
            check("the row's own right arrow changes the board's value and the page shows it (%d)" % width, waitfor(pw, lambda: [r["value"] for r in state()["modal"]["orows"] if not r.get("heading")][0] != v0 and "Saved." in T()))
            pw.click("A", "#bd .ovr[data-bov='4'] .nm")
            check("a click on a row moves the board's cursor there (%d)" % width, waitfor(pw, lambda: [r for r in state()["modal"]["orows"] if r.get("focused")][0]["name"] == [r for r in state()["modal"]["orows"]][4]["name"]))
            pw.click("A", "#bd .ovr[data-bov='7'] .nm")
            pw.click("A", "#bd .ovr[data-bov='7'] .nm")
            check("a row the host cannot change shows its reason and keeps its value (%d)" % width, waitfor(pw, lambda: "running core" in T()))
            open(os.path.join(OUT, "settings-locked-%d.png" % width), "wb").write(pw.shot("A"))
            pw.click("A", "#bd button[data-a=bkey][data-n=esc]")
            check("Close on the page closes the board's overlay (%d)" % width, waitfor(pw, lambda: not state()["modal"]))
            # every other overlay of the board in the one generic form
            for ov, want in (("picmodes", "Settings > Picture"), ("wizard", "Setup 1/3"), ("picture", "Keep this picture mode"), ("colors", "Colour test")):
                intent({"do": "op", "item": "mock.open", "args": {"ov": ov}})
                check("the overlay %s is drawn on the page (%d)" % (ov, width), waitfor(pw, lambda: want in pw.eval("A", "document.querySelector('#bd')?.innerText || ''")))
                if ov == "wizard":
                    pw.click("A", "#bd button[data-a=bkey][data-n=ret]")
                    pw.click("A", "#bd button[data-a=bkey][data-n=ret]")
                    check("a tour step shows its place and the element it marks (%d)" % width, waitfor(pw, lambda: "Look at: Machine list" in T()))
                if ov == "picmodes":
                    pw.click("A", "#bd .ovr[data-bov='1'] .nm")
                    waitfor(pw, lambda: [r for r in state()["modal"]["orows"] if r.get("focused")][0]["name"] == "720p")
                    pw.click("A", "#bd .ovr.selected button[data-a=bovgo]")
                    check("a mode is used with the board's own RETURN (%d)" % width, waitfor(pw, lambda: "720p is used" in T()))
                open(os.path.join(OUT, "ov-%s-%d.png" % (ov, width)), "wb").write(pw.shot("A"))
                pw.click("A", "#bd button[data-a=bkey][data-n=esc]")
                waitfor(pw, lambda: not state()["modal"])
            # the start panel (name, bar, text) and the inspect pick of F8 > ESP32
            intent({"do": "op", "item": "mock.open", "args": {"ov": "start"}})
            check("the start panel shows the name, the bar and the text (%d)" % width, waitfor(pw, lambda: "Starting VC-20" in T() and "Copying the core" in T() and pw.eval("A", "!!document.querySelector('#bd progress')")))
            open(os.path.join(OUT, "ov-start-%d.png" % width), "wb").write(pw.shot("A"))
            intent({"do": "cancel", "job": "j1"})
            waitfor(pw, lambda: not pw.eval("A", "!!document.querySelector('#bd[open]')"))
            intent({"do": "op", "item": "mock.open", "args": {"ov": "inspect"}})
            check("the inspect pick shows the board's note and its keys (%d)" % width, waitfor(pw, lambda: "Pick a .cfw or .ue2" in T() and pw.eval("A", "!![...document.querySelectorAll('section.q button')].find(b => b.textContent.includes('Inspect'))")))
            open(os.path.join(OUT, "ov-inspect-%d.png" % width), "wb").write(pw.shot("A"))
            intent({"do": "op", "item": "mock.open", "args": {"ov": "reset"}})
            # an intent that the board refuses, one that gets no answer and one that is answered late: the page goes back to the board's row and tab, and says why
            pw.press("A", "F1")
            waitfor(pw, lambda: state()["screen"] == "menu")
            time.sleep(1)
            here = "[...document.querySelectorAll('tr[data-id]')].findIndex(r => r.classList.contains('selected'))"
            for how, note in (("refused", "reading the registries"), ("lost", "does not answer"), ("late", "")):
                at = state()["focus"]
                to = 1 if at == 2 else 2
                fault(how)
                pw.click("A", "tr[data-id]:nth-child(%d)" % (to + 1))
                if how == "late":
                    time.sleep(3.4)
                    check("a select that is not answered does not leave the page on its own row (%d)" % width, pw.eval("A", here) == at == state()["focus"], "page %s board %s" % (pw.eval("A", here), state()["focus"]))
                    check("... and its late answer moves both (%d)" % width, waitfor(pw, lambda: pw.eval("A", here) == to == state()["focus"]))
                else:
                    ok = waitfor(pw, lambda: note in T())
                    fault("")
                    check("a select that is %s: the page says so and shows the board's row (%d)" % (how, width), ok and pw.eval("A", here) == at == state()["focus"], "page %s board %s" % (pw.eval("A", here), state()["focus"]))
            fault("refused")
            pw.click("A", "nav button[data-n=F3]")
            time.sleep(1)
            check("a tab the board refuses is not shown (%d)" % width, state()["screen"] == "menu" and "F1" in pw.eval("A", "document.querySelector('nav button.active').textContent"))
            pw.log()                                                                       # the refused and the lost one are in the browser's log by design
            # ONE page at a time (D14): a second browser takes over, the first says so and stops, "Use it here" takes it back
            pw.open("B", width)
            check("a second page takes over: the first says it is open on another device (%d)" % width, waitfor(pw, lambda: "open on another device" in pw.text("A")) and "open on another device" not in pw.text("B"))
            check("the taken page offers one button and keeps no board dialog (%d)" % width, pw.eval("A", "document.querySelectorAll('main button').length") == 1 and not pw.eval("A", "!!document.querySelector('#bd[open]')"))
            open(os.path.join(OUT, "taken-%d.png" % width), "wb").write(pw.shot("A"))
            time.sleep(4)                                                                  # no tug of war: the taken page does not reconnect by itself
            check("the taken page stays taken (%d)" % width, "open on another device" in pw.text("A") and "open on another device" not in pw.text("B"))
            pw.click("A", "main button[data-a=usehere]")
            check("Use it here takes the page back, the other one is told (%d)" % width, waitfor(pw, lambda: "open on another device" in pw.text("B") and "open on another device" not in pw.text("A") and "TRX64U" in pw.text("A")))
            open(os.path.join(OUT, "taken-back-%d.png" % width), "wb").write(pw.shot("B"))
            pw.close("B")
            log = pw.log()
            check("no error of the page's console (%d)" % width, not log, "; ".join(log)[:600])
            pw.close("A")
        except Exception as ex:
            print("   EXCEPTION at %d: %s" % (width, ex))
            print("   page text:", pw.text("A")[:500].replace("\n", "|"), "| mock:", json.dumps(state())[:300])
            open(os.path.join(OUT, "fail-%d.png" % width), "wb").write(pw.shot("A"))
            bad.append("exception at %d" % width)
            try:
                pw.close("A")
            except Exception:
                pass
finally:
    pw.stop()
    mock.terminate()
print("FAILED: %s" % bad if bad else "all views ok")
sys.exit(1 if bad else 0)
