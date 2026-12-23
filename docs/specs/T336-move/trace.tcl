# Record every file a core's mono/build_mono.tcl reads up to synth_design. Run in <mc>/host: tclsh trace.tcl <build_mono.tcl> <record>
set ::rec [dict create]
proc note {f} { if {[file isfile $f]} { dict set ::rec [file normalize $f] 1 } }
rename open _open
proc open {f {mode r} args} { if {![string match {|*} $f] && [string index $mode 0] eq "r"} { note $f }; uplevel 1 [list _open $f $mode {*}$args] }
rename source _source
proc source {args} { note [lindex $args end]; uplevel 1 [list _source {*}$args] }
foreach c {read_verilog read_vhdl read_xdc read_ip read_mem add_files import_files read_checkpoint} {
  proc $c {args} { foreach a $args { foreach f $a { if {![string match -* $f]} { note $f } } }; return "" }
}
proc synth_design {args} {
  set i [lsearch $args -include_dirs]; set ::incs [expr {$i >= 0 ? [lindex $args [expr {$i+1}]] : {}}]
  set o [_open $::out w]
  foreach f [dict keys $::rec] { puts $o "F $f" }
  foreach d $::incs { puts $o "I [file normalize $d]" }
  puts $o "ARGS $args"; close $o; exit 0
}
proc unknown {args} { return "" }
set ::out [lindex $argv 1]; set script [lindex $argv 0]; set argv {}
_source $script
puts stderr "no synth_design reached"; exit 1
