//============================================================================
// TREX: a General Instrument AY-3-8910, for the Microbee BeeThoven.
//
// Written from the transistor-level model of the real chip made from its die
// photos (ay_model.v, deathsoft & lvd, github.com/lvd2/ay-3-8910_reverse_engineered)
// and checked against it, clock by clock, in simulation (a co-simulation bench kept outside this tree).
// Nothing here comes from the YM2149, which differs from the AY in its volume
// steps (32, not 16), its envelope (32 steps) and its bus.
//
//  - clk is the system clock; cen2 pulses on every edge of the AY clock, rising
//    and falling (2.0 MHz for the BeeThoven's 1.0 MHz AY clock): the chip
//    compares its counters on one edge and counts them on another, half a
//    clock apart. Tone, noise and envelope counters advance every 8 AY clocks.
//  - aw latches a register address, wr writes the selected register (one clk
//    pulse each). As on the real chip, an address whose top four bits are not
//    0 deselects the chip: writes are ignored and reads are not driven
//    (dsel = 0) until a valid address is latched. Reset deselects it too.
//  - registers are as wide as on the chip (R1/R3/R5 4 bits, R6 5, R8-R10 5,
//    R13 4); unused bits read back as 0.
//  - R14 / R15 (I/O ports A / B): writes go to the output latch; a read
//    returns the pins, which are the latch when the port is an output (R7
//    bit 6 / 7) and ioa_in / iob_in when it is an input.
//  - levels: the 16 DAC levels measured on a real AY-3-8910 (the table of the
//    Ayumi emulator, scaled to 255), summed for the three channels.
//============================================================================

module ay8910
(
	input            clk,
	input            reset,
	input            cen2,       // each edge of the AY clock (twice per clock)

	input            aw,         // latch an address (din)
	input            wr,         // write the selected register (din)
	input      [7:0] din,
	output     [7:0] dout,       // the selected register
	output           dsel,       // the chip is selected: dout is driven on a read

	input      [7:0] ioa_in,
	input      [7:0] iob_in,

	output reg [3:0] lvl_a,      // 0 .. 15 per channel (0 = off)
	output reg [3:0] lvl_b,
	output reg [3:0] lvl_c,
	output reg [9:0] sound       // 0 .. 765, the three channels summed
);

// ---- bus ----
reg       sel;
reg [3:0] ra;

reg [7:0] r0, r2, r4, r7, r11, r12, r14, r15;
reg [3:0] r1, r3, r5, r13;
reg [4:0] r6, r8, r9, r10;
wire      env_wr = wr & ~aw & sel & (ra == 4'd13);   // R13 written: restart the envelope

always @(posedge clk) begin
	if (reset) begin
		sel <= 1'b0;  ra <= 4'd0;
		r0 <= 0; r1 <= 0; r2 <= 0; r3 <= 0; r4 <= 0; r5 <= 0; r6 <= 0; r7 <= 0;
		r8 <= 0; r9 <= 0; r10 <= 0; r11 <= 0; r12 <= 0; r13 <= 0; r14 <= 0; r15 <= 0;
	end
	else if (aw) begin
		sel <= (din[7:4] == 4'd0);
		if (din[7:4] == 4'd0) ra <= din[3:0];
	end
	else if (wr & sel) begin
		case (ra)
			4'd0:  r0  <= din;        4'd1:  r1  <= din[3:0];
			4'd2:  r2  <= din;        4'd3:  r3  <= din[3:0];
			4'd4:  r4  <= din;        4'd5:  r5  <= din[3:0];
			4'd6:  r6  <= din[4:0];   4'd7:  r7  <= din;
			4'd8:  r8  <= din[4:0];   4'd9:  r9  <= din[4:0];
			4'd10: r10 <= din[4:0];   4'd11: r11 <= din;
			4'd12: r12 <= din;        4'd13: r13 <= din[3:0];
			4'd14: r14 <= din;        4'd15: r15 <= din;
		endcase
	end
end

wire [7:0] pa = r7[6] ? r14 : ioa_in;
wire [7:0] pb = r7[7] ? r15 : iob_in;

reg [7:0] rd;
always @(*)
	case (ra)
		4'd0:  rd = r0;            4'd1:  rd = {4'd0, r1};
		4'd2:  rd = r2;            4'd3:  rd = {4'd0, r3};
		4'd4:  rd = r4;            4'd5:  rd = {4'd0, r5};
		4'd6:  rd = {3'd0, r6};    4'd7:  rd = r7;
		4'd8:  rd = {3'd0, r8};    4'd9:  rd = {3'd0, r9};
		4'd10: rd = {3'd0, r10};   4'd11: rd = r11;
		4'd12: rd = r12;           4'd13: rd = {4'd0, r13};
		4'd14: rd = pa;            default: rd = pb;
	endcase
assign dout = rd;
assign dsel = sel;

// ---- clock: a count every 8 AY clocks ----
// As on the chip, each counter is compared with its period while the compare
// strobe is high, for one AY clock from a rising edge: the first time it is at
// or past its period then (a period written during the strobe counts too), its
// output toggles and the counter goes to 0 and stays there. As the strobe ends
// the counters count up (inc), so a counter at 0 after a match reaches the next
// compare as 1. A period of 0 acts as 1.
// hp counts AY clock edges from reset: the strobe is hp 6 and 7, the count edge
// ends it; from there to 4 clocks later (hp 8 .. 15) the chip's count clock is
// high, and an R13 write in that time frees the envelope counter at once
// instead of at the next count edge.
reg [3:0] hp;
reg       rhold;           // after reset the counters are held until the first count edge: no match before it
wire cw  = ~rhold & ((hp == 4'd6) | (hp == 4'd7));
wire inc = cen2 & (hp == 4'd7);
wire chi = hp[3];

// ---- tone ----
reg [11:0] ca, cb, cc;
reg        ta, tb, tc;
reg        ma, mb, mc;     // matched in this count cycle
wire [11:0] pa_ = {r1, r0}, pb_ = {r3, r2}, pc_ = {r5, r4};
wire       xa = cw & ~ma & (ca >= pa_);     // a match now
wire       xb = cw & ~mb & (cb >= pb_);
wire       xc = cw & ~mc & (cc >= pc_);

// ---- noise: a 17-bit LFSR, shifted on every second match ----
reg  [4:0] cn;
reg        mn, nff;
reg [16:0] lfsr;
wire       noise = ~lfsr[16];
wire       xn = cw & ~mn & (cn >= r6);

// ---- envelope: 16 steps, a step on every second match ----
reg [15:0] ce;
reg        me, fenv;
reg        eus;            // the counter's first stage as it was at the last count edge (the chip keeps it in a latch)
reg  [3:0] es;             // step in the current cycle, 0 .. 15
reg        einv;           // the direction is flipped (alternate)
reg        estop;          // holding
reg        eoff;           // ended without continue: level 0
wire        e_att = r13[2];
wire  [3:0] elev = eoff ? 4'd0 : ((e_att ^ einv) ? es : ~es);
wire        xe = cw & ~me & (ce >= {r12, r11});
wire [15:0] ce0 = xe ? 16'd0 : ce;          // after a match now

always @(posedge clk) begin
	if (reset) begin
		hp <= 4'd0;  rhold <= 1'b1;
		ca <= 0; cb <= 0; cc <= 0;  ta <= 1'b1; tb <= 1'b1; tc <= 1'b1;  ma <= 0; mb <= 0; mc <= 0;
		cn <= 0; mn <= 0; nff <= 1'b0; lfsr <= 17'd0;
	end
	else begin
		if (cen2) hp <= hp + 4'd1;
		if (inc) rhold <= 1'b0;
		if (xa) ta <= ~ta;
		if (xb) tb <= ~tb;
		if (xc) tc <= ~tc;
		if (xn) begin
			nff <= ~nff;
			if (nff) lfsr <= {lfsr[15:0], (lfsr[16] ^ lfsr[13]) | ~|lfsr};
		end
		ca <= (xa ? 12'd0 : ca) + {11'd0, inc};   ma <= ~inc & (ma | xa);
		cb <= (xb ? 12'd0 : cb) + {11'd0, inc};   mb <= ~inc & (mb | xb);
		cc <= (xc ? 12'd0 : cc) + {11'd0, inc};   mc <= ~inc & (mc | xc);
		cn <= (xn ?  5'd0 : cn) + {4'd0, inc};    mn <= ~inc & (mn | xn);
	end
end

always @(posedge clk) begin
	if (reset | env_wr) begin
		// an R13 write while the chip's count clock is high frees the counter at
		// once, and its first stage counts if it was 0 at the last count edge;
		// otherwise the counter is held at 0 until the next count edge
		ce <= {15'd0, ~reset & chi & eus};  me <= reset | ~chi;
		fenv <= 1'b0;  es <= 4'd0;  einv <= 1'b0;  estop <= 1'b0;  eoff <= 1'b0;
		if (reset) eus <= 1'b1;
	end
	else begin
		if (xe) begin
			fenv <= ~fenv;
			if (fenv & ~estop) begin
				if (es == 4'd15) begin
					if (~r13[3]) begin estop <= 1'b1; eoff <= 1'b1; end
					else if (r13[0]) begin estop <= 1'b1; if (r13[1]) einv <= ~einv; end
					else begin es <= 4'd0; if (r13[1]) einv <= ~einv; end
				end
				else es <= es + 4'd1;
			end
		end
		ce <= ce0 + {15'd0, inc};
		me <= ~inc & (me | xe);
		if (inc) eus <= ~ce0[0];
	end
end

// ---- mixer and output ----
wire sa = (ta | r7[0]) & (noise | r7[3]);
wire sb = (tb | r7[1]) & (noise | r7[4]);
wire sc = (tc | r7[2]) & (noise | r7[5]);
wire [3:0] va = r8[4]  ? elev : r8[3:0];
wire [3:0] vb = r9[4]  ? elev : r9[3:0];
wire [3:0] vc = r10[4] ? elev : r10[3:0];

function [7:0] dac(input [3:0] v);
	case (v)
		4'd0:  dac = 8'd0;    4'd1:  dac = 8'd3;    4'd2:  dac = 8'd4;    4'd3:  dac = 8'd5;
		4'd4:  dac = 8'd8;    4'd5:  dac = 8'd12;   4'd6:  dac = 8'd16;   4'd7:  dac = 8'd27;
		4'd8:  dac = 8'd32;   4'd9:  dac = 8'd52;   4'd10: dac = 8'd75;   4'd11: dac = 8'd95;
		4'd12: dac = 8'd126;  4'd13: dac = 8'd162;  4'd14: dac = 8'd205;  default: dac = 8'd255;
	endcase
endfunction

always @(posedge clk) begin
	lvl_a <= sa ? va : 4'd0;
	lvl_b <= sb ? vb : 4'd0;
	lvl_c <= sc ? vc : 4'd0;
	sound <= {2'b00, dac(lvl_a)} + {2'b00, dac(lvl_b)} + {2'b00, dac(lvl_c)};
end

endmodule
