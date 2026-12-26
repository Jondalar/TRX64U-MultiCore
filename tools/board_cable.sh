#!/usr/bin/env bash
# The cable, for both FPGAs of the board (T53 section 8, S8): find the FPGA by its IDCODE, load a bitstream into SRAM, back up the whole flash, put a backup back.
# The USB-Blaster is on the dock; openFPGALoader does the work. The part (XC7A50T or XC7A100T) is read from the FPGA, never given by hand: --fpga-part is chosen from the
# IDCODE, and a bitstream or a backup whose own IDCODE is the other part's is refused before the flash is touched.
#
#   tools/board_cable.sh [--dry-run [--part 50t|100t]] detect
#   tools/board_cable.sh [--dry-run [--part 50t|100t]] load <bitstream.bit|.bin>     into SRAM; nothing is written to the flash (back to the flashed image: power off and on)
#   tools/board_cable.sh [--dry-run [--part 50t|100t]] backup <file>                 the whole flash, 16 MiB, to a new file
#   tools/board_cable.sh [--dry-run [--part 50t|100t]] restore <file>                a whole-flash backup (the 16 MiB file of the installer's Test install, or of `backup`) back
#                                                                                    into the flash, after you typed the confirmation
# --dry-run prints the commands and runs none; the part then comes from --part (there may be no cable). A real run always reads the part from the FPGA.
# Environment: OFL = the openFPGALoader to run (default openFPGALoader), TRX_CABLE = its -c cable (default usb-blaster).
# Flash map (a backup holds all of it): XC7A50T bitstream 0x000000, recovery 0x1E0000, application 0x220000, drive 0x400000; XC7A100T bitstream 0x000000, recovery 0x380000,
# application 0x3C0000, drive 0x580000; settings 0xFE8000 on both.
# Runs with bash 3.2 (macOS) and Linux.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OFL="${OFL:-openFPGALoader}"
CABLE="${TRX_CABLE:-usb-blaster}"
FLASH_SIZE=16777216

usage() { sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'; }
dry=0 part_opt=""
while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) dry=1; shift ;;
        --part) part_opt="${2:-}"; shift 2 ;;
        -h|--help) usage; exit 0 ;;
        -*) echo "board_cable: unknown option $1" >&2; exit 2 ;;
        *) break ;;
    esac
done
cmd="${1:-}"; [ $# -eq 0 ] || shift
[ -n "$cmd" ] || { usage >&2; exit 2; }
if [ -n "$part_opt" ] && [ "$dry" != 1 ]; then
    echo "board_cable: --part is for --dry-run only: a real run reads the part from the FPGA" >&2
    exit 2
fi

die() { echo "board_cable: $*" >&2; exit 1; }

# The IDCODE a bitstream file or a flash image writes (register 0x0C after the sync word, top 4 bits cleared), as 8 hex digits; empty when there is none.
file_idcode() {
    python3 -I - "$HERE" "$1" <<'PY'
import sys
sys.path.insert(0, sys.argv[1])
import trx_pkg as P
with open(sys.argv[2], "rb") as f:
    head = f.read(8192)
v = P.bit_idcode(head)
print("%08X" % v if v is not None else "")
PY
}

part_of_idcode() { case "$1" in 0362C093) echo 50t ;; 03631093) echo 100t ;; esac; }
fpga_part() { case "$1" in 50t) echo xc7a50tfgg484 ;; 100t) echo xc7a100tfgg484 ;; esac; }
part_label() { case "$1" in 50t) echo XC7A50T ;; 100t) echo XC7A100T ;; esac; }

# The FPGA on the cable: sets PART (50t or 100t) and IDCODE.
detect() {
    if [ "$dry" = 1 ]; then
        case "$part_opt" in
            50t) IDCODE=0362C093 ;;
            100t) IDCODE=03631093 ;;
            *) die "--dry-run has no cable to ask: give --part 50t or --part 100t" ;;
        esac
        PART="$part_opt"
        echo "(dry run) FPGA taken from --part: $(part_label "$PART"), IDCODE $IDCODE"
        return
    fi
    local out id
    out="$("$OFL" -c "$CABLE" --detect 2>&1)" || { echo "$out" >&2; die "openFPGALoader could not read the JTAG chain: is the board on and the USB-Blaster plugged in?"; }
    id="$(printf '%s\n' "$out" | sed -n 's/.*idcode[[:space:]]*0x\([0-9A-Fa-f][0-9A-Fa-f]*\).*/\1/p' | head -1)"
    [ -n "$id" ] || { printf '%s\n' "$out" >&2; die "no FPGA found on the cable: is the board on and the USB-Blaster plugged in?"; }
    IDCODE="$(printf '%08X' $(( 0x$id & 0x0FFFFFFF )))"
    PART="$(part_of_idcode "$IDCODE")"
    [ -n "$PART" ] || die "the FPGA on the cable has the IDCODE $IDCODE: neither an XC7A50T nor an XC7A100T. Nothing was done."
    echo "FPGA: $(part_label "$PART"), IDCODE $IDCODE (the top 4 bits are the silicon version)"
}

# The file has to be for the part on the cable.
check_file_part() {   # file, what
    local fid
    fid="$(file_idcode "$1")"
    [ -n "$fid" ] || die "$2 $1 holds no IDCODE (it is no bitstream and no flash image that starts with one). Refused."
    [ "$fid" = "$IDCODE" ] || die "$2 $1 is for the IDCODE $fid ($(part_label "$(part_of_idcode "$fid")")); the FPGA on the cable is an $(part_label "$PART"). Refused; nothing was done."
    echo "$2 is for the $(part_label "$PART") (IDCODE $fid)"
}

run() {   # the command line is printed, and run unless --dry-run
    echo "+ $*"
    if [ "$dry" != 1 ]; then "$@"; fi
}

case "$cmd" in
    detect)
        detect
        ;;
    load)
        file="${1:-}"; [ -f "$file" ] || die "load needs a bitstream file"
        detect
        check_file_part "$file" "bitstream"
        run "$OFL" -c "$CABLE" -m "$file"
        echo "Loaded into SRAM; nothing is written to the flash. Power off and on to go back to the flashed image."
        ;;
    backup)
        file="${1:-}"; [ -n "$file" ] || die "backup needs a file name"
        [ ! -e "$file" ] || die "$file exists already: a backup never overwrites a file"
        detect
        run "$OFL" -c "$CABLE" --fpga-part "$(fpga_part "$PART")" --dump-flash --file-size "$FLASH_SIZE" -o 0 "$file"
        if [ "$dry" != 1 ]; then
            [ -f "$file" ] || die "the dump left no file"
            got="$(wc -c < "$file" | tr -d ' ')"
            [ "$got" = "$FLASH_SIZE" ] || die "the dump is $got bytes, not $FLASH_SIZE: it is no backup. Do not rely on $file"
            fid="$(file_idcode "$file")"
            echo "Backup $file: 16 MiB, the bitstream in it is for the IDCODE ${fid:-none}."
            echo "The file holds your settings, WiFi password included. It is private: never publish it."
        fi
        echo "Unplug the cable, then switch the power off and on."
        ;;
    restore)
        file="${1:-}"; [ -f "$file" ] || die "restore needs a backup file"
        size="$(wc -c < "$file" | tr -d ' ')"
        [ "$size" = "$FLASH_SIZE" ] || die "$file is $size bytes: a whole-flash backup has $FLASH_SIZE. Refused."
        detect
        check_file_part "$file" "backup"
        if [ "$dry" != 1 ]; then
            want="RESTORE $(part_label "$PART")"
            echo
            echo "This erases and writes the WHOLE flash of the $(part_label "$PART"): bitstream, application, recovery program, flash drive and settings."
            echo "To go on, type exactly:  $want"
            printf '> '
            read -r typed || typed=""
            [ "$typed" = "$want" ] || die "not confirmed. Nothing was written."
        else
            echo "(dry run) a real run asks you to type: RESTORE $(part_label "$PART")"
        fi
        run "$OFL" -c "$CABLE" --fpga-part "$(fpga_part "$PART")" -f --verify --file-type bin -o 0 "$file"
        echo "Unplug the cable, then switch the power off and on."
        ;;
    *)
        die "unknown command $cmd (detect, load, backup, restore)"
        ;;
esac
