// T259 D24: av_retime.v (cores/nes/trx) against a machine that stalls. Two machines, one run each (-DAMIGA for the second):
//   default  NES-like: wclk 100 MHz, a dot every 21.477272 / 4 MHz (NCO), 341 dots a line, 262 lines, hs 25 dots, vs 3 lines; stalls: a hold of
//            40-300 wclk at random dots (about 0.85 % of the time, no catch-up), MODE 2 (LP = the machine's mean line - 1)
//   HEAVY    more stalls (NES 3.4 % of the time; Amiga 10.8 %, more than its catch-up pays: ticks are lost, as on the A1200, T188 §5)
//   PAUSE    the machine stops for two fields at field 5 (a pause, a reset): the replay runs dry; the line in progress and the blank lines after
//            it keep LP, the replay starts again on its own
//   SMALL    a ring of 2048 in distributed RAM (SNES, Neo Geo), TARGET 1024
//   CW3      3 bits a colour kept, as the ZX Next (the order check is left out: the sample's tag needs all 8)
//   AMIGA    wclk = rclk, a tick in 9 of 10 clocks (amiga_ce.v), 1816 ticks a line, 312 lines, hs 128 ticks, vs 3 lines; stalls of 10-120 clocks
//            with catch-up (a tick in every clock while a debt is open, up to 4095), MODE 1 (LP = SPL x 10/9)
// rgb carries {line[9:0], x[11:0], 2'b0} of the sample, so the order of the output is checked against the input.
// Checks after the replay has started: every output line (hs rising to hs rising) is LP rclk long; the samples of a stream line come out in
// order and complete (x = previous + 1 within the line); a blank line has no picture (de 0) and comes only before the stream's vsync (the
// stream line before it is at least lpf - 6); no underrun (a blank line that is not an insert) after the start.
`timescale 1ns / 1ps
module tb;
`ifdef AMIGA
    localparam integer SPL = 1816, LPF = 312, HSW = 128, AW = 14, TARGET = 8192, MODE = 1;
`elsif SMALL
    localparam integer SPL = 341, LPF = 262, HSW = 25, AW = 11, TARGET = 1024, MODE = 2;
`else
    localparam integer SPL = 341, LPF = 262, HSW = 25, AW = 13, TARGET = 4096, MODE = 2;
`endif
    reg rclk = 0; always #15.859 rclk = ~rclk;           // 31.527778 MHz
`ifdef AMIGA
    wire wclk = rclk;
`else
    reg wclk = 0; always #5 wclk = ~wclk;               // 100 MHz
`endif
    // ---- the machine
    reg [31:0] nco = 0; reg we = 0; integer x = 0, y = 0, stall = 0, debt = 0; reg [3:0] ph = 0;
`ifdef PAUSE
    initial begin #(LPF * 64000.0 * 5); force we = 1'b0; #(LPF * 64000.0 * 2); release we; end
`endif
    integer seed = 7;
    wire hs = x < HSW, vs = y < 3, de = (x >= 100 && x < SPL - 20) && (y >= 20 && y < LPF - 10);
    wire [23:0] rgb = {y[9:0], x[11:0], 2'b00};
    always @(posedge wclk) begin
        we <= 0;
`ifdef AMIGA
        ph <= (ph == 9) ? 0 : ph + 1;
        if (stall > 0) begin stall <= stall - 1; if (ph != 9 && debt < 4095) debt <= debt + 1; end
        else begin
`ifdef HEAVY
            if ($urandom(seed) % 600 == 0) stall <= 10 + $urandom(seed) % 110;   // about 10.8 % of the clocks: more than the catch-up pays, ticks are lost
`else
            if ($urandom(seed) % 4000 == 0) stall <= 10 + $urandom(seed) % 110;
`endif
            if (ph != 9 || debt > 0) begin
                we <= 1; if (ph == 9) debt <= debt - 1;
            end
        end
`else
        {ph[0], nco} <= {1'b0, nco} + 33'd230610460;      // 2^32 x 5.369318 / 100
        if (stall > 0) stall <= stall - 1;
        else begin
`ifdef HEAVY
            if ($urandom(seed) % 5000 == 0) stall <= 40 + $urandom(seed) % 260;   // about 3.4 % of the time
`else
            if ($urandom(seed) % 20000 == 0) stall <= 40 + $urandom(seed) % 260;
`endif
            if (nco + 32'd230610460 < nco) we <= 1;
        end
`endif
    end
    // advance the raster after each sample is taken
    always @(posedge wclk) if (we) begin
        if (x == SPL - 1) begin x <= 0; y <= (y == LPF - 1) ? 0 : y + 1; end else x <= x + 1;
    end
    wire hs_o, vs_o, cs_o, de_o; wire [23:0] rgb_o;
`ifdef CW3
    localparam integer CW = 3;
`else
    localparam integer CW = 8;
`endif
    av_retime #(.AW(AW), .CW(CW), .TARGET(TARGET), .MODE(MODE), .RAM(AW <= 11 ? "distributed" : "block")) dut (.wclk(wclk), .we(we), .hs(hs), .vs(vs), .cs(hs | vs), .de(de), .rgb(rgb),
        .rclk(rclk), .hs_o(hs_o), .vs_o(vs_o), .cs_o(cs_o), .de_o(de_o), .rgb_o(rgb_o));
    // ---- checks
    integer lps = 0, fails = 0, bad = 0, lines = 0, ins = 0, per = 0, lp0 = -1, started = 0, last_y = -1, last_x = -1, sl = 0;
    reg hs_d = 0; reg [23:0] rgb_d = 0; reg de_d = 0;
    always @(posedge rclk) begin
        hs_d <= hs_o; per <= per + 1;
        if (!started && dut.run) started <= 1;
        if (hs_o && !hs_d) begin
            if (started) sl <= sl + 1;
            if (started && sl > 3) begin
                // every line is LP long: the LP at its start, or (MODE 2, LP changed during the line) one between that and the LP now
                if (lp0 < 0) lp0 <= per;
                else if (!((per >= lps && per <= dut.lp) || (per <= lps && per >= dut.lp)) && fails < 20) begin fails = fails + 1; $display("FAIL line %0d: %0d rclk, want %0d..%0d", lines, per, lps, dut.lp); end
            end
            per <= 1; lines <= lines + 1; lps <= dut.lp;
        end
        // the stream order: a new sample (rgb changed) is the next x of its line, or x 0 of the next line
        if (CW == 8 && started && dut.run && !dut.blank && rgb_o != rgb_d) begin
            if (last_y >= 0 && rgb_o[13:2] != 0 && !(rgb_o[23:14] == last_y && rgb_o[13:2] == last_x + 1) && fails < 20) begin
                fails = fails + 1; $display("FAIL order: line %0d x %0d after line %0d x %0d", rgb_o[23:14], rgb_o[13:2], last_y, last_x);
            end
            last_y = rgb_o[23:14]; last_x = rgb_o[13:2];
        end
        rgb_d <= rgb_o;
        if (dut.r_ins) begin
            ins <= ins + 1;
            if (dut.lpf > 0 && (dut.lc + 6 < dut.lpf || dut.lc >= dut.lpf) && fails < 20) begin fails = fails + 1; $display("FAIL insert at stream line %0d of %0d", dut.lc, dut.lpf); end
        end
`ifndef PAUSE
        if (started && dut.r_bad && fails < 20) begin fails = fails + 1; $display("FAIL underrun/overrun at line %0d (fill %0d)", lines, dut.fill); end
`else
        if (dut.r_bad) bad <= bad + 1;
`endif
        if (dut.blank && de_o && fails < 20) begin fails = fails + 1; $display("FAIL picture in a blank line"); end
    end
    initial begin
        #((LPF * 64000.0) * 12);                                    // 12 fields
        $display("lines %0d, line period %0d rclk, inserts %0d, LP %0d, SPL %0d, started %0d, runs dry %0d, running at the end %0d", lines, lp0, ins, dut.lp, dut.spl, started, bad, dut.run);
`ifdef PAUSE
        if (bad == 0 || !dut.run) begin fails = fails + 1; $display("FAIL the pause did not run the replay dry, or it did not start again"); end
`endif
        if (!started) begin fails = fails + 1; $display("FAIL the replay never started"); end
        if (fails == 0) $display("PASS tb_av_retime"); else $display("FAIL tb_av_retime (%0d)", fails);
        $finish;
    end
endmodule
