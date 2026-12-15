//============================================================================
// TREX: the Microbee BeeThoven, an AY-3-8910 sound generator on the parallel
// port (PIO port A), for the Microbee core.
//
// Behaviour from ubee512 (src/beethoven.c, src/pio.c, K. Duckmanton, GPL-2+):
//  - the AY runs from a 1.0 MHz clock;
//  - PIO ARDY drives the card's strobe and toggles a flip-flop that chooses
//    the AY's address register or its data register. Every ARDY pulse (a
//    port A write in output / bidirectional mode, a port A read in input /
//    bidirectional mode) toggles it. It starts at "address";
//  - a write with the flip-flop on "address" goes to the AY as an address,
//    otherwise as data for the selected register;
//  - a read returns 0 while on "address", else the AY register; the AY's I/O
//    port pins read 0xF9 (as ubee512 gives for registers 14 / 15);
//  - the card does not cause a PIO interrupt.
//
// A read toggles the flip-flop when the read cycle ends, so the value the CPU
// samples is the one for the register it asked for (the PIO raises ARDY
// after the read on the real machine).
//
// The AY itself is rtl/ay8910.v, written from the transistor-level model of
// the real AY-3-8910 and checked against it in simulation. As on the chip, an
// address with its top four bits set deselects it; a read of a deselected AY
// returns 0xFF here (the bus is not driven; the card's own pull-up behaviour
// is not known). The previous AY, jt49 (rtl/jt49), is no longer built.
//============================================================================

module mb_beethoven
(
	input             clk,
	input             reset,
	input             ce_pix,     // 13.5 MHz dot enable (average)
	input             en,         // the card is plugged in

	input             wr_rdy,     // PIO ARDY after a port A write (one-shot)
	input             rd_rdy,     // PIO ARDY after a port A read (one-shot)
	input             rd_end,     // the CPU's I/O read cycle ended (one-shot)
	input       [7:0] din,        // PIO port A output

	output      [7:0] dout,       // to PIO port A input
	output     [15:0] audio       // unsigned, 0 .. 6120
);

// Each edge of a 1.0 MHz AY clock (2.0 MHz) from the 13.5 MHz dot enable:
// 4/27 of its pulses
reg  [4:0] facc;
reg        cen2;
always @(posedge clk) begin
	cen2 <= 1'b0;
	if (reset) facc <= 5'd0;
	else if (ce_pix) begin
		if (facc >= 5'd23) begin
			facc <= facc - 5'd23;
			cen2 <= 1'b1;
		end
		else facc <= facc + 5'd4;
	end
end

reg       addrsel;     // 1 = the next access is the address register
reg       rd_pend;
reg       ay_aw, ay_wr;
reg [7:0] wdat;

always @(posedge clk) begin
	ay_aw <= 1'b0;
	ay_wr <= 1'b0;
	if (reset | ~en) begin
		addrsel <= 1'b1;
		rd_pend <= 1'b0;
	end
	else begin
		if (wr_rdy) begin
			wdat  <= din;
			ay_aw <= addrsel;
			ay_wr <= ~addrsel;
			addrsel <= ~addrsel;
		end
		if (rd_rdy) rd_pend <= 1'b1;
		if (rd_end & rd_pend) begin
			rd_pend <= 1'b0;
			addrsel <= ~addrsel;
		end
	end
end

wire [7:0] ay_dout;
wire       ay_dsel;
wire [9:0] ay_sound;

ay8910 ay
(
	.clk     (clk),
	.reset   (reset),
	.cen2    (cen2),
	.aw      (ay_aw),
	.wr      (ay_wr),
	.din     (wdat),
	.dout    (ay_dout),
	.dsel    (ay_dsel),
	.ioa_in  (8'hF9),
	.iob_in  (8'hF9),
	.lvl_a   (),
	.lvl_b   (),
	.lvl_c   (),
	.sound   (ay_sound)
);

assign dout  = addrsel ? 8'h00 : (ay_dsel ? ay_dout : 8'hFF);
assign audio = en ? {3'b000, ay_sound, 3'b000} : 16'd0;   // 0 .. 6120: the speaker is +-6000, and the sum is doubled later (mbee_core.v)

endmodule
