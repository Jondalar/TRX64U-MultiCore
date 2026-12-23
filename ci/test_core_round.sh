#!/usr/bin/env bash
# T239.5 D18: step 12 of a core lane, tests/coreapp/emu/core_round.sh, with a fake ue2emu (no emulator, no ROMs): the machine it starts (the core's profile,
# no C64, the .cor's app as the firmware, the .cor and the ROM stand-ins on the stick), the menu key it sends (the hotkey with RESTORE, the menu button for a
# core without one), the steps it reads from the console in order (a missing one is named), and tools/ue2emu_core.py firmware (the .cor's app in the ELF:
# the heap word may differ, nothing else).
# T336 S9: the cores whose profiles showed the four kinds of start left the tree; diag (menu_first) is the only one that is here. The other three are stand-ins made from
# cores/diag in a scratch copy of the tree (ci/standin.py): runner (a running core, the menu hotkey CTRL+RESTORE, a required ROM), pager (ends on its ROM page,
# [round] ends = "rompage"), waiter (waits for a program). The round and the tools run in that copy.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
SRC="$PWD"
W="$(mktemp -d)"; trap 'rm -rf "${W:?}"' EXIT
fail() { echo "FAIL: $*"; exit 1; }
mkdir -p "$W/bin" "$W/roms"
S="$W/tree"
python3 -I ci/standin.py tree "$S" || fail "no scratch copy of the tree"
python3 -I - "$SRC" "$S" <<'PY' || fail "the stand-in cores were not made"
import os, re, sys
src, s = sys.argv[1:3]
sys.path.insert(0, os.path.join(src, "ci"))
import standin
rom = lambda role, name, size: '\n[[rom]]\nrole = "%s"\nnames = ["%s"]\nsizes = [%d]\nrequired = true\nput_op = "x.put"\n' % (role, name, size)
def edit(cid, **kw):
    d = standin.core(s, cid, name=kw["name"], ident=kw["ident"])
    p = os.path.join(d, "app", "desc.toml")
    t = open(p).read()
    t = re.sub(r"^menu_first\s*=\s*true\s*$", "", t, flags=re.M)
    t += kw.get("desc", "")
    open(p, "w").write(t)
    if kw.get("prof"):
        open(os.path.join(d, "app", "ue2emu.toml"), "a").write(kw["prof"])
edit("runner", name="Runner Core", ident="RUN1", desc='\n[hotkeys]\nmod = [58, 255]\nactions = [64, 40, 43]\n' + rom("BASIC", "basic.bin", 8192))
edit("pager", name="Pager Core", ident="PAG1", prof='\n[round]\nends = "rompage"\n', desc=rom("KERNAL", "kernal.bin", 8192))
edit("waiter", name="Waiter Core", ident="WAI1", desc='\n[core_program]\n')
p = os.path.join(s, "cores", "waiter", "app", "desc.toml")
t = open(p).read().replace('\n[core_program]\n', '')
t = t.replace('[core]\n', '[core]\nneeds_program = "Choose a file"\nprogram_ext = ".bin"\n', 1)
open(p, "w").write(t)
PY
cd "$S"
# the fake emulator: `run --help` answers; a run checks the machine, keeps its control script and stick listing, writes one file per png line, prints the
# console of the scenario ($FAKE_LOG) and exits $FAKE_RC
cat > "$W/bin/ue2emu" <<'EOS'
#!/usr/bin/env bash
[ "$1 ${2:-}" != "run --help" ] || exit 0
a=" $* "
for w in " run " " --board c64u " " --trx-io=on " " --c64 none " " --headless "; do case "$a" in *"$w"*) ;; *) echo "bad ue2emu line, no$w: $*" >&2; exit 3 ;; esac; done
case "$a" in *" --cor-dir "*|*" --core-dir "*|*" --icap "*) echo "the round starts no host: $*" >&2; exit 3 ;; esac
prof="" fw="" stick="" ctl=""
while [ $# -gt 0 ]; do case "$1" in --core) prof="$2" ;; --firmware) fw="$2" ;; --usb-dir) stick="$2" ;; --script) ctl="$2" ;; esac; shift; done
[ -f "$prof" ] && [ -f "$fw" ] && [ -d "$stick" ] && [ -f "$ctl" ] || { echo "a file of the run is missing" >&2; exit 4; }
cp "$ctl" "$FAKE_DIR/ctl"; cp "$fw" "$FAKE_DIR/fw.elf"; echo "$prof" > "$FAKE_DIR/prof"
( cd "$stick" && find . -type f | sort ) > "$FAKE_DIR/stick"
while read -r cmd arg _; do [ "$cmd" != png ] || echo "picture $(basename "$arg")" > "$arg"; done < "$ctl"
cat "$FAKE_LOG"
exit "${FAKE_RC:-0}"
EOS
chmod +x "$W/bin/ue2emu"
printf 'rom\n' > "$W/roms/font.bin"
# a .cor and the ELF of its app: the app at 0x30000 with one heap record, its heap word set by the packer (0) where the link has the default (0x7A0000)
mk() {   # mk NAME MANIFEST_JSON [ELF_CHANGE]: $W/NAME.cor and $W/NAME.elf; ELF_CHANGE "other" changes a byte outside the heap word, "size" adds one
    python3 -I - "$W/$1" "$2" "${3:-}" <<'PY'
import hashlib, json, struct, sys
out, man, change = sys.argv[1], json.loads(sys.argv[2]), sys.argv[3]
app = bytearray(b"\x13\x00\x00\x00" + bytes(60) + b"TRXHEAP:" + struct.pack("<4I", 0, 0x30100, 0x800000, 0x1000) + bytes(40))
link = bytearray(app); link[72:76] = struct.pack("<I", 0x7A0000)
if change == "other":
    link[8] = 0x55
elif change == "size":
    link += b"\0"
man.update(app_load=0x30000, app_entry=0x30000, app_size=len(app), app_sha256=hashlib.sha256(app).hexdigest())
m = json.dumps(man).encode()
body = struct.pack("<II", 1, len(m)) + m + struct.pack("<II", 3, len(app)) + app
open(out + ".cor", "wb").write(b"TRXCOR01" + struct.pack("<I", len(body)) + body)
ph = struct.pack("<8I", 1, 0x1000, 0x30000, 0x30000, len(link), len(link), 5, 0x1000)
eh = b"\x7fELF\x01\x01\x01" + bytes(9) + struct.pack("<HHIIIIIHHHHHH", 2, 0xF3, 1, 0x30000, 52, 0, 0, 52, 32, 1, 40, 0, 0)
open(out + ".elf", "wb").write(eh + ph + bytes(0x1000 - len(eh) - len(ph)) + link)
PY
}
mk runner '{"kind": "large", "id": "runner", "name": "Runner Core"}'
mk waiter '{"kind": "large", "id": "waiter", "name": "Waiter Core"}'
mk pager '{"kind": "large", "id": "pager", "name": "Pager Core"}'
mk diag '{"kind": "large", "id": "diag", "name": "Port Diagnostics"}'
mk other '{"kind": "large", "id": "other", "name": "Runner Core"}' other
mk size '{"kind": "large", "id": "size", "name": "Runner Core"}' size

# tools/ue2emu_core.py firmware: the ELF with the .cor's app; another byte or another size is not the link of this app
python3 -I tools/ue2emu_core.py firmware "$W/runner.cor" "$W/runner.elf" "$W/fw.elf" > /dev/null || fail "firmware refused the link of the .cor's app"
python3 -I - "$W" <<'PY' || fail "the firmware's segment is not the .cor's app"
import struct, sys
w = sys.argv[1]
cor, fw = open(w + "/runner.cor", "rb").read(), open(w + "/fw.elf", "rb").read()
n, = struct.unpack_from("<I", cor, 16); off = 20 + n
assert struct.unpack_from("<I", cor, off)[0] == 3
size, = struct.unpack_from("<I", cor, off + 4)
sys.exit(0 if fw[0x1000:0x1000 + size] == cor[off + 8:off + 8 + size] and fw[:0x1000] == open(w + "/runner.elf", "rb").read()[:0x1000] else 1)
PY
for bad in other size; do
    if python3 -I tools/ue2emu_core.py firmware "$W/$bad.cor" "$W/$bad.elf" "$W/fw.elf" > /dev/null 2>&1; then fail "firmware took an ELF that is not the link ($bad)"; fi
done

say() { printf '%s\n' "$@" > "$W/log"; }
round() {   # round CORE NAME: the round of CORE on $W/NAME.cor, $W/NAME.elf; its output in $W/out
    rm -rf "$W/fake" "$W/o"; mkdir -p "$W/fake"
    FAKE_DIR="$W/fake" FAKE_LOG="$W/log" UE2EMU="$W/bin/ue2emu" UE2EMU_ROMS="$W/roms" tests/coreapp/emu/core_round.sh "$1" "$W/$2.cor" "$W/$2.elf" "$W/o" > "$W/out" 2>&1
}
id="[t+340 ms] phase core identified: [core] RUN1 Runner Core, cor /Usb0/cores/runner.cor"
up="[t+2590 ms] phase boot_start returned (running)"
say "$id" "$up" "[core] menu open 709 ms after the request" "[core] menu closed, machine running 12 ms after the close key"
round runner runner || { cat "$W/out"; fail "the runner's round did not pass"; }
grep -q '^PASS runner alone: RUN1 identified (Runner Core), started, the hotkey ctrl+RESTORE opened the menu and closed it' "$W/out" || { cat "$W/out"; fail "no PASS line"; }
[ "$(basename "$(cat "$W/fake/prof")")" = ue2emu.toml ] || fail "the round does not run a profile"
cmp -s "$W/fake/fw.elf" "$W/fw.elf" || fail "the firmware is not the .cor's app in its ELF"
grep -qx './cores/runner.cor' "$W/fake/stick" && grep -qx './cores/runner/roms/basic.bin' "$W/fake/stick" || { cat "$W/fake/stick"; fail "the stick lacks the .cor or a ROM stand-in"; }
[ "$(grep -c '^hold ctrl$' "$W/fake/ctl")" = 2 ] && [ "$(grep -c '^restore$' "$W/fake/ctl")" = 2 ] || { cat "$W/fake/ctl"; fail "the hotkey is not pressed twice"; }
grep -qF 'expect-console "phase core identified: [core] RUN1 Runner Core," ' "$W/fake/ctl" || fail "the control script does not wait for the identification"
[ -s "$W/o/core-menu.png" ] && [ -s "$W/o/core-back.png" ] && [ ! -e "$W/o/work" ] || fail "the pictures are missing or the work folder stayed"
# a missing step is named: the close, the identification (another core's line), the start (the ROM page's line is shown)
say "$id" "$up" "[core] menu open 709 ms after the request"
if round runner runner; then fail "a round without the close passed"; fi
grep -q '^FAIL runner alone: the hotkey ctrl+RESTORE did not close the menu' "$W/out" || { cat "$W/out"; fail "the missing close is not named"; }
say "[t+340 ms] phase core identified: [core] PAG1 Pager Core, cor /Usb0/cores/pager.cor" "$up" "[core] menu open 1 ms" "[core] menu closed, 1 ms"
if round runner runner; then fail "another core's identification passed"; fi
grep -q '^FAIL runner alone: the core app did not identify RUN1 (.*PAG1 Pager Core' "$W/out" || { cat "$W/out"; fail "the wrong identification is not named"; }
# D20: a core whose profile says [round] ends = "rompage" (the pager's) ends on its ROM page: identified, then the app's own ROM page line, and the picture
idp="[t+340 ms] phase core identified: [core] PAG1 Pager Core, cor /Usb0/cores/pager.cor"
say "$idp" "[coreapp] ROM files: ROM files of the pager in cores/pager/roms:" "wrong content: kernal.bin"
round pager pager || { cat "$W/out"; fail "a core held on its ROM page did not pass"; }
grep -q '^PASS pager alone: .* waits on its ROM page as its profile says: .*wrong content: kernal.bin' "$W/out" && [ -s "$W/o/core-rompage.png" ] || { cat "$W/out"; fail "no PASS line or no picture of the ROM page"; }
! grep -q '^\[round\]' "$W/fake/prof" || fail "the emulator got the [round] section"
# the same console of a core that does not declare it is no pass: its start did not come
say "$id" "[coreapp] ROM files: ROM files of the runner in cores/runner/roms:" "wrong content: kernal.bin"
if round runner runner; then fail "a core that did not declare the ROM page ending passed on it"; fi
grep -q '^FAIL runner alone: the core did not start' "$W/out" || { cat "$W/out"; fail "the missing start is not named"; }
# a ROM page without the identification before it, or after the core started, is no proof
say "[coreapp] ROM files: ROM files of the pager in cores/pager/roms:" "wrong content: kernal.bin"
if round pager pager; then fail "a ROM page without the core's identification passed"; fi
say "$idp" "phase boot_start returned (running)" "[coreapp] ROM files: x"
if round pager pager; then fail "a ROM page behind the core's start passed as a held core"; fi
# a core that started, with one menu open and one close; a second open (the menu opening by itself) is no pass
say "$id" "$up" "[core] menu open 1 ms" "[core] menu closed, 1 ms" "[core] menu open 5 ms"
if round runner runner; then fail "a menu that opened twice passed"; fi
grep -q '^FAIL runner alone: a running core.s round shows one menu open' "$W/out" || { cat "$W/out"; fail "the second open is not named"; }
# a refused identity is no start: the accepted line passes, any other identity line or "The core stays held" fails
idn="phase core identified: [core] WAI1 Waiter Core, cor x"; wp="phase boot_start returned (waiting for a program)"
say "$idn" "[core] identity: WAI1 build 0000002A, as the description says" "$wp" "[core] menu open 1 ms"
round waiter waiter || { cat "$W/out"; fail "an accepted identity failed the round"; }
say "$idn" "[core] identity: the bitstream is not the one of the record" "$wp" "[core] menu open 1 ms"
if round waiter waiter; then fail "a refused identity passed as a core that waits for a program"; fi
grep -q '^FAIL waiter alone: the identity of the core was refused' "$W/out" || { cat "$W/out"; fail "the refused identity is not named"; }
say "$idn" "[core] identity: WAI1 build 1, as the description says" "[core] identity: another" "$wp" "[core] menu open 1 ms"
if round waiter waiter; then fail "a refused identity behind an accepted line passed"; fi
say "$idn" "$wp" "The core stays held" "[core] menu open 1 ms"
if round waiter waiter; then fail "a held core passed"; fi
# a menu_first core (diag): its menu is its screen; no key, no close
idd="phase core identified: [core] DIAG Port Diagnostics, cor x"
say "$idd" "$up" "[core] menu open 1 ms"
round diag diag || { cat "$W/out"; fail "the menu_first core's round did not pass"; }
grep -q '^PASS diag alone: DIAG identified (Port Diagnostics), its menu is its screen and open' "$W/out" || { cat "$W/out"; fail "no PASS line of a menu_first core"; }
! grep -q -E '^(hold|restore|rocker)' "$W/fake/ctl" || fail "the round of a menu_first core presses a menu key"
say "$idd" "$up"
if round diag diag; then fail "a menu_first core passed without its menu"; fi
# the emulator's report of the control line that failed quotes the line's text: it is no step
say "$id" "$up" "[core] menu open 709 ms after the request" '    1: expect-console "[core] menu closed": not in the console output within 30000 ms emulated'
if round runner runner; then fail "the emulator's report of the missing close passed as the close"; fi
grep -q '^FAIL runner alone: the hotkey ctrl+RESTORE did not close the menu' "$W/out" || { cat "$W/out"; fail "the missing close behind the report is not named"; }
# the steps in order: a close before the open does not count
say "$id" "$up" "[core] menu closed, machine running 1 ms" "[core] menu open 1 ms"
if round runner runner; then fail "a close before the open passed"; fi
# the emulator's exit counts
say "$id" "$up" "[core] menu open 709 ms after the request" "[core] menu closed, machine running 12 ms after the close key"
if FAKE_RC=1 round runner runner; then fail "a run whose emulator exited 1 passed"; fi
# a core that waits for a program: its menu opens by itself and stays open (no key: its hotkeys are off until it runs).
# (the menu button of a running core without [hotkeys] has no stand-in: the last such core, ddt_novic, left with T284.)
say "phase core identified: [core] WAI1 Waiter Core, cor x" "phase boot_start returned (waiting for a program)" "[core] menu open 1 ms"
round waiter waiter || { cat "$W/out"; fail "the waiter's round did not pass"; }
grep -q '^PASS waiter alone: WAI1 identified (Waiter Core), waits for a program with its menu open' "$W/out" \
    || { cat "$W/out"; fail "no PASS line of a core that waits for a program"; }
! grep -q -E '^(hold|restore|rocker)' "$W/fake/ctl" || { cat "$W/fake/ctl"; fail "the round of a core that waits for a program presses a menu key"; }
say "phase core identified: [core] WAI1 Waiter Core, cor x" "phase boot_start returned (waiting for a program)"
if round waiter waiter; then fail "a core that waits for a program passed without its menu"; fi
grep -q '^FAIL waiter alone: the menu did not open' "$W/out" || { cat "$W/out"; fail "the missing menu is not named"; }
# a .cor that is not the core's is refused before the emulator runs
if round waiter runner; then fail "the runner's .cor passed as the waiter's"; fi
[ ! -e "$W/fake/ctl" ] || fail "the emulator ran for a .cor that is not the core's"
echo "core round: ok"
