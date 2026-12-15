#!/bin/sh
# T85 / T317 P1 (#232): the A1200's sector service (its amiga_sdc, the two queues in block RAM) with its register block (amiga_regs: the hard disk
# mailbox the application answers) on the real mig_arb and a DDR2 model. tb_sdc.sv is the A1200's own copy of cores/amiga/sim/tb_sdc.sv; it adds the
# application's side through the registers and the cases of T317 H2 (a reset gives up a hard disk request, its late DONE). Both size units of the
# HDF size register (the A1200 builds sectors, HDF_SECT = 1). PASS when errors=0.
# T317 P1 (#232): the IDE trace (amiga_trc) on page 2; each run dumps its records (trc_bytes.trc, trc_sect.trc), the decoder reads them.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
a12=$root/cores/amiga1200
out=$here/build
mkdir -p "$out"
cd "$out"
src="$here/tb_sdc.sv $root/host/sim/mig_ui_model.v $a12/mono/host/ddr2_port.v $a12/rtl/trx_afifo_rr.v $a12/rtl/amiga_sdc.v $a12/rtl/amiga_regs.v $a12/rtl/amiga_eport.v $a12/rtl/amiga_trc.v $root/cores/amiga/rtl/trx/trx_afifo.v"
run() {   # name, then iverilog -P options
    n=$1; shift
    iverilog -g2012 "$@" -o tb_sdc_$n.vvp $src > build_$n.log 2>&1 || { head -30 build_$n.log; echo FAIL build; exit 1; }
    nice -n 15 vvp -n tb_sdc_$n.vvp > run_$n.log
    cat run_$n.log
    grep -q 'PASS tb_sdc errors=0' run_$n.log
    # T317 P1: the decoder on the run's dump; the bench builds H1 (a link map inside the first out-of-order read), four late DONEs that
    # did not answer the next request (H2 a-c, t2; t2's data words are lba 111's), H3 (the CPU probes Gayle before HD0 is announced)
    python3 "$a12/tools/a1200trc.py" --verdicts trc_$n.trc > dec_$n.log
    cat dec_$n.log
    grep -q '^H1 SUPPORTED' dec_$n.log && grep -q '^H2 NOT SUPPORTED: 4 late DONEs' dec_$n.log && grep -q 'lba 111 .*its own sector (byte 2i high)' dec_$n.log &&
        grep -q '^H3 SUPPORTED' dec_$n.log || { echo FAIL decoder; exit 1; }
}
echo "== bytes (HDF_SECT=0), 4 MiB image"
run bytes
echo "== sectors (HDF_SECT=1), MegaAGS.hdf 9,008,283,648 bytes, last sector 17,594,303"
run sect -Ptb_sdc.HDFSECT=1 -Ptb_sdc.HSIZE_REG=17594304 -Ptb_sdc.HSIZE_BYTES=9008283648 -Ptb_sdc.HLBA_LAST=17594303
echo "PASS amiga1200_sdc"
