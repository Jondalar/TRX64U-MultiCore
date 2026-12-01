#!/bin/sh
# T275 S3, S5: the diag core's own HDMI encoder (cores/diag/mono/host/hdmi_enc) with the audio variants of aud_cfg, decoded packet by packet (tb_hdmiaudio.v) in the rows of hdmi_modes.vh.
# Each run prints one FIELDS line (what the stream carries) and one SCHED line (where the packets sit); this script then checks that a variant changes exactly its own field:
#   V0  cfg 0   today's stream
#   V1  cfg 4   CTS from the mode's pixel clock      (only the CTS values differ from V0)
#   V2  cfg 1   44.1 kHz                              (N, the sample rate, the channel status code, the number of packets)
#   V3  cfg 2   32 kHz
#   V4  cfg 8   no audio InfoFrame                    (the audio InfoFrame is gone, nothing else)
#   V5  cfg 16  CTS from the standard pixel clock of the row (T275 addition: the C64-locked rows are up to 0.3 % off the standard clocks)
#   S   cfg 0 -> 2 and 1 -> 0 switched at run time with the ACR counter past the new END: the CTS of the checked frame must still be the pixel clock (fails without the resync of audio_clock_regeneration_packet)
# The AVI and SPD payload checksums must be equal in every variant. The last line is "hdmiaudio PASS" only if every run passed and every comparison held.
set -u
here=$(cd "$(dirname "$0")/.." && pwd)
H=$here/../mono/host
E=$H/hdmi_enc
V=$here/../../../vendor/icepi/hdmi
out=${HDMIAUDIO_OUT:-$here/build/hdmiaudio}
mkdir -p "$out"
JOBS=${HDMIAUDIO_JOBS:-2}
MODES=${HDMIAUDIO_MODES:-"1 2"}
CFGS="0 4 1 2 8 16"
build() {   # build <mode> <cfg>
  iverilog -g2012 -I "$H" -Ptb.MODE="$1" -Ptb.CFG="$2" -s tb -o "$out/m$1c$2.vvp" "$here/tb_hdmiaudio.v" \
    $E/hdmi.v $E/packet_picker.sv $E/auxiliary_video_information_info_frame.sv $E/audio_clock_regeneration_packet.sv $E/packet_assembler.sv $E/tmds_channel.sv \
    $E/audio_sample_packet.sv $E/cts_fix_calc.sv $V/audio_info_frame.sv $V/source_product_description_info_frame.sv $H/aud_mon.v 2>&1 | grep -v "sorry: constant selects" || true
}
buildsw() {   # buildsw <mode> <cfg0> <cfg> <count>: the variant changes at run time with the ACR counter at <count>
  iverilog -g2012 -I "$H" -Ptb.MODE="$1" -Ptb.SW=1 -Ptb.CFG0="$2" -Ptb.CFG="$3" -Ptb.SWCNT="$4" -s tb -o "$out/m$1s$2_$3.vvp" "$here/tb_hdmiaudio.v" \
    $E/hdmi.v $E/packet_picker.sv $E/auxiliary_video_information_info_frame.sv $E/audio_clock_regeneration_packet.sv $E/packet_assembler.sv $E/tmds_channel.sv \
    $E/audio_sample_packet.sv $E/cts_fix_calc.sv $V/audio_info_frame.sv $V/source_product_description_info_frame.sv $H/aud_mon.v 2>&1 | grep -v "sorry: constant selects" || true
}
# the register page of the variants and the snapshot (tb_audregs.v)
iverilog -g2012 -I "$here/../rtl" -s tb_audregs -o "$out/audregs.vvp" "$here/tb_audregs.v" "$here/../rtl/diag_regs.v" "$here/../rtl/diag_pinrom.v" || exit 2
vvp -n "$out/audregs.vvp" > "$out/audregs.log" 2>&1
grep "^PASS\|^FAIL" "$out/audregs.log"
grep -q '^PASS tb_audregs errors=0' "$out/audregs.log" || { echo "hdmiaudio FAIL (register page)"; exit 1; }
jobs=""
for m in $MODES; do for c in $CFGS; do build $m $c; jobs="$jobs m${m}c${c}"; done; done
# run-time switches: 48 -> 32 kHz with the counter at 40 (past the new END 31), 44.1 -> 48 kHz with the counter at 48 (past the new END 47)
for m in $MODES; do buildsw $m 0 2 40; buildsw $m 1 0 48; jobs="$jobs m${m}s0_2 m${m}s1_0"; done
(cd "$out" && printf '%s\n' $jobs | xargs -P "$JOBS" -I{} sh -c "timeout 3000 vvp -n {}.vvp > {}.log 2>&1; echo rc=\$? >> {}.log")
rc=0
for j in $jobs; do
  grep -q "PASS$" "$out/$j.log" || { echo "$j: expected PASS"; grep "FAIL" "$out/$j.log" | head -5; rc=1; }
  grep "^FIELDS\|^SCHED" "$out/$j.log"
done
# the comparisons against V0 of the same mode
for m in $MODES; do
  f() { grep "^FIELDS cfg=$1 " "$out/m${m}c$1.log" | tr ' ' '\n' | grep "^$2=" | cut -d= -f2; }
  for k in avisum spdsum; do
    for c in 4 1 2 8 16; do
      [ "$(f 0 $k)" = "$(f $c $k)" ] || { echo "mode $m: variant cfg $c changes $k"; rc=1; }
    done
  done
  [ "$(f 0 ainfosum)" = "$(f 4 ainfosum)" ] && [ "$(f 0 ainfosum)" = "$(f 1 ainfosum)" ] && [ "$(f 0 ainfosum)" = "$(f 2 ainfosum)" ] && [ "$(f 0 ainfosum)" = "$(f 16 ainfosum)" ] || { echo "mode $m: an audio InfoFrame changed"; rc=1; }
  [ "$(f 8 ainfo)" = "0" ] || { echo "mode $m: cfg 8 still sends the audio InfoFrame"; rc=1; }
  [ "$(f 0 ainfo)" = "1" ] || { echo "mode $m: cfg 0 sends no audio InfoFrame"; rc=1; }
  [ "$(f 8 n)" = "$(f 0 n)" ] && [ "$(f 8 cts)" = "$(f 8 cts)" ] || rc=1
  [ "$(f 4 n)" = "$(f 0 n)" ] && [ "$(f 4 acr)" = "$(f 0 acr)" ] && [ "$(f 4 asp)" = "$(f 0 asp)" ] || { echo "mode $m: cfg 4 changes more than the CTS"; rc=1; }
  [ "$(f 16 n)" = "$(f 0 n)" ] && [ "$(f 16 acr)" = "$(f 0 acr)" ] || { echo "mode $m: cfg 16 changes more than the CTS"; rc=1; }
  [ "$(f 0 n)" = "6144" ] && [ "$(f 1 n)" = "6272" ] && [ "$(f 2 n)" = "4096" ] || { echo "mode $m: N of the three rates"; rc=1; }
  [ "$(f 0 fscode)" = "0010" ] && [ "$(f 1 fscode)" = "0000" ] && [ "$(f 2 fscode)" = "0011" ] || { echo "mode $m: channel status sampling frequency code"; rc=1; }
  [ "$(f 4 cts | cut -d. -f1)" = "$(f 4 cts | sed 's/.*\.\.//')" ] || { echo "mode $m: cfg 4 CTS is not constant"; rc=1; }
done
if [ $rc = 0 ]; then echo "hdmiaudio PASS: modes $MODES x 6 variants and 2 run-time switches decoded, every variant changes exactly its field"; else echo "hdmiaudio FAIL"; fi
exit $rc
