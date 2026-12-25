# T53 8.1: the placement of the true random generator's ring oscillators (host/trng.v: trng/ro0..ro3), the one source of its geometry for both parts, and the check that it
# took. Sourced by host/build.tcl; trx_trng_place runs after synth_design, trx_trng_check after it and after place_design.
#
# Geometry: one CLB tile (two SLICEL, slice columns X and X+1) per ring, rows four apart, the two sampling flip-flops in the slice of stages 0-3 (slice_a). The slice
# columns lie in one clock region (rows 120-133 are in X0Y2 on both parts) and in CLBLL tiles (SLICEL only: a loop of LUT1s needs no memory slice):
#   XC7A50T   X26|X27  CLBLL_R_X17Y120..Y133 (prjxray tilegrid of the 50T; inside the former host pblock pb_l1 of the floorplans, which the flat host (T284) has not)
#   XC7A100T  X28|X29  CLBLL_R_X19Y120..Y133 (prjxray tilegrid of the 100T: X26-27 of these rows do not exist there, the row has X0-15 and X28-89)
# Why a check: a LOC on a site that does not exist is a CRITICAL WARNING and the cell is placed anywhere; the 100T host of 2026-12-25 went through its whole build with all
# eight lines failed. Here a site that does not exist, a cell that is not found and a LOC that is not what was asked end the build.

proc trx_trng_x0 {part} {
  if {[string match xc7a100t* $part]} { return 28 }
  if {[string match xc7a50t* $part]} { return 26 }
  error "trng_place: no slice column for the part $part"
}

# {y column-offset ring slices}: the filter of the cells of a slice is in trx_trng_filter
proc trx_trng_sites {x0} {
  set x1 [expr {$x0 + 1}]
  return [list \
    [list SLICE_X${x0}Y120 ro0 {slice_a smp_reg}] \
    [list SLICE_X${x0}Y124 ro1 {slice_a smp_reg}] [list SLICE_X${x1}Y124 ro1 {slice_b}] \
    [list SLICE_X${x0}Y128 ro2 {slice_a smp_reg}] [list SLICE_X${x1}Y128 ro2 {slice_b}] \
    [list SLICE_X${x0}Y132 ro3 {slice_a smp_reg}] [list SLICE_X${x1}Y132 ro3 {slice_b}] \
    [list SLICE_X${x0}Y133 ro3 {slice_c}]]
}

proc trx_trng_cells {ring tags} {
  set found {}
  foreach c [get_cells -quiet -hier -filter "IS_PRIMITIVE && NAME =~ trng/$ring/*"] {
    foreach t $tags {
      if {[string match "*$t*" [get_property NAME $c]]} { lappend found $c; break }
    }
  }
  return $found
}

proc trx_trng_place {part} {
  set x0 [trx_trng_x0 $part]
  foreach s [trx_trng_sites $x0] {
    lassign $s site ring tags
    if {[llength [get_sites -quiet $site]] == 0} { error "trng_place: the site $site does not exist on $part" }
    set cells [trx_trng_cells $ring $tags]
    if {[llength $cells] == 0} { error "trng_place: no cell of trng/$ring matches {$tags} for $site" }
    set_property LOC $site $cells
  }
  trx_trng_check "after synth_design" $part
}

proc trx_trng_check {when part} {
  set x0 [trx_trng_x0 $part]
  set n 0
  foreach s [trx_trng_sites $x0] {
    lassign $s site ring tags
    foreach c [trx_trng_cells $ring $tags] {
      set got [get_property LOC $c]
      if {$got ne $site} { error "trng_place ($when): [get_property NAME $c] has LOC '$got', asked $site" }
      incr n
    }
  }
  if {$n == 0} { error "trng_place ($when): no ring cell found" }
  puts "=== trng_place ($when): $n ring cells on their sites ($part, slice columns X$x0|X[expr {$x0 + 1}])"
}
