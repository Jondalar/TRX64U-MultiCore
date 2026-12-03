# Standalone out-of-context synthesis check of the Defender core (no registration needed). Run from host/ (see the core's README
# section in rtl/NOTICE or the hand-over): the output goes to /w/defender-synth-out, delete it afterwards.
set part xc7a50tfgg484-1
set bdir /w/defender-synth-out
file mkdir $bdir
source ../cores/defender/core_sources.tcl
set fh [open $bdir/utilization_defender_hier_synth.rpt]
set n 0
foreach ln [split [read $fh] "\n"] { if {$n < 40} { puts "=== $ln" }; incr n }
close $fh
