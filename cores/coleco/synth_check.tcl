# Standalone out-of-context synthesis check of the ColecoVision layer-2 module (no registration needed). From the repo root:
#   docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -v ~/TRX64U-MultiCore:/w -w /w/host vivado-env:2024.1 vivado -mode batch -nojournal -nolog \
#     -source /w/cores/coleco/synth_check.tcl 2>&1 | grep -E "ERROR|CRITICAL|=== |Finished Synth"
# Budget of the DFX partition: 13,600 LUT, 40 block RAM tiles. Delete /w/coleco-synth-out afterwards.
set part xc7a50tfgg484-1
set bdir /w/coleco-synth-out
file mkdir $bdir
source ../cores/coleco/core_sources.tcl
