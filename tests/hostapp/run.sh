#!/usr/bin/env bash
# Boot app host tests (T84): the .cor reader and SHA-256 of host-app against cor_pack.py bundles.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
source "$ROOT/tests/hostgen.sh"   # T239.3 V-3b: CPATH holds hostio.h (IOBASE, U2P_IO_BASE) and basetab.h, generated from the TOML A of the host
H="$ROOT/host/app/lib"; HB="$ROOT/coreapp/src"
hp() { if [ -e "$H/$1" ]; then echo "$H/$1"; else echo "$HB/$1"; fi; }   # a source of the host libraries (host/app/lib) or of the SDK base (coreapp/src)
HS="$ROOT/host-app/software"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
CXX="${CXX:-c++}"
"$ROOT/tests/ctlcache_selftest.sh"
# T100 D13, D14: every test program and every negative control below is a unit (tests/ctlcache.sh): served from the cache when what it reads
# is unchanged. cc_block wraps the ones that are shell functions (compile and run, recorded whole), the keyed helpers (bc_control, mutant)
# use the compiler's dependency list. T174 D5.4: negative controls remain only for flash operations and persistence (ci/controls.allow.d/hostapp.allow).
source "$ROOT/tests/ctlcache.sh"
source "$ROOT/tests/keepgoing.sh"; kg_wrap cc_block
CC_SUITE=hostapp
trap 'cc_summary; rm -rf "$T"' EXIT
CC_EXTRA="$HB/sha256.c"   # what $T/sha256.o is made of
# T284 S3: a partial core of 0.3.x (cor_pack.py cannot write one any more: test_cor_pack.legacy_partial writes the old format by hand) - the host refuses it
python3 - "$T" <<'PY'
import os, struct, sys
sys.path.insert(0, os.path.join(os.environ.get("ROOT", "."), "tools"))
sys.path.insert(0, "tools")
import test_cor_pack as TC
t = sys.argv[1]
open(t + "/good.cor", "wb").write(TC.legacy_partial('VIC-20 "test"', "0.1", entry=0x30010, icon=bytes(2048)))
open(t + "/short.cor", "wb").write(TC.legacy_partial("Commodore PET", "0.1", entry=0x30010, short="PET"))
open(t + "/noname.cor", "wb").write(TC.legacy_partial("noname", "1").replace(b'"name"', b'"nXme"'))    # a manifest of 0.3.x that names nothing: not a bundle, no refusal that names it
PY
# T115 §7: large .cor packages made by cor_pack.py pack-large (the bitstreams are synthetic: header, IDCODE, AXSS, frames, DESYNC)
python3 - "$T" <<'PY'
import json, os, struct, sys
sys.path.insert(0, "tools")
import cor_pack as C
import test_cor_pack as TC
t = sys.argv[1]
app = bytes((i * 7 + 1) & 0xFF for i in range(70001))        # not a multiple of 128: the staging pads it
icon = bytes((i * 3) & 0xFF for i in range(2048))
bit = TC.full_bit(frames=3000)
open(t + "/lbit.bin", "wb").write(bit)
open(t + "/lapp.bin", "wb").write(app)
open(t + "/licon.bin", "wb").write(icon)
def pk(**kw):
    a = dict(cid="amiga1200", name='Amiga 1200 "test"', version="0.3.0", bit=bit, app=app, icon=icon)
    a.update(kw)
    return C.pack_large(**a)
open(t + "/large.cor", "wb").write(pk())
open(t + "/large_backup.cor", "wb").write(pk(origin="backup", flash_id="Winbond W25Q128"))   # T304 D3: a stock firmware as a large .cor (the config overlay's defaults row)
open(t + "/large_foreign.cor", "wb").write(pk(origin="foreign"))
open(t + "/large_gbl4.cor", "wb").write(pk(bit=TC.full_bit(axss=None)))
open(t + "/large100t.cor", "wb").write(pk(bit=TC.full_bit(idcode=0x03631093), fpga="xc7a100t"))   # T53 P4: a .cor for the 100T (the packer takes the part by --fpga)
def hand(m_over, bit2):
    m, r = C.parse(pk(bit=bit2))
    m.update(m_over)
    body = C.rec(1, json.dumps(m, sort_keys=True, separators=(",", ":")).encode()) + C.rec(3, r[3]) + C.rec(4, r[4]) + C.rec(5, r[5])
    return C.MAGIC + struct.pack("<I", len(body)) + body
open(t + "/large_idm.cor", "wb").write(hand({"idcode": "03631093"}, bit))                # manifest 100T, bitstream 50T
b100 = TC.full_bit(idcode=0x03631093)
m100, r100 = C.parse(pk(bit=b100, fpga="xc7a100t"))
m100["idcode"] = "0362c093"                                  # manifest says 50T, the bitstream is the 100T's
body = C.rec(1, json.dumps(m100, sort_keys=True, separators=(",", ":")).encode()) + C.rec(3, r100[3]) + C.rec(4, r100[4]) + C.rec(5, r100[5])
open(t + "/large_bit100.cor", "wb").write(C.MAGIC + struct.pack("<I", len(body)) + body)
open(t + "/large_mapm.cor", "wb").write(hand({"map": "gideon_bl4"}, bit))                 # manifest map against the AXSS write
open(t + "/large_short.cor", "wb").write(pk(short="PET"))
open(t + "/dfx2.cor", "wb").write(TC.legacy_partial("x", "1", icon=bytes(2048)))      # T284: a partial core of 0.3.x is refused by cfw_probe as it was
PY
# T104.1 D9, D12: bundles with the optional records 6 (description) and 7 (libraries), and the ways a manifest and its records can disagree
mkdir -p "$T/rec"
python3 - "$T/rec" <<'PY'
import json, os, struct, sys
sys.path.insert(0, "tools")
import cor_pack as C
import descrec
import test_cor_pack as TC
t = sys.argv[1]
desc = descrec.compile_text(open("tests/coreapp/golden/desc_test.toml").read())
# base 4.0 (T239.3 D58): record 7 holds the menu records of the libraries linked with `register`, from the core's TOML B; a poll keeps a menu out of the merge into record 6,
# so both stay in record 7, the second much larger than the partial and the application
_menu = open("tests/loader/menu_lib.toml").read().replace('op = "test.poll"', 'op = "beta.poll"')
_big = _menu + "".join('\n[[node]]\nanchor = "F5/lib"\nkind = "op"\nlabel = "Pulse number %d of the big record"\nop = "test.echo"\norder = %d\n' % (i, i + 2) for i in range(120))
libs = TC.blibs([("alpha", [], '[poll]\nop = "alpha.poll"\nperiod_ms = 10\n'), ("beta", [], _big)])
lib1 = TC.blibs([("alpha", [], '[poll]\nop = "alpha.poll"\nperiod_ms = 10\n')])
app = bytes((i * 5) & 0xFF for i in range(512))
kw = dict(cid="vic20", name="VIC-20 rec", version="0.1", bit=TC.full_bit(frames=500), app=app)       # T284: every core is a large core
open(t + "/old.cor", "wb").write(C.pack_large(**kw))
open(t + "/rec.cor", "wb").write(C.pack_large(desc=desc, libs=libs, **kw))
open(t + "/desc.bin", "wb").write(desc)
open(t + "/libs.bin", "wb").write(C.pack_libs([(n, b) for n, _, b in libs]))
open(t + "/libsonly.cor", "wb").write(C.pack_large(libs=lib1, **kw))
open(t + "/recl.cor", "wb").write(C.pack_large("amiga1200", "Amiga 1200", "0.3.0", TC.full_bit(frames=500), app, desc=desc, libs=lib1))
# T239.4.4 P2: the hooks records 9 (pre) and 10 (post), a layer-2 and a large .cor, and the two texts as the packer wrote them
pre = b'[[step]]\nop = "mkdir"\npath = "data"\n'
post = b'[[step]]\nop = "rm"\npath = "tmp"\n'
open(t + "/pre.bin", "wb").write(pre)
open(t + "/post.bin", "wb").write(post)
open(t + "/hooks.cor", "wb").write(C.pack_large(desc=desc, libs=libs, pre=pre, post=post, **kw))
open(t + "/hooksl.cor", "wb").write(C.pack_large("amiga1200", "Amiga 1200", "0.3.0", TC.full_bit(frames=500), app, desc=desc, libs=lib1, pre=pre, post=post))
mh, rh = C.parse(open(t + "/hooks.cor", "rb").read())                       # L1: records 9 and 10 without "records": 1 in the manifest
bodyh = C.rec(1, json.dumps({k: v for k, v in mh.items() if k != "records"}, sort_keys=True, separators=(",", ":")).encode())
for k in (3, 5, 6, 7, 9, 10):
    bodyh += C.rec(k, rh[k])
open(t + "/hooks_norecords.cor", "wb").write(C.MAGIC + struct.pack("<I", len(bodyh)) + bodyh)
m, r = C.parse(open(t + "/rec.cor", "rb").read())
def rebuild(mm, drop=()):
    body = C.rec(1, json.dumps(mm, sort_keys=True, separators=(",", ":")).encode())
    for k in (3, 5, 6, 7):
        if k in r and k not in drop:
            body += C.rec(k, r[k])
    return C.MAGIC + struct.pack("<I", len(body)) + body
open(t + "/nomanifest.cor", "wb").write(rebuild({k: v for k, v in m.items() if k not in ("records", "desc_size", "desc_sha256", "libs_size", "libs_sha256", "libs_count")}))
open(t + "/v2.cor", "wb").write(rebuild(dict(m, records=2)))
open(t + "/nodesc.cor", "wb").write(rebuild(m, drop=(6,)))
PY
cc -c -Wall -I"$H" -I"$HB" -o "$T/sha256.o" "$HB/sha256.c"
# T271: the files of the app patch tests: real .txp from tools/txp_pack.py, vendor-style firmware images and a large .cor made from the bitstreams the patches name, and the damaged ones
python3 -I "$ROOT/tests/hostapp/mktxptest.py" "$T/txp"
t_test_cor() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_cor" "$ROOT/tests/hostapp/test_cor.cc" "$HB/cor.cc" "$T/sha256.o" 2>&1 | head -30
  "$T/test_cor" "$T/good.cor" "$T/large.cor" "$T/lapp.bin" "$T/large_short.cor" "$T/noname.cor"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_cor t_test_cor
t_test_correc() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_correc" "$ROOT/tests/hostapp/test_correc.cc" "$HB/cor.cc" "$H/startcheck.cc" "$HB/bootcfg.cc" "$T/sha256.o" 2>&1 | head -30
  "$T/test_correc" "$T/rec"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_correc t_test_correc
t_test_bootcfg() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_bootcfg" "$ROOT/tests/hostapp/test_bootcfg.cc" "$HB/bootcfg.cc" 2>&1
  "$T/test_bootcfg"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_bootcfg t_test_bootcfg
# T135: the direct-start decision table, the return marker, direct= in boot.cfg, the text layer's layout (no hardware: -DOVTEXT_BENCH)
t_test_directboot() {
  c++ -std=gnu++11 -Wall -DOVTEXT_BENCH -I"$H" -I"$HB" -I"$ROOT/app/video" -o "$T/test_directboot" "$ROOT/tests/hostapp/test_directboot.cc" "$H/directboot.cc" "$HB/handover.cc" "$HB/bootcfg.cc" "$ROOT/app/video/ovtext.cc" 2>&1
  "$T/test_directboot"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_directboot t_test_directboot
# T203 (#69): the start log - the block per start, the file on the SD card (last 10, no SD / read-only), the late boot.cfg read, the late "started by".
t_test_startfile() {
c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_startfile" "$ROOT/tests/hostapp/test_startfile.cc" "$H/startfile.cc" "$H/directboot.cc" 2>&1
"$T/test_startfile"
return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_startfile t_test_startfile
# T351: the installer's pages with made-up data and the longest names: no text leaves its columns, no line of trxtexts.h is longer than a row
t_installer_pages() {
  local d="$ROOT/vendor/gideon/software/application/update_u2p"
  c++ -std=gnu++11 -Wall -I"$d" -o "$T/pages_dump" "$ROOT/tests/updater/pages_dump.cc" "$d/trxpages.cc" 2>&1
  "$T/pages_dump" > /dev/null
}
cc_block installer_pages t_installer_pages
# T135 B1/B2: "ours" is the stamp AND the word TRX64 in the application; the updater's copy of ourfw.h is the same file
t_test_ourfw() {
  cmp -s "$H/ourfw.h" "$ROOT/vendor/gideon/software/application/update_u2p/ourfw.h" || { echo "FAIL: ourfw.h differs between host-app and vendor/gideon (update_trx.cc)" >&2; exit 1; }
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_ourfw" "$ROOT/tests/hostapp/test_ourfw.cc" "$HB/handover.cc" 2>&1
  "$T/test_ourfw"
  return 0
}
cc_block test_ourfw t_test_ourfw
# T139: the kept boot.cfg save, with one decision taken out
bc_control() { cc_no_controls && return 0;   # name, sed expression
  local name="$1" expr="$2" key
  key="$(cc_key hostapp "bc $name $expr" -- -std=gnu++11 -w -I"$H" -I"$HB" -- "$ROOT/tests/hostapp/test_bootcfg.cc" "$HB/bootcfg.cc")"
  cc_cached "$name" "$key" && return 0
  sed -e "$expr" "$HB/bootcfg.cc" > "$T/bc_$name.cc"
  cmp -s "$T/bc_$name.cc" "$HB/bootcfg.cc" && { echo "CONTROL $name: the sed changed nothing" >&2; exit 1; }
  c++ -std=gnu++11 -w -I"$H" -I"$HB" -o "$T/test_bc_$name" "$ROOT/tests/hostapp/test_bootcfg.cc" "$T/bc_$name.cc" 2>&1
  if cc_exec "$T/rl_$name" "$T/test_bc_$name" > "$T/bc_$name.log" 2>&1; then
    echo "CONTROL $name: the test PASSED against the mutant" >&2; exit 1
  fi
  grep -q '^FAIL' "$T/bc_$name.log" || { echo "CONTROL $name: no red check" >&2; exit 1; }
  echo "control $name: fails as it must ($(grep -c '^FAIL' "$T/bc_$name.log") check(s) red)"
  cc_store "$name" "$key" "$T/rl_$name"
}
# T139: the text field's keys (D3), delete / copy / move over a RAM disk (D1, D2).
KBD="$ROOT/host-app/software/io/c64"
LE="$ROOT/app/edit"   # T180 D8: the line editor of the host and the core application
t_test_lineedit() {
  c++ -std=gnu++11 -Wall -I"$LE" -I"$KBD" -o "$T/test_lineedit" "$ROOT/tests/hostapp/test_lineedit.cc" "$LE/lineedit.cc" 2>&1
  "$T/test_lineedit"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_lineedit t_test_lineedit
FOT="$ROOT/tests/hostapp/test_fileops.cc"
t_test_fileops() {
  fb_build() { c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$1" "$FOT" "$2" "$HB/fileops.cc" "$HB/bootcfg.cc" "$T/sha256.o" 2>&1; }
  fb_build "$T/test_fileops" "$H/fobatch.cc" && "$T/test_fileops" || return 1
  # T393: the paths that delete and move people's data, with controls: each changed copy of the engine must fail
  local one
  local -a M
  M=('s|b.host_inside = true;|b.host_inside = false;|'
     's@|| I.bytes > fr) {@) {@'
     's|} else if (I.dir \&\& under(to, src)) {|} else if (false) {|'
     's|I.why = fb_refuse(src, op);|I.why = 0;|'
     's@r = op == FB_MOVE ? fo_move(fs, plan, replace, buf, buflen, h.progress, h.ctx) : fo_copy(fs, plan, replace, buf, buflen, h.progress, h.ctx);@r = fo_copy(fs, plan, replace, buf, buflen, h.progress, h.ctx); if (op == FB_MOVE) { fs.remove(src); }@'
     's|if (r == FO_EXISTS \&\& !all \&\& !yes) {|if (false) {|'
     's@(secret || hostown(path, false)@(hostown(path, false)@'
     's|    I.why = why;|    (void)why;|')
  for one in "${!M[@]}"; do
    sed "${M[$one]}" "$H/fobatch.cc" > "$T/fobatch_m$one.cc"
    cmp -s "$T/fobatch_m$one.cc" "$H/fobatch.cc" && { echo "FAIL control $one changed nothing"; return 1; }
    fb_build "$T/fobatch_m$one" "$T/fobatch_m$one.cc" || return 1
    "$T/fobatch_m$one" > /dev/null 2>&1 && { echo "FAIL control fobatch $one was not noticed"; return 1; }
    echo "control fobatch $one: fails as it must"
  done
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_fileops t_test_fileops
# T146: the menu picture (codec, key, settle timer, key queue).
MST="$ROOT/tests/hostapp/test_menusnap.cc"
t_test_menusnap() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_menusnap" "$MST" "$H/menusnap.cc" 2>&1
  "$T/test_menusnap"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_menusnap t_test_menusnap
# T105: which picture the applications choose - a screen that lists no 50 Hz mode must
# not be given one, which is the defect a tester hit on 2026-10-16.
t_test_videomode() {
  c++ -std=gnu++11 -Wall -DVIDEOMODE_NO_BOARD=1 -I"$ROOT/app/video" -o "$T/test_videomode" "$ROOT/tests/hostapp/test_videomode.cc" "$ROOT/app/video/videomode.cc" "$ROOT/app/video/edid.cc" 2>&1
  "$T/test_videomode"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_videomode t_test_videomode
# T101: UI_RES picks the layer's scale and position; 2 does not exist (a canvas of 1280 would not fit pix_layer.v's line buffer), and a
# wrong expectation has to fail.
PORT="$ROOT/host-app/software/lvgl_port"
t_uires() {
  for r in 0 1; do
    c++ -std=gnu++11 -Wall -DUI_RES=$r -DWANT_SCALE=$((2 - r)) -I"$PORT" -o "$T/test_uires$r" "$ROOT/tests/hostapp/test_uires.cc" 2>&1
    "$T/test_uires$r"
  done
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block uires t_uires

# T106: the page and the JSON the host application answers with, and the routes a form drives.
t_test_webui() {
  c++ -std=gnu++11 -Wall -DWEBUI_NO_BOARD=1 -DVIDEOMODE_NO_BOARD=1 -I"$H" -I"$HB" -I"$ROOT/app/video" -o "$T/test_webui" \
    "$ROOT/tests/hostapp/test_webui.cc" "$H/webui.cc" "$H/webapi.cc" "$HB/svcjson.cc" "$HB/bugreport.cc" "$ROOT/app/video/videomode.cc" 2>&1
  "$T/test_webui" "$H/webui.cc" "$H/webui.h" "$H/webnet.cc"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_webui t_test_webui

# T192.2 P1/P4 (T192 D23): the host's key map is one table (host_core.cc); the legends are generated from it and equal the footers of the screen before the cut.
# No negative control: not a flash or persistence operation (T174 D5.4).
t_test_hostcore() {
  c++ -std=gnu++11 -Wall -Wextra -I"$H" -I"$HB" -I"$ROOT/app/video" -I"$ROOT/host-app/software/io/c64" -o "$T/test_hostcore" "$ROOT/tests/hostapp/test_hostcore.cc" "$ROOT/tests/hostapp/hostcore_stubs.cc" \
    "$H/host_core.cc" "$H/host_core_nav.cc" "$H/host_core_nd.cc" "$H/menulist.cc" "$H/host_core_txp.cc" "$H/txp.cc" "$H/startcheck.cc" "$HB/cor.cc" "$H/cfw.cc" "$HB/handover.cc" "$HB/bootcfg.cc" "$T/sha256.o" 2>&1
  "$T/test_hostcore" "$T/large.cor"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_hostcore t_test_hostcore
# T347 S4: the move of the list from boot.cfg to menu.cfg writes menu.cfg first; a cut after any single write leaves a whole list. The control writes boot.cfg without the lines first: the test finds the lost list.
HCC_SRC=("$ROOT/tests/hostapp/hostcore_stubs.cc" "$H/host_core.cc" "$H/host_core_nav.cc" "$H/host_core_nd.cc" "$H/menulist.cc" "$H/host_core_txp.cc" "$H/txp.cc" "$H/startcheck.cc" "$HB/cor.cc" "$H/cfw.cc" "$HB/handover.cc" "$HB/bootcfg.cc" "$T/sha256.o")
HCC_FLAGS=(-std=gnu++11 -Wall -Wextra -I"$H" -I"$HB" -I"$ROOT/app/video" -I"$ROOT/host-app/software/io/c64")
hc_control() { cc_no_controls && return 0;   # name, file to mutate (host_core.cc), sed expression
  local name="$1" file="$2" expr="$3" key srcs=() s
  for s in "${HCC_SRC[@]}"; do srcs+=("$s"); done
  key="$(cc_key hostapp "hc $name $file $expr" -- "${HCC_FLAGS[@]}" -- "$ROOT/tests/hostapp/test_hostcore.cc" "${srcs[@]}")"
  cc_cached "$name" "$key" && return 0
  sed -e "$expr" "$H/$file" > "$T/hc_$name.cc"
  cmp -s "$T/hc_$name.cc" "$H/$file" && { echo "CONTROL $name: the sed changed nothing" >&2; exit 1; }
  local args=()
  for s in "${srcs[@]}"; do if [ "$s" = "$H/$file" ]; then args+=("$T/hc_$name.cc"); else args+=("$s"); fi; done
  c++ "${HCC_FLAGS[@]}" -w -o "$T/test_hc_$name" "$ROOT/tests/hostapp/test_hostcore.cc" "${args[@]}" 2>&1
  if cc_exec "$T/rl_hc_$name" "$T/test_hc_$name" > "$T/hc_$name.log" 2>&1; then
    echo "CONTROL $name: the test PASSED against the mutant" >&2; exit 1
  fi
  grep -q 'FAIL' "$T/hc_$name.log" || { echo "CONTROL $name: no red check" >&2; exit 1; }
  echo "control $name: fails as it must ($(grep -c 'FAIL' "$T/hc_$name.log") check(s) red)"
  cc_store "$name" "$key" "$T/rl_hc_$name"
}
hc_control hc_menu_boot_first host_core.cc 's|^    if (!list_write()) {|    g_menu_ok = true; if (!boot_write() \|\| !list_write()) {|'
# T360: a settings file that a power cut left between its two renames is put right by every start; without the call the direct start finds no file.
hc_control hc_cfg_settle_left_out host_core.cc 's/if (g_plat.settle_cfg \&\& /if (false \&\& /'

# GitHub #93 (T209 spec section "File Browser, n entries"): the File Browser lists a folder of 784 / 3000 entries and pages to its end; what the heap budget cuts is said on a last row.
# No negative control: not a flash or persistence operation (T174 D5.4).
t_test_browser_n() {
  c++ -std=gnu++11 -Wall -Wextra -I"$H" -I"$HB" -I"$ROOT/app/edit" -I"$ROOT/app/video" -I"$ROOT/host-app/software/io/c64" -o "$T/test_browser_n" "$ROOT/tests/hostapp/test_browser_n.cc" "$ROOT/tests/hostapp/hostcore_stubs.cc" \
    "$H/host_core.cc" "$H/host_core_txp.cc" "$H/txp.cc" "$H/host_core_nav.cc" "$H/startcheck.cc" "$HB/cor.cc" "$H/cfw.cc" "$HB/handover.cc" "$HB/bootcfg.cc" "$T/sha256.o" 2>&1
  "$T/test_browser_n"
  return 0
}
cc_block test_browser_n t_test_browser_n

# T296: + and - page every list by default; the editor's own + and - move an entry (key map, the one page function, the legends). No negative control (T174 D5.4).
t_test_listpage() {
  c++ -std=gnu++11 -Wall -Wextra -I"$H" -I"$HB" -I"$ROOT/app/edit" -I"$ROOT/app/video" -I"$ROOT/host-app/software/io/c64" -o "$T/test_listpage" "$ROOT/tests/hostapp/test_listpage.cc" "$ROOT/tests/hostapp/hostcore_stubs.cc" \
    "$H/host_core.cc" "$H/host_core_txp.cc" "$H/txp.cc" "$H/host_core_nav.cc" "$H/startcheck.cc" "$HB/cor.cc" "$H/cfw.cc" "$HB/handover.cc" "$HB/bootcfg.cc" "$T/sha256.o" 2>&1
  "$T/test_listpage"
  return 0
}
cc_block test_listpage t_test_listpage

# T348 (S6, S7): the File Browser reads nothing for a move; the panel, the backup state and the config count are read one step at a time when the keys rest, kept per file. Counted fakes.
# No negative control (T174 D5.4).
t_test_browse_read() {
  c++ -std=gnu++11 -Wall -Wextra -I"$H" -I"$HB" -I"$ROOT/host-app/software/io/c64" -o "$T/test_browse_read" "$ROOT/tests/hostapp/test_browse_read.cc" "$H/host_core_brread.cc" 2>&1
  "$T/test_browse_read"
  return 0
}
cc_block test_browse_read t_test_browse_read

# T198 (S2, S3, S9, S12, S15): the config overlay's state over a fake file system. No negative control (T174 D5.4: not a flash operation).
t_test_cfgov() {
  c++ -std=gnu++11 -Wall -Wextra -I"$H" -I"$HB" -I"$LE" -I"$KBD" -I"$ROOT/uicore" -I"$HS/filesystem" -I"$ROOT/app/video" -I"$ROOT/host-app/software/io/c64" -o "$T/test_cfgov" "$ROOT/tests/hostapp/test_cfgov.cc" "$ROOT/tests/hostapp/hostcore_stubs.cc" "$ROOT/tests/hostapp/cfgops_stub.cc" \
    "$H/host_core.cc" "$H/host_core_txp.cc" "$H/txp.cc" "$H/host_core_cfgov.cc" "$HB/configlist.cc" "$H/startcheck.cc" "$HB/cor.cc" "$H/cfw.cc" "$HB/handover.cc" "$HB/bootcfg.cc" "$T/sha256.o" 2>&1
  "$T/test_cfgov" "$T"
  return 0
}
cc_block test_cfgov t_test_cfgov

# T271 S1, S5-S7: the .txp reader (txp.cc) against the files of mktxptest.py; the real file of an outside author is read too when TXP_REAL names one (never in the repository)
t_test_txp() {
  c++ -std=gnu++11 -Wall -Wextra -I"$H" -I"$HB" -o "$T/test_txp" "$ROOT/tests/hostapp/test_txp.cc" "$H/txp.cc" "$HB/cor.cc" "$T/sha256.o" 2>&1
  "$T/test_txp" "$T/txp" ${TXP_REAL:+"$TXP_REAL"}
  return 0
}
cc_block test_txp t_test_txp

# T271 S2, S4-S8 (D5, D7, D12, D14, D16): the app patches in the host core over a fake file system with the real files: the bitstream hash stored with an entry, the registering and the delete of the
# file browser, the Config overlay's patch rows, the default and the start, the ESP32 question and its remembered pair. Negative controls below: persistence only (T174 D5.4).
TXH_SRC=("$ROOT/tests/hostapp/hostcore_stubs.cc" "$ROOT/tests/hostapp/cfgops_stub.cc" "$H/host_core_flow_move.cc" "$H/mcmove.cc" "$H/host_core.cc" "$H/host_core_txp.cc" "$H/host_core_txp_page.cc" "$H/txp.cc" "$H/host_core_cfgov.cc" "$HB/configlist.cc" "$H/host_core_flow_check.cc" "$H/host_core_flow_fileops.cc" "$H/corerepair.cc" "$H/fobatch.cc" "$H/host_core_flow_patch.cc" "$HB/fileops.cc" "$H/startcheck.cc" "$HB/cor.cc" "$H/cfw.cc" "$HB/handover.cc" "$HB/bootcfg.cc" "$T/sha256.o")
TXH_FLAGS=(-std=gnu++11 -Wall -Wextra -Wno-unused-parameter -I"$H" -I"$HB" -I"$ROOT/uicore" -I"$HS/filesystem" -I"$LE" -I"$KBD" -I"$ROOT/app/video" -I"$ROOT/host-app/software/io/c64")
t_test_txp_host() {
  c++ "${TXH_FLAGS[@]}" -o "$T/test_txp_host" "$ROOT/tests/hostapp/test_txp_host.cc" "${TXH_SRC[@]}" 2>&1
  "$T/test_txp_host" "$T/txp"
  return 0
}
cc_block test_txp_host t_test_txp_host
txp_control() { cc_no_controls && return 0;   # name, file to mutate (one of the sources above), sed expression
  local name="$1" file="$2" expr="$3" key srcs=() s
  for s in "${TXH_SRC[@]}"; do srcs+=("$s"); done
  key="$(cc_key hostapp "txp $name $file $expr" -- "${TXH_FLAGS[@]}" -- "$ROOT/tests/hostapp/test_txp_host.cc" "${srcs[@]}")"
  cc_cached "$name" "$key" && return 0
  sed -e "$expr" "$H/$file" > "$T/txp_$name.cc"
  cmp -s "$T/txp_$name.cc" "$H/$file" && { echo "CONTROL $name: the sed changed nothing" >&2; exit 1; }
  local args=()
  for s in "${srcs[@]}"; do if [ "$s" = "$H/$file" ]; then args+=("$T/txp_$name.cc"); else args+=("$s"); fi; done
  c++ "${TXH_FLAGS[@]}" -w -o "$T/test_txp_$name" "$ROOT/tests/hostapp/test_txp_host.cc" "${args[@]}" 2>&1
  if cc_exec "$T/rl_txp_$name" "$T/test_txp_$name" "$T/txp" > "$T/txp_$name.log" 2>&1; then
    echo "CONTROL $name: the test PASSED against the mutant" >&2; exit 1
  fi
  grep -q 'FAIL' "$T/txp_$name.log" || { echo "CONTROL $name: no red check" >&2; exit 1; }
  echo "control $name: fails as it must ($(grep -c 'FAIL' "$T/txp_$name.log") check(s) red)"
  cc_store "$name" "$key" "$T/rl_txp_$name"
}
# D16: the answer yes is written to /Flash/trx/txp.cfg; an answer no remembers nothing
txp_control txp_ack_not_saved host_core_txp.cc 's|return ack_save() ? HCR_OK : HCR_SAVE_FAILED;|return HCR_OK;|'
txp_control txp_ack_on_no host_core_txp.cc 's|if (!yes \|\| r < 0) {|if (r < 0) {|'
# D7: the bitstream's SHA-256 is stored with the entry when the firmware is added; D12: deleting the file takes it out of the default of every core
txp_control txp_hash_not_stored host_core_flow_fileops.cc 's|return add_entry(e, name, path, sha, size, 0, "firmware", old_name);|return add_entry(e, name, path, "", size, 0, "firmware", old_name);|'
txp_control txp_delete_keeps_default host_core_txp.cc 's|hc_entry_defcfg(k, "");|(void)k;|'

# T192 D23: the gate. hostui.cc changes no state outside host_core, acts on no key itself and carries no hand-written legend; what is not cut is the ledger.
t_check_host_cut() {
  python3 -I "$ROOT/tools/check_host_cut.py" --selftest || return 1
  python3 -I "$ROOT/tools/check_host_cut.py" "$H" || return 1
  python3 -I "$ROOT/tools/render_compare.py" --selftest > /dev/null || return 1
}
cc_block check_host_cut t_check_host_cut

# T192.1 Q5 / S19: the same routes on the shared transport (coreapp/src: the HTTP reader, the WS framing, the JSON writer), driven with raw requests
t_test_webnet() {
  c++ -std=gnu++11 -Wall -DWEBUI_NO_BOARD=1 -DVIDEOMODE_NO_BOARD=1 -DNET_ALLOC=webnet_test_alloc -include "$ROOT/tests/hostapp/webnet_alloc.h" -I"$H" -I"$HB" -I"$ROOT/coreapp/src" -I"$ROOT/uicore" -I"$ROOT/app/video" -o "$T/test_webnet" \
    "$ROOT/tests/hostapp/test_webnet.cc" "$ROOT/tests/hostapp/opsglue_stub.cc" "$H/webnet.cc" "$H/webapi.cc" "$HB/webfile.cc" "$H/webpkg.cc" "$H/webui.cc" "$HB/bugreport.cc" "$ROOT/app/video/videomode.cc" \
    "$ROOT/coreapp/src/httpreq.cc" "$ROOT/coreapp/src/svcjson.cc" "$ROOT/coreapp/src/svc.cc" "$ROOT/coreapp/src/ops.cc" "$ROOT/coreapp/src/wsproto.cc" "$ROOT/coreapp/src/svclocal.cc" \
    "$ROOT/uicore/uic_json.cc" "$ROOT/uicore/uic_sha.cc" "$ROOT/uicore/uic_svc.cc" "$ROOT/uicore/uic_net.cc" 2>&1
  "$T/test_webnet"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_webnet t_test_webnet

# T360 E: the settings editor's engine against the record of a real core (VIC-20's description, compiled by tools/descrec.py, read by the SDK's descrec_parse)
t_test_webcset() {
  mkdir -p "$T/webcset"
  python3 -I "$ROOT/tools/descrec.py" drivers "$ROOT/coreapp/gateware/shared.toml" "$T/webcset" --maps "$ROOT/app/sdkpkg/maps" > /dev/null || return 1
  python3 -I "$ROOT/tools/descrec.py" basetab "$ROOT/coreapp/gateware/shared.toml" "$T/webcset" > /dev/null || return 1
  python3 -I "$ROOT/tools/descrec.py" compile "$ROOT/tests/coreapp/golden/vc20/desc.toml" "$T/webcset/vc20.rec" > /dev/null || return 1
  c++ -std=gnu++11 -Wall -Wno-unused-function -I"$T/webcset" -I"$ROOT/host-app/software/io/c64" -I"$H" -I"$HB" -I"$ROOT/app/edit" -I"$ROOT/app/video" -I"$ROOT/uicore" -o "$T/test_webcset" \
    "$ROOT/tests/hostapp/test_webcset.cc" "$H/host_core_webcset.cc" "$H/host_core_setov.cc" "$HB/descrec.cc" "$HB/overlay.cc" "$HB/cfgfile.cc" "$HB/svcjson.cc" 2>&1
  "$T/test_webcset" "$T/webcset/vc20.rec"
  return 0
}
cc_block test_webcset t_test_webcset

# T192 D21: the host's API from its declaration against a fake model with the real service (uicore) underneath: every page / item / action has an id and an
# intent that reaches the model, the destructive ones ask first, flows are questions and jobs, text entry, the token. No negative control: not a flash or
# persistence operation (T174 D5.4).
t_test_hostapi() {
  c++ -std=gnu++11 -Wall -Wextra -Wno-unused-parameter -g -I"$H" -I"$HB" -I"$ROOT/app/edit" -I"$ROOT/app/video" -I"$ROOT/uicore" -I"$ROOT/host-app/software/io/c64" -o "$T/test_hostapi" \
    "$ROOT/tests/hostapp/test_hostapi.cc" "$ROOT/tests/hostapp/hostcore_stubs.cc" "$ROOT/tests/hostapp/hostops_stubs.cc" "$ROOT/tests/hostapp/opsglue_stub.cc" "$H/host_core.cc" "$H/host_core_nd.cc" "$H/menulist.cc" "$H/host_core_txp.cc" "$H/txp.cc" "$H/startcheck.cc" "$HB/cor.cc" "$H/cfw.cc" "$HB/handover.cc" "$HB/bootcfg.cc" "$T/sha256.o" "$H/hostdecl.cc" "$H/hostdomain.cc" "$H/webapi.cc" "$H/webfsops.cc" "$HB/webfile.cc" "$HB/fileops.cc" "$HB/httpreq.cc" "$HB/svcjson.cc" "$HB/svc.cc" "$HB/ops.cc" "$ROOT/uicore/uic_json.cc" "$ROOT/uicore/uic_sha.cc" "$ROOT/uicore/uic_svc.cc" "$ROOT/uicore/uic_net.cc" 2>&1
  "$T/test_hostapi"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_hostapi t_test_hostapi

# T192.1 Q5: the socket loop itself (coreapp/src/nettransport.cc, both apps run it) against a shim of FreeRTOS and lwIP: the client path in pieces, the 503 and
# the slots, the WebSocket loop, the shared response buffer, memory that is not there
t_test_nettransport() {
  c++ -std=gnu++14 -Wall -Wno-unused-function -pthread -I"$ROOT/tests/hostapp/netshim" -I"$ROOT/coreapp/src" -DNET_ALLOC=net_test_alloc -o "$T/test_nettransport" \
    "$ROOT/tests/hostapp/test_nettransport.cc" "$ROOT/coreapp/src/nettransport.cc" "$ROOT/coreapp/src/httpreq.cc" "$ROOT/coreapp/src/wsproto.cc" 2>&1
  timeout 120 "$T/test_nettransport"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_nettransport t_test_nettransport

# T360 B/1: the page's file transfer (webfile.cc) through the real HTTP reader over a RAM disk; the controls (flash and persistence: what an upload may leave on a medium) follow the mutant helper below
t_test_webfile() {
  c++ -std=gnu++11 -Wall -Wno-unused-function -I"$H" -I"$HB" -o "$T/test_webfile" "$ROOT/tests/hostapp/test_webfile.cc" "$HB/webfile.cc" "$H/webapi.cc" "$HB/httpreq.cc" "$HB/svcjson.cc" 2>&1
  "$T/test_webfile"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_webfile t_test_webfile

# T360 B/2: the page's file operations (webfsops.cc) over a RAM disk
t_test_webfsops() {
  c++ -std=gnu++11 -Wall -Wno-unused-function -I"$ROOT/tests/hostapp" -I"$H" -I"$HB" -o "$T/test_webfsops" "$ROOT/tests/hostapp/test_webfsops.cc" "$H/webfsops.cc" "$HB/webfile.cc" "$H/webapi.cc" "$HB/fileops.cc" "$T/sha256.o" "$HB/httpreq.cc" "$HB/svcjson.cc" 2>&1
  "$T/test_webfsops"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_webfsops t_test_webfsops

# T360 (review of 2026-12-26): the settings file that neither a failed read nor a power cut loses
t_test_cfgswap() {
  c++ -std=gnu++11 -Wall -Wno-unused-function -I"$ROOT/tests/hostapp" -I"$H" -I"$HB" -o "$T/test_cfgswap" "$ROOT/tests/hostapp/test_cfgswap.cc" 2>&1
  "$T/test_cfgswap"
}
cc_block test_cfgswap t_test_cfgswap

# T360 D17: a new access key never destroys the old one before it is safe
t_test_keyfile() {
  c++ -std=gnu++11 -Wall -Wno-unused-function -I"$ROOT/tests/hostapp" -I"$H" -I"$HB" -I"$ROOT/uicore" -o "$T/test_keyfile" "$ROOT/tests/hostapp/test_keyfile.cc" 2>&1
  "$T/test_keyfile"
}
cc_block test_keyfile t_test_keyfile
# ... and the way before it, the old file removed first, must be seen
c_keyfile_old_first() {
  mkdir -p "$T/kf"
  sed -e 's|^    void \*h = fo->open_write(fresh);|    fo->remove(path);\n&|' "$H/keyfile.h" > "$T/kf/keyfile.h"
  cmp -s "$T/kf/keyfile.h" "$H/keyfile.h" && { echo "CONTROL keyfile_old_first: the sed changed nothing" >&2; exit 1; }
  c++ -std=gnu++11 -w -I"$T/kf" -I"$ROOT/tests/hostapp" -I"$H" -I"$HB" -I"$ROOT/uicore" -o "$T/kf/t" "$ROOT/tests/hostapp/test_keyfile.cc" 2>&1
  "$T/kf/t" > "$T/kf/log" 2>&1 && { echo "CONTROL keyfile_old_first: the test PASSED against the mutant" >&2; exit 1; }
  grep -q '^FAIL' "$T/kf/log" || { echo "CONTROL keyfile_old_first: no red check" >&2; exit 1; }
  echo "control keyfile_old_first: fails as it must ($(grep -c '^FAIL' "$T/kf/log") check(s) red)"
}
cc_no_controls || CC_KIND=control cc_block keyfile_old_first c_keyfile_old_first

# T360: one page of a folder in constant memory (hostpage.h): 6000 entries, every one once, in order
t_test_hostpage() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_hostpage" "$ROOT/tests/hostapp/test_hostpage.cc" 2>&1
  "$T/test_hostpage"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_hostpage t_test_hostpage

# T101 S3: the list window and the browser's file-name test (S1, the scan, is gone: T101 S10)
t_test_discover() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_discover" "$ROOT/tests/hostapp/test_discover.cc" "$H/discover.cc" 2>&1
  "$T/test_discover"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_discover t_test_discover
# T101 S10: the start reads (a) the directory entry and (b) the package header of each entry - no part, no listing; adding does the
# full check once. The stub file system counts stats, opens, listings and bytes.
SC_SRC=("$H/startcheck.cc" "$HB/cor.cc" "$HB/bootcfg.cc" "$T/sha256.o")
t_test_startcheck() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_startcheck" "$ROOT/tests/hostapp/test_startcheck.cc" "${SC_SRC[@]}" 2>&1
  "$T/test_startcheck" "$T/good.cor" "$T/large.cor"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_startcheck t_test_startcheck
# the host app no longer searches: no scan, no discovery of bundles anywhere in the app's own sources
if grep -nE "scan_found|discover_cors|FoundCor|found_filter|add_found" "$H"/*.cc "$H"/*.h; then
  echo "T101 S10: the host app still searches for bundles" >&2; exit 1
fi
echo "host app: no scan_found / discover_cors left"
# T115 S1, S2: the .cfw reader, the DDR2 address map and the IPROG bytes, on vectors of the two layouts measured on the board
t_test_cfw() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_cfw" "$ROOT/tests/hostapp/test_cfw.cc" "$H/cfw.cc" "$HB/cor.cc" "$HB/handover.cc" "$T/sha256.o" 2>&1
  "$T/test_cfw"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_cfw t_test_cfw
# T115 §7: the large .cor (a full bitstream in a package) read through the same parser: offsets, map, IDCODE, hashes on adding, refusals
LARGEARGS=("$T/large.cor" "$T/lbit.bin" "$T/lapp.bin" "$T/licon.bin" "$T/large_gbl4.cor" "$T/large100t.cor" "$T/large_idm.cor" "$T/large_mapm.cor" "$T/dfx2.cor" "$T/large_bit100.cor")
t_test_corlarge() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_corlarge" "$ROOT/tests/hostapp/test_corlarge.cc" "$H/cfw.cc" "$HB/cor.cc" "$HB/handover.cc" "$T/sha256.o" 2>&1
  "$T/test_corlarge" "${LARGEARGS[@]}"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_corlarge t_test_corlarge
# a part read from the medium is checked before it is written/used: a flipped bit on the first read is re-read (board 2026-10-28)
t_test_srcverify() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_srcverify" "$ROOT/tests/hostapp/test_srcverify.cc" "$H/srcverify.cc" "$T/sha256.o" 2>&1
  "$T/test_srcverify"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_srcverify t_test_srcverify
# the stamp text of the flash file carries a version (cor4/cor4o/cfw4, T297): a stamp of the old format never matches (board 2026-10-28); the application line; the order of the staging read from legacy.cc
t_test_legacystamp() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_legacystamp" "$ROOT/tests/hostapp/test_legacystamp.cc" "$H/legacyhave.cc" "$H/corerec.cc" "$H/cfw.cc" "$HB/cor.cc" "$HB/handover.cc" "$T/sha256.o" 2>&1
  "$T/test_legacystamp" "$H/legacy.cc" "$H/host_core.cc"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_legacystamp t_test_legacystamp
# T356 S1: the one bar of a core's copy over the calls legacy_stage makes: never falls, 0 to 100, the bytes read plus the bytes written
t_test_legacybar() {
  c++ -std=gnu++11 -Wall -I"$H" -o "$T/test_legacybar" "$ROOT/tests/hostapp/test_legacybar.cc" 2>&1
  "$T/test_legacybar"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_legacybar t_test_legacybar
# T297 S2/S5: the decision "the core is in the flash" over a fake flash drive (stamp, lengths, one run, CRC of both files), and the negative control of the flash operation
t_test_legacyhave() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_legacyhave" "$ROOT/tests/hostapp/test_legacyhave.cc" "$H/legacyhave.cc" "$H/corerec.cc" "$H/fatwalk.cc" "$H/cfw.cc" "$HB/cor.cc" "$HB/handover.cc" "$T/sha256.o" 2>&1
  "$T/test_legacyhave"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_legacyhave t_test_legacyhave
# T297 S6: the start panel is drawn at most twice a second, a held-back step is not lost, the urgent draws are never held back (drawgate.h); the wiring is read from hostui.cc
t_test_hostui_start() {
  c++ -std=gnu++11 -Wall -I"$H" -o "$T/test_hostui_start" "$ROOT/tests/hostapp/test_hostui_start.cc" 2>&1
  "$T/test_hostui_start" "$H/hostui.cc"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_hostui_start t_test_hostui_start
# T139: SD data CRC16 is checked, a damaged block is read again (sd_card.cc / sdio.cc built unchanged against a fake card).
SDI="-I$HS/filesystem -I$HS/system -I$HS/io/sd_card -I$ROOT/tests/hostapp"
t_sdcrc() {
  for v in sdcrc; do
    X=""
    for f in io/sd_card/sd_card.cc io/sd_card/sdio.cc filesystem/blockdev.cc; do
      c++ -std=gnu++11 -w $SDI $X -include "$ROOT/tests/hostapp/sdio_fake.h" -c "$HS/$f" -o "$T/${v}_$(basename "$f").o"
    done
    c++ -std=gnu++11 -Wall $SDI $X -c "$ROOT/tests/hostapp/test_sdcrc.cc" -o "$T/${v}_t.o"
    c++ -o "$T/test_$v" "$T/${v}_"*.o
  done
  "$T/test_sdcrc" "$T/sdcrc.log"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block sdcrc t_sdcrc
# T149 D5: the SD speed follows the gateware. sdio.cc built against fake registers: control register bit 7 (SDIO_CAP_IOB) set -> the fast divider,
# clear -> the safe one, the divider is written to SDIO_SPEED; sd_card.cc passes 3 (12.5 MHz) and 1 (25 MHz) and uses nothing else.
t_sdspeed() {
  for v in sdspeed; do
    X=""
    c++ -std=gnu++11 -w $SDI $X -include "$ROOT/tests/hostapp/sdio_fake.h" -c "$HS/io/sd_card/sdio.cc" -o "$T/${v}_sdio.o"
    c++ -std=gnu++11 -Wall $SDI -c "$ROOT/tests/hostapp/test_sdspeed.cc" -o "$T/${v}_t.o"
    c++ -o "$T/test_$v" "$T/${v}_sdio.o" "$T/${v}_t.o"
  done
  "$T/test_sdspeed"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block sdspeed t_sdspeed
# T322: multi-block SD reads and writes. The real sd_card.cc and sdio.cc against the fake card of sdcard_fake.h (slow cards, refused CMD18 / CMD25 / ACMD23, a wrong CRC,
# a drop-out, a card that stays busy, a stop that is not answered, SSn held, critical sections of one block, the counters). The driver is built with the shim
# tests/hostapp/sdcrit/itu.h (counts the SPI bytes inside each critical section) and the fake clock. The writing side is persistence (the data of the
# user's files), so each decision of it is taken out once below and the test has to go red.
SDM_INC="-I$ROOT/tests/hostapp/sdcrit -I$HS/filesystem -I$HS/system -I$HS/io/sd_card -I$ROOT/tests/hostapp"
SDM_FORCE="-include $ROOT/tests/hostapp/sdio_fake.h -include $ROOT/tests/hostapp/sdfake_clock.h"
_sdm_build() {   # dir, then optionally: the file under io/sd_card/ to replace and the replacement's path
  local d="$1" rf="${2:-}" rp="${3:-}" f src srcs="io/sd_card/sd_card.cc io/sd_card/sdio.cc filesystem/blockdev.cc" mg=""
  [ "${SDM_TEST:-}" = test_sdmgr ] && { srcs="$srcs io/sd_card/sdcard_manager.cc"; mg="-I$ROOT/tests/hostapp/sdmgr"; }   # the card manager against stubs of the RTOS and the file manager
  mkdir -p "$d"
  for f in $srcs; do
    src="$HS/$f"; [ -n "$rf" ] && [ "$f" = "io/sd_card/$rf" ] && src="$rp"
    # shellcheck disable=SC2086
    c++ -std=gnu++11 -w -O1 -DCLOCK_FREQ=100000000 $mg $SDM_INC $SDM_FORCE -c "$src" -o "$d/$(basename "$f").o"   # CLOCK_FREQ as the board's: 12.5 MHz (25 MHz on a control register that says so)
  done
  # shellcheck disable=SC2086
  c++ -std=gnu++11 -Wall -O1 -DSD_FAKE_ENGINE="${SDM_ENGINE:-0}" $mg $SDM_INC -c "$ROOT/tests/hostapp/${SDM_TEST:-test_sdmulti}.cc" -o "$d/test.o"   # SDM_ENGINE 1: the fake card sits behind the streaming block (T322 D3), 0: old hardware
  c++ -o "$d/test_sdmulti" "$d"/*.o
}
t_sdmulti() {
  _sdm_build "$T/sdm"
  "$T/sdm/test_sdmulti" "$T/sdm/driver.log"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block sdmulti t_sdmulti
# T322 review: 100000 calls of read and write with random length, alignment and position, random faults of every kind of the fake card, a reference copy of the card beside it
# and guards around the buffers (tests/hostapp/test_sdrandom.cc); the numbers of the run are in the log of the unit.
t_sdrandom() {
  SDM_TEST=test_sdrandom _sdm_build "$T/sdr"
  "$T/sdr/test_sdmulti" 100000 1 "$T/sdr/driver.log" | tee "$T/sdr/result.txt"
  # T322 D3: on old hardware the driver makes the register accesses of the driver before the streaming block, except the repeat of a one-sector read after a missing start token or an
  # error token (read_single, found by the co-simulation soak): the driver of commit dcc8553b3 made 8024721456 accesses, hash 2a52752e1606d0c8, with this fake (its (void)SDIO_DATA
  # reads are clocked since 2026-12-23; the old hardware path has none), and this driver with the repeat switched off (control sdm_single_read_no_retry) makes the same; with the repeat
  # 8210677703 accesses, hash 64e4a0c5edb62ff0. Nothing at the offsets above 0x0F but the one read of 0x1C.
  grep -q 'register trace: 8210677703 accesses, hash 64e4a0c5edb62ff0, capability reads [01], accesses to other new offsets 0$' "$T/sdr/result.txt" \
    || { echo "sdrandom: the register accesses of the driver on old hardware are not those of the driver before T322 D3" >&2; exit 1; }
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block sdrandom t_sdrandom
# T322 D3: the same two units with the streaming block behind the fake card (the capability read finds it, the sample point is searched, reads and writes go through the engine
# model of tests/hostapp/sdcard_fake.h, which follows host/sd_stream.vhd); the old hardware is the two units above, unchanged.
t_sdmulti_eng() {
  SDM_ENGINE=1 _sdm_build "$T/sdme"
  "$T/sdme/test_sdmulti" "$T/sdme/driver.log"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block sdmulti_eng t_sdmulti_eng
t_sdrandom_eng() {
  SDM_ENGINE=1 SDM_TEST=test_sdrandom _sdm_build "$T/sdre"
  "$T/sdre/test_sdmulti" 100000 1 "$T/sdre/driver.log"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block sdrandom_eng t_sdrandom_eng
# T322 review 2: the card manager (a card the driver gave up is started again, the observers are told once, a lost lock is no error of the card) and Partition (sector + count)
t_sdmgr() {
  SDM_TEST=test_sdmgr _sdm_build "$T/sdg"
  "$T/sdg/test_sdmulti" "$T/sdg/driver.log"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block sdmgr t_sdmgr
_part_build() {   # dir, then optionally the replacement of partition.cc
  local d="$1" src="${2:-$HS/filesystem/partition.cc}"
  mkdir -p "$d"
  local inc="-I$ROOT/tests/hostapp/partstub -I$HS/filesystem -I$HS/system -I$HS/components -I$HS/filemanager -I$HS/infra -I$HS/api"
  # shellcheck disable=SC2086
  c++ -std=gnu++11 -w -DU64=2 -DRUNS_ON_PC $inc -c "$src" -o "$d/partition.o"
  # shellcheck disable=SC2086
  c++ -std=gnu++11 -w $inc -c "$HS/filesystem/blockdev.cc" -o "$d/blockdev.o"
  # shellcheck disable=SC2086
  c++ -std=gnu++11 -Wall -DU64=2 -DRUNS_ON_PC $inc -c "$ROOT/tests/hostapp/test_partspan.cc" -o "$d/test.o"
  c++ -o "$d/test_partspan" "$d"/*.o
}
t_partspan() {
  _part_build "$T/psp"
  "$T/psp/test_partspan"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block partspan t_partspan
_sdm_control() {   # name, file under io/sd_card/, perl substitution (perl -0pe)
  local name="$1" rf="$2" expr="$3" d="$T/sdm_$1"
  mkdir -p "$d"
  perl -0pe "$expr" "$HS/io/sd_card/$rf" > "$d/mut_$rf"
  cmp -s "$d/mut_$rf" "$HS/io/sd_card/$rf" && { echo "CONTROL $name: the substitution changed nothing" >&2; exit 1; }
  _sdm_build "$d" "$rf" "$d/mut_$rf"
  if "$d/test_sdmulti" "$d/driver.log" > "$d/log" 2>&1; then
    echo "CONTROL $name: the test PASSED against the mutant" >&2; exit 1
  fi
  grep -q '^FAIL' "$d/log" || { echo "CONTROL $name: no red check" >&2; exit 1; }
  echo "control $name: fails as it must ($(grep -c '^FAIL' "$d/log") check(s) red)"
}
sdm_control() { CC_KIND=control cc_block "$1" _sdm_control -- "$@"; }
sdm_control sdm_resp_ignored_multi sd_card.cc 's/if \(dresp != SDIO_RESP_ACCEPTED\) \{/if (0) {/'
sdm_control sdm_resp_ignored_single sd_card.cc 's/if \(dresp == SDIO_RESP_ACCEPTED\)/if (1)/'
sdm_control sdm_block_lost sd_card.cc 's/dresp = sdio_write_data\(buf \+ SD_SECTOR_SIZE \* i, 0xFC, write_crc\);/dresp = (i == 7) ? SDIO_RESP_ACCEPTED : sdio_write_data(buf + SD_SECTOR_SIZE * i, 0xFC, write_crc);/'
sdm_control sdm_busy_between_blocks sd_card.cc 's/(\t\tif \()!sdio_wait_ready\(SD_BUSY_MS\)(\) \{\r?\n\t\t\tres = sdio_card_gone\(\) \? M_NOMEDIA : M_BUSY;)/$1 0 $2/'
sdm_control sdm_busy_after_block sd_card.cc 's/bool ready = sdio_wait_ready\(SD_BUSY_MS\); \/\*/bool ready = true; \/*/'
sdm_control sdm_sync_no_wait sd_card.cc 's/if \(!settle\(true\)\) \{( \/\* waits SD_BUSY_MS)/if (0) {$1/'
sdm_control sdm_ss_not_held sdio.cc 's/SDIO_CTRL = hold \? SPI_FORCE_SS : 0;/SDIO_CTRL = 0;/'
sdm_control sdm_stop_missing sd_card.cc 's/if \(res != M_NOMEDIA\) \{(\r?\n\t\tuint8_t st = stop_card)/if (0) {$1/'
sdm_control sdm_crc_ignored_multi sd_card.cc 's/\t\tif \(r\) \{(\r?\n\t\t\tres = M_CRC;)/\t\tif (0) {$1/'
# the review of the multi-block driver (1: a failure after a full write went on to write one sector beyond the range; 2: a card that was slow was reset;
# 4: the stuff byte of CMD12; 5: the write CRC; ACMD23 is gone). Each mutation puts one of the old behaviours back, the test has to go red.
sdm_control sdm_full_write_then_fail sd_card.cc 's/return M_BUSY; \/\* every block was accepted/*done = sectors; return M_BUSY; \/* every block was accepted/; s/ \|\| \(st != M_OK && done == sectors\)//; s/if \(st == M_BUSY\) \{ \/\* the card does not leave busy/if (0) { \/* x/; s/bool ok = \(call_count > 0\)/bool ok = 1 || (call_count > 0)/'
sdm_control sdm_full_write_gate_only sd_card.cc 's/return M_BUSY; \/\* every block was accepted/*done = sectors; return M_BUSY; \/* every block was accepted/; s/ \|\| \(st != M_OK && done == sectors\)//; s/if \(st == M_BUSY\) \{ \/\* the card does not leave busy/if (0) { \/* x/'
sdm_control sdm_gate_off sd_card.cc 's/bool ok = \(call_count > 0\)/bool ok = 1 || (call_count > 0)/'
sdm_control sdm_acmd_count_signed sd_card.cc 's/\*done = \(n < \(uint32_t\)i\) \? \(int\)n : i;/*done = ((int)n < i) ? (int)n : i;/'
sdm_control sdm_status_ignored sd_card.cc 's/if \(r1 != 0 \|\| r2 != 0\) \{/if (0) {/'
sdm_control sdm_reset_busy_card sd_card.cc 's/\*done = i; \/\* the blocks before i were each followed by a ready line \*\//*done = i; sdio_hold_ss(false); init_card(); \/**\//'
sdm_control sdm_busy_by_polls sdio.cc 's/n % SD_TIMER_EVERY == 0 && sd_expired\(t0, ms\)/n > 600000/g'
sdm_control sdm_no_wait_before_call sd_card.cc 's/(call_first = address; call_count = sectors;\r?\n\teng_call_off = false;[^\n]*\r?\n\t)if \(!settle\(true\)\) \{(\r?\n\t\tcall_count = 0;\r?\n\t\treturn RES_NOTRDY;\r?\n\t\})/$1if (0) {$2/'
sdm_control sdm_stuff_not_skipped sdio.cc 's/\s*uint8_t stuff = SDIO_DATA;\s*\(void\)stuff;/ \/\/ no stuff byte/'
sdm_control sdm_crc_default_off sd_card.cc 's/write_crc_want = true;/write_crc_want = false;/'
sdm_control sdm_crc_hw_unchecked sdio.cc 's/if\(\(uint8_t\)SDIO_CRC != want\[k\]\)/if(0)/'
# the second review (CMD12 not carried out, a command refused with a CRC error, a card left in a transfer, the CRC probe, the size above 32 GB, CTRL_SYNC, the budget of aborts)
sdm_control sdm_stop_refused_ignored sdio.cc 's/if\(r1 & 0x08\)(\r?\n\s+)return SDIO_ERR_REFUSED;/if(0)$1return SDIO_ERR_REFUSED;/; s/(for\(int i=0; i<4; i\+\+\) \{\r?\n\s+if\(SDIO_DATA != 0xFF\)\r?\n\s+return )SDIO_ERR_REFUSED;/$1r1;/'
sdm_control sdm_illegal_idle_refused sdio.cc 's/(\s+)return r1;(\r?\n    \}\r?\n    if\(!sdio_wait_ready\(busy_ms\)\))/$1return SDIO_ERR_REFUSED;$2/'
sdm_control sdm_cmd_no_retry sd_card.cc 's/if \(r1 == 0xFF \|\| \(r1 & 0x80\) \|\| !\(r1 & 0x08\) \|\| tries >= SD_CMD_RETRIES\)/if (1)/'
sdm_control sdm_stop_no_resend sd_card.cc 's/if \(st == SDIO_ERR_NORESP \|\| st == SDIO_ERR_STRAY \|\| st == SDIO_ERR_REFUSED\) \{/if (0) {/'
sdm_control sdm_leftover_open sd_card.cc 's/\tif \(!abort_leftover\(\)\) \{/\tif (0) {/'
sdm_control sdm_leftover_no_token sd_card.cc 's/\tSDIO_DATA = 0xFD; \/\* the stop token, for a card/\t\/\/ no stop token; \/* for a card/'
sdm_control sdm_leftover_busy_cmd sd_card.cc 's/\tif \(SDIO_DATA == 0x00\)\r?\n\t\tsdio_wait_ready\(SD_BUSY_MS\);/\t\/\/ no wait/'
sdm_control sdm_no_crc_probe sd_card.cc 's/if \(!probe_crc\(\)\) \{/if (0) {/'
sdm_control sdm_size_cut_to_bits sd_card.cc 's/uint32_t c_size; \/\* 22 bits/uint16_t c_size; \/* 22 bits/'
sdm_control sdm_size_busy_ignored sd_card.cc 's/if \(!settle\(true\)\) \{ \/\* a card that is still busy from before is sent no command \(CMD9/if (0) { \/* (CMD9/'
sdm_control sdm_sync_dead_ok sd_card.cc 's/if \(!\(sdio_sense\(\) & SD_CARD_DETECT\) \|\| dead\)/if (0)/'
sdm_control sdm_no_abort_budget sd_card.cc 's/if \(SD_CLOCK_MS\(\) - t0 >= SD_ABORT_BUDGET_MS\)/if (0)/g'
sdm_control sdm_open_read_forgotten sd_card.cc 's/open_read = \(st == SDIO_ERR_STRAY\);/open_read = false;/'
_sdmgr_control() {   # name, file under io/sd_card/, perl substitution: the same against the manager's test
  SDM_TEST=test_sdmgr _sdm_control "$@"
}
sdmg_control() { CC_KIND=control cc_block "$1" _sdmgr_control -- "$@"; }
sdmg_control sdm_mgr_dead_stays sdcard_manager.cc 's/\} else if\(sd_card->is_dead\(\)\) \{/} else if(0) {/'
sdmg_control sdm_mgr_no_retry sdcard_manager.cc 's/\} else if\(now_ms\(\) - err_ms >= SD_RETRY_MS\) \{/} else if(0) {/'
sdmg_control sdm_mgr_lock_is_error sdcard_manager.cc 's/if\(ist & SD_STA_LOCKED\)/if(0)/g'
sdmg_control sdm_mgr_lock_not_flagged sd_card.cc 's/return STA_NOINIT \| SD_STA_LOCKED;/return STA_NOINIT;/'
sdmg_control sdm_mgr_retry_tells sdcard_manager.cc 's/if\(!err_told\) \{/if(1) {/'
_part_control() {   # name, perl substitution on partition.cc
  local name="$1" expr="$2" d="$T/sdm_$1"
  mkdir -p "$d"
  perl -0pe "$expr" "$HS/filesystem/partition.cc" > "$d/mut_partition.cc"
  cmp -s "$d/mut_partition.cc" "$HS/filesystem/partition.cc" && { echo "CONTROL $name: the substitution changed nothing" >&2; exit 1; }
  _part_build "$d" "$d/mut_partition.cc"
  if "$d/test_partspan" > "$d/log" 2>&1; then
    echo "CONTROL $name: the test PASSED against the mutant" >&2; exit 1
  fi
  grep -q '^FAIL' "$d/log" || { echo "CONTROL $name: no red check" >&2; exit 1; }
  echo "control $name: fails as it must ($(grep -c '^FAIL' "$d/log") check(s) red)"
}
sdp_control() { CC_KIND=control cc_block "$1" _part_control -- "$@"; }
sdp_control sdm_part_count_unbounded 's/return end <= \(uint64_t\)length && \(uint64_t\)start \+ end <= 0x100000000ull;/return true;/'
sdp_control sdm_part_wrap_allowed 's/ && \(uint64_t\)start \+ end <= 0x100000000ull;/;/'
sdp_control sdm_part_old_check 's/static bool span_ok\(uint32_t start, uint32_t length, uint32_t sector, int count\)\r?\n\{/static bool span_ok(uint32_t start, uint32_t length, uint32_t sector, int count)\n{ return sector < length;/'
# T322 D3: the streaming block. Each rule of the driver that protects data or the card, taken out once (engine controls run with the card behind the streaming block; the capability one on old hardware).
_sdme_control() { SDM_ENGINE=1 _sdm_control "$@"; }
sdme_control() { CC_KIND=control cc_block "$1" _sdme_control -- "$@"; }
sdm_control sdm_eng_no_cap_check sdio.cc 's/if\(SDIO_REG8\(SDIO_E_CAP\) != SDIO_CAP_ID\)(\r?\n\s+)return false;/if(0)$1return false;/'
sdme_control sdm_eng_crc_block_counted sd_card.cc 's/i \+= en\.good;/i += en.good + (en.fault == SDIO_F_CRC);/'
sdme_control sdm_eng_resp_block_counted sd_card.cc 's/(i \+= en\.good;)(.*?)(i \+= en\.good;)/$1$2i += en.good + (en.fault == SDIO_F_RESP);/s'
sdme_control sdm_eng_bounce_not_copied sd_card.cc 's/\t\t\tmemcpy\(buf, sd_bounce, \(size_t\)e->good \* SD_SECTOR_SIZE\);/\t\t\t;/'
sdme_control sdm_eng_pick_edge sd_card.cc 's/best = \(a \+ b \+ 1\) \/ 2;/best = a;/'
sdme_control sdm_eng_probe_unchecked sd_card.cc 's/ok = \(e\.fault == 0 && e\.good == 1\);/ok = true;/'
sdme_control sdm_eng_no_stepdown sd_card.cc 's/eng_stepdown_due = true; \/\* the sample point is marginal/eng_stepdown_due = false; \/* the sample point is marginal/'
sdme_control sdm_eng_block_not_filled sd_card.cc 's/\t\t\t\t\tif \(en\.fault != SDIO_F_NONE\)\r?\n\t\t\t\t\t\teng_fill_block\(\);/\t\t\t\t\tif (0)\n\t\t\t\t\t\teng_fill_block();/'
sdme_control sdm_eng_busy_after_resp_skipped sd_card.cc 's/(case SDIO_F_RESP: \/\* the card refused block i[^\n]*\r?\n\t\t\t\t\tif \()!sdio_wait_ready\(SD_BUSY_MS\)\)/$1 0)/'
sdm_control sdm_single_read_no_retry sd_card.cc 's/rd_data_stage && tries == 0/0/'
sdme_control sdme_single_read_no_retry sd_card.cc 's/rd_data_stage && tries == 0/0/'
sdm_control sdm_crit_whole_transfer sd_card.cc 's/(\tsd_stats\.multi_reads\+\+;\r?\n)/$1\tENTER_SAFE_SECTION\n/; s/(\t\*done = i;\r?\n)/$1\tLEAVE_SAFE_SECTION\n/'
grep -q 'RW_SPEED      3' "$HS/io/sd_card/sd_card.cc" && grep -q 'RW_SPEED_IOB  1' "$HS/io/sd_card/sd_card.cc" \
  && grep -q 'sdio_set_rw_speed(RW_SPEED, RW_SPEED_IOB)' "$HS/io/sd_card/sd_card.cc" && ! grep -q 'rw_speed = sdio_set_speed(RW_SPEED' "$HS/io/sd_card/sd_card.cc" \
  || { echo "sd_card.cc: the read/write speed is not 3 (safe) / 1 (IOB gateware) through sdio_set_rw_speed" >&2; exit 1; }
# T358: a stamp that does not match is no longer a file to remove: the record (corerec.h) is destroyed first in every copy (corecopy.cc cc_begin, benched in test_flashhealth.cc t358 with its controls)
# T115 S3: the FAT12/16 chain walker over fake volumes (the flash drive's measured geometry among them)
t_test_fatwalk() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_fatwalk" "$ROOT/tests/hostapp/test_fatwalk.cc" "$H/fatwalk.cc" 2>&1
  "$T/test_fatwalk"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_fatwalk t_test_fatwalk
# T115 D2 flash file: the real FatFS over a RAM disk - a plain write over scattered free clusters is NOT one run, f_expand makes it one,
# and no free run gives FR_DENIED with the text that names the size. Control: the same test without the reservation must go red.
FFS="$ROOT/vendor/gideon/software/chan_fat/ff14/source"
t_test_fatexpand() {
  if [ -f "$FFS/ff.c" ]; then
    mkdir -p "$T/ffc" "$T/stub"
    # the base's ffconf.h (coreapp/ffconf: the application's with f_expand on, D11.7; stub RTOS headers: the original includes them)
    : > "$T/stub/FreeRTOS.h"; : > "$T/stub/semphr.h"
    printf '#include "ffconf.h"\n#if FF_USE_EXPAND != 1\n#error the base ffconf.h does not enable f_expand\n#endif\n' > "$T/ffcheck.c"
    cc -fsyntax-only -I"$ROOT/coreapp/ffconf" -I"$T/stub" "$T/ffcheck.c"
    printf '#include "ffconf.h"\n#if FF_USE_EXPAND != 0\n#error the application ffconf.h is not the 0 this test expects\n#endif\n' > "$T/ffcheck0.c"
    cc -fsyntax-only -I"$ROOT/vendor/gideon/software/chan_fat/full" -I"$T/stub" "$T/ffcheck0.c"
    sed -E -e "s/^(#define FF_USE_EXPAND)[[:space:]]+0/\1 1/" -e "s/^(#define FF_MAX_SS)[[:space:]]+4096/\1 512/" "$ROOT/vendor/gideon/software/chan_fat/pc/ffconf.h" > "$T/ffc/ffconf.h"
    grep -q '^#define FF_USE_EXPAND 1' "$T/ffc/ffconf.h" || { echo "fatexpand: the test ffconf.h did not get f_expand" >&2; exit 1; }
    for c in ff ffunicode ffsystem; do
      cc -w -I"$T/ffc" -I"$FFS" -I"$ROOT/vendor/gideon/software/filesystem" -c -o "$T/ffc/$c.o" "$FFS/$c.c"
    done
    c++ -std=gnu++11 -Wall -I"$T/ffc" -I"$H" -I"$HB" -I"$FFS" -I"$ROOT/vendor/gideon/software/filesystem" -o "$T/test_fatexpand" \
      "$ROOT/tests/hostapp/test_fatexpand.cc" "$H/fatwalk.cc" "$T/ffc/ff.o" "$T/ffc/ffunicode.o" "$T/ffc/ffsystem.o" 2>&1
    "$T/test_fatexpand"
    if "$T/test_fatexpand" 0 > "$T/fatexpand_bad.log" 2>&1; then
      echo "CONTROL fatexpand_noreserve: the test PASSED without the reservation" >&2; exit 1
    fi
    grep -q '^FAIL' "$T/fatexpand_bad.log" || { echo "CONTROL fatexpand_noreserve: no red check" >&2; exit 1; }
    echo "control fatexpand_noreserve: fails as it must ($(grep -c '^FAIL' "$T/fatexpand_bad.log") check(s) red)"
  else
    echo "SKIPPED test_fatexpand: vendor/gideon/software is missing (tools/gideon_sources.sh)"
  fi
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_fatexpand t_test_fatexpand

# #540: a folder that grows upload by upload on FAT32 and exFAT, and what one false zero read does to it; the check of the stick's answer that keeps such a read out (usb_bot.h).
t_test_fatdirgrow() {
  if [ -f "$FFS/ff.c" ]; then
    mkdir -p "$T/ffd"
    : > "$T/ffd/FreeRTOS.h"; : > "$T/ffd/semphr.h"
    sed -E -e "s/^(#define FF_FS_REENTRANT)[[:space:]]+1/\1 0/" -e "s/^(#define FF_MAX_SS)[[:space:]]+4096/\1 512/" "$ROOT/vendor/gideon/software/chan_fat/full/ffconf.h" > "$T/ffd/ffconf.h"
    for c in ff ffunicode ffsystem; do
      cc -w -O1 -I"$T/ffd" -I"$FFS" -I"$ROOT/vendor/gideon/software/filesystem" -c -o "$T/ffd/$c.o" "$FFS/$c.c"
    done
    c++ -std=gnu++11 -O1 -Wall -I"$T/ffd" -I"$FFS" -I"$ROOT/vendor/gideon/software/filesystem" -o "$T/test_fatdirgrow" \
      "$ROOT/tests/hostapp/test_fatdirgrow.cc" "$T/ffd/ff.o" "$T/ffd/ffunicode.o" "$T/ffd/ffsystem.o" 2>&1
    "$T/test_fatdirgrow"
  else
    echo "SKIPPED test_fatdirgrow: vendor/gideon/software is missing (tools/gideon_sources.sh)"
  fi
  c++ -std=gnu++11 -Wall -I"$ROOT/host-app/software/io/usb" -o "$T/test_usbbot" "$ROOT/tests/hostapp/test_usbbot.cc" 2>&1
  "$T/test_usbbot"
}
cc_block test_fatdirgrow t_test_fatdirgrow
# T404: the REAL usb_scsi.cc and usb_hub.cc against a stick and a hub made of code (usbfake/usbfake.h)
usbrec_build() {   # out, extra flags
  local U="$ROOT/host-app/software/io/usb" out="$1"; shift
  c++ -std=gnu++11 -w "$@" -I"$ROOT/tests/hostapp/usbfake" -I"$U" -include "$ROOT/tests/hostapp/usbfake/usbfake.h" -o "$out" "$ROOT/tests/hostapp/test_usbrecover.cc" "$U/usb_scsi.cc" "$U/usb_hub.cc" 2>&1
}
t_test_usbrecover() {
  usbrec_build "$T/test_usbrecover"
  "$T/test_usbrecover" > "$T/usbrec.log" 2>&1 || { grep -a 'FAIL\|test_usbrecover' "$T/usbrec.log"; exit 1; }
  grep -a '^test_usbrecover' "$T/usbrec.log"
}
cc_block test_usbrecover t_test_usbrecover
# S2, persistence: without the repeat a write that fails once is refused
t_usb_norepeat() { cc_no_controls && return 0
  usbrec_build "$T/usb_norepeat" -DSCSI_TRIES=1
  if "$T/usb_norepeat" s2 > "$T/usb_norepeat.log" 2>&1; then echo "CONTROL usb_norepeat: the test PASSED without the repeat" >&2; exit 1; fi
  grep -aq '^FAIL' "$T/usb_norepeat.log" || { echo "CONTROL usb_norepeat: it failed without a red check" >&2; exit 1; }
  echo "control usb_norepeat: fails as it must"
}
CC_KIND=control cc_block usb_norepeat t_usb_norepeat
# D4: a file closed after its stick was dropped writes nothing (the REAL filesystem_fat.cc over the REAL FatFs, the address sanitizer where there is one)
t_test_fatclose() {
  local V="$ROOT/vendor/gideon/software" HS="$ROOT/host-app/software" D="$T/fcl" c san=""
  [ -f "$FFS/ff.c" ] || { echo "SKIPPED test_fatclose: vendor/gideon/software is missing (tools/gideon_sources.sh)"; return 0; }
  mkdir -p "$D"; : > "$D/FreeRTOS.h"; : > "$D/semphr.h"; : > "$D/filemanager.h"
  printf '#define ENTER_SAFE_SECTION\n#define LEAVE_SAFE_SECTION\n' > "$D/itu.h"
  sed -E -e "s/^(#define FF_FS_REENTRANT)[[:space:]]+1/\1 0/" "$V/chan_fat/full/ffconf.h" > "$D/ffconf.h"
  local inc=(-I"$D" -I"$FFS" -I"$HS/filesystem" -I"$HS/components" -I"$HS/system" -I"$HS/infra" -I"$HS/filemanager")
  for c in ff ffunicode ffsystem; do cc -w -O1 "${inc[@]}" -c -o "$D/$c.o" "$FFS/$c.c"; done
  if echo 'int main(){return 0;}' | c++ -fsanitize=address -x c++ - -o "$T/asan_probe2" 2>/dev/null && "$T/asan_probe2"; then san=-fsanitize=address; fi
  local gc="-Wl,--gc-sections"; [ "$(uname)" = Darwin ] && gc="-Wl,-dead_strip"
  c++ -std=gnu++11 -w -g $san -ffunction-sections -fdata-sections $gc "${inc[@]}" -o "$T/test_fatclose" "$ROOT/tests/hostapp/test_fatclose.cc" \
    "$HS/filesystem/filesystem_fat.cc" "$HS/filesystem/file_system.cc" "$HS/filesystem/directory.cc" "$HS/filemanager/path.cc" "$HS/components/pattern.cc" "$HS/components/mystring.cc" \
    "$D/ff.o" "$D/ffunicode.o" "$D/ffsystem.o" 2>&1
  "$T/test_fatclose" > "$T/fatclose.log" 2>&1 || { grep -a 'FAIL\|test_fatclose\|ERROR' "$T/fatclose.log"; exit 1; }
  grep -a '^test_fatclose' "$T/fatclose.log"
}
cc_block test_fatclose t_test_fatclose
# T115 D7 S10: the logo of a .cfw row (built in by design name, a sidecar of exactly 2048 bytes replaces it); the header must be the logo files
kg_check python3 "$ROOT/tools/gen_cfw_icons.py" --check
ICONT="$ROOT/tests/hostapp/test_cfwicon.cc"
ICONARGS=("$ROOT/tools/core_logos/u64/icon.rgb565" "$ROOT/tools/core_logos/trx64/icon.rgb565" "$ROOT/tools/core_logos/firmware/icon.rgb565")
t_test_cfwicon() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -o "$T/test_cfwicon" "$ICONT" "$H/cfwicon.cc" 2>&1
  "$T/test_cfwicon" "${ICONARGS[@]}"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_cfwicon t_test_cfwicon
# Flash-file controls (T174 D5.4: flash and persistence only): each takes one decision out of the code under test, and the bench has to go red.
mutant() { cc_no_controls && return 0;   # name, source file, sed expression, test source, then the other sources of the bench (the arguments: MUTARGS)
  local name="$1" src="$2" expr="$3" test="$4"; shift 4
  local bad="$T/mut_$name.cc" key
  key="$(cc_key hostapp "mutant $name $src $expr $test $* ${MUTARGS[*]-}" --runargs "${MUTARGS[*]-}" -- -std=gnu++11 -w -I"$H" -I"$HB" -- "$test" "$src" "$@")"
  cc_cached "$name" "$key" && return 0
  sed -e "$expr" "$src" > "$bad"
  cmp -s "$bad" "$src" && { echo "CONTROL $name: the sed changed nothing" >&2; exit 1; }
  c++ -std=gnu++11 -w -I"$H" -I"$HB" -o "$T/mut_$name" "$test" "$bad" "$@" 2>&1
  if cc_exec "$T/rl_$name" "$T/mut_$name" ${MUTARGS[@]+"${MUTARGS[@]}"} > "$T/mut_$name.log" 2>&1; then
    echo "CONTROL $name: the test PASSED against the mutant" >&2; exit 1
  fi
  grep -q '^FAIL' "$T/mut_$name.log" || { echo "CONTROL $name: it failed without a red check" >&2; exit 1; }
  echo "control $name: fails as it must ($(grep -c '^FAIL' "$T/mut_$name.log") check(s) red)"
  cc_store "$name" "$key" "$T/rl_$name"
}
FATT="$ROOT/tests/hostapp/test_fatwalk.cc"
mutant sv_unchecked "$H/srcverify.cc" 's|bool check = j.expect_sha \|\| j.twice;|bool check = false;|' "$ROOT/tests/hostapp/test_srcverify.cc" "$T/sha256.o"
# the full check's scratch buffer has to hold the largest part, the records included (a heap overflow only the address sanitizer sees)
t_rec_scratch() {
  if echo 'int main(){return 0;}' | c++ -fsanitize=address -x c++ - -o "$T/asan_probe" 2>/dev/null && "$T/asan_probe"; then
    c++ -std=gnu++11 -w -g -fsanitize=address -I"$H" -I"$HB" -o "$T/test_correc_asan" "$ROOT/tests/hostapp/test_correc.cc" "$HB/cor.cc" "$H/startcheck.cc" "$HB/bootcfg.cc" "$T/sha256.o" 2>&1 | head
    "$T/test_correc_asan" "$T/rec" > /dev/null
  else
    echo "NOTE: no AddressSanitizer in this image: the full check's buffer was NOT checked" >&2
  fi
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block rec_scratch t_rec_scratch
MUTARGS=()
mutant fat_gap_allowed "$H/fatwalk.cc" 's|if (next != c + 1) {|if (false) {|' "$FATT"
mutant fat_odd_entry "$H/fatwalk.cc" 's|((c \& 1) ? v >> 4 : v \& 0xFFF)|(v \& 0xFFF)|' "$FATT"
mutant fat_long_chain "$H/fatwalk.cc" 's|} else if (next < eoc) {|} else if (false) {|' "$FATT"
WFT="$ROOT/tests/hostapp/test_webfile.cc"
mutant webfile_part_skipped "$HB/webfile.cc" 's|"%s%s", t.path, WEBFILE_UP_EXT|"%s%s", t.path, ""|' "$WFT" "$H/webapi.cc" "$HB/httpreq.cc" "$HB/svcjson.cc"
mutant webfile_room_unchecked "$HB/webfile.cc" 's|room < (uint64_t)len + WEBFILE_SLACK|false|' "$WFT" "$H/webapi.cc" "$HB/httpreq.cc" "$HB/svcjson.cc"
mutant webfile_host_file_open "$HB/webfile.cc" 's/if (use != WFU_READ \&\& hostown(t->path, use == WFU_AWAY)) {/if (false) {/' "$WFT" "$H/webapi.cc" "$HB/httpreq.cc" "$HB/svcjson.cc"
mutant webfile_flash_unlimited "$HB/webfile.cc" 's|in_flash(t.path) \&\& (uint64_t)len > WEBFILE_FLASH_MAX|false|' "$WFT" "$H/webapi.cc" "$HB/httpreq.cc" "$HB/svcjson.cc"
WFO="$ROOT/tests/hostapp/test_webfsops.cc"
mutant webfsops_host_file_renamed "$H/webfsops.cc" 's|why, WFU_AWAY)|why, WFU_READ)|' "$WFO" "$HB/webfile.cc" "$H/webapi.cc" "$HB/fileops.cc" "$T/sha256.o" "$HB/httpreq.cc" "$HB/svcjson.cc"
# T358 D1: the record's decision (corerec.cc over the fake drive of test_legacyhave): the places, the sampled sectors, the room, the record's CRC, an older host's stamp file
LHT="$ROOT/tests/hostapp/test_legacyhave.cc"
LHO=("$H/legacyhave.cc" "$H/fatwalk.cc" "$H/cfw.cc" "$HB/cor.cc" "$HB/handover.cc" "$T/sha256.o")
mutant lh_places_ignored "$H/corerec.cc" 's|^    if (get32(area + 8) != bit_addr \|\| get32(area + 12) != app_addr) {|    if (false) {|' "$LHT" "${LHO[@]}"
mutant lh_sample_ignored "$H/corerec.cc" 's|^    if (c != bc) {|    if (false) {|;s|^        if (c != ac) {|        if (false) {|' "$LHT" "${LHO[@]}"
mutant lh_room_ignored "$H/corerec.cc" 's|^    if (!lh_rec_fits(slot, bit_len)) {|    if (false) {|' "$LHT" "${LHO[@]}"
mutant lh_crc_ignored "$H/corerec.cc" 's|get32(area + end) != lh_crc32_update(0, area, end)|false|' "$LHT" "${LHO[@]}"
mutant lh_stm_ignored "$H/corerec.cc" 's|^    if (io.old_stamp \&\& io.old_stamp(io.ctx)) {|    if (false) {|' "$LHT" "${LHO[@]}"
# T111: the media list, the confirmation, the format over a sparse medium, the independent checker, each with its negative controls
t_fmt() { bash "$ROOT/tests/hostapp/run_fmt.sh" "$T"; }
cc_block fmt t_fmt
# T167 5.9: every page change of an overlay panel goes through TrxPage / trx_page_hide() (lint on hostui.cc)
t_pages() { bash "$ROOT/tests/hostapp/pages_lint.sh" "$H/hostui.cc"; return 0; }
cc_block pages_lint t_pages
# T101 S7: the host app names no machine
kg_check python3 "$ROOT/tests/hostapp/neutral.py" --selftest
kg_check python3 "$ROOT/tests/hostapp/neutral.py"
# T139: BlockDevice_Flash::write erases every sector of a run (fake flash with erase semantics); the control is the old single erase.
# The bench builds the class (everything above "BlockDevice *flashdisk_blk;"); the registration with the FileManager below it is board code.
FWS="$ROOT/vendor/gideon/software"
t_test_flashwrite() {
  if [ -f "$FWS/chan_fat/ff14/source/ff.c" ]; then
    mkdir -p "$T/fw"
    sed -E -e '/#include "FreeRTOS.h"/d' -e '/#include "semphr.h"/d' -e 's/^(#define FF_FS_REENTRANT)[[:space:]]+1/\1 0/' "$FWS/chan_fat/full/ffconf.h" > "$T/fw/ffconf.h"
    FWINC=(-I"$T/fw" -I"$FWS/chan_fat/ff14/source" -I"$ROOT/tests/hostapp/stubfs" -I"$ROOT/tests/hostapp" -I"$H" -I"$HB" -I"$HS/filesystem" -I"$HS/filemanager" -I"$HS/components" -I"$HS/infra" -I"$HS/system" -I"$HS/api" -I"$HS/io/flash")
    sed -E -e '/^BlockDevice \*flashdisk_blk;/,$d' -e '/#include "(filemanager|file_device|filesystem_fat|init_function|u64|c64).h"/d' "$HS/filesystem/blockdev_flash.cc" > "$T/fw/blockdev_flash_class.cc"
    grep -q 'BlockDevice_Flash::write' "$T/fw/blockdev_flash_class.cc" || { echo "test_flashwrite: the cut lost write()" >&2; exit 1; }
    c++ -std=gnu++14 -w "${FWINC[@]}" -I"$HS/filesystem" -o "$T/test_flashwrite" "$ROOT/tests/hostapp/test_flashwrite.cc" "$T/fw/blockdev_flash_class.cc" "$HS/filesystem/blockdev.cc" 2>&1
    "$T/test_flashwrite"
    sed -e 's|n < count; n++) {|n < 1; n++) {|' "$T/fw/blockdev_flash_class.cc" > "$T/fw/mut_flash_erase_first.cc"
    cmp -s "$T/fw/mut_flash_erase_first.cc" "$T/fw/blockdev_flash_class.cc" && { echo "CONTROL flash_erase_first: the sed changed nothing" >&2; exit 1; }
    c++ -std=gnu++14 -w "${FWINC[@]}" -I"$HS/filesystem" -o "$T/mut_flash_erase_first" "$ROOT/tests/hostapp/test_flashwrite.cc" "$T/fw/mut_flash_erase_first.cc" "$HS/filesystem/blockdev.cc" 2>&1
    if "$T/mut_flash_erase_first" > "$T/mut_flash_erase_first.log" 2>&1; then echo "CONTROL flash_erase_first: the test PASSED against the old single erase" >&2; exit 1; fi
    grep -q '^FAIL' "$T/mut_flash_erase_first.log" || { echo "CONTROL flash_erase_first: it failed without a red check" >&2; exit 1; }
    echo "control flash_erase_first: fails as it must ($(grep -c '^FAIL' "$T/mut_flash_erase_first.log") check(s) red)"
  else
    echo "SKIPPED test_flashwrite: vendor/gideon/software is missing (tools/gideon_sources.sh)"
  fi
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_flashwrite t_test_flashwrite

# T148 S6: the "Cores and ROMs" scan and the removal of what belongs to no core, over a RAM disk. Controls only for what protects saves and the flash medium.
CMT="$ROOT/tests/hostapp/test_coremaint.cc"
CMX=("$HB/fileops.cc" "$HB/bootcfg.cc" "$ROOT/coreapp/src/descrec.cc" "$ROOT/coreapp/src/overlay.cc" "$T/sha256.o")
# T239.3 P1-6: the records the host reads a core's ROM needs from (record 6): trx64u's four ROMs, and the Amiga's ROM set
mkdir -p "$T/cmrec"
python3 -I - "$ROOT" "$T/cmrec" <<'PY'
import sys
root, out = sys.argv[1:3]
sys.path.insert(0, root + "/tools")
import descrec
open(out + "/roms4.bin", "wb").write(descrec.compile_text(open(root + "/tests/hostapp/golden/roms_record.toml").read()))
# T336 S9: the descriptions of the Amiga, the C128 and the PET left with their cores; the fixtures are their [core] and ROM sections (tests/hostapp/golden/roms_<core>.toml, frozen)
for n, b in (("amiga", "romset"), ("c128", "c128"), ("pet", "pet")):   # the Amiga's ROM set; the C128's system image and the six files of VICE that make it (ROM parts: into, T258); the PET's four ROMs with many names each (T294 review S4)
    f = root + "/tests/hostapp/golden/roms_" + n + ".toml"
    open(out + "/" + b + ".bin", "wb").write(descrec.compile_text(open(f).read()))
PY
t_test_coremaint() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -I"$ROOT/coreapp/src" -I"$ROOT/uicore" -o "$T/test_coremaint" "$CMT" "$H/coremaint.cc" "${CMX[@]}" 2>&1
  "$T/test_coremaint" "$T/cmrec/roms4.bin" "$T/cmrec/romset.bin" "$T/cmrec/c128.bin"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block test_coremaint t_test_coremaint

# T373 (#516): the import of ROM files, over a RAM disk
t_test_romimport() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -I"$ROOT/coreapp/src" -I"$ROOT/uicore" -o "$T/test_romimport" "$ROOT/tests/hostapp/test_romimport.cc" "$H/romimport.cc" "$H/coremaint.cc" "${CMX[@]}" 2>&1
  "$T/test_romimport" || return 1
  # the folder of dropped files is deleted at the end: without the look at its mark, and with a failed stat taken for "not there", the test must fail
  local n=0 m
  for m in 's/if (!hc_roms_drop_ours(fs, dir)) {/if (false) {/' 's/: !cfgswap_absent(&fs, folder)) {/: false) {/'; do
    n=$((n + 1))
    sed "$m" "$H/romimport.cc" > "$T/romimport_m$n.cc"
    cmp -s "$T/romimport_m$n.cc" "$H/romimport.cc" && { echo "FAIL control $n changed nothing"; return 1; }
    c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -I"$ROOT/coreapp/src" -I"$ROOT/uicore" -o "$T/test_romimport_m$n" "$ROOT/tests/hostapp/test_romimport.cc" "$T/romimport_m$n.cc" "$H/coremaint.cc" "${CMX[@]}" 2>&1 || return 1
    if "$T/test_romimport_m$n" > /dev/null 2>&1; then echo "FAIL control $n was not noticed"; return 1; fi
  done
  echo "test_romimport: 2 controls noticed"
}
cc_block test_romimport t_test_romimport

# T358 part B (S7, S12, S13, S15): MultiCore's folder and settings to another place, the power cut after every write. Persistence, so with controls: ten changed copies must fail: of mcmove.cc, and of its walk (fowalk.h, T393 D9) for the last.
t_test_mcmove() {
  local src="$ROOT/tests/hostapp/test_mcmove.cc" one
  mcm_build() { c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -I"$ROOT/coreapp/src" -I"$ROOT/uicore" -o "$1" "$src" "$2" "$HB/fileops.cc" "$HB/bootcfg.cc" "$HB/configlist.cc" "$T/sha256.o" 2>&1; }
  mcm_build "$T/test_mcmove" "$H/mcmove.cc" && "$T/test_mcmove" || return 1
  local -a M=('s/return same && off == n;/return true;/' 's/if (!pl->again \&\& !journal_write(e, \*pl))/if (false)/' 's/ok = fix_settings(e, j.settings/ok = true || fix_settings(e, j.settings/'
              's/|| !d.e->fs->stat(n, \&b) || b.dir ||/||/' 's/if (!pointer_names(e, j.to) \&\& !write_pointer/if (false \&\& !write_pointer/' 's/mc_path(pl->to, MC_COPYING, c.to/mc_path(pl->to, "cores", c.to/'
              's/ok = ok \&\& d > 0 \&\& e->fs->remove(dst);/;/'
              's/|| !seen_same(d.pl, path, a) ||/||/' 's/if (!have \&\& !del \&\& !cfgswap_absent(e->fs, src))/if (false)/' 's/if (n < 0) {/if (false) {/'
              's/return e.all ? e.all : e.page;/return e.page;/')
  local file
  for one in "${!M[@]}"; do
    file=mcmove.cc; [ "$one" = 9 ] && file=fowalk.h                    # "a folder that cannot be read stops the move" is the walk's check
    mkdir -p "$T/mcm$one" && cp "$H/mcmove.cc" "$T/mcm$one/mcmove.cc"   # a quoted include is looked up beside the file first: the changed header wins
    sed "${M[$one]}" "$H/$file" > "$T/mcm$one/$file"
    cmp -s "$T/mcm$one/$file" "$H/$file" && { echo "FAIL control $one changed nothing"; return 1; }
    mcm_build "$T/mcmove_m$one" "$T/mcm$one/mcmove.cc" || return 1
    "$T/mcmove_m$one" > /dev/null 2>&1 && { echo "FAIL control $one was not noticed"; return 1; }
    echo "control $one noticed"
  done
  return 0
}
cc_block test_mcmove t_test_mcmove
# T294: the setup wizard's pure parts (flow file, the .cfg item it reads, folders, the cores) and its ROM list with the foot's text, over a RAM disk; the built-in
# flow is host/app/wizardFlow.toml
t_test_wizard() {
  python3 "$ROOT/tools/gen_wizflow.py" --check || return 1
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -I"$ROOT/coreapp/src" -I"$ROOT/uicore" -I"$ROOT/app/video" -o "$T/test_wizard" "$ROOT/tests/hostapp/test_wizard.cc" "$H/wizard.cc" "$H/coremaint.cc" \
    "$HB/corefolder.cc" "$HB/cfgfile.cc" "$HB/tour.cc" "$H/hostdecl.cc" "${CMX[@]}" 2>&1
  "$T/test_wizard" "$T/cmrec/c128.bin" "$T/cmrec/pet.bin"
}
cc_block test_wizard t_test_wizard
# T319 S1-S6: the core table (coretable.cc) in front of a card that counts its reads per .cor: the whole setup (host_core_wiz.cc) and the page Cores and ROMs
# (host_core_cm.cc) over it, a changed, new or removed .cor, a read that fails, the host's own actions (coretouch.h), the pool of the ROM rows, and its sizes
t_test_coretable() {
  c++ -std=gnu++11 -Wall -I"$H" -I"$HB" -I"$ROOT/coreapp/src" -I"$ROOT/uicore" -I"$ROOT/app/video" -I"$LE" -I"$KBD" -I"$HS/filesystem" -o "$T/test_coretable" \
    "$ROOT/tests/hostapp/test_coretable.cc" "$H/coretable.cc" "$H/wizard.cc" "$H/coremaint.cc" "$HB/corefolder.cc" "$HB/cfgfile.cc" "$HB/tour.cc" "$H/hostdecl.cc" \
    "$H/host_core_wiz.cc" "$H/host_core_cm.cc" "$H/host_core.cc" "$H/host_core_nav.cc" "$ROOT/tests/hostapp/hostcore_stubs.cc" "$H/host_core_txp.cc" "$H/txp.cc" \
    "$H/startcheck.cc" "$HB/cor.cc" "$H/cfw.cc" "$HB/handover.cc" "${CMX[@]}" 2>&1
  "$T/test_coretable" "$T/cmrec/c128.bin" "$T/cmrec/pet.bin" "$T/cmrec/roms4.bin" | grep -v '^\[host\] core table:'
}
cc_block test_coretable t_test_coretable
# T407, T404 D10: the board's RcEnv (regclient_board.cc) and the core table over a disk in RAM
t_test_boardenv() {
  c++ -std=gnu++11 -Wall -Wno-unused-function -I"$ROOT/tests/hostapp/boardstub" -I"$H" -I"$HB" -I"$ROOT/coreapp/src" -I"$ROOT/app/video" -I"$ROOT/uicore" -I"$ROOT/host-app/software/io/c64" -o "$T/test_boardenv" \
    "$ROOT/tests/hostapp/test_boardenv.cc" "$H/regclient_board.cc" "$H/coretable.cc" "$HB/bootcfg.cc" "$T/sha256.o" 2>&1
  "$T/test_boardenv" | grep -v '^\[host\] core table:'
}
cc_block test_boardenv t_test_boardenv
# T299 S4: the player's pure parts (coreapp/src/tour.cc), shared with the core app: the same test as tests/coreapp/run.sh runs
t_test_tour() {
  c++ -std=gnu++11 -Wall -I"$HB" -o "$T/test_tour" "$ROOT/tests/coreapp/test_tour.cc" "$HB/tour.cc" 2>&1
  "$T/test_tour"
}
cc_block test_tour t_test_tour
_cm_control() {   # name, sed expression
  local name="$1" expr="$2"
  mkdir -p "$T/cm_$name"
  cp "$H/romreq_table.inc" "$H"/*.h "$HB"/{bootcfg,bugreport,configlist,cor,fileops,fmt,ftpstate,handover,hostcfg,hostvideo,listwin,lv_conf,mediasniff,mediaui,menu_pictos,semver,sha256,wifinet}.h "$T/cm_$name/"
  sed -e "$expr" "$H/coremaint.cc" > "$T/cm_$name/coremaint.cc"
  cmp -s "$T/cm_$name/coremaint.cc" "$H/coremaint.cc" && { echo "CONTROL $name: the sed changed nothing" >&2; exit 1; }
  c++ -std=gnu++11 -w -I"$T/cm_$name" -I"$H" -I"$HB" -I"$ROOT/coreapp/src" -I"$ROOT/uicore" -o "$T/cm_$name/t" "$CMT" "$T/cm_$name/coremaint.cc" "${CMX[@]}" 2>&1
  if "$T/cm_$name/t" > "$T/cm_$name/log" 2>&1; then
    echo "CONTROL $name: the test PASSED against the mutant" >&2; exit 1
  fi
  grep -q '^FAIL' "$T/cm_$name/log" || { echo "CONTROL $name: no red check" >&2; exit 1; }
  echo "control $name: fails as it must ($(grep -c '^FAIL' "$T/cm_$name/log") check(s) red)"
}
cm_control() { CC_KIND=control cc_block "$1" _cm_control -- "$@"; }
cm_control cm_saves_deleted 's|add_orphan(rep, p, CMK_FOLDER, false, mine\[i\].size, !in_saves, |add_orphan(rep, p, CMK_FOLDER, false, mine[i].size, true, |'
cm_control cm_folder_with_saves 's|    if (me \&\& kept) {|    if (false) {|'
cm_control cm_flash_scanned 's|!strcasecmp(media\[i\].name, "flash")|false|'
cm_control cm_flash_deletable 's/ || !strncasecmp(path, "\/flash\/", 7)) {/) {/'
cm_control cm_apps_orphan 's|if (!strcasecmp(e\[i\].name, "apps")) {|if (false) {|'
cm_control cm_apps_deletable 's|!strncasecmp(rest, "apps", 4) \&\&|false \&\&|'

# T137 S1: the conversion of a .cfw/.ue2 to a .cor, the table of official firmware, the manifest's origin (run_fwconvert.sh)
t_fwconvert() { bash "$ROOT/tests/hostapp/run_fwconvert.sh" "$T"; }
cc_block fwconvert t_fwconvert

# T137 S2/S3: the restore of the original firmware and the flash layer it shares with T152 (run_fwrestore.sh)
t_fwrestore() { bash "$ROOT/tests/hostapp/run_fwrestore.sh" "$T"; }
cc_block fwrestore t_fwrestore

# T152 S1-S4: the MultiCore update package (.txu), single-part writes of the flash layer, the survey of the cores (run_txu.sh)
t_txu() { bash "$ROOT/tests/hostapp/run_txu.sh" "$T"; }
cc_block txu t_txu

# T265 S3-S6: the guard's application side: provisioning, the write order application -> copy -> record, the repair, over a flash and a RAM disk that lose their power at every operation (run_guard.sh)
t_guard() { bash "$ROOT/tests/hostapp/run_guard.sh" "$T"; }
cc_block guard t_guard

# T290: the fast-start record (encode, parse, the boot ROM's range rules), the header patch of a stock bitstream (dual SPI, faster clock, CRC made right) and the record's place in the flash over power cuts (run_faststart.sh)
t_faststart() { bash "$ROOT/tests/hostapp/run_faststart.sh" "$T"; }
cc_block faststart t_faststart
# T239.4.2 P3 / S7: the host side of the true random generator, trng_board.cc over a register model (run_trng.sh)
t_trng() { bash "$ROOT/tests/hostapp/run_trng.sh" "$T"; }
cc_block trng t_trng

# T53 8.1 D3, D4: the texts of F8 tab 1's Board box and the report line (run_boardinfo.sh)
t_boardinfo() { bash "$ROOT/tests/hostapp/run_boardinfo.sh" "$T"; }
cc_block boardinfo t_boardinfo

# T304: the settings seesaw of the stock firmwares: the config sectors saved as the last one's file, the new one's file written in, over power cuts (run_cfgseesaw.sh)
t_cfgseesaw() { bash "$ROOT/tests/hostapp/run_cfgseesaw.sh" "$T"; }
cc_block cfgseesaw t_cfgseesaw

# T192.2-S3/S4: the MultiCore update as a job: the record of every case (pages, notes, flash counts) of the blocking call and of the stepped job equals the golden
# capture of the flow before it was cut into steps; a job that asks writes nothing until it is answered (run_hostjobs.sh)
t_hostjobs() { bash "$ROOT/tests/hostapp/run_hostjobs.sh" "$T"; }
cc_block hostjobs t_hostjobs
# T324 S3: Unzip in the File Browser: RETURN on a .zip, the actions of unzip's app.toml and the Mac build of unzip + miniz (run_hostzip.sh)
t_hostzip() { bash "$ROOT/tests/hostapp/run_hostzip.sh" "$T/hostzip"; }
cc_block hostzip t_hostzip
# T324 S4, S6-S8, S11-S13: the host runs applications; two tasks and two loaders (run_hostapps.sh)
t_hostapps() { bash "$ROOT/tests/hostapp/run_hostapps.sh" "$T/hostapps"; }
cc_block hostapps t_hostapps
# T53 S6, S7: the flash regions by FPGA part and the writers over them
t_flashregion() { bash "$ROOT/tests/hostapp/run_flashregion.sh" "$T/flashregion"; }
cc_block flashregion t_flashregion

# T239.4.2: the registry client on a RAM disk with a fake https (run_regclient.sh); the controls are S17's SHA-256 compare and S15's core folder
t_regclient() { bash "$ROOT/tests/hostapp/run_regclient.sh" "$T/regclient"; }
cc_block regclient t_regclient
# T239.4.2 D9: the host's loader of registry.u2a: missing, not matching, no room, open and close (run_regload.sh)
t_regload() { bash "$ROOT/tests/hostapp/run_regload.sh" "$T/regload"; }
cc_block regload t_regload

# T192.2-S10 (no radio): the WiFi page's modal actions as jobs: blocking call and stepped job equal the golden capture of the old flows (run_hostwifi.sh)
t_hostwifi() { bash "$ROOT/tests/hostapp/run_hostwifi.sh" "$T"; }
cc_block hostwifi t_hostwifi

# T327 S1-S6, S8: the flash drive's health: the slots, the check, the compaction, freeing lost clusters, the recovery copy in its slot, over the real FatFS (run_flashhealth.sh)
t_flashhealth() { bash "$ROOT/tests/hostapp/run_flashhealth.sh" "$T"; }
cc_block flashhealth t_flashhealth
# T152 S5-S7: the flash protection before a large core against a W25Q128JV model, the SRP controls (run_flashlock.sh)
t_flashlock() { bash "$ROOT/tests/hostapp/run_flashlock.sh" "$T"; }
cc_block flashlock t_flashlock
# T358 D17: the block erase sequence against a W25Q128JV model with the data sheet's times (run_flasherase.sh)
t_flasherase() { bash "$ROOT/tests/hostapp/run_flasherase.sh" "$T"; }
cc_block flasherase t_flasherase

# T239.6 S6: the flash units above compile the sources of the host's flash library, the ones the SDK build links (run_s6.sh)
t_s6() { bash "$ROOT/tests/hostapp/run_s6.sh"; }
cc_block s6 t_s6

# T152 D8/S9: the inspection of a .cfw/.ue2 for an ESP32 image set (run_espinspect.sh)
t_espinspect() { bash "$ROOT/tests/hostapp/run_espinspect.sh" "$T"; }
cc_block espinspect t_espinspect

# T152 S8: flashing the ESP32 image set against a model of the ESP32 ROM loader (run_espflash.sh)
t_espflash() { bash "$ROOT/tests/hostapp/run_espflash.sh" "$T"; }
cc_block espflash t_espflash

# T239.4.2 S5, S7, S25: the host's HTTPS client and its gate (NTP once, the generator's health flag) with mbedTLS, against fakes (run_https.sh)
t_https() { bash "$ROOT/tests/hostapp/run_https.sh" "$T"; }
cc_block https t_https

# T330 S5: the driver of the host's AES-GCM block and its hooks in mbedTLS against a C model of the block (run_crypto.sh)
t_crypto() { bash "$ROOT/tests/hostapp/run_crypto.sh" "$T"; }
cc_block crypto t_crypto

# T330 D6: the driver of the host's ECC block and its hook in mbedTLS's point multiplication against a C model of the block (run_ecc.sh)
t_ecc() { bash "$ROOT/tests/hostapp/run_ecc.sh" "$T"; }
cc_block ecc t_ecc

# T164 WP17 S10-S12, Q7: the host's picture (hostvideo.cc) against a fake screen and a fake mode-request gateware (run_hostvideo.sh)
t_hostvideo() { bash "$ROOT/tests/hostapp/run_hostvideo.sh" "$T"; }
cc_block hostvideo t_hostvideo
# T163 S1/S2: the host's own settings store (hostcfg.cc, the backend hooks in config.cc) against the real ConfigManager (run_hostcfg.sh)
t_hostcfg() { bash "$ROOT/tests/hostapp/run_hostcfg.sh" "$T"; }
cc_block hostcfg t_hostcfg
# T184 D4: the WiFi command channel (reply slots with sequence, timeouts, bounded scan decode, connect feedback) against stubs of the UART and the RTOS (run_wifireply.sh)
t_wifireply() { bash "$ROOT/tests/hostapp/run_wifireply.sh" "$T"; }
cc_block wifireply t_wifireply

# T162: the host app's bug report - the sections, the file on the SD card, the REST route, the log limits, no secrets.
RPT_SRCS=(hostreport.cc hostreport_live.cc bugreport.cc webui.cc)
rpt_build() {   # dir (holds the sources, mutated or not), out
  c++ -std=gnu++11 -w -DWEBUI_NO_BOARD=1 -DVIDEOMODE_NO_BOARD=1 -I"$1" -I"$H" -I"$HB" -I"$ROOT/app/video" -o "$2" "$ROOT/tests/hostapp/test_report.cc" \
    "$1/hostreport.cc" "$1/hostreport_live.cc" "$1/bugreport.cc" "$1/webui.cc" "$H/webapi.cc" "$HB/svcjson.cc" "$H/boardinfo.cc" "$H/startfile.cc" "$H/directboot.cc" "$ROOT/app/video/videomode.cc" 2>&1
}
t_rpt_ok() {
  mkdir -p "$T/rpt_ok"
  for f in "${RPT_SRCS[@]}"; do cp "$(hp "$f")" "$T/rpt_ok/"; done
  rpt_build "$T/rpt_ok" "$T/rpt_ok/t"
  "$T/rpt_ok/t"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block rpt_ok t_rpt_ok rpt_build

# T164 D1: SNTP time -> software clock -> FAT time stamp in the configured zone. The real rtc_dummy.cc and sntp_time.cc,
# ntpstub/ stands in for FreeRTOS, lwIP and the settings store.
NT="$ROOT/tests/hostapp/test_ntp.cc"
ntp_build() {   # out, rtc source, sntp source (copied next to the stubs: its own directory has the real network_config.h)
  mkdir -p "$T/ntp_$1"; cp "$3" "$T/ntp_$1/sntp_time.cc"
  c++ -std=gnu++11 -w -I"$ROOT/tests/hostapp/ntpstub" -I"$HS/io/rtc" -I"$HS/network" -o "$T/ntp_$1/t" "$NT" "$2" "$T/ntp_$1/sntp_time.cc" 2>&1
}
t_ntp_ok() {
  ntp_build ok "$HS/io/rtc/rtc_dummy.cc" "$HS/network/sntp_time.cc"
  "$T/ntp_ok/t"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block ntp_ok t_ntp_ok ntp_build

# T328 S13 (rel035 review, finding 1): Use DHCP on after off starts the DHCP client again. The host's lwIP core (its own lwipopts.h; lwipstub/ has the
# two arch headers of a 64-bit build) and dhcp_start_if_stopped() of network_interface.h, which effectuate_settings calls; what it covers: test_dhcprestart.cc.
t_dhcprestart() {
  local L="$HS/lwip/src" o="$T/dhcp" f
  local inc=(-I"$ROOT/tests/hostapp/lwipstub" -I"$ROOT/tests/hostapp/stubfs" -I"$ROOT/tests/hostapp/cfgstub" -I"$HS/components" -I"$HS/infra" -I"$HS/system"
             -I"$HS/userinterface" -I"$HS/filemanager" -I"$HS/filesystem" -I"$HS/io/flash" -I"$HS/network/config" -I"$L/include" -I"$HS/io/network")
  mkdir -p "$o"
  for f in "$L"/core/*.c "$L"/core/ipv4/*.c "$L"/netif/ethernet.c; do
    [ "$(basename "$f")" = sys.c ] || cc -w -c "${inc[@]}" -o "$o/$(basename "$f" .c).o" "$f" 2>&1
  done
  c++ -std=gnu++14 -w -DU64=2 -DRUNS_ON_PC "${inc[@]}" -o "$o/t" "$ROOT/tests/hostapp/test_dhcprestart.cc" "$o"/*.o 2>&1
  "$o/t"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block dhcprestart t_dhcprestart

# T367: the FTP server resumes an interrupted transfer. ftpd.cc itself, once as the host links it (host-app/software) and once as vendor/gideon has it (the
# build that is offered upstream, vfs_close without a result), against a fake file system and fake sockets; what it covers: test_ftpresume.cc. ftpd.cc and its
# headers are copied next to each other first: a quoted include looks beside the including file before the stubs.
t_ftpresume() {
  local v s d x
  for v in host vendor; do
    if [ "$v" = host ]; then s="$HS"; x=""; else s="$ROOT/vendor/gideon/software"; x="-DVENDOR_VFS"; fi
    d="$T/ftp_$v"; mkdir -p "$d"
    cp "$s/network/ftpd.cc" "$s/network/ftpd.h" "$s/network/vfs.h" "$s/network/ftp_format.h" "$d/"
    c++ -std=gnu++14 -w $x -I"$d" -I"$ROOT/tests/hostapp/ftpstub" -I"$HS/components" -o "$d/t" "$ROOT/tests/hostapp/test_ftpresume.cc" "$d/ftpd.cc" -lpthread 2>&1
    "$d/t" | grep -v '^Hmm\|^FTPDaemonThread\|^Got:'
    [ "${PIPESTATUS[0]}" = 0 ] || return 1
  done
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block ftpresume t_ftpresume
# T367 S16: vfs.cc below it with the real FileManager and a drive in memory, both copies
t_ftpvfs() {
  local v s x
  for v in host vendor; do
    if [ "$v" = host ]; then s="$HS"; x="-DFM_HOSTED_LOCK"; else s="$ROOT/vendor/gideon/software"; x="-DVENDOR_VFS"; fi
    c++ -std=gnu++17 -w -DRUNS_ON_PC $x -I"$s/network" -I"$s/filemanager" -I"$s/filesystem" -I"$s/components" -I"$s/infra" -I"$s/system" -I"$s/api" -o "$T/ftpvfs_$v" \
      "$ROOT/tests/hostapp/test_ftpvfs.cc" "$s/network/vfs.cc" "$s/filemanager/filemanager.cc" "$s/filemanager/path.cc" "$s/filesystem/file_system.cc" \
      "$s/filesystem/filesystem_root.cc" "$s/filesystem/directory.cc" "$s/filesystem/file.cc" "$s/components/mystring.cc" "$s/components/pattern.cc" -lpthread 2>&1
    "$T/ftpvfs_$v" | grep '^FAIL\|^test_ftpvfs'
    [ "${PIPESTATUS[0]}" = 0 ] || return 1
  done
  return 0
}
cc_block ftpvfs t_ftpvfs

# T164 D1: the zone table's POSIX strings give the real zones' offsets around the EU, US and southern-hemisphere changes.
TZT="$ROOT/tests/hostapp/test_tz.cc"
t_tz_ok() {
  c++ -std=gnu++11 -w -DTZ_TABLE="\"$HS/io/rtc/timezones.cc\"" -o "$T/tz_ok" "$TZT" 2>&1
  "$T/tz_ok"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block tz_ok t_tz_ok

# T191: the host's time through the hand-over page into the core application's clock (what CoreIo::wall_time reads on the board).
# The real handover.cc, rtc_dummy.cc and coreapp/src/walltime.h.
WT="$ROOT/tests/hostapp/test_walltime.cc"
wt_build() {   # out, handover.cc source, walltime.h source
  mkdir -p "$T/wt_$1"; cp "$3" "$T/wt_$1/walltime.h"; cp "$2" "$T/wt_$1/handover.cc"
  c++ -std=gnu++11 -w -I"$T/wt_$1" -I"$ROOT/tests/hostapp/ntpstub" -I"$HS/io/rtc" -I"$HB" -o "$T/wt_$1/t" "$WT" "$HS/io/rtc/rtc_dummy.cc" "$T/wt_$1/handover.cc" 2>&1
}
t_wt_ok() {
  wt_build ok "$HB/handover.cc" "$ROOT/coreapp/src/walltime.h"
  "$T/wt_ok/t"
  return 0   # a closing "cmd && {...}" that did not fire is no failure of the unit
}
cc_block wt_ok t_wt_ok wt_build
# T347 review: the list is replaced only by a whole one: menu.new is written and read back before menu.cfg is removed, and a menu.new that is whole is the list when menu.cfg is gone.
hc_control ml_unsafe_order menulist.cc 's|^    if (!write_file(fs, MENUNEW_PATH, text, n)|    fs->remove(MENUCFG_PATH); if (!write_file(fs, MENUNEW_PATH, text, n)|'
hc_control ml_no_readback menulist.cc 's|!reads_back(fs, MENUNEW_PATH, text, n)|0|'
hc_control ml_new_ignored menulist.cc 's|} else if (whole(b, t)) {|} else if (0 \&\& whole(b, t)) {|'
kg_end
