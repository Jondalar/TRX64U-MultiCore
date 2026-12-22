// T259 P5: the timing guard (cores/common/av_guard.v) in front of the foundation block (av_port.v, mode 2), as the large cores wire it: the port's
// mode is the register's while ok, else 0. A raster generator changes its line length and lines per field at a field start; the checker counts,
// per phase, the clocks the port is lit (a word not 0, SYNCn low or FB high) and the clocks it is black (every word 0, SYNCn high, FB low):
//   inside the band (15 kHz band, the defaults, F_CLK 32 MHz):  the C64's PAL raster 2016 x 312 and NTSC raster 2080 x 263 open within four
//                    fields and stay lit to the phase's end
//   outside the band: a 31 kHz raster (1008 clocks a line, 525 lines) is black from its second line on; 15 kHz lines at 100 Hz fields
//                    (2016 x 156) are black from the end of the first short field on; a raster that stops (no hs, no vs) is black within the
//                    band's longest line (2133 clocks)
//   the band is the parameters: a second guard with a 31 kHz band (30-33 kHz, 55-65 Hz) passes the 31 kHz raster and blacks out the 15 kHz one
//                    (its ok is watched; the port behind it is the same wiring as the first guard's)
// PASS tb_av_guard when every phase does what it must.
`timescale 1ns / 1ps

module tb_av_guard;
    reg clk = 1'b0;
    always #5 clk = ~clk;

    // ---- the raster: L clocks a line, N lines a field, three broad lines; the next L / N are taken at a field start
    integer L = 2016, N = 312, nL = 2016, nN = 312, hc = 0, ly = 0, stop = 0;
    reg hs = 1'b0, vs = 1'b0, cs = 1'b0, de = 1'b0;
    always @(posedge clk) if (!stop) begin
        hs <= hc < L / 14;
        vs <= ly < 3;
        cs <= (ly < 3) ? (hc < L - L / 14) : (hc < L / 14);
        de <= ly >= 20 && hc >= L / 5 && hc < L - L / 20;
        if (hc >= L - 1) begin
            hc <= 0;
            if (ly >= N - 1) begin ly <= 0; L <= nL; N <= nN; end else ly <= ly + 1;
        end else hc <= hc + 1;
    end else begin hs <= 1'b0; vs <= 1'b0; cs <= 1'b0; de <= 1'b0; end

    wire ok15, ok31;
    av_guard g15 (.clk(clk), .hs(hs), .vs(vs), .ok(ok15));
    av_guard #(.LINE_MIN(30000), .LINE_MAX(33000), .FIELD_MIN(55), .FIELD_MAX(65)) g31 (.clk(clk), .hs(hs), .vs(vs), .ok(ok31));
    wire [7:0] r15, g15w, b15;
    wire s15, f15;
    av_port p15 (.clk(clk), .mode(ok15 ? 2'd2 : 2'd0), .vmode(2'd0), .v60(1'b0), .hs(hs), .cs(cs), .de(de), .rgb(24'h808080),
        .av_r(r15), .av_g(g15w), .av_b(b15), .av_syn_n(s15), .av_fb(f15));
    wire lit15 = r15 != 0 || g15w != 0 || b15 != 0 || !s15 || f15;
    wire lit31 = ok31;

    // ---- per phase: clocks since the phase began, the first lit clock, lit / black counts after a given clock
    integer t = 0, t_ph = 0, first15 = -1, first31 = -1, lit15_after = 0, blk15_after = 0, lit31_after = 0, blk31_after = 0, from = 0, last_dark15 = -1;
    always @(negedge clk) begin
        t = t + 1;
        if (lit15 && first15 < 0) first15 = t - t_ph;
        if (lit31 && first31 < 0) first31 = t - t_ph;
        if (!lit15) last_dark15 = t - t_ph;
        if (t - t_ph >= from) begin
            if (lit15) lit15_after = lit15_after + 1; else blk15_after = blk15_after + 1;
            if (lit31) lit31_after = lit31_after + 1; else blk31_after = blk31_after + 1;
        end
    end
    task begin_phase(input integer f); begin t_ph = t; from = f; first15 = -1; first31 = -1; lit15_after = 0; blk15_after = 0; lit31_after = 0; blk31_after = 0; last_dark15 = -1; end endtask
    // the first clock of the first field with the new L / N (the raster takes them at the end of a field)
    task at_field_start; begin @(posedge clk); while (!(ly == 0 && hc == 0 && L == nL && N == nN)) @(posedge clk); end endtask

    integer fails = 0;
    task check(input [8*80-1:0] what, input integer cond);
        begin if (!cond) begin fails = fails + 1; $display("FAIL %0s", what); end end
    endtask

    initial begin
        // 1: PAL 2016 x 312 from power-up: opens within four fields (about 2.5 M clocks), lit from then on
        begin_phase(0);
        repeat (5 * 2016 * 312) @(posedge clk);
        $display("phase 1 PAL 2016 x 312: lit from clock %0d (dark until %0d), %0d clocks lit / %0d black since", first15, last_dark15, lit15_after, blk15_after);
        check("PAL raster opens within four fields", first15 > 0 && first15 <= 4 * 2016 * 312);
        check("PAL raster stays lit once open", last_dark15 < first15 + 20);
        check("31 kHz guard keeps the 15 kHz raster black", lit31_after == 0);
        // 2: 31 kHz, 1008 x 525: black from the second line on (the first short line ends at most 1008 clocks after the change)
        nL = 1008; nN = 525; at_field_start; begin_phase(2 * 1008 + 16);
        repeat (6 * 1008 * 525) @(posedge clk);
        $display("phase 2 31 kHz 1008 x 525: %0d lit / %0d black from the second line on; the 31 kHz guard: lit from %0d, %0d lit / %0d black", lit15_after, blk15_after, first31, lit31_after, blk31_after);
        check("31 kHz raster black on the 15 kHz guard", lit15_after == 0 && blk15_after > 1000000);
        check("31 kHz raster passes the 31 kHz guard", first31 > 0 && first31 <= 4 * 1008 * 525);
        // 3: back to PAL
        nL = 2016; nN = 312; at_field_start; begin_phase(0);
        repeat (5 * 2016 * 312) @(posedge clk);
        $display("phase 3 PAL again: lit from clock %0d (dark until %0d)", first15, last_dark15);
        check("PAL raster opens again", first15 > 0 && first15 <= 5 * 2016 * 312 && last_dark15 < first15 + 20);
        // 4: 15 kHz lines, 100 Hz fields: black once the first short field ends
        nN = 156; at_field_start; begin_phase(156 * 2016 + 16);
        repeat (4 * 2016 * 156) @(posedge clk);
        $display("phase 4 2016 x 156 (100 Hz): %0d lit / %0d black after the first short field", lit15_after, blk15_after);
        check("100 Hz fields black", lit15_after == 0 && blk15_after > 900000);
        // 5: NTSC 2080 x 263
        nL = 2080; nN = 263; at_field_start; begin_phase(0);
        repeat (5 * 2080 * 263) @(posedge clk);
        $display("phase 5 NTSC 2080 x 263: lit from clock %0d (dark until %0d)", first15, last_dark15);
        check("NTSC raster opens and stays lit", first15 > 0 && first15 <= 5 * 2080 * 263 && last_dark15 < first15 + 20);
        // 6: the raster stops: black within the band's longest line (2133 clocks) plus the port's pipeline
        @(posedge clk); while (hc != 1000) @(posedge clk);
        stop = 1; begin_phase(2133 + 16);
        repeat (100000) @(posedge clk);
        $display("phase 6 stopped: %0d lit / %0d black after 2149 clocks", lit15_after, blk15_after);
        check("stopped raster black", lit15_after == 0 && blk15_after > 90000);
        if (fails == 0) $display("PASS tb_av_guard");
        else $display("FAIL tb_av_guard: %0d checks", fails);
        $finish;
    end
endmodule
