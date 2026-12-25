# T239.4.2 P3: the ring oscillators of the true random generator (host/trng.v: trng/ro0..ro3, 3, 5, 7 and 9 LUT1 stages).
# Each ring is a combinational loop on purpose: ALLOW_COMBINATORIAL_LOOPS waives the bitstream DRC LUTLP-1, DONT_TOUCH keeps
# synthesis, opt_design and phys_opt_design from removing, merging or rewiring the stages. Placement is host/trng_place.tcl (by part, checked
# after synth_design and after place_design): the sites differ between the XC7A50T and the XC7A100T.
set_property ALLOW_COMBINATORIAL_LOOPS TRUE [get_nets -hier -filter {NAME =~ trng/ro*/ro_loop*}]
set_property DONT_TOUCH TRUE [get_nets -hier -filter {NAME =~ trng/ro*/ro_loop*}]
set_property DONT_TOUCH TRUE [get_cells -hier -filter {IS_PRIMITIVE && REF_NAME == LUT1 && NAME =~ trng/ro*/g_st*}]
