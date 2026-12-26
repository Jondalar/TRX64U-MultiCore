#!/usr/bin/env bash
# T367 S11: the FTP server resumes, with a real client. The host application image (hostapp_emu.elf) runs in ue2emu with --net user: the control port 21 and the
# passive data ports 51000-51199 (the server counts up from 51000, one per PASV) are forwarded to the Mac, an empty FAT16 SD card is the medium. tests/hostapp/emu_t367.py
# runs curl -C - for a broken download and a broken upload, curl -a, and raw commands (STOR after REST n over a longer file: FatFs f_lseek and f_truncate; REST beyond the size;
# REST kept over PASV; RETR from cluster and buffer edges; APPE; a second session on an open upload; the client that comes back while its old upload is still open); after the emulator is stopped the card image is read back and every file compared byte by byte.
#
#   tests/hostapp/emu_t367.sh <images dir> <out dir>        (<images dir>: hostapp_emu.elf, as tools/dev.sh emu copies it)
# Exit 0 = PASS, 1 = FAIL, 77 = nothing to run with, or an emulator built without --net user (said out loud).
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
source "$ROOT/ci/lib.sh"
img="${1:?usage: emu_t367.sh <images dir> <out dir>}"; out="${2:?usage: emu_t367.sh <images dir> <out dir>}"
UE2EMU="${UE2EMU:-$ROOT/ci/ue2emu.sh}"
skip() { echo "emu_t367 SKIPPED out loud: $*" >&2; exit 77; }
[ -f "$img/hostapp_emu.elf" ] || skip "no hostapp_emu.elf in $img"
kit="$(ue2emu_kit)" || skip "no emulator kit (UE2EMU_KIT, tools/ue2emu_kit.sh)"
"$UE2EMU" run --help >/dev/null 2>&1 || skip "no emulator ($UE2EMU)"
"$UE2EMU" run --help 2>&1 | grep -q -- '--hostfwd' || skip "this ue2emu has no --net user / --hostfwd"
command -v curl >/dev/null || skip "no curl"
mkdir -p "$out"; out="$(cd "$out" && pwd -P)"; img="$(cd "$img" && pwd -P)"
rm -rf "$out"/*.log "$out/summary.txt" "$out/img" "$out"/work-* "$out/exp" "$out/tmp" "$out/sd.img" "$out/flash.bin"
mkdir -p "$out/img"; cp "$img/hostapp_emu.elf" "$out/img/"
for fld in "TRXVSTAMP hostapp" "TRXHSTAMP host" "TRXBSTAMP bundle"; do
    python3 -I "$ROOT/tools/stamp_version.py" stamp "$out/img/hostapp_emu.elf" --marker "${fld% *}" --version "$("$ROOT/ci/version.sh" "${fld#* }")" >/dev/null || skip "cannot stamp ${fld% *}"
done
img="$out/img"
hostver="$("$ROOT/ci/version.sh" hostapp)"
caps="${EMU_CAPS:-24E40226}"
say() { printf '%s\n' "$*" | tee -a "$out/summary.txt"; }
free_port() { python3 -I -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])'; }
echo seed > "$out/seed.txt"
python3 -I "$HERE/mkemusd.py" "$out/sd.img" 64 seed.txt="$out/seed.txt" >/dev/null || { say "FAIL T367: no SD image"; exit 1; }
cp "$kit/flash.bin" "$out/flash.bin"
python3 -I "$ROOT/tests/updater/fatwrite.py" --caps "$caps" section "$out/flash.bin" trx/host.cfg Setup Wizard=none "Version=$hostver" >/dev/null || { say "FAIL T367: no flash image"; exit 1; }
fport="$(free_port)"; cport="$(free_port)"
fwd="tcp:127.0.0.1:$fport:21"
for ((p = 51000; p < 51200; p++)); do fwd="$fwd,tcp:127.0.0.1:$p:$p"; done
w="$out/work-run"; mkdir -p "$w/cors" "$w/profiles" "$w/stick"
( cd "$w" && nice -n 15 "$UE2EMU" run --board c64u --caps "$caps" --trx-io=on --icap --cor-dir "$w/cors" --core-dir "$w/profiles" --firmware "$img/hostapp_emu.elf" \
    --roms "$kit/roms" --flash "$out/flash.bin" --sd "$out/sd.img" --usb-dir "$w/stick" --usb-dir-work "$w/usbwork" --headless --speed max \
    --net user --hostfwd "$fwd" --control "127.0.0.1:$cport" --max-seconds 1500 > "$out/run.log" 2>&1 ) &
emu=$!
sleep 5
if ! kill -0 "$emu" 2>/dev/null; then say "FAIL T367: the emulator did not start: $(tail -3 "$out/run.log")"; exit 1; fi
if grep -aqF 'built without libslirp' "$out/run.log"; then kill "$emu" 2>/dev/null; skip "this ue2emu is built without libslirp (no --net user)"; fi
python3 -I "$HERE/emu_t367.py" run "$fport" "$out" 2>&1 | tee "$out/client.log" | tee -a "$out/summary.txt"
crc=${PIPESTATUS[0]}
python3 -I - "$cport" <<'PY'
import socket, sys
try:
    s = socket.create_connection(("127.0.0.1", int(sys.argv[1])), timeout=5)
    s.sendall(b"quit\n")
    s.close()
except OSError:
    pass
PY
for _ in $(seq 1 60); do kill -0 "$emu" 2>/dev/null || break; sleep 1; done
pkill -P "$emu" 2>/dev/null; kill "$emu" 2>/dev/null; wait "$emu" 2>/dev/null
rc2=1
if [ "$crc" = 0 ] || [ -d "$out/exp" ]; then
    python3 -I "$HERE/emu_t367.py" check "$out/sd.img" "$out" 2>&1 | tee -a "$out/summary.txt"; rc2=${PIPESTATUS[0]}
fi
rm -rf "$w"
if [ "$crc" = 0 ] && [ "$rc2" = 0 ]; then say "PASS T367 S11: curl -C - (download, upload), curl -a, STOR after REST over a longer file, REST beyond the size, APPE, one writer per file, the reconnect, with the card read back byte by byte"; exit 0; fi
say "FAIL T367 S11: client rc $crc, card check rc $rc2 (see $out/client.log, $out/run.log)"; exit 1
