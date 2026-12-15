//============================================================================
// TREX: the SN76489AN sound chip that can be fitted to the empty socket on the
// Microbee Premium (Alpha+) main board, for the Microbee core. Written for
// this project.
//
// Behaviour after ubee512 (src/sn76489an_core.c, K. Duckmanton, GPL-2+) and
// the chip's data sheet:
//  - write only, at ports $10-$13 of an Alpha+ machine; reads are not
//    answered;
//  - clocked from the CPU clock, 3.375 MHz; every counter runs at clock / 16;
//  - a byte with b7 set latches a register (b6:4) and writes its low 4 bits;
//    a byte with b7 clear writes the high 6 bits of a tone period, or the
//    whole of an attenuation / the noise control (b2:0) to the latched one;
//  - a tone period of 0 counts 1024;
//  - noise: a 15 bit shift register, white (taps 0 and 1) or periodic, shifted
//    every 32 / 64 / 128 ticks, or every two periods of tone 3. A write to the
//    noise control restarts it;
//  - attenuation in 2 dB steps, 15 = off.
// The chip has no reset pin. Here reset (and the setting off) silences it,
// which is what a boot ROM that does not know about it would want.
//
// Each channel is a square wave of +-volume around 0, as in ubee512;
// the four together stay within +-3060.
//============================================================================

module mb_sn76489
(
	input                 clk,
	input                 reset,
	input                 ce_pix,     // 13.5 MHz dot enable (average)
	input                 en,         // the chip is fitted
	input                 wr,         // a write to $10-$13 (one-shot)
	input           [7:0] din,
	output reg signed [15:0] audio = 16'sd0
);

// clock / 16 = 13.5 MHz / 64
reg [5:0] pdiv = 6'd0;
reg       tick = 1'b0;
always @(posedge clk) begin
	tick <= 1'b0;
	if (ce_pix) begin
		pdiv <= pdiv + 6'd1;
		if (pdiv == 6'd63) tick <= 1'b1;
	end
end

reg  [2:0] latch = 3'd0;
reg  [9:0] per0 = 10'd0, per1 = 10'd0, per2 = 10'd0;
reg  [3:0] att0 = 4'hF, att1 = 4'hF, att2 = 4'hF, att3 = 4'hF;
reg  [2:0] nctl = 3'd0;
reg        nrst = 1'b0;

always @(posedge clk) begin
	nrst <= 1'b0;
	if (reset | ~en) begin
		latch <= 3'd0;
		att0 <= 4'hF; att1 <= 4'hF; att2 <= 4'hF; att3 <= 4'hF;
	end
	else if (wr) begin
		if (din[7]) begin
			latch <= din[6:4];
			case (din[6:4])
				3'd0: per0[3:0] <= din[3:0];
				3'd1: att0      <= din[3:0];
				3'd2: per1[3:0] <= din[3:0];
				3'd3: att1      <= din[3:0];
				3'd4: per2[3:0] <= din[3:0];
				3'd5: att2      <= din[3:0];
				3'd6: begin nctl <= din[2:0]; nrst <= 1'b1; end
				3'd7: att3      <= din[3:0];
			endcase
		end
		else begin
			case (latch)
				3'd0: per0[9:4] <= din[5:0];
				3'd1: att0      <= din[3:0];
				3'd2: per1[9:4] <= din[5:0];
				3'd3: att1      <= din[3:0];
				3'd4: per2[9:4] <= din[5:0];
				3'd5: att2      <= din[3:0];
				3'd6: begin nctl <= din[2:0]; nrst <= 1'b1; end
				3'd7: att3      <= din[3:0];
			endcase
		end
	end
end

// tone counters: count down, reload, flip the output
reg [9:0] cnt0 = 10'd1, cnt1 = 10'd1, cnt2 = 10'd1;
reg       out0 = 1'b0, out1 = 1'b0, out2 = 1'b0;
reg       t2_rise = 1'b0;                     // tone 3 went high: the noise's "period 3" clock

always @(posedge clk) begin
	t2_rise <= 1'b0;
	if (tick) begin
		if (cnt0 == 10'd1) begin cnt0 <= per0; out0 <= ~out0; end else cnt0 <= cnt0 - 10'd1;
		if (cnt1 == 10'd1) begin cnt1 <= per1; out1 <= ~out1; end else cnt1 <= cnt1 - 10'd1;
		if (cnt2 == 10'd1) begin cnt2 <= per2; out2 <= ~out2; t2_rise <= ~out2; end else cnt2 <= cnt2 - 10'd1;
	end
end
// (a period of 0 reloads 0, which counts down through 1023 .. 1: 1024 ticks)

// noise
reg  [6:0]  ncnt = 7'd1;
reg  [14:0] lfsr = 15'h4000;
wire        nfb  = nctl[2] ? (lfsr[0] ^ lfsr[1]) : lfsr[0];
reg         nshift;

always @(*) begin
	nshift = 1'b0;
	if (nctl[1:0] == 2'b11) nshift = t2_rise;
	else if (tick && ncnt == 7'd1) nshift = 1'b1;
end

always @(posedge clk) begin
	if (tick) begin
		if (ncnt == 7'd1)
			case (nctl[1:0])
				2'b00:   ncnt <= 7'd32;
				2'b01:   ncnt <= 7'd64;
				default: ncnt <= 7'd0;          // 128
			endcase
		else ncnt <= ncnt - 7'd1;
	end
	if (nrst) lfsr <= 15'h4000;
	else if (nshift) lfsr <= {nfb, lfsr[14:1]};
end

// volume: 2 dB steps, 765 at full
function [9:0] vol(input [3:0] a);
	case (a)
		4'd0: vol = 10'd765;  4'd1: vol = 10'd608;  4'd2: vol = 10'd483;  4'd3: vol = 10'd383;
		4'd4: vol = 10'd305;  4'd5: vol = 10'd242;  4'd6: vol = 10'd192;  4'd7: vol = 10'd153;
		4'd8: vol = 10'd121;  4'd9: vol = 10'd96;   4'd10: vol = 10'd76;  4'd11: vol = 10'd61;
		4'd12: vol = 10'd48;  4'd13: vol = 10'd38;  4'd14: vol = 10'd30;  default: vol = 10'd0;
	endcase
endfunction

wire signed [15:0] v0 = {6'd0, vol(att0)};
wire signed [15:0] v1 = {6'd0, vol(att1)};
wire signed [15:0] v2 = {6'd0, vol(att2)};
wire signed [15:0] v3 = {6'd0, vol(att3)};

always @(posedge clk)
	audio <= en ? ((out0 ? v0 : -v0) + (out1 ? v1 : -v1) + (out2 ? v2 : -v2) + (lfsr[0] ? v3 : -v3)) : 16'sd0;

endmodule
